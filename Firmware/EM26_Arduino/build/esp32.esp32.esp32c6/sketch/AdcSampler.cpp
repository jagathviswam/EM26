#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\AdcSampler.cpp"
/**
 * @file AdcSampler.cpp
 * @brief Anti-Ghosting 3-Phase Analog Sampling Engine Implementation
 */

#include "AdcSampler.h"
#include "driver/gpio.h"
#include <math.h>

AdcSampler MeterSampler;
uint16_t AdcSampler::s_sampleBuffer[SAMPLES_PER_BURST];

AdcSampler::AdcSampler() : _isPaused(false) {
}

void AdcSampler::begin() {
    // Sanitize GPIO mux and disable internal pullup/pulldown resistors on all 6 analog channels
    // (Especially important for IO5, which is MTDI/JTAG on ESP32-C6)
    const gpio_num_t analogPins[] = {
        (gpio_num_t)PIN_VOLTAGE_PHASE_A,
        (gpio_num_t)PIN_VOLTAGE_PHASE_B,
        (gpio_num_t)PIN_VOLTAGE_PHASE_C,
        (gpio_num_t)PIN_CURRENT_PHASE_A,
        (gpio_num_t)PIN_CURRENT_PHASE_B,
        (gpio_num_t)PIN_CURRENT_PHASE_C
    };

    for (int i = 0; i < 6; i++) {
        gpio_reset_pin(analogPins[i]);
        gpio_pullup_dis(analogPins[i]);
        gpio_pulldown_dis(analogPins[i]);
    }

    analogReadResolution(ADC_RESOLUTION_BITS);

    // Configure 11dB attenuation (up to 3.3V full scale) on all 6 channels
    analogSetPinAttenuation(PIN_VOLTAGE_PHASE_A, ADC_11db);
    analogSetPinAttenuation(PIN_VOLTAGE_PHASE_B, ADC_11db);
    analogSetPinAttenuation(PIN_VOLTAGE_PHASE_C, ADC_11db);

    analogSetPinAttenuation(PIN_CURRENT_PHASE_A, ADC_11db);
    analogSetPinAttenuation(PIN_CURRENT_PHASE_B, ADC_11db);
    analogSetPinAttenuation(PIN_CURRENT_PHASE_C, ADC_11db);

    Serial.println("[adc] 3-Phase ADC initialized (12-bit, 11dB attenuation, pins sanitized, 6 channels configured).");
}

void AdcSampler::setPaused(bool paused) {
    _isPaused = paused;
}

bool AdcSampler::isPaused() const {
    return _isPaused;
}

/**
 * @brief Sample a single analog channel in a continuous burst with anti-ghosting protection.
 */
