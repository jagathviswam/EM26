#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\PowerCalculator.cpp"
/**
 * @file PowerCalculator.cpp
 * @brief PZEM-6L24 Complete 3-Phase Electrical Parameter Calculator Implementation
 */

#include "PowerCalculator.h"
#include <math.h>

PowerCalculator MeterCalculator;

// Minimum current threshold (50 mA) below which we consider the line idle
#define CURRENT_NOISE_FLOOR_AMPS    0.05f

// Energy auto-save interval to external flash (every 60 seconds)
#define ENERGY_SAVE_INTERVAL_MS     60000UL

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

PowerCalculator::PowerCalculator()
    : _lastEnergyCalcTimeMs(0), _lastEnergySaveTimeMs(0)
{
    memset(&_latestData, 0, sizeof(_latestData));
    memset(&_cal, 0, sizeof(_cal));
}

void PowerCalculator::begin() {
    reloadCalibration();

    // Load saved cumulative energy from external flash
    EnergyRecord energyRec;
    if (FlashStorage.loadEnergy(energyRec)) {
        _latestData.activeEnergyKwh = energyRec.activeEnergyKwh;
        _latestData.reactiveEnergyKvarh = energyRec.reactiveEnergyKvarh;
        Serial.printf("[calc] Loaded cumulative energy from flash: Active=%.3f kWh, Reactive=%.3f kVARh\n",
                      _latestData.activeEnergyKwh, _latestData.reactiveEnergyKvarh);
    } else {
        _latestData.activeEnergyKwh = 0.0;
        _latestData.reactiveEnergyKvarh = 0.0;
        Serial.println("[calc] No energy record in flash - initialized energy to 0.0 kWh.");
    }

    _lastEnergyCalcTimeMs = millis();
    _lastEnergySaveTimeMs = millis();
}

void PowerCalculator::reloadCalibration() {
    if (!FlashStorage.loadCalibration(_cal)) {
        Serial.println("[calc] WARNING: No calibration found in flash. Using defaults.");
        _cal.v1RefRms = 600.0f; // Typical raw ADC RMS count at 230V RMS
        _cal.v2RefRms = 600.0f;
        _cal.v3RefRms = 600.0f;
        _cal.vCalValid = false;

        _cal.i1Scale = 1.0f;
        _cal.i2Scale = 1.0f;
        _cal.i3Scale = 1.0f;
        _cal.iCalValid = false;
    } else {
        Serial.printf("[calc] Calibration loaded: V_Refs=[%.1f, %.1f, %.1f], I_Scales=[%.3f, %.3f, %.3f]\n",
                      _cal.v1RefRms, _cal.v2RefRms, _cal.v3RefRms,
                      _cal.i1Scale, _cal.i2Scale, _cal.i3Scale);
    }
}

/**
 * @brief Calculate parameters for a single phase.
 */
