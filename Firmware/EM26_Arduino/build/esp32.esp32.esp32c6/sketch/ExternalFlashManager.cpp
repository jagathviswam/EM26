#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\ExternalFlashManager.cpp"
/**
 * @file ExternalFlashManager.cpp
 * @brief High-reliability SPI NOR Flash Driver implementation for GD25Q128ESIGR
 */

#include "ExternalFlashManager.h"
#include "SystemWatchdog.h"
#include <esp_mac.h>

// =============================================================================
// GD25Q128 STANDARD SPI COMMAND OPCODES
// =============================================================================
#define CMD_WRITE_ENABLE        0x06
#define CMD_WRITE_DISABLE       0x04
#define CMD_READ_STATUS_REG1    0x05
#define CMD_READ_DATA           0x03
#define CMD_PAGE_PROGRAM        0x02
#define CMD_SECTOR_ERASE_4KB    0x20
#define CMD_BLOCK_ERASE_64KB    0xD8
#define CMD_CHIP_ERASE          0xC7
#define CMD_READ_JEDEC_ID       0x9F

#define STATUS_BUSY_MASK        0x01   // Bit 0 = Write In Progress (WIP)
#define FLASH_PAGE_SIZE         256    // NOR Flash programming page size

// Global instance
ExternalFlashManager FlashStorage;

ExternalFlashManager::ExternalFlashManager()
    : _spi(FSPI), _isInitialized(false)
{
}

void ExternalFlashManager::select() {
    digitalWrite(PIN_FLASH_CS, LOW);
}

void ExternalFlashManager::deselect() {
    digitalWrite(PIN_FLASH_CS, HIGH);
}

uint8_t ExternalFlashManager::readStatusRegister() {
    select();
    _spi.transfer(CMD_READ_STATUS_REG1);
    uint8_t status = _spi.transfer(0x00);
    deselect();
    return status;
}

void ExternalFlashManager::waitBusy(uint32_t timeoutMs) {
    uint32_t start = millis();
    while ((readStatusRegister() & STATUS_BUSY_MASK) != 0) {
        Watchdog.feed();
        if (millis() - start > timeoutMs) {
            Serial.println("[flash] ERROR: Timeout waiting for busy flag to clear!");
            break;
        }
        delay(2);
    }
}

void ExternalFlashManager::writeEnable() {
    select();
    _spi.transfer(CMD_WRITE_ENABLE);
    deselect();
}

bool ExternalFlashManager::begin() {
    pinMode(PIN_FLASH_CS, OUTPUT);
    deselect();

    // Start hardware SPI on ESP32-C6 FSPI with 10MHz clock for clean signal integrity
    _spi.begin(PIN_FLASH_SCK, PIN_FLASH_MISO, PIN_FLASH_MOSI, PIN_FLASH_CS);
    _spi.setFrequency(10000000); // 10 MHz
    _spi.setDataMode(SPI_MODE0);

    delay(10); // Power-up stabilization delay

    uint32_t jedecId = readJedecId();
    Serial.printf("[flash] Initializing GD25Q128... JEDEC ID: 0x%06X\n", jedecId);

    // GigaDevice GD25Q128: Mfr=0xC8, Memory Type=0x40, Capacity=0x18
    if ((jedecId & 0xFFFF00) == 0xC84000 || jedecId == GD25Q128_JEDEC_ID) {
        Serial.println("[flash] GD25Q128 (16MB NOR Flash) DETECTED and READY.");
        _isInitialized = true;
        return true;
    } else {
        Serial.printf("[flash] WARNING: Unexpected JEDEC ID (0x%06X). Check SPI wiring.\n", jedecId);
        _isInitialized = (jedecId != 0x000000 && jedecId != 0xFFFFFF);
        return _isInitialized;
    }
}

uint32_t ExternalFlashManager::readJedecId() {
    select();
    _spi.transfer(CMD_READ_JEDEC_ID);
    uint8_t mfr = _spi.transfer(0x00);
    uint8_t memType = _spi.transfer(0x00);
    uint8_t capacity = _spi.transfer(0x00);
    deselect();

    return ((uint32_t)mfr << 16) | ((uint32_t)memType << 8) | capacity;
}

bool ExternalFlashManager::isConnected() {
    return _isInitialized;
}

