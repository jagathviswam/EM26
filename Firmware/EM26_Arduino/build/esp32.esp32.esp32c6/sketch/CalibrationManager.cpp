#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\CalibrationManager.cpp"
/**
 * @file CalibrationManager.cpp
 * @brief Interactive 3-Phase Serial Calibration Manager Implementation
 */

#include "CalibrationManager.h"

CalibrationManager Calibrator;

#define CAL_TIMEOUT_MS  120000UL // 2 minutes timeout

CalibrationManager::CalibrationManager()
    : _state(CAL_STATE_IDLE), _stateEnteredAt(0)
{
    memset(&_tempCal, 0, sizeof(_tempCal));
}

void CalibrationManager::begin() {
    // Load existing calibration from flash if available
    if (!FlashStorage.loadCalibration(_tempCal)) {
        _tempCal.magic = RECORD_MAGIC_NUMBER;
        _tempCal.v1RefRms = 600.0f;
        _tempCal.v2RefRms = 600.0f;
        _tempCal.v3RefRms = 600.0f;
        _tempCal.vCalValid = false;

        _tempCal.i1Scale = 1.0f;
        _tempCal.i2Scale = 1.0f;
        _tempCal.i3Scale = 1.0f;
        _tempCal.iCalValid = false;
    }
}

bool CalibrationManager::isCalibrating() const {
    return (_state != CAL_STATE_IDLE);
}

float CalibrationManager::parseChannelValue(const String &line, const String &key) {
    int idx = line.indexOf(key);
    if (idx < 0) return NAN;
    idx += key.length();
    int comma = line.indexOf(',', idx);
    String val = (comma < 0) ? line.substring(idx) : line.substring(idx, comma);
    val.trim();
    return val.toFloat();
}

void CalibrationManager::startCalibration() {
    _state = CAL_STATE_WAIT_VOLTAGE;
    _stateEnteredAt = millis();

    // Reload latest saved calibration into working buffer
    if (!FlashStorage.loadCalibration(_tempCal)) {
        _tempCal.magic = RECORD_MAGIC_NUMBER;
        _tempCal.v1RefRms = 600.0f;
        _tempCal.v2RefRms = 600.0f;
        _tempCal.v3RefRms = 600.0f;
        _tempCal.i1Scale = 1.0f;
        _tempCal.i2Scale = 1.0f;
        _tempCal.i3Scale = 1.0f;
    }

    Serial.println("\n========================================================");
    Serial.println("   >>> 3-PHASE CALIBRATION MODE INITIATED <<<");
    Serial.println("========================================================");
    Serial.println("STEP 1: Measure phase voltages (V1, V2, V3) with a multimeter.");
    Serial.println("Then send the actual readings in this format:");
    Serial.println("   V1-<volts>,V2-<volts>,V3-<volts>");
    Serial.println("Examples:");
    Serial.println("   3-Phase: V1-230.5,V2-229.8,V3-231.0");
    Serial.println("   1-Phase: V1-230.0,V2-0,V3-0  (V2/V3 uncalibrated)");
    Serial.println("Type 'cancel' to exit anytime.");
    Serial.println("--------------------------------------------------------\n");
}

