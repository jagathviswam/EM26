#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\EM26_Arduino.ino"
/**
 * @file EM26_Arduino.ino
 * @brief Production 3-Phase Energy Meter Firmware - Main Coordinator
 *
 * Hardware:
 *   - ESP32-C6 Microcontroller
 *   - External SPI Flash: GD25Q128ESIGR (CS=18, MOSI=19, MISO=20, SCK=21)
 *   - 3-Phase Voltage Inputs: ZMPT101B on IO0 (V1), IO1 (V2), IO2 (V3)
 *   - 3-Phase Current Inputs: SCT-013 on IO3 (I1), IO4 (I2), IO5 (I3)
 *
 * Available Serial Commands (type in Serial Monitor with newline):
 *   calibrate      -> Interactive 3-phase calibration session (V1/V2/V3 & I1/I2/I3)
 *   stream on/off  -> Toggle continuous live 3-phase monitoring dashboard
 *   read           -> Perform an immediate single 3-phase reading
 *   reset-energy   -> Reset accumulated energy counters (kWh) to 0.0
 *   rst / factory-reset -> Complete 16MB Factory Reset (wipes entire flash including certificates)
 *   e-mem          -> Memory Wipe (erases Wi-Fi, calibration & energy; PRESERVES AWS IoT certs & keys)
 *   test-flash     -> Performs write/read integrity verification on external flash
 *   status         -> Displays external memory state and stored records
 */

#include <Arduino.h>
#include "Config.h"
#include "ExternalFlashManager.h"
#include "OfflineStorageManager.h"
#include "AdcSampler.h"
#include "PowerCalculator.h"
#include "CalibrationManager.h"
#include "WifiProvManager.h"
#include "CloudProvisioning.h"
#include "MqttManager.h"
#include "SystemWatchdog.h"
#include "OtaManager.h"

// Serial Command Buffer
static String s_serialCommandBuf = "";

// Continuous Streaming Toggle (Default off for production; enable with 'stream on')
static bool s_liveStreamEnabled = false;
static bool s_cloudStarted = false;
static uint32_t s_lastMeasurementTimeMs = 0;
#define MEASUREMENT_INTERVAL_MS 2000UL  // Read and display every 2 seconds

void processSerialCommand(const String &cmd);
void printThreePhaseDashboard(const ThreePhaseMeterData &d);

