#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\OtaManager.h"
/**
 * @file OtaManager.h
 * @brief Secure Dual-Partition Over-The-Air (OTA) Firmware Updater
 *
 * Downloads new firmware binary over HTTPS into the inactive ESP32 flash partition,
 * verifies image integrity, and triggers a clean restart into the new firmware.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"

class OtaManager {
public:
    OtaManager();

    /**
     * @brief Initialize OTA manager.
     */
    void begin();

    /**
     * @brief Starts an OTA download from an HTTPS URL.
     * @param url Direct download URL for firmware.bin (e.g. AWS S3 presigned URL).
     * @param version Optional version string (e.g. "1.1.0").
     * @param expectedSha256 Optional SHA256 checksum for verification.
     * @return true if update succeeded and reboot scheduled.
     */
    bool startOta(const char *url, const char *version = nullptr, const char *expectedSha256 = nullptr);

    /**
     * @brief Returns true if an OTA update is actively downloading.
     */
    bool isOtaInProgress() const;

    /**
     * @brief Get current OTA download progress percentage (0-100%).
     */
    int getProgressPercent() const;

private:
    bool _isOtaInProgress;
    int  _progressPercent;
};

extern OtaManager OtaUpdater;