void ExternalFlashManager::readData(uint32_t address, uint8_t *buffer, size_t length) {
    if (!buffer || length == 0) return;

    waitBusy();
    select();
    _spi.transfer(CMD_READ_DATA);
    _spi.transfer((address >> 16) & 0xFF);
    _spi.transfer((address >> 8) & 0xFF);
    _spi.transfer(address & 0xFF);

    for (size_t i = 0; i < length; i++) {
        buffer[i] = _spi.transfer(0x00);
    }
    deselect();
}

bool ExternalFlashManager::eraseSector(uint32_t address) {
    waitBusy();
    writeEnable();

    select();
    _spi.transfer(CMD_SECTOR_ERASE_4KB);
    _spi.transfer((address >> 16) & 0xFF);
    _spi.transfer((address >> 8) & 0xFF);
    _spi.transfer(address & 0xFF);
    deselect();

    waitBusy(1000); // 4KB erase usually takes 45-300ms
    return true;
}

bool ExternalFlashManager::eraseBlock64K(uint32_t address) {
    waitBusy();
    writeEnable();

    select();
    _spi.transfer(CMD_BLOCK_ERASE_64KB);
    _spi.transfer((address >> 16) & 0xFF);
    _spi.transfer((address >> 8) & 0xFF);
    _spi.transfer(address & 0xFF);
    deselect();

    waitBusy(2000); // 64KB erase takes ~150-1000ms
    return true;
}

bool ExternalFlashManager::eraseOfflineArea() {
    Serial.println("[flash] Wiping 15MB offline storage (Sectors 256-4095)...");
    for (uint32_t addr = ADDR_OFFLINE_START; addr < ADDR_OFFLINE_END; addr += 65536) {
        Watchdog.feed();
        eraseBlock64K(addr);
    }
    Serial.println("[flash] 15MB offline storage erased.");
    return true;
}

void ExternalFlashManager::writePage(uint32_t address, const uint8_t *data, size_t length) {
    if (!data || length == 0 || length > FLASH_PAGE_SIZE) return;

    waitBusy();
    writeEnable();

    select();
    _spi.transfer(CMD_PAGE_PROGRAM);
    _spi.transfer((address >> 16) & 0xFF);
    _spi.transfer((address >> 8) & 0xFF);
    _spi.transfer(address & 0xFF);

    for (size_t i = 0; i < length; i++) {
        _spi.transfer(data[i]);
    }
    deselect();

    waitBusy(50); // Page write takes ~0.7ms - 3ms
}

bool ExternalFlashManager::writeData(uint32_t address, const uint8_t *data, size_t length) {
    if (!data || length == 0) return false;

    size_t bytesWritten = 0;
    while (bytesWritten < length) {
        // Calculate page boundary
        uint32_t pageOffset = (address + bytesWritten) % FLASH_PAGE_SIZE;
        size_t chunkSize = FLASH_PAGE_SIZE - pageOffset;
        if (chunkSize > (length - bytesWritten)) {
            chunkSize = length - bytesWritten;
        }

        writePage(address + bytesWritten, data + bytesWritten, chunkSize);
        bytesWritten += chunkSize;
    }

    return true;
}

// =============================================================================
// HIGH-LEVEL STORAGE: WI-FI CREDENTIALS & IDENTITY (SECTOR 0)
// =============================================================================
bool ExternalFlashManager::saveWifiCredentials(const char *ssid, const char *password,
                                               const char *hardwareId, const char *claimToken,
                                               const uint8_t *bssid, int32_t channel) {
    if (!ssid || strlen(ssid) == 0) return false;

    WifiRecord record;
    memset(&record, 0, sizeof(record));
    record.magic = RECORD_MAGIC_NUMBER;
    strncpy(record.ssid, ssid, sizeof(record.ssid) - 1);
    if (password) {
        strncpy(record.password, password, sizeof(record.password) - 1);
    }

    // Hardware ID (defaults to physical factory MAC if null/empty)
    if (hardwareId && strlen(hardwareId) > 0) {
        strncpy(record.hardwareId, hardwareId, sizeof(record.hardwareId) - 1);
    } else {
        uint8_t mac[6];
        if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
            snprintf(record.hardwareId, sizeof(record.hardwareId), "%02X%02X%02X%02X%02X%02X",
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        } else {
            strncpy(record.hardwareId, DEFAULT_HARDWARE_ID, sizeof(record.hardwareId) - 1);
        }
    }

    // Claim Token (defaults to DEFAULT_CLAIM_TOKEN "IM_YOUR_DEVICE" if null/empty)
    if (claimToken && strlen(claimToken) > 0) {
        strncpy(record.claimToken, claimToken, sizeof(record.claimToken) - 1);
    } else {
        strncpy(record.claimToken, DEFAULT_CLAIM_TOKEN, sizeof(record.claimToken) - 1);
    }

    // Store BSSID (MAC of the specific 2.4GHz AP) if provided
    if (bssid) {
        memcpy(record.bssid, bssid, 6);
        record.channel = channel;
        Serial.printf("[flash] Wi-Fi BSSID stored: %02X:%02X:%02X:%02X:%02X:%02X ch=%d\n",
                      bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5], channel);
    }
    record.valid = true;

    eraseSector(ADDR_WIFI_SECTOR);
    bool ok = writeData(ADDR_WIFI_SECTOR, (const uint8_t *)&record, sizeof(record));
    if (ok) {
        Serial.printf("[flash] Wi-Fi credentials saved: SSID='%s', HWID='%s', Token='%s'\n",
                      record.ssid, record.hardwareId, record.claimToken);
    }
    return ok;
}