#line 47 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\EM26_Arduino.ino"
void setup();
#line 135 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\EM26_Arduino.ino"
void loop();
#line 47 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\EM26_Arduino.ino"
void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n========================================================");
    Serial.println("   EM26 3-PHASE ENERGY METER (ESP32-C6)");
    Serial.printf("   Firmware: %s | Hardware: %s\n", FIRMWARE_VERSION, HARDWARE_MODEL);
    Serial.println("========================================================");

    // -------------------------------------------------------------------------
    // Phase 0: System Watchdog & Memory Monitor Initialization
    // -------------------------------------------------------------------------
    Watchdog.begin();

    // -------------------------------------------------------------------------
    // Phase 1: Initialize External SPI NOR Flash (GD25Q128ESIGR)
    // -------------------------------------------------------------------------
    Serial.println("\n[init] Initializing External SPI Flash (GD25Q128)...");
    if (!FlashStorage.begin()) {
        Serial.println("[init] CRITICAL ERROR: Could not communicate with external flash!");
        Serial.println("[init] Check SPI connections on Pins CS=18, MOSI=19, MISO=20, SCK=21.");
    } else {
        Serial.println("[init] External Flash Initialized Successfully.");
        OfflineStorage.begin();
    }

    // -------------------------------------------------------------------------
    // Phase 2: Initialize ADC Sampler & Power Calculator
    // -------------------------------------------------------------------------
    Serial.println("[init] Initializing 3-Phase ADC Sampler (IO0-IO5)...");
    MeterSampler.begin();

    Serial.println("[init] Initializing Power Calculator & Energy Accumulator...");
    MeterCalculator.begin();

    // -------------------------------------------------------------------------
    // Phase 3: Initialize Interactive Calibration Manager
    // -------------------------------------------------------------------------
    Calibrator.begin();

    // -------------------------------------------------------------------------
    // Phase 4: Initialize Wi-Fi (STA or SoftAP Captive Portal) + NTP
    // NOTE: This call is blocking until Wi-Fi is connected or AP mode is launched.
    // During AP mode, update() handles all incoming HTTP/DNS requests in loop().
    // -------------------------------------------------------------------------
    WifiManager.begin();

    // -------------------------------------------------------------------------
    // Phase 5: Cloud Provisioning (HTTPS Claim) & Enterprise AWS IoT MQTT
    // Only runs when successfully connected to Wi-Fi in Station mode
    // -------------------------------------------------------------------------
    if (WifiManager.isConnected()) {
        Serial.println("[init] Initializing Cloud Provisioning...");
        bool provOk = CloudProvisioner.begin();
        if (provOk) {
            Serial.println("[init] Starting AWS IoT MQTT Manager (Port 443 ALPN)...");
            MqttClient.begin();
            s_cloudStarted = true;
        } else {
            Serial.println("[init] WARNING: Cloud provisioning failed. MQTT offline.");
        }
    }

    // -------------------------------------------------------------------------
    // Phase 6: Dual-Partition Secure OTA Updater Initialization
    // -------------------------------------------------------------------------
    OtaUpdater.begin();

    // Print final boot status
    Serial.println("\n========================================================");
    if (WifiManager.isAPMode()) {
        Serial.printf(" Wi-Fi Mode : SETUP (Connect to '%s')\n", AP_SSID);
        Serial.printf(" Config URL : http://%s\n", AP_IP);
    } else {
        Serial.printf(" Wi-Fi Mode : CONNECTED | IP: %s | Signal: %d%%\n",
                      WifiManager.getIPAddress().c_str(), WifiManager.getRSSIPercent());
        Serial.printf(" Cloud ID   : %s\n", CloudProvisioner.getDeviceId());
        Serial.printf(" MQTT State : %s (Broker: %s)\n",
                      MqttClient.isConnected() ? "ONLINE" : "CONNECTING",
                      CloudProvisioner.getMqttHost());
    }
    Serial.println(" Type 'calibrate' to calibrate Voltage and Current");
    Serial.println(" Commands: 'wifi <ssid> <pass>' | 'claim' | 'mqtt-status' | 'mem'");
    Serial.println("           'ota <url>' | 'stream on/off' | 'read' | 'reset-energy'");
    Serial.println("           'status' | 'rst' | 'e-mem' | 'test-flash'");
    Serial.println("========================================================\n");
}

