#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\Config.h"
/**
 * @file Config.h
 * @brief System Configuration, Pin Mapping, and Data Structures for EM26 3-Phase Meter
 * 
 * Hardware: ESP32-C6 + 3x ZMPT101B + 3x SCT-013 + External GD25Q128 SPI NOR Flash
 */

#pragma once

#include <Arduino.h>

// =============================================================================
// FIRMWARE & HARDWARE IDENTIFIERS
// =============================================================================
#define FIRMWARE_VERSION        "v3.0.0"
#define HARDWARE_MODEL          "esp32-c6-em26-3phase"

// =============================================================================
// 3-PHASE ANALOG INPUT PINS (ADC1)
// =============================================================================
// Voltage Transformers (ZMPT101B)
#define PIN_VOLTAGE_PHASE_A     0   // IO0 -> Phase 1 / A Voltage
#define PIN_VOLTAGE_PHASE_B     1   // IO1 -> Phase 2 / B Voltage
#define PIN_VOLTAGE_PHASE_C     2   // IO2 -> Phase 3 / C Voltage

// Current Transformers (SCT-013)
#define PIN_CURRENT_PHASE_A     3   // IO3 -> Phase 1 / A Current
#define PIN_CURRENT_PHASE_B     4   // IO4 -> Phase 2 / B Current
#define PIN_CURRENT_PHASE_C     5   // IO5 -> Phase 3 / C Current

// ADC Electrical Parameters
#define ADC_RESOLUTION_BITS     12                  // 12-bit ADC (0 to 4095)
#define ADC_MAX_COUNTS          4095.0f
#define ADC_REFERENCE_VOLTAGE   3.3f                // 3.3V full scale
#define ADC_VOLTS_PER_COUNT     (ADC_REFERENCE_VOLTAGE / ADC_MAX_COUNTS)

// =============================================================================
// ADC SAMPLING & ANTI-CROSSTALK (S/H CAPACITOR) TIMINGS
// =============================================================================
/**
 * All ADC1 pins share a single internal Sample & Hold (S/H) capacitor on the ESP32.
 * Phase-Grouped Anti-Crosstalk Design:
 *  1. Sample V_phase (1000 samples = 100 ms = 5 full 50 Hz AC cycles).
 *  2. Hardware Settling Delay: 200 µs + 3 dummy ADC reads to fully discharge S/H cap.
 *  3. Immediately sample I_phase (1000 samples = 100 ms = 5 full 50 Hz AC cycles).
 *  4. Cycle drift between V and I is minimized from 600 ms down to only ~100 ms.
 */
#define SAMPLES_PER_BURST       1000                // 1000 samples @ 100 us = 100 ms (5 full 50 Hz AC cycles)
#define SAMPLE_INTERVAL_US      100                 // 100 microseconds between samples
#define MUX_SETTLE_DELAY_US     200                 // Settling time after switching ADC pin (increased to 200 µs)
#define MUX_DUMMY_READ_COUNT    3                   // Discarded dummy conversions to clear S/H capacitor charge
#define CT_HARDWARE_PHASE_LEAD_DEG 2.4f             // Typical phase lead compensation for ZMPT + SCT-013 core

// Mains Nominal Parameters
#define NOMINAL_VOLTAGE_RMS     230.0f              // 230V reference baseline
#define NOMINAL_MAINS_FREQ      50.0f               // 50 Hz nominal line frequency

// SCT-013-000 Transformer Specifications (100A : 50mA)
#define CT_PRIMARY_AMPS         100.0f
#define CT_SECONDARY_AMPS       0.050f              // 50 mA
#define CT_TURNS_RATIO          (CT_PRIMARY_AMPS / CT_SECONDARY_AMPS) // 2000:1
#define CT_BURDEN_RESISTOR_OHMS 50.0f               // 50 Ohm burden resistor

// =============================================================================
// EXTERNAL SPI NOR FLASH (GD25Q128ESIGR - 16 Megabytes / 128 Megabits)
// =============================================================================
#define PIN_FLASH_CS            18  // IO18 -> Chip Select
#define PIN_FLASH_MOSI          19  // IO19 -> Master Out Slave In
#define PIN_FLASH_MISO          20  // IO20 -> Master In Slave Out
#define PIN_FLASH_SCK           21  // IO21 -> Serial Clock

// GD25Q128 JEDEC ID (Manufacturer 0xC8, Memory Type 0x40, Capacity 0x18)
#define GD25Q128_JEDEC_ID       0x00C84018