void CalibrationManager::applyVoltageCalibration(float v1, float v2, float v3) {
    Serial.println("[cal] Capturing ZMPT waveforms on all 3 phases...");

    // Sample all 3 voltage channels
    ChannelRawResult rA = MeterSampler.sampleChannel(PIN_VOLTAGE_PHASE_A);
    ChannelRawResult rB = MeterSampler.sampleChannel(PIN_VOLTAGE_PHASE_B);
    ChannelRawResult rC = MeterSampler.sampleChannel(PIN_VOLTAGE_PHASE_C);

    bool anyCalibrated = false;

    // Phase A
    if (!isnan(v1) && v1 >= 50.0f && v1 <= 350.0f) {
        _tempCal.v1RefRms = rA.stats.rawRms * (NOMINAL_VOLTAGE_RMS / v1);
        Serial.printf("[cal] Phase A: Raw RMS=%.2f, Actual=%.1fV -> New 230V Ref RMS = %.2f\n",
                      rA.stats.rawRms, v1, _tempCal.v1RefRms);
        anyCalibrated = true;
    } else {
        Serial.println("[cal] Phase A: Skipped (no valid voltage given).");
    }

    // Phase B
    if (!isnan(v2) && v2 >= 50.0f && v2 <= 350.0f) {
        _tempCal.v2RefRms = rB.stats.rawRms * (NOMINAL_VOLTAGE_RMS / v2);
        Serial.printf("[cal] Phase B: Raw RMS=%.2f, Actual=%.1fV -> New 230V Ref RMS = %.2f\n",
                      rB.stats.rawRms, v2, _tempCal.v2RefRms);
        anyCalibrated = true;
    } else {
        Serial.println("[cal] Phase B: Skipped (no valid voltage given).");
    }

    // Phase C
    if (!isnan(v3) && v3 >= 50.0f && v3 <= 350.0f) {
        _tempCal.v3RefRms = rC.stats.rawRms * (NOMINAL_VOLTAGE_RMS / v3);
        Serial.printf("[cal] Phase C: Raw RMS=%.2f, Actual=%.1fV -> New 230V Ref RMS = %.2f\n",
                      rC.stats.rawRms, v3, _tempCal.v3RefRms);
        anyCalibrated = true;
    } else {
        Serial.println("[cal] Phase C: Skipped (no valid voltage given).");
    }

    if (anyCalibrated) {
        _tempCal.vCalValid = true;
        Serial.println("\n[cal] >>> VOLTAGE CALIBRATION ACCEPTED <<<");
    } else {
        Serial.println("\n[cal] WARNING: No phase had a valid voltage (50-350V). Voltage calibration unchanged.");
    }

    // Transition to Current Calibration
    _state = CAL_STATE_WAIT_CURRENT;
    _stateEnteredAt = millis();

    Serial.println("\n--------------------------------------------------------");
    Serial.println("STEP 2: Connect a known load and measure currents with a clamp meter.");
    Serial.println("Then send the actual readings in this format:");
    Serial.println("   I1-<amps>,I2-<amps>,I3-<amps>");
    Serial.println("Examples:");
    Serial.println("   3-Phase: I1-2.50,I2-2.45,I3-2.52");
    Serial.println("   1-Phase: I1-2.50,I2-0,I3-0");
    Serial.println("Type 'cancel' to exit.");
    Serial.println("--------------------------------------------------------\n");
}