void loop() {
    // -------------------------------------------------------------------------
    // 0. Hardware Watchdog Feed & Heap Fragmentation Guard
    // -------------------------------------------------------------------------
    Watchdog.update();

    // If an OTA update is actively downloading, suspend telemetry to dedicate CPU/RAM
    if (OtaUpdater.isOtaInProgress()) {
        delay(10);
        return;
    }

    // -------------------------------------------------------------------------
    // 1. Network Subsystems Update (Wi-Fi captive portal + MQTT watchdog)
    // -------------------------------------------------------------------------
    WifiManager.update();

    // If Wi-Fi connected in background (e.g. slow-boot router retry), start Cloud & MQTT
    if (WifiManager.isConnected()) {
        if (!s_cloudStarted) {
            Serial.println("\n[init] Wi-Fi connection active! Starting Cloud Provisioning & AWS MQTT...");
            if (CloudProvisioner.begin()) {
                MqttClient.begin();
                s_cloudStarted = true;
            }
        }
        MqttClient.update();
    }

    // -------------------------------------------------------------------------
    // 2. Process Serial CLI Commands & Calibration State Machine
    // -------------------------------------------------------------------------
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\n') {
            s_serialCommandBuf.trim();
            if (s_serialCommandBuf.length() > 0) {
                // First, check if input belongs to an active calibration session
                if (!Calibrator.handleSerialInput(s_serialCommandBuf)) {
                    // If not calibration, process general system commands
                    processSerialCommand(s_serialCommandBuf);
                }
            }
            s_serialCommandBuf = "";
        } else if (c != '\r') {
            if (s_serialCommandBuf.length() < 256) {
                s_serialCommandBuf += c;
            } else {
                s_serialCommandBuf = ""; // Guard against memory leak from un-terminated noise
            }
        }
    }

    // Update calibration timer (handles 2-minute safety timeout)
    Calibrator.update();

    // -------------------------------------------------------------------------
    // 3. Dual Independent Cadence Engine (Online Live vs Offline Storage)
    // -------------------------------------------------------------------------
    if (!Calibrator.isCalibrating()) {
        static uint32_t s_lastTickMs = 0;
        bool isOnline = (WifiManager.isConnected() && MqttClient.isConnected());
        // Distinct cadences loaded from persistent Sector 6:
        // Online: e.g. 2000 ms live deliverable
        // Offline: e.g. 5000 ms flash storage
        uint32_t targetInterval = isOnline ? MqttClient.getTelemetryIntervalMs() : MqttClient.getOfflineIntervalMs();

        if (millis() - s_lastTickMs >= targetInterval) {
            s_lastTickMs = millis();

            // Static buffer to eliminate stack allocation & prevent stack overflow
            static ChannelRawResult vA, vB, vC, iA, iB, iC;
            MeterSampler.sampleAllPhases(vA, vB, vC, iA, iB, iC);
            ThreePhaseMeterData data = MeterCalculator.computeParameters(vA, vB, vC, iA, iB, iC);

            uint32_t nowTs = (uint32_t)time(nullptr);
            bool isClockSynced = (nowTs >= 1700000000UL);
            uint32_t tsToStore;
            if (isClockSynced) {
                tsToStore = nowTs;
            } else {
                tsToStore = millis() / 1000UL;
                if (tsToStore == 0) tsToStore = 1; // Reserve 0 for empty/legacy
            }
            data.timestamp = tsToStore;

            if (isOnline) {
                // Ensure any pending offline metadata from an earlier outage is committed
                OfflineStorage.flushMeta();
                // Online: Sample every 2s into dynamic RAM; flush to cloud in 1-minute batches (30 records)
                MqttClient.queueTelemetrySample(data);
            } else {
                // If connection just dropped with samples still in RAM, save them to flash first
                if (MqttClient.getRamBufferedCount() > 0) {
                    MqttClient.divertRamBatchToOffline();
                }
                // Offline: Commit compact V, I record into 15MB external flash
                OfflineStorage.storeRecord(data, tsToStore);
                Serial.printf("[offline] Record saved (%s: %lu | Pending: %lu)\n",
                              isClockSynced ? "TS" : "BootSec",
                              (unsigned long)tsToStore,
                              OfflineStorage.getPendingCount());
            }

            if (s_liveStreamEnabled) {
                printThreePhaseDashboard(data);
            }
        }
    }

    delay(10);
}

/**
 * @brief Prints a clean PZEM-6L24 multifunction 3-phase dashboard to Serial
 */