static bool isCleanAsciiString(const char *s) {
    if (!s || s[0] == '\0' || (uint8_t)s[0] == 0xFF) return false;
    for (size_t i = 0; s[i] != '\0'; i++) {
        if ((uint8_t)s[i] == 0xFF || (unsigned char)s[i] < 32 || (unsigned char)s[i] > 126) {
            return false;
        }
    }
    return true;
}

bool ExternalFlashManager::loadWifiCredentials(WifiRecord &outRecord) {
    memset(&outRecord, 0, sizeof(outRecord));
    readData(ADDR_WIFI_SECTOR, (uint8_t *)&outRecord, sizeof(outRecord));

    if (outRecord.magic == RECORD_MAGIC_NUMBER && outRecord.valid && strlen(outRecord.ssid) > 0) {
        bool needsResave = false;

        // Ensure SSID is clean ASCII
        if (!isCleanAsciiString(outRecord.ssid)) {
            return false;
        }

        // Sanitize hardwareId against 0xFF unwritten flash bytes from older firmware versions
        if (!isCleanAsciiString(outRecord.hardwareId)) {
            uint8_t mac[6];
            if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
                snprintf(outRecord.hardwareId, sizeof(outRecord.hardwareId), "%02X%02X%02X%02X%02X%02X",
                         mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            } else {
                strncpy(outRecord.hardwareId, DEFAULT_HARDWARE_ID, sizeof(outRecord.hardwareId) - 1);
            }
            needsResave = true;
        }

        // Sanitize claimToken against 0xFF unwritten flash bytes from older firmware versions
        if (!isCleanAsciiString(outRecord.claimToken)) {
            strncpy(outRecord.claimToken, DEFAULT_CLAIM_TOKEN, sizeof(outRecord.claimToken) - 1);
            needsResave = true;
        }

        // If newly added fields were corrupt/unwritten from Phase 4, rewrite clean record now
        if (needsResave) {
            Serial.println("[flash] Upgrading older Wi-Fi record in flash with default HWID and Claim Token...");
            saveWifiCredentials(outRecord.ssid, outRecord.password,
                                outRecord.hardwareId, outRecord.claimToken,
                                outRecord.bssid, outRecord.channel);
        }
        return true;
    }
    return false;
}

// =============================================================================
// HIGH-LEVEL STORAGE: CLOUD CREDENTIALS & CERTIFICATES (SECTORS 1 & 2)
// =============================================================================
bool ExternalFlashManager::saveCloudCredentials(const CloudRecord &record) {
    // Erase both Sector 1 and Sector 2 (Cloud record is up to ~4.5KB)
    eraseSector(ADDR_CLOUD_SECTOR);
    eraseSector(ADDR_CLOUD_SECTOR + FLASH_SECTOR_SIZE);

    bool ok = writeData(ADDR_CLOUD_SECTOR, (const uint8_t *)&record, sizeof(record));
    if (ok) {
        Serial.printf("[flash] Cloud credentials saved: DeviceID='%s', Host='%s'\n", 
                      record.deviceId, record.mqttHost);
    }
    return ok;
}