PhaseMeasurement PowerCalculator::calculateSinglePhase(const ChannelRawResult &vResult,
                                                      const ChannelRawResult &iResult,
                                                      float vRefRms,
                                                      float iScaleFactor,
                                                      float lineFreqHz) {
    PhaseMeasurement p;
    memset(&p, 0, sizeof(p));

    // 1. RMS Voltage
    if (vRefRms <= 0.0f) {
        // Phase explicitly disabled (Single-phase mode)
        p.voltage = 0.0f;
        p.current = 0.0f;
        p.isLoadPresent = false;
        p.powerFactor = 1.0f;
        return p;
    } else if (vRefRms > 10.0f) {
        p.voltage = NOMINAL_VOLTAGE_RMS * (vResult.stats.rawRms / vRefRms);
    } else {
        // Fallback scaling if uncalibrated
        p.voltage = NOMINAL_VOLTAGE_RMS * (vResult.stats.rawRms / 600.0f);
    }
    if (p.voltage < 10.0f) p.voltage = 0.0f; // Clamp disconnected phase noise

    // 2. RMS Current (SCT-013 100A:50mA with 50 ohm burden resistor)
    if (iScaleFactor <= 0.0f) {
        p.current = 0.0f;
    } else {
        float burdenVoltageRms = iResult.stats.rawRms * ADC_VOLTS_PER_COUNT;
        float secondaryCurrent = burdenVoltageRms / CT_BURDEN_RESISTOR_OHMS;
        float rawPrimaryCurrent = secondaryCurrent * CT_TURNS_RATIO;
        p.current = rawPrimaryCurrent * iScaleFactor;
    }

    // 3. Noise Floor Clamping
    if (p.current < CURRENT_NOISE_FLOOR_AMPS) {
        p.current = 0.0f;
        p.isLoadPresent = false;
        p.activePower = 0.0f;
        p.reactivePower = 0.0f;
        p.apparentPower = 0.0f;
        p.powerFactor = 1.0f;
        p.phaseAngleDeg = 0.0f;
        return p;
    }

    p.isLoadPresent = true;

    // 4. Phase Angle & Dynamic Displacement Power Factor
    // Uses the live measured AC period from the voltage channel to eliminate modulo cycle drift
    if (lineFreqHz > 30.0f && lineFreqHz < 80.0f && vResult.firstZeroCrossUs > 0 && iResult.firstZeroCrossUs > 0 && p.current >= 0.08f) {
        float periodUs = 1000000.0f / lineFreqHz;
        int64_t diffUs = (int64_t)iResult.firstZeroCrossUs - (int64_t)vResult.firstZeroCrossUs;

        // Modulo normalized to the exact live AC period
        double modUs = fmod((double)diffUs, (double)periodUs);
        if (modUs < 0) modUs += periodUs;

        // Center on [-period/2, period/2]
        if (modUs > (periodUs / 2.0f)) {
            modUs -= periodUs;
        }

        float rawAngleDeg = (float)(modUs / periodUs) * 360.0f;

        // Apply hardware lead compensation for ZMPT & SCT-013 core phase shift
        float compensatedAngle = rawAngleDeg - CT_HARDWARE_PHASE_LEAD_DEG;

        // Normalize angle to [-180, 180]
        while (compensatedAngle > 180.0f) compensatedAngle -= 360.0f;
        while (compensatedAngle < -180.0f) compensatedAngle += 360.0f;

        p.phaseAngleDeg = compensatedAngle;
        p.powerFactor = fabsf(cosf(compensatedAngle * (M_PI / 180.0f)));

        // Near-unity noise clamp (0.985 - 1.000 regarded as pure resistive load)
        if (p.powerFactor > 0.985f) {
            p.powerFactor = 1.0f;
            p.phaseAngleDeg = 0.0f;
        }
    } else {
        p.phaseAngleDeg = 0.0f;
        p.powerFactor = 1.0f;
    }

    // Clamp Power Factor between 0.00 and 1.00
    if (p.powerFactor > 1.0f) p.powerFactor = 1.0f;
    if (p.powerFactor < 0.0f) p.powerFactor = 0.0f;

    // 5. Apparent, Active, and Reactive Power
    p.apparentPower = p.voltage * p.current;
    p.activePower = p.apparentPower * p.powerFactor;

    float diff = (p.apparentPower * p.apparentPower) - (p.activePower * p.activePower);
    p.reactivePower = (diff > 0.0f) ? sqrtf(diff) : 0.0f;

    return p;
}