void printThreePhaseDashboard(const ThreePhaseMeterData &d) {
    Serial.println("------------------------------------------------------------------------");
    Serial.printf(" [3-PHASE LIVE MONITOR]  Grid Frequency: %.2f Hz | Total Active: %.2f W\n",
                  d.lineFrequency, d.totalActivePower);
    if (WifiManager.isConnected()) {
        Serial.printf(" Wi-Fi: CONNECTED | IP: %s | Signal: %d%%\n",
                      WifiManager.getIPAddress().c_str(), WifiManager.getRSSIPercent());
        Serial.printf(" Cloud: %s | AWS MQTT: %s\n",
                      CloudProvisioner.getDeviceId(),
                      MqttClient.isConnected() ? "CONNECTED (Port 443 ALPN)" : "RECONNECTING...");
    } else if (WifiManager.isAPMode()) {
        Serial.printf(" Wi-Fi: SETUP MODE (Connect phone to '%s')\n", AP_SSID);
    } else {
        Serial.println(" Wi-Fi: RECONNECTING...");
    }
    Serial.println("------------------------------------------------------------------------");
    Serial.println(" Phase | Voltage (V) | Current (A) | Active (W) | Apparent (VA) | Reactive (VAR) | PF  ");
    Serial.println("-------+-------------+-------------+------------+---------------+----------------+-----");

    Serial.printf("   A   |   %6.1f    |   %6.3f    |   %6.1f   |    %6.1f     |     %6.1f     | %4.2f\n",
                  d.phaseA.voltage, d.phaseA.current, d.phaseA.activePower,
                  d.phaseA.apparentPower, d.phaseA.reactivePower, d.phaseA.powerFactor);

    Serial.printf("   B   |   %6.1f    |   %6.3f    |   %6.1f   |    %6.1f     |     %6.1f     | %4.2f\n",
                  d.phaseB.voltage, d.phaseB.current, d.phaseB.activePower,
                  d.phaseB.apparentPower, d.phaseB.reactivePower, d.phaseB.powerFactor);

    Serial.printf("   C   |   %6.1f    |   %6.3f    |   %6.1f   |    %6.1f     |     %6.1f     | %4.2f\n",
                  d.phaseC.voltage, d.phaseC.current, d.phaseC.activePower,
                  d.phaseC.apparentPower, d.phaseC.reactivePower, d.phaseC.powerFactor);

    Serial.println("-------+-------------+-------------+------------+---------------+----------------+-----");
    Serial.printf(" TOTAL |  V_LL(AB):%4.0f |   %6.3f    |   %6.1f   |    %6.1f     |     %6.1f     | %4.2f\n",
                  d.vLineAB, d.totalCurrent, d.totalActivePower,
                  d.totalApparentPower, d.totalReactivePower, d.totalPowerFactor);
    Serial.printf(" Line-to-Line: V_AB=%.1f V | V_BC=%.1f V | V_CA=%.1f V\n",
                  d.vLineAB, d.vLineBC, d.vLineCA);
    Serial.printf(" Cumulative Energy: Active = %.4f kWh | Reactive = %.4f kVARh\n",
                  d.activeEnergyKwh, d.reactiveEnergyKvarh);
    Serial.println("------------------------------------------------------------------------\n");
}

/**
 * @brief Handle general commands typed into the Serial Monitor
 */
