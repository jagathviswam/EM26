#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\CalibrationManager.h"
/**
 * @file CalibrationManager.h
 * @brief Interactive 3-Phase Serial Calibration Manager for EM26
 * 
 * Commands:
 *   calibrate                  -> Starts interactive calibration session
 *   V1-<val>,V2-<val>,V3-<val> -> Submitted when prompted for voltage
 *   I1-<val>,I2-<val>,I3-<val> -> Submitted when prompted for current
 *   cancel                     -> Aborts calibration session
 */

#pragma once

#include <Arduino.h>
#include "Config.h"
#include "ExternalFlashManager.h"
#include "AdcSampler.h"
#include "PowerCalculator.h"

enum CalibState {
    CAL_STATE_IDLE,
    CAL_STATE_WAIT_VOLTAGE,
    CAL_STATE_WAIT_CURRENT
};

class CalibrationManager {
public:
    CalibrationManager();

    void begin();

    /**
     * @brief Process incoming Serial text.
     * @param line Text line entered by user.
     * @return true if line was consumed by calibration, false if it is a general command.
     */
    bool handleSerialInput(const String &line);

    /**
     * @brief Periodic housekeeping (handles 2-minute safety timeout).
     */
    void update();

    /**
     * @brief Check if calibration session is currently active.
     */
    bool isCalibrating() const;

    /**
     * @brief Manually start calibration session.
     */
    void startCalibration();

    /**
     * @brief Abort calibration and resume normal operation.
     */
    void abortCalibration(const char *reason);

    /**
     * @brief Direct programmatic calibration (e.g. from SoftAP web portal or remote command).
     * @param v1 Target Phase A voltage (0 = disabled / uncalibrated, NAN = keep existing)
     * @param v2 Target Phase B voltage (0 = disabled / uncalibrated, NAN = keep existing)
     * @param v3 Target Phase C voltage (0 = disabled / uncalibrated, NAN = keep existing)
     * @param i1 Target Phase A current (0 = disabled / uncalibrated, NAN = keep existing)
     * @param i2 Target Phase B current (0 = disabled / uncalibrated, NAN = keep existing)
     * @param i3 Target Phase C current (0 = disabled / uncalibrated, NAN = keep existing)
     * @return true if calibration was computed and saved to flash, false otherwise.
     */
    bool calibrateDirect(float v1, float v2, float v3, float i1, float i2, float i3);

private:
    CalibState _state;
    uint32_t   _stateEnteredAt;
    CalibrationRecord _tempCal;

    void applyVoltageCalibration(float v1, float v2, float v3);
    void applyCurrentCalibration(float i1, float i2, float i3);
    float parseChannelValue(const String &line, const String &key);
};

extern CalibrationManager Calibrator;