ChannelRawResult AdcSampler::sampleChannel(uint8_t pin) {
    ChannelRawResult result;
    memset(&result, 0, sizeof(result));

    result.stats.minVal = 4095;
    result.stats.maxVal = 0;

    if (_isPaused) {
        return result;
    }

    // -------------------------------------------------------------------------
    // ANTI-GHOSTING STEP 1: Channel Switching Settling Delay
    // Allows the analog input line to settle after the internal MUX switches.
    // -------------------------------------------------------------------------
    delayMicroseconds(MUX_SETTLE_DELAY_US);

    // -------------------------------------------------------------------------
    // ANTI-GHOSTING STEP 2: Dummy Reads
    // Flushes residual charge left in the internal Sample & Hold (S/H) capacitor
    // from the previously sampled channel before capturing true data.
    // -------------------------------------------------------------------------
    for (int d = 0; d < MUX_DUMMY_READ_COUNT; d++) {
        (void)analogRead(pin);
        delayMicroseconds(10);
    }

    // -------------------------------------------------------------------------
    // STEP 3: Coherent Burst Capture (2000 samples @ 100us = 200ms = 10 AC cycles)
    // Uses pacing against micros() to eliminate sampling jitter.
    // -------------------------------------------------------------------------
    uint64_t sum = 0;
    uint32_t burstStartUs = micros();

    for (int i = 0; i < SAMPLES_PER_BURST; i++) {
        uint32_t tTarget = burstStartUs + (i * SAMPLE_INTERVAL_US);
        while ((int32_t)(micros() - tTarget) < 0) {
            // Precise wait for exact 100 us grid
        }

        int val = analogRead(pin);
        s_sampleBuffer[i] = (uint16_t)val;
        sum += val;

        if (val < result.stats.minVal) result.stats.minVal = val;
        if (val > result.stats.maxVal) result.stats.maxVal = val;
    }

    // Calculate DC Center (Midpoint offset)
    result.stats.dcCenter = (float)sum / SAMPLES_PER_BURST;
    result.stats.peakToPeak = result.stats.maxVal - result.stats.minVal;

    // -------------------------------------------------------------------------
    // STEP 4: True RMS Calculation
    // Sums the squares of AC deviations around the DC center.
    // -------------------------------------------------------------------------
    double squareSum = 0.0;
    for (int i = 0; i < SAMPLES_PER_BURST; i++) {
        float ac = (float)s_sampleBuffer[i] - result.stats.dcCenter;
        squareSum += (double)ac * (double)ac;
    }
    result.stats.rawRms = sqrt(squareSum / SAMPLES_PER_BURST);

    // -------------------------------------------------------------------------
    // STEP 5: Zero-Crossing Detection (Line Frequency & Phase Angle)
    // -------------------------------------------------------------------------
    int zeroCrossCount = 0;
    uint32_t firstCrossUs = 0;
    uint32_t lastCrossUs = 0;
    float dc = result.stats.dcCenter;

    // Hysteresis threshold to ignore noise near the center line
    float hyst = (result.stats.peakToPeak > 100) ? (result.stats.peakToPeak * 0.05f) : 10.0f;

    for (int i = 1; i < SAMPLES_PER_BURST - 1; i++) {
        // Detect clean rising zero-crossing
        if (s_sampleBuffer[i - 1] < (dc - hyst) && s_sampleBuffer[i] >= dc) {
            uint32_t crossTime = burstStartUs + (i * SAMPLE_INTERVAL_US);
            if (zeroCrossCount == 0) {
                firstCrossUs = crossTime;
            }
            lastCrossUs = crossTime;
            zeroCrossCount++;
        }
    }

    result.firstZeroCrossUs = firstCrossUs;

    // If we detected at least 4 full cycles, compute line frequency
    if (zeroCrossCount >= 4 && (lastCrossUs > firstCrossUs)) {
        float totalPeriodUs = (float)(lastCrossUs - firstCrossUs);
        float avgPeriodUs = totalPeriodUs / (zeroCrossCount - 1);
        if (avgPeriodUs > 10000.0f && avgPeriodUs < 30000.0f) { // Valid 33Hz - 100Hz range
            result.estimatedFreqHz = 1000000.0f / avgPeriodUs;
        } else {
            result.estimatedFreqHz = NOMINAL_MAINS_FREQ;
        }
    } else {
        result.estimatedFreqHz = NOMINAL_MAINS_FREQ;
    }

    return result;
}

/**
 * @brief Execute sequential sweep across all 6 channels in tightly coupled Phase Groups:
 * Phase A (V_A -> settling -> I_A) -> Phase B (V_B -> settling -> I_B) -> Phase C (V_C -> settling -> I_C).
 * This eliminates the 600 ms gap between voltage and current and enables true Power Factor calculation.
 */
void AdcSampler::sampleAllPhases(ChannelRawResult &vA, ChannelRawResult &vB, ChannelRawResult &vC,
                                 ChannelRawResult &iA, ChannelRawResult &iB, ChannelRawResult &iC) {
    if (_isPaused) return;

    // -------------------------------------------------------------------------
    // Phase A Pair (V_A followed immediately by I_A)
    // -------------------------------------------------------------------------
    vA = sampleChannel(PIN_VOLTAGE_PHASE_A);
    iA = sampleChannel(PIN_CURRENT_PHASE_A);

    // -------------------------------------------------------------------------
    // Phase B Pair (V_B followed immediately by I_B)
    // -------------------------------------------------------------------------
    vB = sampleChannel(PIN_VOLTAGE_PHASE_B);
    iB = sampleChannel(PIN_CURRENT_PHASE_B);

    // -------------------------------------------------------------------------
    // Phase C Pair (V_C followed immediately by I_C)
    // -------------------------------------------------------------------------
    vC = sampleChannel(PIN_VOLTAGE_PHASE_C);
    iC = sampleChannel(PIN_CURRENT_PHASE_C);
}