bool ExternalFlashManager::loadCloudCredentials(CloudRecord &outRecord) {
    memset(&outRecord, 0, sizeof(outRecord));
    readData(ADDR_CLOUD_SECTOR, (uint8_t *)&outRecord, sizeof(outRecord));

    if (outRecord.magic == RECORD_MAGIC_NUMBER && outRecord.provisioned &&
        strlen(outRecord.deviceId) > 0 && isCleanAsciiString(outRecord.deviceId)) {
        return true;
    }
    memset(&outRecord, 0, sizeof(outRecord));
    return false;
}

// =============================================================================
// HIGH-LEVEL STORAGE: 3-PHASE CALIBRATION CONSTANTS (SECTOR 3)
// =============================================================================
bool ExternalFlashManager::saveCalibration(const CalibrationRecord &record) {
    eraseSector(ADDR_CALIB_SECTOR);
    bool ok = writeData(ADDR_CALIB_SECTOR, (const uint8_t *)&record, sizeof(record));
    if (ok) {
        CalibrationRecord verifyRecord;
        memset(&verifyRecord, 0, sizeof(verifyRecord));
        readData(ADDR_CALIB_SECTOR, (uint8_t *)&verifyRecord, sizeof(verifyRecord));
        if (verifyRecord.magic == RECORD_MAGIC_NUMBER &&
            memcmp(&record, &verifyRecord, sizeof(record)) == 0) {
            Serial.println("[flash] 3-Phase calibration constants saved and verified in external memory.");
            return true;
        } else {
            Serial.println("[flash] ERROR: Calibration readback verification failed!");
            return false;
        }
    }
    return false;
}

bool ExternalFlashManager::loadCalibration(CalibrationRecord &outRecord) {
    memset(&outRecord, 0, sizeof(outRecord));
    readData(ADDR_CALIB_SECTOR, (uint8_t *)&outRecord, sizeof(outRecord));

    if (outRecord.magic == RECORD_MAGIC_NUMBER) {
        return true;
    }
    return false;
}

// =============================================================================
// HIGH-LEVEL STORAGE: ENERGY COUNTERS (SECTOR 4)
// =============================================================================
bool ExternalFlashManager::saveEnergy(double activeKwh, double reactiveKvarh) {
    EnergyRecord record;
    record.magic = RECORD_MAGIC_NUMBER;
    record.activeEnergyKwh = activeKwh;
    record.reactiveEnergyKvarh = reactiveKvarh;
    record.lastSavedTimestamp = (uint32_t)time(nullptr);

    eraseSector(ADDR_ENERGY_SECTOR);
    return writeData(ADDR_ENERGY_SECTOR, (const uint8_t *)&record, sizeof(record));
}

bool ExternalFlashManager::loadEnergy(EnergyRecord &outRecord) {
    memset(&outRecord, 0, sizeof(outRecord));
    readData(ADDR_ENERGY_SECTOR, (uint8_t *)&outRecord, sizeof(outRecord));

    if (outRecord.magic == RECORD_MAGIC_NUMBER) {
        return true;
    }
    return false;
}

// =============================================================================
// HIGH-LEVEL STORAGE: TELEMETRY INTERVALS (SECTOR 6)
// =============================================================================
bool ExternalFlashManager::saveIntervalConfig(uint32_t onlineMs, uint32_t offlineMs) {
    IntervalConfigRecord record;
    memset(&record, 0, sizeof(record));
    record.magic = RECORD_MAGIC_NUMBER;
    record.onlineIntervalMs = onlineMs;
    record.offlineIntervalMs = offlineMs;

    // Additive checksum
    const uint8_t *p = (const uint8_t *)&record;
    size_t len = sizeof(record) - sizeof(record.checksum);
    uint16_t sum = 0;
    for (size_t i = 0; i < len; i++) sum += p[i];
    record.checksum = sum;

    eraseSector(ADDR_CONFIG_SECTOR);
    return writeData(ADDR_CONFIG_SECTOR, (const uint8_t *)&record, sizeof(record));
}

bool ExternalFlashManager::loadIntervalConfig(IntervalConfigRecord &outRecord) {
    memset(&outRecord, 0, sizeof(outRecord));
    readData(ADDR_CONFIG_SECTOR, (uint8_t *)&outRecord, sizeof(outRecord));

    if (outRecord.magic == RECORD_MAGIC_NUMBER) {
        const uint8_t *p = (const uint8_t *)&outRecord;
        size_t len = sizeof(outRecord) - sizeof(outRecord.checksum);
        uint16_t sum = 0;
        for (size_t i = 0; i < len; i++) sum += p[i];

        if (outRecord.checksum == sum) {
            return true;
        }
    }
    return false;
}