// Sector Allocation (Each sector is 4096 bytes / 4KB)
#define FLASH_SECTOR_SIZE       4096
#define ADDR_WIFI_SECTOR        0x000000            // Sector 0: Wi-Fi credentials
#define ADDR_CLOUD_SECTOR       0x001000            // Sector 1-2: AWS IoT certificates (8KB allocated)
#define ADDR_CALIB_SECTOR       0x003000            // Sector 3: 3-Phase calibration constants
#define ADDR_ENERGY_SECTOR      0x004000            // Sector 4: Cumulative kWh / kVARh counters
#define ADDR_OFFLINE_META_SECTOR   0x005000         // Sector 5: Offline buffer metadata A (4KB)
#define ADDR_CONFIG_SECTOR         0x006000         // Sector 6: Online & Offline telemetry intervals (4KB)
#define ADDR_OFFLINE_META_SECTOR_B 0x007000         // Sector 7: Offline buffer metadata B (ping-pong backup)

// 15MB Offline Telemetry Storage (Sectors 256 to 4095)
#define ADDR_OFFLINE_START       0x100000           // Sector 256: 1MB offset
#define ADDR_OFFLINE_END         0x1000000          // 16MB end of flash
#define OFFLINE_TOTAL_SECTORS    3840               // 15MB / 4KB = 3840 sectors
#define OFFLINE_RECORD_SIZE      32                 // Compact binary record: TS (4B) + 3x V (12B) + 3x I (12B) + magic (2B) + CRC (2B)
#define OFFLINE_RECORDS_PER_SEC  128                // 128 records * 32 bytes = 4096 bytes (exact 4KB sector fit)
#define OFFLINE_MAX_RECORDS      (3840 * 128)       // 491,520 records (~11.4 days at 2s, ~28.4 days at 5s)
#define OFFLINE_INTERVAL_MS      5000UL             // Default offline storage interval (5000ms = 5 sec)
#define OFFLINE_WIFI_RETRY_MS    10000UL            // 10-second non-blocking Wi-Fi retry
#define OFFLINE_CHUNK_SIZE       5                  // Chunks of 5 records transmitted at an instance
#define OFFLINE_95_PCT_RECORDS   466944UL           // 95% threshold of 491,520 records
#define OFFLINE_1DAY_RECORDS     43200UL            // 24 hours * (3600 / 2) = 43,200 records at 2s (337.5 sectors)

#define RECORD_MAGIC_NUMBER     0xAA55E261          // Used to verify if data is valid in flash

// =============================================================================
// CLOUD / PROVISIONING / MQTT CONFIGURATION
// =============================================================================
#define PROVISION_URL           "https://api.360watts.com/api/devices/provision"
#define PROVISION_BACKUP_URL    "https://api.360watts.com/api/devices/backup"
#define DEFAULT_HARDWARE_ID     "F21A13A8DC4D"
#define DEFAULT_DEVICE_ID       "F21A13A8DC4D"
#define DEFAULT_CLAIM_TOKEN     "IM_YOUR_DEVICE"
#define DEFAULT_MQTT_HOST       "a3abbajlzutkd4-ats.iot.ap-south-1.amazonaws.com"
#define MQTT_PORT               443                 // AWS IoT over 443 with ALPN
#define MQTT_ALPN_PROTOCOL      "x-amzn-mqtt-ca"
#define TELEMETRY_INTERVAL_MS   2000UL              // Default live sampling every 2s into RAM
#define ONLINE_BATCH_INTERVAL_MS 60000UL            // Flush RAM telemetry batch to cloud every 1 minute (30 records)
#define RAM_BATCH_CAPACITY      64                  // Dynamic RAM ring buffer capacity (holds >2 mins of 2s samples)
#define STATUS_INTERVAL_MS      60000UL             // Heartbeat every 60s

// =============================================================================
// SYSTEM WATCHDOG & MEMORY SAFETY CONFIGURATION
// =============================================================================
#define WDT_TIMEOUT_SECONDS     30                  // Hardware Task Watchdog timeout (seconds)
#define HEAP_WARN_THRESHOLD     45000U              // Free heap warning threshold (bytes)
#define HEAP_CRIT_THRESHOLD     25000U              // Critical free heap threshold (triggers clean reboot)
#define HEAP_MAX_ALLOC_CRIT     12000U              // Critical contiguous block threshold (mbedTLS limit)
#define MEMORY_CHECK_INTERVAL_MS 5000UL             // Periodic memory health check interval

// =============================================================================
// OVER-THE-AIR (OTA) UPDATE CONFIGURATION
// =============================================================================
#define OTA_BUFFER_SIZE         2048                // Chunk size for OTA streaming
#define OTA_TIMEOUT_MS          60000UL             // Timeout for OTA download (ms)

