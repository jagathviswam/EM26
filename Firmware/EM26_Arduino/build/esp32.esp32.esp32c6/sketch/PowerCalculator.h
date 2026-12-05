#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\PowerCalculator.h"
/**
 * @file PowerCalculator.h
 * @brief PZEM-6L24 Complete 3-Phase Electrical Parameter Calculator & Energy Accumulator
 * 
 * Computes:
 *   - Phase Voltages (V1, V2, V3) & Line-to-Line Voltages (V12, V23, V31)
 *   - Phase Currents (I1, I2, I3) & Total Current
 *   - Active Power (P), Reactive Power (Q), Apparent Power (S), Power Factor (PF)
 *   - Frequency (Hz)
 *   - Cumulative Active (kWh) and Reactive (kVARh) Energy with SPI Flash Auto-Save
 */

#pragma once

#include <Arduino.h>
#include "Config.h"
#include "AdcSampler.h"
#include "ExternalFlashManager.h"

class PowerCalculator {
public:
    PowerCalculator();

    /**
     * @brief Initialize calculator, load calibration factors and saved energy counters from flash.
     */
    void begin();

    /**
     * @brief Compute all 3-phase parameters from raw ADC burst captures.
     * @param vA Raw statistics for Voltage Phase A
     * @param vB Raw statistics for Voltage Phase B
     * @param vC Raw statistics for Voltage Phase C
     * @param iA Raw statistics for Current Phase A
     * @param iB Raw statistics for Current Phase B
     * @param iC Raw statistics for Current Phase C
     * @return Complete ThreePhaseMeterData structure populated with real engineering units.
     */
    ThreePhaseMeterData computeParameters(const ChannelRawResult &vA, const ChannelRawResult &vB, const ChannelRawResult &vC,
                                         const ChannelRawResult &iA, const ChannelRawResult &iB, const ChannelRawResult &iC);

    /**
     * @brief Reload calibration constants from external SPI flash.
     */
    void reloadCalibration();

    /**
     * @brief Force save accumulated energy to external SPI flash.
     */
    void saveEnergyToFlash();
    inline void saveEnergyImmediate() { saveEnergyToFlash(); }

    /**
     * @brief Reset accumulated energy counters to 0.0 kWh.
     */
    void resetEnergy();

    /**
     * @brief Get the latest calculated 3-phase measurement data.
     */
    const ThreePhaseMeterData& getLatestData() const;

private:
    ThreePhaseMeterData _latestData;
    CalibrationRecord   _cal;
    uint32_t            _lastEnergyCalcTimeMs;
    uint32_t            _lastEnergySaveTimeMs;

    PhaseMeasurement calculateSinglePhase(const ChannelRawResult &vResult,
                                         const ChannelRawResult &iResult,
                                         float vRefRms,
                                         float iScaleFactor,
                                         float lineFreqHz);
};

extern PowerCalculator MeterCalculator;
