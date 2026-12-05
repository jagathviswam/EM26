#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\AdcSampler.h"
/**
 * @file AdcSampler.h
 * @brief Anti-Ghosting 3-Phase Analog Sampling Engine for ESP32-C6
 * 
 * Hardware:
 *   - 3x ZMPT101B Voltage Inputs on IO0, IO1, IO2
 *   - 3x SCT-013 Current Inputs on IO3, IO4, IO5
 * 
 * Anti-Crosstalk Design:
 *   - Contiguous 2,000-sample bursts per channel (200ms = 10 full 50Hz cycles).
 *   - Channel switching delay + dummy read discarding to clear S/H capacitor charge.
 *   - Zero-crossing timestamp capture for line frequency and phase angle measurement.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"

struct ChannelRawResult {
    WaveformStats stats;
    uint32_t firstZeroCrossUs; // Microsecond timestamp of first rising zero-crossing
    float estimatedFreqHz;     // Frequency derived from zero-crossing intervals
};

class AdcSampler {
public:
    AdcSampler();

    /**
     * @brief Configure ADC resolution and pin attenuation for all 6 analog channels.
     */
    void begin();

    /**
     * @brief Pause/resume sampling (called during OTA updates or interactive calibration).
     */
    void setPaused(bool paused);
    bool isPaused() const;

    /**
     * @brief Sample a single analog pin with anti-ghosting settling and dummy reads.
     * @param pin The ADC GPIO pin to sample.
     * @return Raw waveform statistics (DC offset, True RMS counts, min, max, peak-to-peak).
     */
    ChannelRawResult sampleChannel(uint8_t pin);

    /**
     * @brief Execute a complete 3-phase measurement sweep across all 6 channels.
     * Captures V1, V2, V3 and I1, I2, I3 sequentially with proper settling.
     */
    void sampleAllPhases(ChannelRawResult &vA, ChannelRawResult &vB, ChannelRawResult &vC,
                         ChannelRawResult &iA, ChannelRawResult &iB, ChannelRawResult &iC);

private:
    bool _isPaused;
    static uint16_t s_sampleBuffer[SAMPLES_PER_BURST];
};

extern AdcSampler MeterSampler;