// =============================================================================
// DATA STRUCTURES
// =============================================================================

/**
 * @brief Raw ADC Waveform Capture Statistics for a Single Channel
 */
struct WaveformStats {
    float dcCenter;       // Calculated DC midpoint offset
    float rawRms;         // AC Root Mean Square (ADC counts)
    int minVal;           // Minimum ADC sample encountered
    int maxVal;           // Maximum ADC sample encountered
    int peakToPeak;       // Max - Min amplitude
};

/**
 * @brief Single-Phase Electrical Measurement (PZEM-6L24 compatible)
 */
struct PhaseMeasurement {
    float voltage;        // RMS Voltage (V)
    float current;        // RMS Current (A)
    float activePower;    // Active Power (W)
    float reactivePower;  // Reactive Power (VAR)
    float apparentPower;  // Apparent Power (VA)
    float powerFactor;    // Power Factor (0.00 to 1.00)
    float phaseAngleDeg;  // Phase angle between V and I (degrees)
    bool  isLoadPresent;  // True if current > 0.05 A
};

/**
 * @brief Full 3-Phase Electrical Parameter Set (PZEM-6L24 Complete Suite)
 */
struct ThreePhaseMeterData {
    // Individual Phase Readings
    PhaseMeasurement phaseA;
    PhaseMeasurement phaseB;
    PhaseMeasurement phaseC;

    // Line-to-Line Voltages
    float vLineAB;        // V_AB (V)
    float vLineBC;        // V_BC (V)
    float vLineCA;        // V_CA (V)

    // Total System Aggregates
    float totalCurrent;   // Sum of currents (A)
    float totalActivePower;   // Total Active Power (W)
    float totalReactivePower; // Total Reactive Power (VAR)
    float totalApparentPower; // Total Apparent Power (VA)
    float totalPowerFactor;   // System Power Factor
    float lineFrequency;      // Grid Frequency (Hz)

    // Cumulative Energies
    double activeEnergyKwh;   // Accumulated Active Energy (kWh)
    double reactiveEnergyKvarh; // Accumulated Reactive Energy (kVARh)

    uint32_t timestamp;   // Epoch timestamp of measurement
};

// =============================================================================
// STORAGE RECORD STRUCTURES (Saved in External GD25Q128 Flash)
// =============================================================================

/**
 * @brief Wi-Fi Credentials Record (Sector 0)
 *
 * Stores SSID, password, AND the specific BSSID (MAC address) + channel of the
 * 2.4GHz AP. This is essential when the router broadcasts the same SSID on both
 * 2.4GHz and 5GHz bands. ESP32-C6 is 2.4GHz-only, so we must lock onto the
 * correct radio using its BSSID to avoid connecting to the incompatible 5GHz band.
 */
struct WifiRecord {
    uint32_t magic;
    char     ssid[33];
    char     password[65];
    char     hardwareId[33];   // e.g. "A07723DACAC4" or "0001360wem26"
    char     claimToken[65];   // e.g. "IM_YOUR_DEVICE" or custom token
    uint8_t  bssid[6];         // MAC address of the specific 2.4GHz AP (all zeros = not set)
    int32_t  channel;          // 2.4GHz channel 1-13 (0 = not set)
    bool     valid;
};

/**
 * @brief Cloud Certificate & Endpoint Record (Sector 1 & 2, max 8KB)
 */
struct CloudRecord {
    uint32_t magic;
    char deviceId[33];
    char mqttHost[128];
    char mqttCert[2048];  // Device PEM certificate
    char mqttKey[2048];   // Device Private Key
    bool provisioned;
};

/**
 * @brief 3-Phase Calibration Constants (Sector 3)
 */
struct CalibrationRecord {
    uint32_t magic;

    // Voltage reference RMS values at 230V
    float v1RefRms;
    float v2RefRms;
    float v3RefRms;
    bool  vCalValid;

    // Current scale multiplier factors
    float i1Scale;
    float i2Scale;
    float i3Scale;
    bool  iCalValid;
};

/**
 * @brief Non-volatile Energy Counter Record (Sector 4)
 */
struct EnergyRecord {
    uint32_t magic;
    double activeEnergyKwh;
    double reactiveEnergyKvarh;
    uint32_t lastSavedTimestamp;
};

/**
 * @brief Persistent Telemetry Interval Configuration Record (Sector 6)
 */
struct IntervalConfigRecord {
    uint32_t magic;              // RECORD_MAGIC_NUMBER
    uint32_t onlineIntervalMs;   // Live publish interval (e.g. 2000 ms)
    uint32_t offlineIntervalMs;  // Offline logging interval (e.g. 5000 ms)
    uint16_t checksum;
};