void CalibrationManager::applyCurrentCalibration(float i1, float i2, float i3) {
    Serial.println("[cal] Capturing SCT-013 waveforms on all 3 phases...");

    ChannelRawResult rA = MeterSampler.sampleChannel(PIN_CURRENT_PHASE_A);
    ChannelRawResult rB = MeterSampler.sampleChannel(PIN_CURRENT_PHASE_B);
    ChannelRawResult rC = MeterSampler.sampleChannel(PIN_CURRENT_PHASE_C);

    auto computeScale = [](const ChannelRawResult &res, float actualAmps) -> float {
        float burdenRms = res.stats.rawRms * ADC_VOLTS_PER_COUNT;
        float secCurrent = burdenRms / CT_BURDEN_RESISTOR_OHMS;
        float theoreticalPrimary = secCurrent * CT_TURNS_RATIO;
        if (theoreticalPrimary < 0.01f) {
            return 0.0f; // No load detected
        }
        return (actualAmps / theoreticalPrimary);
    };

    bool anyCalibrated = false;

    // Phase A Current
    if (!isnan(i1) && i1 >= 0.05f && i1 <= 200.0f) {
        float scale = computeScale(rA, i1);
        if (scale > 0.0f) {
            _tempCal.i1Scale = scale;
            Serial.printf("[cal] Phase A: Raw RMS=%.2f, Actual=%.3fA -> New Scale Factor = %.4f\n",
                          rA.stats.rawRms, i1, scale);
            anyCalibrated = true;
        } else {
            Serial.println("[cal] Phase A: WARNING! Current < 0.01A detected. Connect real load!");
        }
    }

    // Phase B Current
    if (!isnan(i2) && i2 >= 0.05f && i2 <= 200.0f) {
        float scale = computeScale(rB, i2);
        if (scale > 0.0f) {
            _tempCal.i2Scale = scale;
            Serial.printf("[cal] Phase B: Raw RMS=%.2f, Actual=%.3fA -> New Scale Factor = %.4f\n",
                          rB.stats.rawRms, i2, scale);
            anyCalibrated = true;
        } else {
            Serial.println("[cal] Phase B: WARNING! Current < 0.01A detected. Connect real load!");
        }
    }

    // Phase C Current
    if (!isnan(i3) && i3 >= 0.05f && i3 <= 200.0f) {
        float scale = computeScale(rC, i3);
        if (scale > 0.0f) {
            _tempCal.i3Scale = scale;
            Serial.printf("[cal] Phase C: Raw RMS=%.2f, Actual=%.3fA -> New Scale Factor = %.4f\n",
                          rC.stats.rawRms, i3, scale);
            anyCalibrated = true;
        } else {
            Serial.println("[cal] Phase C: WARNING! Current < 0.01A detected. Connect real load!");
        }
    }

    if (anyCalibrated) {
        _tempCal.iCalValid = true;
        Serial.println("\n[cal] >>> CURRENT CALIBRATION ACCEPTED <<<");
    }

    // Save permanently to external flash
    _tempCal.magic = RECORD_MAGIC_NUMBER;
    FlashStorage.saveCalibration(_tempCal);

    // Apply immediately to live calculator
    MeterCalculator.reloadCalibration();

    Serial.println("\n========================================================");
    Serial.println("   >>> 3-PHASE CALIBRATION SAVED & COMPLETE <<<");
    Serial.printf("   V_Refs : [A: %.1f, B: %.1f, C: %.1f]\n", 
                  _tempCal.v1RefRms, _tempCal.v2RefRms, _tempCal.v3RefRms);
    Serial.printf("   I_Scales: [A: %.4f, B: %.4f, C: %.4f]\n", 
                  _tempCal.i1Scale, _tempCal.i2Scale, _tempCal.i3Scale);
    Serial.println("   Saved permanently to GD25Q128 external flash.");
    Serial.println("   Resuming normal live monitoring...");
    Serial.println("========================================================\n");

    _state = CAL_STATE_IDLE;
}