ThreePhaseMeterData PowerCalculator::computeParameters(const ChannelRawResult &vA, const ChannelRawResult &vB, const ChannelRawResult &vC,
                                                     const ChannelRawResult &iA, const ChannelRawResult &iB, const ChannelRawResult &iC) {
    // Determine system line frequency (derived primarily from Phase A voltage)
    float systemFreq = vA.estimatedFreqHz;
    if (systemFreq < 40.0f || systemFreq > 70.0f) {
        systemFreq = (vB.estimatedFreqHz >= 40.0f && vB.estimatedFreqHz <= 70.0f) ? vB.estimatedFreqHz : NOMINAL_MAINS_FREQ;
    }
    _latestData.lineFrequency = systemFreq;

    // Calculate each phase individually
    _latestData.phaseA = calculateSinglePhase(vA, iA, _cal.v1RefRms, _cal.i1Scale, systemFreq);
    _latestData.phaseB = calculateSinglePhase(vB, iB, _cal.v2RefRms, _cal.i2Scale, systemFreq);
    _latestData.phaseC = calculateSinglePhase(vC, iC, _cal.v3RefRms, _cal.i3Scale, systemFreq);

    // Line-to-Line Voltages (120-degree balanced 3-phase delta: V_LL = sqrt(Va^2 + Vb^2 + Va*Vb))
    float v1 = _latestData.phaseA.voltage;
    float v2 = _latestData.phaseB.voltage;
    float v3 = _latestData.phaseC.voltage;

    _latestData.vLineAB = sqrtf((v1 * v1) + (v2 * v2) + (v1 * v2));
    _latestData.vLineBC = sqrtf((v2 * v2) + (v3 * v3) + (v2 * v3));
    _latestData.vLineCA = sqrtf((v3 * v3) + (v1 * v1) + (v3 * v1));

    // System Totals
    _latestData.totalCurrent = _latestData.phaseA.current + _latestData.phaseB.current + _latestData.phaseC.current;
    _latestData.totalActivePower = _latestData.phaseA.activePower + _latestData.phaseB.activePower + _latestData.phaseC.activePower;
    _latestData.totalApparentPower = _latestData.phaseA.apparentPower + _latestData.phaseB.apparentPower + _latestData.phaseC.apparentPower;
    _latestData.totalReactivePower = _latestData.phaseA.reactivePower + _latestData.phaseB.reactivePower + _latestData.phaseC.reactivePower;

    if (_latestData.totalApparentPower > 0.5f) {
        _latestData.totalPowerFactor = _latestData.totalActivePower / _latestData.totalApparentPower;
        if (_latestData.totalPowerFactor > 1.0f) _latestData.totalPowerFactor = 1.0f;
    } else {
        _latestData.totalPowerFactor = 1.0f;
    }

    // -------------------------------------------------------------------------
    // Energy Integration (Active kWh & Reactive kVARh)
    // -------------------------------------------------------------------------
    uint32_t nowMs = millis();
    if (_lastEnergyCalcTimeMs == 0) _lastEnergyCalcTimeMs = nowMs;
    uint32_t deltaMs = nowMs - _lastEnergyCalcTimeMs;
    _lastEnergyCalcTimeMs = nowMs;

    if (deltaMs > 0 && deltaMs < 10000) { // Safety check against clock jumps
        double deltaHours = (double)deltaMs / 3600000.0;
        _latestData.activeEnergyKwh += ((double)_latestData.totalActivePower / 1000.0) * deltaHours;
        _latestData.reactiveEnergyKvarh += ((double)_latestData.totalReactivePower / 1000.0) * deltaHours;
    }

    // Auto-save energy to external flash every 60 seconds
    if (nowMs - _lastEnergySaveTimeMs >= ENERGY_SAVE_INTERVAL_MS) {
        saveEnergyToFlash();
        _lastEnergySaveTimeMs = nowMs;
    }

    _latestData.timestamp = (uint32_t)time(nullptr);
    return _latestData;
}

void PowerCalculator::saveEnergyToFlash() {
    FlashStorage.saveEnergy(_latestData.activeEnergyKwh, _latestData.reactiveEnergyKvarh);
}

void PowerCalculator::resetEnergy() {
    _latestData.activeEnergyKwh = 0.0;
    _latestData.reactiveEnergyKvarh = 0.0;
    saveEnergyToFlash();
    Serial.println("[calc] Energy counters reset to 0.0 kWh.");
}

const ThreePhaseMeterData& PowerCalculator::getLatestData() const {
    return _latestData;
}