// =============================================================================
// RESET COMMANDS: 'rst' (Factory Reset) & 'e-mem' (Full Memory Wipe)
// =============================================================================

/**
 * @brief Memory Erase ('e-mem' command).
 * Erases Wi-Fi credentials, calibration, and energy logs, but PRESERVES AWS IoT
 * Certificates and Private Keys in Sectors 1 & 2 so cloud access is not lost.
 */
bool ExternalFlashManager::eraseAllMemory() {
    Serial.println("\n[flash] ========================================");
    Serial.println("[flash] MEMORY ERASE TRIGGERED ('e-mem')");
    Serial.println("[flash] Erasing Wi-Fi, Calibration, and Energy counters...");
    Serial.println("[flash] PRESERVING AWS IoT Certificates & Private Key (Sectors 1 & 2)...");

    // 1. Erase Wi-Fi credentials (Sector 0)
    Watchdog.feed();
    eraseSector(ADDR_WIFI_SECTOR);
    Serial.println("[flash]   + Sector 0 (Wi-Fi Credentials) erased.");

    // Sectors 1 & 2 (ADDR_CLOUD_SECTOR): PRESERVED!

    // 2. Erase Calibration parameters (Sector 3)
    Watchdog.feed();
    eraseSector(ADDR_CALIB_SECTOR);
    Serial.println("[flash]   + Sector 3 (Calibration Constants) erased.");

    // 3. Erase Cumulative Energy counters (Sector 4)
    Watchdog.feed();
    eraseSector(ADDR_ENERGY_SECTOR);
    Serial.println("[flash]   + Sector 4 (Energy Registers) erased.");

    // 4. Erase Offline metadata (Sector 5) and buffers
    Watchdog.feed();
    eraseSector(ADDR_OFFLINE_META_SECTOR);
    for (uint32_t s = 6; s <= 15; s++) {
        Watchdog.feed();
        eraseSector(s * FLASH_SECTOR_SIZE);
    }

    // 5. Erase 15MB offline telemetry storage
    eraseOfflineArea();

    Watchdog.feed();
    Serial.println("[flash] 'e-mem' complete: Wi-Fi, Calib, Energy & Offline Data wiped.");
    Serial.println("[flash] AWS IoT Certificates and Private Key PRESERVED.");
    Serial.println("[flash] Restarting ESP32 in 2 seconds...");

    for (int k = 0; k < 20; k++) {
        Watchdog.feed();
        delay(100);
    }
    ESP.restart();
    return true;
}

/**
 * @brief Full Factory Reset ('rst' / 'factory-reset' command).
 * Performs a complete hardware chip erase (0xC7) wiping all 16MB including certificates.
 */
void ExternalFlashManager::factoryReset() {
    Serial.println("\n[flash] ========================================");
    Serial.println("[flash] COMPLETE FACTORY RESET TRIGGERED ('rst' / 'factory-reset')");
    Serial.println("[flash] Performing full 16MB GD25Q128 chip erase...");
    Serial.println("[flash] ALL data (Certificates, Keys, Wi-Fi, Calibration, Energy) will be wiped!");
    Serial.println("[flash] This operation takes ~15 to 30 seconds. Do not power off!");

    Watchdog.feed();
    waitBusy();
    writeEnable();

    select();
    _spi.transfer(CMD_CHIP_ERASE);
    deselect();

    // Poll until chip erase completes with visible progress dots
    uint32_t start = millis();
    while ((readStatusRegister() & STATUS_BUSY_MASK) != 0) {
        Serial.print(".");
        for (int k = 0; k < 10; k++) {
            Watchdog.feed();
            delay(100);
        }
        if (millis() - start > 90000) { // 90-second safety timeout for full 16MB chip
            Serial.println("\n[flash] ERROR: Chip erase timeout!");
            return;
        }
    }

    Watchdog.feed();
    Serial.printf("\n[flash] COMPLETE CHIP ERASE FINISHED! Elapsed: %lu ms\n", millis() - start);
    Serial.println("[flash] Entire external flash is now in factory blank state.");
    Serial.println("[flash] Restarting ESP32 in 2 seconds...");
    Serial.println("[flash] ========================================\n");
    for (int k = 0; k < 20; k++) {
        Watchdog.feed();
        delay(100);
    }
    ESP.restart();
}