bool CalibrationManager::calibrateDirect(float v1, float v2, float v3, float i1, float i2, float i3) {
    Serial.println("\n========================================================");
    Serial.println("   >>> DIRECT 3-PHASE / 1-PHASE CALIBRATION <<<");
    Serial.println("========================================================");
    Serial.printf("[cal] Target Voltages : V1=%.1fV, V2=%.1fV, V3=%.1fV\n", v1, v2, v3);
    Serial.printf("[cal] Target Currents : I1=%.3fA, I2=%.3fA, I3=%.3fA\n", i1, i2, i3);

    // 1. Reload existing calibration record from external flash as baseline
    if (!FlashStorage.loadCalibration(_tempCal)) {
        _tempCal.magic = RECORD_MAGIC_NUMBER;
        _tempCal.v1RefRms = 600.0f;
        _tempCal.v2RefRms = 600.0f;
        _tempCal.v3RefRms = 600.0f;
        _tempCal.vCalValid = false;
        _tempCal.i1Scale = 1.0f;
        _tempCal.i2Scale = 1.0f;
        _tempCal.i3Scale = 1.0f;
        _tempCal.iCalValid = false;
    }

    bool anyCalibrated = false;

    // 2. Voltage Calibration (if any voltage parameter was specified > 0)
    bool hasVoltReq = (!isnan(v1) && v1 > 0.0f) || (!isnan(v2) && v2 > 0.0f) || (!isnan(v3) && v3 > 0.0f);
    if (hasVoltReq) {
        Serial.println("[cal] Capturing ZMPT waveforms on voltage channels...");
        ChannelRawResult rA = MeterSampler.sampleChannel(PIN_VOLTAGE_PHASE_A);
        ChannelRawResult rB = MeterSampler.sampleChannel(PIN_VOLTAGE_PHASE_B);
        ChannelRawResult rC = MeterSampler.sampleChannel(PIN_VOLTAGE_PHASE_C);

        // Phase A
        if (!isnan(v1) && v1 >= 50.0f && v1 <= 350.0f) {
            _tempCal.v1RefRms = rA.stats.rawRms * (NOMINAL_VOLTAGE_RMS / v1);
            Serial.printf("[cal] Phase A: Raw RMS=%.2f, Actual=%.1fV -> Ref RMS=%.2f\n",
                          rA.stats.rawRms, v1, _tempCal.v1RefRms);
            anyCalibrated = true;
        } else if (!isnan(v1) && v1 == 0.0f) {
            _tempCal.v1RefRms = 0.0f;
        }

        // Phase B
        if (!isnan(v2) && v2 >= 50.0f && v2 <= 350.0f) {
            _tempCal.v2RefRms = rB.stats.rawRms * (NOMINAL_VOLTAGE_RMS / v2);
            Serial.printf("[cal] Phase B: Raw RMS=%.2f, Actual=%.1fV -> Ref RMS=%.2f\n",
                          rB.stats.rawRms, v2, _tempCal.v2RefRms);
            anyCalibrated = true;
        } else if (!isnan(v2) && v2 == 0.0f) {
            _tempCal.v2RefRms = 0.0f;
            Serial.println("[cal] Phase B: Voltage disabled (0.0V / 1-Phase mode).");
        }

        // Phase C
        if (!isnan(v3) && v3 >= 50.0f && v3 <= 350.0f) {
            _tempCal.v3RefRms = rC.stats.rawRms * (NOMINAL_VOLTAGE_RMS / v3);
            Serial.printf("[cal] Phase C: Raw RMS=%.2f, Actual=%.1fV -> Ref RMS=%.2f\n",
                          rC.stats.rawRms, v3, _tempCal.v3RefRms);
            anyCalibrated = true;
        } else if (!isnan(v3) && v3 == 0.0f) {
            _tempCal.v3RefRms = 0.0f;
            Serial.println("[cal] Phase C: Voltage disabled (0.0V / 1-Phase mode).");
        }

        if (anyCalibrated) {
            _tempCal.vCalValid = true;
        }
    }

    // 3. Current Calibration (if any current parameter was specified > 0)
    bool hasCurrReq = (!isnan(i1) && i1 > 0.0f) || (!isnan(i2) && i2 > 0.0f) || (!isnan(i3) && i3 > 0.0f);
    if (hasCurrReq) {
        Serial.println("[cal] Capturing SCT-013 waveforms on current channels...");
        ChannelRawResult rA = MeterSampler.sampleChannel(PIN_CURRENT_PHASE_A);
        ChannelRawResult rB = MeterSampler.sampleChannel(PIN_CURRENT_PHASE_B);
        ChannelRawResult rC = MeterSampler.sampleChannel(PIN_CURRENT_PHASE_C);

        auto computeScale = [](const ChannelRawResult &res, float actualAmps) -> float {
            float burdenRms = res.stats.rawRms * ADC_VOLTS_PER_COUNT;
            float secCurrent = burdenRms / CT_BURDEN_RESISTOR_OHMS;
            float theoreticalPrimary = secCurrent * CT_TURNS_RATIO;
            if (theoreticalPrimary < 0.01f) {
                return 0.0f; // No load detected
            }
            return (actualAmps / theoreticalPrimary);
        };

        bool currCalibrated = false;

        // Phase A Current
        if (!isnan(i1) && i1 >= 0.05f && i1 <= 200.0f) {
            float scale = computeScale(rA, i1);
            if (scale > 0.0f) {
                _tempCal.i1Scale = scale;
                Serial.printf("[cal] Phase A: Raw RMS=%.2f, Actual=%.3fA -> Scale=%.4f\n",
                              rA.stats.rawRms, i1, scale);
                currCalibrated = true;
            } else {
                Serial.println("[cal] Phase A: WARNING! Current < 0.01A detected. Connect real load!");
            }
        } else if (!isnan(i1) && i1 == 0.0f) {
            _tempCal.i1Scale = 0.0f;
        }

        // Phase B Current
        if (!isnan(i2) && i2 >= 0.05f && i2 <= 200.0f) {
            float scale = computeScale(rB, i2);
            if (scale > 0.0f) {
                _tempCal.i2Scale = scale;
                Serial.printf("[cal] Phase B: Raw RMS=%.2f, Actual=%.3fA -> Scale=%.4f\n",
                              rB.stats.rawRms, i2, scale);
                currCalibrated = true;
            }
        } else if (!isnan(i2) && i2 == 0.0f) {
            _tempCal.i2Scale = 0.0f;
            Serial.println("[cal] Phase B: Current disabled (0.0A / 1-Phase mode).");
        }

        // Phase C Current
        if (!isnan(i3) && i3 >= 0.05f && i3 <= 200.0f) {
            float scale = computeScale(rC, i3);
            if (scale > 0.0f) {
                _tempCal.i3Scale = scale;
                Serial.printf("[cal] Phase C: Raw RMS=%.2f, Actual=%.3fA -> Scale=%.4f\n",
                              rC.stats.rawRms, i3, scale);
                currCalibrated = true;
            }
        } else if (!isnan(i3) && i3 == 0.0f) {
            _tempCal.i3Scale = 0.0f;
            Serial.println("[cal] Phase C: Current disabled (0.0A / 1-Phase mode).");
        }

        if (currCalibrated) {
            _tempCal.iCalValid = true;
            anyCalibrated = true;
        }
    }

    if (!anyCalibrated) {
        Serial.println("[cal] Direct calibration produced no valid changes.");
        return false;
    }

    // 4. Save permanently to GD25Q128 external flash & reload active calculator
    _tempCal.magic = RECORD_MAGIC_NUMBER;
    FlashStorage.saveCalibration(_tempCal);
    MeterCalculator.reloadCalibration();

    Serial.println("\n[cal] >>> DIRECT CALIBRATION SAVED & ACTIVE <<<");
    Serial.printf("   V_Refs : [A: %.1f, B: %.1f, C: %.1f]\n", 
                  _tempCal.v1RefRms, _tempCal.v2RefRms, _tempCal.v3RefRms);
    Serial.printf("   I_Scales: [A: %.4f, B: %.4f, C: %.4f]\n", 
                  _tempCal.i1Scale, _tempCal.i2Scale, _tempCal.i3Scale);
    Serial.println("========================================================\n");
    return true;
}