void processSerialCommand(const String &cmd) {
    Serial.printf("\n[cli] Command: '%s'\n", cmd.c_str());

    if (cmd.equalsIgnoreCase("stream on")) {
        s_liveStreamEnabled = true;
        Serial.println("[cli] Live 3-phase telemetry streaming ENABLED.");
    }
    else if (cmd.equalsIgnoreCase("stream off")) {
        s_liveStreamEnabled = false;
        Serial.println("[cli] Live 3-phase telemetry streaming DISABLED.");
    }
    else if (cmd.equalsIgnoreCase("read")) {
        ChannelRawResult vA, vB, vC, iA, iB, iC;
        MeterSampler.sampleAllPhases(vA, vB, vC, iA, iB, iC);
        ThreePhaseMeterData data = MeterCalculator.computeParameters(vA, vB, vC, iA, iB, iC);
        printThreePhaseDashboard(data);
    }
    else if (cmd.equalsIgnoreCase("reset-energy")) {
        MeterCalculator.resetEnergy();
    }
    else if (cmd.equalsIgnoreCase("rst") || cmd.equalsIgnoreCase("factory-reset")) {
        Watchdog.feed();
        FlashStorage.factoryReset();
    }
    else if (cmd.equalsIgnoreCase("e-mem")) {
        Watchdog.feed();
        FlashStorage.eraseAllMemory();
    }
    else if (cmd.equalsIgnoreCase("test-flash")) {
        Serial.println("[test] Testing Sector 5 write/read on GD25Q128...");
        uint32_t testAddr = 0x005000;
        FlashStorage.eraseSector(testAddr);

        const char testMsg[] = "EM26-ESP32C6-FLASH-TEST-123456789";
        uint8_t writeBuf[sizeof(testMsg)];
        memcpy(writeBuf, testMsg, sizeof(testMsg));

        FlashStorage.writeData(testAddr, writeBuf, sizeof(writeBuf));

        uint8_t readBuf[sizeof(testMsg)];
        memset(readBuf, 0, sizeof(readBuf));
        FlashStorage.readData(testAddr, readBuf, sizeof(readBuf));

        if (memcmp(writeBuf, readBuf, sizeof(writeBuf)) == 0) {
            Serial.printf("[test] Flash test PASSED! Verified string: '%s'\n", (char *)readBuf);
        } else {
            Serial.println("[test] Flash test FAILED! Data mismatch.");
        }
    }
    else if (cmd.equalsIgnoreCase("status")) {
        Serial.println("\n--- SYSTEM & STORAGE STATUS ---");
        Serial.printf("External Flash Connected : %s\n", FlashStorage.isConnected() ? "YES" : "NO");
        Serial.printf("Flash JEDEC ID           : 0x%06X\n", FlashStorage.readJedecId());

        static WifiRecord w;
        bool hasWifi = FlashStorage.loadWifiCredentials(w);
        Serial.printf("Wi-Fi Credentials        : %s (SSID: %s)\n",
                      hasWifi ? "SAVED" : "EMPTY", hasWifi ? w.ssid : "none");
        Serial.printf("Wi-Fi Connection         : %s | IP: %s | Signal: %d%%\n",
                      WifiManager.isConnected() ? "CONNECTED" : (WifiManager.isAPMode() ? "AP MODE" : "DISCONNECTED"),
                      WifiManager.getIPAddress().c_str(), WifiManager.getRSSIPercent());
        Serial.printf("Hardware ID              : %s\n", WifiManager.getHardwareId().c_str());
        Serial.printf("Claim Token              : %s\n", WifiManager.getClaimToken().c_str());

        static CloudRecord c;
        bool hasCloud = FlashStorage.loadCloudCredentials(c);
        Serial.printf("Cloud Provisioning       : %s (DeviceID: %s)\n",
                      hasCloud ? "PROVISIONED" : "UNPROVISIONED", hasCloud ? c.deviceId : "none");
        Serial.printf("AWS MQTT Connection      : %s (Broker: %s)\n",
                      MqttClient.isConnected() ? "CONNECTED" : "DISCONNECTED",
                      hasCloud ? c.mqttHost : "none");

        static CalibrationRecord cal;
        bool hasCal = FlashStorage.loadCalibration(cal);
        Serial.printf("Voltage Calibrated       : %s (Refs: A=%.1f, B=%.1f, C=%.1f)\n",
                      hasCal && cal.vCalValid ? "YES" : "NO",
                      cal.v1RefRms, cal.v2RefRms, cal.v3RefRms);
        Serial.printf("Current Calibrated       : %s (Scales: A=%.4f, B=%.4f, C=%.4f)\n",
                      hasCal && cal.iCalValid ? "YES" : "NO",
                      cal.i1Scale, cal.i2Scale, cal.i3Scale);

        const ThreePhaseMeterData &d = MeterCalculator.getLatestData();
        Serial.printf("Cumulative Active Energy : %.4f kWh\n", d.activeEnergyKwh);
        Serial.printf("Cumulative Reactive Energy: %.4f kVARh\n", d.reactiveEnergyKvarh);
        Serial.printf("Offline 15MB Storage     : %lu / %lu records (~%.1f%% full)\n",
                      OfflineStorage.getPendingCount(), (unsigned long)OFFLINE_MAX_RECORDS,
                      (float)OfflineStorage.getPendingCount() * 100.0f / OFFLINE_MAX_RECORDS);
        Serial.println("-------------------------------\n");
    }
    else if (cmd.equalsIgnoreCase("offline-status")) {
        Serial.println("\n--- 15MB OFFLINE STORAGE STATUS ---");
        Serial.printf("Pending Records   : %lu / %lu\n", OfflineStorage.getPendingCount(), (unsigned long)OFFLINE_MAX_RECORDS);
        Serial.printf("Storage Filled    : %.2f%%\n", (float)OfflineStorage.getPendingCount() * 100.0f / OFFLINE_MAX_RECORDS);
        Serial.printf("Last Record TS    : %lu\n", OfflineStorage.getLastTimestamp());
        Serial.printf("Days of Backlog   : %.1f days\n", (float)OfflineStorage.getPendingCount() / OFFLINE_1DAY_RECORDS);
        Serial.println("-----------------------------------\n");
    }
    else if (cmd.equalsIgnoreCase("offline-clear")) {
        OfflineStorage.clearStorage();
    }
    else if (cmd.equalsIgnoreCase("mqtt-status")) {
        Serial.println("\n--- AWS IOT MQTT STATUS ---");
        Serial.printf("MQTT Client State : %s\n", MqttClient.isConnected() ? "CONNECTED (ONLINE)" : "DISCONNECTED");
        Serial.printf("Device ID         : %s\n", MqttClient.getDeviceId());
        Serial.printf("Broker Endpoint   : %s:443 (ALPN: %s)\n", CloudProvisioner.getMqttHost(), MQTT_ALPN_PROTOCOL);
        Serial.printf("Telemetry Topic   : devices/%s/data/energymeter\n", MqttClient.getDeviceId());
        Serial.printf("Status Topic      : devices/%s/data/status\n", MqttClient.getDeviceId());
        Serial.println("---------------------------\n");
    }
    else if (cmd.equalsIgnoreCase("prov-factory") || cmd.equalsIgnoreCase("loadcert")) {
        Serial.println("[cli] Forcing factory AWS IoT certificates into GD25Q128 external flash...");
        bool ok = CloudProvisioner.forceFactoryCredentials();
        if (ok) {
            Serial.println("[cli] Factory credentials saved to flash! Connecting to AWS IoT Core...");
            MqttClient.begin();
        } else {
            Serial.println("[cli] Failed to write factory credentials to flash.");
        }
    }
    else if (cmd.equalsIgnoreCase("mqtt-reconnect")) {
        Serial.println("[cli] Re-initializing MQTT connection...");
        MqttClient.begin();
    }
    else if (cmd.startsWith("claim")) {
        String token = cmd.substring(5);
        token.trim();
        const char *t = (token.length() > 0) ? token.c_str() : WifiManager.getClaimToken().c_str();
        Serial.printf("[cli] Forcing device claim with HWID='%s', Token='%s'...\n",
                      WifiManager.getHardwareId().c_str(), t);
        bool ok = CloudProvisioner.forceClaim(WifiManager.getHardwareId().c_str(), t);
        if (ok) {
            Serial.println("[cli] Claim successful. Re-initializing MQTT...");
            MqttClient.begin();
        } else {
            Serial.println("[cli] Claim failed.");
        }
    }
    else if (cmd.startsWith("wifi ") || cmd.startsWith("wifi=")) {
        String args = cmd.startsWith("wifi ") ? cmd.substring(5) : cmd.substring(5);
        args.trim();
        int spaceIdx = args.indexOf(' ');
        String ssid, pass;
        if (spaceIdx > 0) {
            ssid = args.substring(0, spaceIdx);
            pass = args.substring(spaceIdx + 1);
            pass.trim();
        } else {
            ssid = args;
            pass = "";
        }
        if (ssid.length() > 0) {
            Serial.printf("[cli] Configuring Wi-Fi: SSID='%s'...\n", ssid.c_str());
            WifiManager.configureAndConnect(ssid.c_str(), pass.c_str());
        } else {
            Serial.println("[cli] Usage: wifi <SSID> <PASSWORD>");
        }
    }
    else if (cmd.equalsIgnoreCase("mem") || cmd.equalsIgnoreCase("heap")) {
        Watchdog.printMemoryReport();
    }
    else if (cmd.startsWith("ota ")) {
        String url = cmd.substring(4);
        url.trim();
        if (url.length() > 0) {
            Serial.printf("[cli] Triggering manual OTA from URL: %s\n", url.c_str());
            OtaUpdater.startOta(url.c_str());
        } else {
            Serial.println("[cli] Usage: ota <https://url-to-firmware.bin>");
        }
    }
    else {
        Serial.printf("[cli] Unknown command '%s'. Valid: 'calibrate', 'wifi <ssid> <pass>', 'claim', 'mqtt-status', 'mem', 'ota <url>', "
                      "'stream on/off', 'read', 'reset-energy', 'status', 'rst', 'e-mem', 'test-flash'\n", cmd.c_str());
    }
}

