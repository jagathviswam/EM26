#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\ExternalFlashManager.h"
/**
 * @file ExternalFlashManager.h
 * @brief High-reliability SPI NOR Flash Driver for GigaDevice GD25Q128ESIGR
 * 
 * Hardware: Pins CS=18, MOSI=19, MISO=20, SCK=21.
 * Supports structured storage for Wi-Fi, Cloud certificates, 3-Phase Calibration,
 * and Cumulative Energy, along with 'e-mem' (chip wipe) and 'rst' (factory reset).
 */

#pragma once

#include <Arduino.h>
#include <SPI.h>
#include "Config.h"

class ExternalFlashManager {
public:
    ExternalFlashManager();

    /**
     * @brief Initialize SPI bus on custom pins (18, 19, 20, 21) and verify GD25Q128.
     * @return true if JEDEC ID matches GD25Q128 (0xC84018), false otherwise.
     */
    bool begin();

    /**
     * @brief Read the 24-bit JEDEC Manufacturer and Device ID.
     * @return 24-bit ID (Expected 0x00C84018 for GD25Q128).
     */
    uint32_t readJedecId();

    /**
     * @brief Check if the external flash is communicating properly.
     */
    bool isConnected();

    // -------------------------------------------------------------------------
    // High-Level Data Persistence
    // -------------------------------------------------------------------------

    // Wi-Fi Credentials & Identity
    // hardwareId: e.g. "A07723DACAC4" or "0001360wem26" (defaults to DEFAULT_HARDWARE_ID)
    // claimToken: e.g. "IM_YOUR_DEVICE" (defaults to DEFAULT_CLAIM_TOKEN)
    bool saveWifiCredentials(const char *ssid, const char *password,
                             const char *hardwareId = nullptr, const char *claimToken = nullptr,
                             const uint8_t *bssid = nullptr, int32_t channel = 0);
    bool loadWifiCredentials(WifiRecord &outRecord);

    // Cloud Certificates & Connection
    bool saveCloudCredentials(const CloudRecord &record);
    bool loadCloudCredentials(CloudRecord &outRecord);

    // 3-Phase Calibration Factors
    bool saveCalibration(const CalibrationRecord &record);
    bool loadCalibration(CalibrationRecord &outRecord);

    // Energy Counters (kWh)
    bool saveEnergy(double activeKwh, double reactiveKvarh);
    bool loadEnergy(EnergyRecord &outRecord);

    // Online & Offline Telemetry Intervals (Sector 6)
    bool saveIntervalConfig(uint32_t onlineMs, uint32_t offlineMs);
    bool loadIntervalConfig(IntervalConfigRecord &outRecord);

    // -------------------------------------------------------------------------
    // Reset and Erase Routines
    // -------------------------------------------------------------------------

    /**
     * @brief Factory Reset ('rst' command).
     * Erases Wi-Fi and Cloud credentials, resets calibration defaults.
     */
    void factoryReset();

    /**
     * @brief Total Chip Erase ('e-mem' command).
     * Completely wipes the entire 16MB GD25Q128 flash memory.
     */
    bool eraseAllMemory();

    // -------------------------------------------------------------------------
    // Low-Level Flash Operations
    // -------------------------------------------------------------------------
    void readData(uint32_t address, uint8_t *buffer, size_t length);
    bool writeData(uint32_t address, const uint8_t *data, size_t length);
    bool eraseSector(uint32_t address);
    bool eraseBlock64K(uint32_t address);
    bool eraseOfflineArea();

private:
    SPIClass _spi;
    bool _isInitialized;

    void select();
    void deselect();
    void writeEnable();
    void waitBusy(uint32_t timeoutMs = 2000);
    uint8_t readStatusRegister();
    void writePage(uint32_t address, const uint8_t *data, size_t length);
};

// Global singleton instance
extern ExternalFlashManager FlashStorage;