void CalibrationManager::abortCalibration(const char *reason) {
    Serial.printf("\n[cal] CALIBRATION ABORTED: %s\n", reason);
    Serial.println("[cal] Resuming normal live monitoring.\n");
    _state = CAL_STATE_IDLE;
}

void CalibrationManager::update() {
    if (_state != CAL_STATE_IDLE) {
        if (millis() - _stateEnteredAt > CAL_TIMEOUT_MS) {
            abortCalibration("Session timed out (2 minutes with no response)");
        }
    }
}

bool CalibrationManager::handleSerialInput(const String &line) {
    if (line.equalsIgnoreCase("cancel")) {
        if (_state != CAL_STATE_IDLE) {
            abortCalibration("Cancelled by user");
            return true;
        }
        return false;
    }

    if (line.equalsIgnoreCase("calibrate")) {
        startCalibration();
        return true;
    }

    if (_state == CAL_STATE_WAIT_VOLTAGE) {
        if (line.indexOf("V1-") >= 0 || line.indexOf("V2-") >= 0 || line.indexOf("V3-") >= 0) {
            float v1 = parseChannelValue(line, "V1-");
            float v2 = parseChannelValue(line, "V2-");
            float v3 = parseChannelValue(line, "V3-");
            applyVoltageCalibration(v1, v2, v3);
            return true;
        } else {
            Serial.println("[cal] Invalid format! Please enter: V1-<volts>,V2-<volts>,V3-<volts> (or 'cancel')");
            return true;
        }
    }

    if (_state == CAL_STATE_WAIT_CURRENT) {
        if (line.indexOf("I1-") >= 0 || line.indexOf("I2-") >= 0 || line.indexOf("I3-") >= 0) {
            float i1 = parseChannelValue(line, "I1-");
            float i2 = parseChannelValue(line, "I2-");
            float i3 = parseChannelValue(line, "I3-");
            applyCurrentCalibration(i1, i2, i3);
            return true;
        } else {
            Serial.println("[cal] Invalid format! Please enter: I1-<amps>,I2-<amps>,I3-<amps> (or 'cancel')");
            return true;
        }
    }

    return false;
}
