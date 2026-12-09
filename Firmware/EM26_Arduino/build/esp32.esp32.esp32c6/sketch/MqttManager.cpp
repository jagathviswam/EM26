#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\MqttManager.cpp"
/**
 * @file MqttManager.cpp
 * @brief Enterprise AWS IoT Core MQTT Client over Port 443 with ALPN
 */

#include "MqttManager.h"
#include "WifiProvManager.h"
#include "OtaManager.h"
#include "PowerCalculator.h"
#include "CalibrationManager.h"
#include "ExternalFlashManager.h"
#include "OfflineStorageManager.h"
#include "SystemWatchdog.h"
#include <ArduinoJson.h>
#include <sys/time.h>
#include <time.h>

MqttManager MqttClient;

// ALPN protocol string for AWS IoT over Port 443
static const char *kAlpnProtocols[] = { MQTT_ALPN_PROTOCOL, NULL };

// Last Will and Testament offline payload
static const char kLwtOffline[] = "offline";

// Authentic Amazon Root CA 1 certificate
static const char kAmazonRootCA1[] PROGMEM =
"-----BEGIN CERTIFICATE-----\n"
"MIIDQTCCAimgAwIBAgITBmyfz5m/jAo54vB4ikPmljZbyjANBgkqhkiG9w0BAQsF\n"
"ADA5MQswCQYDVQQGEwJVUzEPMA0GA1UEChMGQW1hem9uMRkwFwYDVQQDExBBbWF6\n"
"b24gUm9vdCBDQSAxMB4XDTE1MDUyNjAwMDAwMFoXDTM4MDExNzAwMDAwMFowOTEL\n"
"MAkGA1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJv\n"
"b3QgQ0EgMTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALJ4gHHKeNXj\n"
"ca9HgFB0fW7Y14h29Jlo91ghYPl0hAEvrAIthtOgQ3pOsqTQNroBvo3bSMgHFzZM\n"
"9O6II8c+6zf1tRn4SWiw3te5djgdYZ6k/oI2peVKVuRF4fn9tBb6dNqcmzU5L/qw\n"
"IFAGbHrQgLKm+a/sRxmPUDgH3KKHOVj4utWp+UhnMJbulHheb4mjUcAwhmahRWa6\n"
"VOujw5H5SNz/0egwLX0tdHA114gk957EWW67c4cX8jJGKLhD+rcdqsq08p8kDi1L\n"
"93FcXmn/6pUCyziKrlA4b9v7LWIbxcceVOF34GfID5yHI9Y/QCB/IIDEgEw+OyQm\n"
"jgSubJrIqg0CAwEAAaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMC\n"
"AYYwHQYDVR0OBBYEFIQYzIU07LwMlJQuCFmcx7IQTgoIMA0GCSqGSIb3DQEBCwUA\n"
"A4IBAQCY8jdaQZChGsV2USggNiMOruYou6r4lK5IpDB/G/wkjUu0yKGX9rbxenDI\n"
"U5PMCCjjmCXPI6T53iHTfIUJrU6adTrCC2qJeHZERxhlbI1Bjjt/msv0tadQ1wUs\n"
"N+gDS63pYaACbvXy8MWy7Vu33PqUXHeeE6V/Uq2V8viTO96LXFvKWlJbYK8U90vv\n"
"o/ufQJVtMVT8QtPHRh8jrdkPSHCa2XV4cdFyQzR1bldZwgJcJmApzyMZFo6IQ6XU\n"
"5MsI+yMRQ+hDKXJioaldXgjUkK642M4UwtBV8ob2xJNDd2ZhwLnoQdeXeGADbkpy\n"
"rqXRfboQnoZsG4q5WTP468SQvvG5\n"
"-----END CERTIFICATE-----\n";

MqttManager::MqttManager()
    : _mqttClient(_secureClient),
      _telemetryIntervalMs(TELEMETRY_INTERVAL_MS),
      _offlineIntervalMs(OFFLINE_INTERVAL_MS),
      _lastTelemetryTimeMs(0),
      _lastStatusTimeMs(0),
      _lastReconnectAttemptMs(0),
      _isConfigured(false),
      _ramBatch(nullptr),
      _ramHead(0),
      _ramTail(0),
      _ramCount(0),
      _ramReadyToFlush(0),
      _ramWindowCount(0),
      _ramBatchStartMs(0)
{
    memset(_deviceId, 0, sizeof(_deviceId));
    memset(_mqttHost, 0, sizeof(_mqttHost));
}

// Static bridge for PubSubClient callback
void MqttManager::onMqttCallback(char *topic, uint8_t *payload, unsigned int length) {
    MqttClient.handleIncomingMessage(topic, payload, length);
}

// =============================================================================
// PUBLIC: begin() - Initialize TLS and MQTT with Flash Credentials
// =============================================================================
bool MqttManager::begin() {
    Serial.println("\n[mqtt] ===== Initializing Enterprise AWS IoT MQTT Manager =====");

    if (!CloudProvisioner.isProvisioned()) {
        Serial.println("[mqtt] ERROR: Device is not cloud-provisioned! Cannot initialize MQTT.");
        return false;
    }

    strncpy(_deviceId, CloudProvisioner.getDeviceId(), sizeof(_deviceId) - 1);
    strncpy(_mqttHost, CloudProvisioner.getMqttHost(), sizeof(_mqttHost) - 1);

    constructTopics();

    // Configure mutual TLS on Port 443 with ALPN
    Serial.println("[mqtt] Configuring TLS credentials for AWS IoT...");
    const char *cert = CloudProvisioner.getMqttCert();
    const char *key  = CloudProvisioner.getMqttKey();

    _secureClient.setTimeout(2);
    _secureClient.setCACert(kAmazonRootCA1);
    _secureClient.setCertificate(cert);
    _secureClient.setPrivateKey(key);
    _secureClient.setAlpnProtocols(kAlpnProtocols);

    _mqttClient.setServer(_mqttHost, MQTT_PORT);
    _mqttClient.setCallback(onMqttCallback);
    _mqttClient.setBufferSize(2048); // Ensure large enough buffer for full 3-phase payloads
    _mqttClient.setKeepAlive(60);

    Serial.printf("[mqtt] Broker: %s | Client ID: %s\n", _mqttHost, _deviceId);

    _isConfigured = true;

    // Allocate dynamic RAM 1-minute batch buffer once
    if (_ramBatch == nullptr) {
        _ramBatch = (ThreePhaseMeterData *)calloc(RAM_BATCH_CAPACITY, sizeof(ThreePhaseMeterData));
        if (_ramBatch != nullptr) {
            Serial.printf("[mqtt] Allocated dynamic RAM batch buffer (%u slots, %u bytes).\n",
                          RAM_BATCH_CAPACITY, (unsigned)(RAM_BATCH_CAPACITY * sizeof(ThreePhaseMeterData)));
        } else {
            Serial.println("[mqtt] WARNING: Failed to allocate RAM batch buffer; will use flash fallback.");
        }
    }

    // Load persistent intervals from Sector 6 if available
    IntervalConfigRecord cfgRec;
    if (FlashStorage.loadIntervalConfig(cfgRec)) {
        if (cfgRec.onlineIntervalMs >= 1000UL && cfgRec.onlineIntervalMs <= 3600000UL) {
            _telemetryIntervalMs = cfgRec.onlineIntervalMs;
        }
        if (cfgRec.offlineIntervalMs >= 1000UL && cfgRec.offlineIntervalMs <= 3600000UL) {
            _offlineIntervalMs = cfgRec.offlineIntervalMs;
        }
        Serial.printf("[mqtt] Loaded persistent intervals -> Online: %u ms | Offline: %u ms\n",
                      _telemetryIntervalMs, _offlineIntervalMs);
    } else {
        Serial.printf("[mqtt] Using default intervals -> Online: %u ms | Offline: %u ms\n",
                      _telemetryIntervalMs, _offlineIntervalMs);
    }

    // Perform initial connection
    connectBroker();
    return _mqttClient.connected();
}

// =============================================================================
// PUBLIC: syncOfflineData() - Flush stored 15MB offline records in chunks of 5
// =============================================================================
bool MqttManager::syncOfflineData() {
    if (!_mqttClient.connected() || !OfflineStorage.hasRecords()) return false;

    // Never upload offline records until NTP clock is synced (prevents 1970 timestamps)
    uint32_t currentClock = (uint32_t)time(nullptr);
    if (currentClock < 1700000000UL) {
        return false;
    }
    uint32_t bootSec = millis() / 1000UL;
    uint32_t bootEpoch = (currentClock > bootSec) ? (currentClock - bootSec) : 0;

    static OfflineRecord s_chunk[OFFLINE_CHUNK_SIZE];
    uint8_t count = OfflineStorage.readChunk(s_chunk, OFFLINE_CHUNK_SIZE);
    if (count == 0) return false;

    uint8_t sentCount = 0;
    for (uint8_t i = 0; i < count; i++) {
        Watchdog.feed();
        const OfflineRecord &r = s_chunk[i];

        if (!OfflineStorage.isRecordValid(r)) {
            Serial.printf("[offline] WARN: Corrupt record (magic: 0x%04X). Discarding slot.\n", r.magic);
            sentCount++;
            continue;
        }

        uint32_t recTs = r.timestamp;
        if (recTs < 1700000000UL) {
            if (recTs > 0 && bootEpoch > 0) {
                recTs = bootEpoch + recTs;
            } else {
                uint32_t offsetSec = (OfflineStorage.getPendingCount() - sentCount) * (_offlineIntervalMs / 1000UL);
                recTs = (currentClock > offsetSec) ? (currentClock - offsetSec) : currentClock;
            }
        }
        if (recTs == 0 || recTs > currentClock) {
            recTs = currentClock;
        }

        static char payload[384];
        snprintf(payload, sizeof(payload),
                 "%s^%lu^1^"
                 "V:%.1f,%.1f,%.1f^"
                 "I:%.3f,%.3f,%.3f^"
                 "F:0.00,0.00,0.00^"
                 "PA:0.0,0.0,0.0,0.0^"
                 "QA:0.0,0.0,0.0,0.0^"
                 "SA:0.0,0.0,0.0,0.0^"
                 "PF:0.000,0.000,0.000,0.000",
                 _deviceId,
                 (unsigned long)recTs,
                 r.vA, r.vB, r.vC,
                 r.iA, r.iB, r.iC);

        if (_mqttClient.publish(_topicEnergy, payload)) {
            sentCount++;
            Serial.printf("[mqtt] PUB (offline) -> %s (TS: %lu)\n", _topicEnergy, (unsigned long)recTs);
            _mqttClient.loop();
        } else {
            Serial.println("[mqtt] Offline publish socket busy. Pausing batch.");
            break;
        }
        delay(30);
    }

    if (sentCount > 0) {
        OfflineStorage.confirmSent(sentCount);
        Serial.printf("[mqtt] Flushed %d offline records (Pending: %lu)\n",
                      sentCount, OfflineStorage.getPendingCount());
    }

    if (!OfflineStorage.hasRecords()) {
        OfflineStorage.clearStorage();
    }

    return true;
}

// =============================================================================
// PUBLIC: 1-Minute Dynamic RAM Batching (2s samples -> 1-min batch upload)
// =============================================================================
void MqttManager::queueTelemetrySample(const ThreePhaseMeterData &data) {
    if (_ramBatch == nullptr) {
        OfflineStorage.storeRecord(data, data.timestamp);
        return;
    }

    // If RAM buffer is full, spill oldest record to 15MB external flash so zero data is lost
    if (_ramCount >= RAM_BATCH_CAPACITY) {
        const ThreePhaseMeterData &oldest = _ramBatch[_ramTail];
        OfflineStorage.storeRecord(oldest, oldest.timestamp);
        _ramTail = (_ramTail + 1) % RAM_BATCH_CAPACITY;
        _ramCount--;
        if (_ramReadyToFlush > 0) {
            _ramReadyToFlush--;
        } else if (_ramWindowCount > 0) {
            _ramWindowCount--;
        }
    }

    _ramBatch[_ramHead] = data;
    _ramHead = (_ramHead + 1) % RAM_BATCH_CAPACITY;
    _ramCount++;

    if (_ramWindowCount == 0) {
        _ramBatchStartMs = millis();
    }
    _ramWindowCount++;

    uint32_t intervalMs = (_telemetryIntervalMs >= 1000UL) ? _telemetryIntervalMs : 2000UL;
    uint16_t targetBatchCount = (uint16_t)(ONLINE_BATCH_INTERVAL_MS / intervalMs);
    if (targetBatchCount < 1) targetBatchCount = 1;
    if (targetBatchCount > (RAM_BATCH_CAPACITY / 2)) targetBatchCount = (RAM_BATCH_CAPACITY / 2);

    if (_ramWindowCount >= targetBatchCount || (millis() - _ramBatchStartMs >= ONLINE_BATCH_INTERVAL_MS)) {
        _ramReadyToFlush += _ramWindowCount;
        Serial.printf("[batch] 1-minute RAM batch ready (%u records queued, total in RAM: %u)\n",
                      _ramWindowCount, _ramCount);
        _ramWindowCount = 0;
        _ramBatchStartMs = millis();
    }
}

void MqttManager::divertRamBatchToOffline() {
    if (_ramBatch == nullptr || _ramCount == 0) return;

    Serial.printf("[batch] Connection lost: saving %u RAM-buffered samples to 15MB flash...\n", _ramCount);
    while (_ramCount > 0) {
        const ThreePhaseMeterData &rec = _ramBatch[_ramTail];
        OfflineStorage.storeRecord(rec, rec.timestamp);
        _ramTail = (_ramTail + 1) % RAM_BATCH_CAPACITY;
        _ramCount--;
    }
    _ramReadyToFlush = 0;
    _ramWindowCount = 0;
    OfflineStorage.flushMeta();
}

bool MqttManager::flushRamBatch() {
    if (!_mqttClient.connected() || _ramBatch == nullptr || _ramReadyToFlush == 0 || _ramCount == 0) {
        return false;
    }

    uint32_t currentClock = (uint32_t)time(nullptr);
    if (currentClock < 1700000000UL) {
        return false; // Wait for NTP sync before uploading
    }
    uint32_t bootSec = millis() / 1000UL;
    uint32_t bootEpoch = (currentClock > bootSec) ? (currentClock - bootSec) : 0;

    uint8_t toSend = (_ramReadyToFlush < OFFLINE_CHUNK_SIZE) ? (uint8_t)_ramReadyToFlush : OFFLINE_CHUNK_SIZE;
    if (toSend > _ramCount) toSend = (uint8_t)_ramCount;

    uint8_t sentCount = 0;
    for (uint8_t i = 0; i < toSend; i++) {
        Watchdog.feed();
        const ThreePhaseMeterData &d = _ramBatch[_ramTail];

        uint32_t recTs = d.timestamp;
        if (recTs < 1700000000UL) {
            recTs = (recTs > 0 && bootEpoch > 0) ? (bootEpoch + recTs) : currentClock;
        }
        if (recTs == 0 || recTs > currentClock) {
            recTs = currentClock;
        }

        if (publishTelemetryWithTs(d, recTs)) {
            _ramTail = (_ramTail + 1) % RAM_BATCH_CAPACITY;
            _ramCount--;
            _ramReadyToFlush--;
            sentCount++;
            _mqttClient.loop();
        } else {
            Serial.println("[batch] MQTT publish failed during RAM batch flush. Diverting remainder to flash.");
            divertRamBatchToOffline();
            break;
        }
        delay(25);
    }

    if (sentCount > 0) {
        Serial.printf("[batch] Flushed %u RAM batch records (Remaining ready: %u | Window: %u)\n",
                      sentCount, _ramReadyToFlush, _ramWindowCount);
    }
    return sentCount > 0;
}

uint16_t MqttManager::getRamBufferedCount() const {
    return _ramCount;
}

// =============================================================================
// PUBLIC: update() - Loop Tick Watchdog
// =============================================================================
void MqttManager::update() {
    if (!_isConfigured || !WifiManager.isConnected()) return;

    if (_mqttClient.connected()) {
        _mqttClient.loop();

        // Flush completed 1-minute RAM batch in chunks of 5
        static uint32_t s_lastRamFlushTickMs = 0;
        if (_ramReadyToFlush > 0 && (millis() - s_lastRamFlushTickMs >= 150UL)) {
            s_lastRamFlushTickMs = millis();
            flushRamBatch();
        }

        // Flush offline flash records in chunks of 5 if pending
        static uint32_t s_lastSyncTickMs = 0;
        if (OfflineStorage.hasRecords() && (millis() - s_lastSyncTickMs >= 400UL)) {
            s_lastSyncTickMs = millis();
            syncOfflineData();
        }

        // Periodic heartbeat publish (every 60s)
        if (millis() - _lastStatusTimeMs >= STATUS_INTERVAL_MS) {
            _lastStatusTimeMs = millis();
            publishStatus("online");
        }
    } else {
        // Non-blocking auto-reconnect watchdog (retries every 10s)
        if (millis() - _lastReconnectAttemptMs >= 10000UL) {
            _lastReconnectAttemptMs = millis();
            Serial.println("[mqtt] Connection lost. Attempting auto-reconnect to AWS IoT...");
            connectBroker();
        }
    }
}

// =============================================================================
// PRIVATE: connectBroker()
// =============================================================================
bool MqttManager::connectBroker() {
    if (!WifiManager.isConnected()) return false;

    _secureClient.setTimeout(2);
    Serial.printf("[mqtt] Connecting to AWS IoT Core as '%s'...", _deviceId);

    // Connect with Last Will & Testament (LWT) on /data/status
    if (_mqttClient.connect(_deviceId, _topicStatus, 1, false, kLwtOffline)) {
        Serial.println(" CONNECTED!");
        subscribeTopics();
        publishStatus("online");
        _lastStatusTimeMs = millis();
        return true;
    }

    Serial.printf(" FAILED (State: %d)", _mqttClient.state());
    char errBuf[128] = {0};
    int errCode = _secureClient.lastError(errBuf, sizeof(errBuf));
    if (errCode != 0) {
        Serial.printf(" -> TLS Error %d: %s", errCode, errBuf);
    }
    Serial.println();
    return false;
}

// =============================================================================
// PRIVATE: constructTopics()
// =============================================================================
void MqttManager::constructTopics() {
    snprintf(_topicCmd,         sizeof(_topicCmd),         "devices/%s/cmd", _deviceId);
    snprintf(_topicConfig,      sizeof(_topicConfig),      "devices/%s/data/config", _deviceId);
    snprintf(_topicOta,         sizeof(_topicOta),         "devices/%s/data/ota", _deviceId);
    snprintf(_topicWifi,        sizeof(_topicWifi),        "devices/%s/data/wifi", _deviceId);
    snprintf(_topicCalibration, sizeof(_topicCalibration), "devices/%s/data/calibration", _deviceId);
    snprintf(_topicTime,        sizeof(_topicTime),        "devices/%s/data/time", _deviceId);
    snprintf(_topicEnergy,      sizeof(_topicEnergy),      "devices/%s/data/energymeter", _deviceId);
    snprintf(_topicStatus,      sizeof(_topicStatus),      "devices/%s/data/status", _deviceId);
    snprintf(_topicAck,         sizeof(_topicAck),         "devices/%s/ack", _deviceId);
    snprintf(_topicEvent,       sizeof(_topicEvent),       "devices/%s/data/event", _deviceId);
}

// =============================================================================
// PRIVATE: subscribeTopics()
// =============================================================================
void MqttManager::subscribeTopics() {
    _mqttClient.subscribe(_topicCmd, 1);
    _mqttClient.subscribe(_topicConfig, 1);
    _mqttClient.subscribe(_topicOta, 1);
    _mqttClient.subscribe(_topicWifi, 1);
    _mqttClient.subscribe(_topicCalibration, 1);
    _mqttClient.subscribe(_topicTime, 1);
    Serial.println("[mqtt] Subscribed to control topics.");
}

// =============================================================================
// PUBLIC: publishTelemetry() - Publishes full 3-phase live metrics
// Format matches document specification:
// deviceId^unixTs^nodeId^V:a,b,c^I:a,b,c^F:a,b,c^PA:a,b,c,tot^QA:...^SA:...^PF:...
// =============================================================================
bool MqttManager::publishTelemetry(const ThreePhaseMeterData &d) {
    uint32_t ts = (d.timestamp >= 1700000000UL) ? d.timestamp : (uint32_t)time(nullptr);
    return publishTelemetryWithTs(d, ts);
}

bool MqttManager::publishTelemetryWithTs(const ThreePhaseMeterData &d, uint32_t timestamp) {
    if (!_mqttClient.connected()) return false;

    static char payload[384];
    snprintf(payload, sizeof(payload),
             "%s^%lu^1^"
             "V:%.1f,%.1f,%.1f^"
             "I:%.3f,%.3f,%.3f^"
             "F:%.2f,%.2f,%.2f^"
             "PA:%.1f,%.1f,%.1f,%.1f^"
             "QA:%.1f,%.1f,%.1f,%.1f^"
             "SA:%.1f,%.1f,%.1f,%.1f^"
             "PF:%.3f,%.3f,%.3f,%.3f",
             _deviceId,
             (unsigned long)timestamp,
             d.phaseA.voltage, d.phaseB.voltage, d.phaseC.voltage,
             d.phaseA.current, d.phaseB.current, d.phaseC.current,
             d.lineFrequency, d.lineFrequency, d.lineFrequency,
             d.phaseA.activePower, d.phaseB.activePower, d.phaseC.activePower, d.totalActivePower,
             d.phaseA.reactivePower, d.phaseB.reactivePower, d.phaseC.reactivePower, d.totalReactivePower,
             d.phaseA.apparentPower, d.phaseB.apparentPower, d.phaseC.apparentPower, d.totalApparentPower,
             d.phaseA.powerFactor, d.phaseB.powerFactor, d.phaseC.powerFactor, d.totalPowerFactor);

    bool ok = _mqttClient.publish(_topicEnergy, payload);
    if (ok) {
        Serial.printf("[mqtt] PUB -> %s (TS: %lu)\n", _topicEnergy, (unsigned long)timestamp);
    }
    return ok;
}

// =============================================================================
// PUBLIC: publishStatus() - Heartbeat status
// Document format: deviceId^unixTs^fwVer^configId^cfgVer^linkCode^ip^rssi^tempC^uptimeSec
// =============================================================================
bool MqttManager::publishStatus(const char *statusStr) {
    (void)statusStr;
    if (!_mqttClient.connected()) return false;

    static char payload[256];
    int rssiDbm = WiFi.isConnected() ? WiFi.RSSI() : -100;
    float tempC = temperatureRead();
    unsigned long uptimeSec = millis() / 1000UL;

    snprintf(payload, sizeof(payload), "%s^%lu^%s^^1^1^%s^%d^%.1f^%lu",
             _deviceId,
             (unsigned long)time(nullptr),
             FIRMWARE_VERSION,
             WifiManager.getIPAddress().c_str(),
             rssiDbm,
             tempC,
             uptimeSec);

    bool ok = _mqttClient.publish(_topicStatus, payload);
    if (ok) {
        Serial.printf("[mqtt] PUB -> %s (%s)\n", _topicStatus, payload);
    }
    return ok;
}

// =============================================================================
// PUBLIC: publishAck()
// =============================================================================
bool MqttManager::publishAck(int configFlag, int otaFlag, int wifiFlag) {
    if (!_mqttClient.connected()) return false;

    static char payload[32];
    snprintf(payload, sizeof(payload), "%d^%d^%d", configFlag, otaFlag, wifiFlag);
    return _mqttClient.publish(_topicAck, payload);
}

// =============================================================================
// PUBLIC: publishEvent() - Publishes event JSON matching document spec
// =============================================================================
bool MqttManager::publishEvent(const char *event, const char *type, const char *message) {
    if (!_mqttClient.connected() || !event) return false;

    static char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"deviceId\":\"%s\",\"timestamp\":%lu,\"event\":\"%s\",\"type\":\"%s\",\"message\":\"%s\"}",
             _deviceId, (unsigned long)time(nullptr), event,
             type ? type : "info",
             message ? message : "");

    bool ok = _mqttClient.publish(_topicEvent, payload);
    if (ok) {
        Serial.printf("[mqtt] PUB event -> %s (%s)\n", _topicEvent, payload);
    }
    return ok;
}

// =============================================================================
// PRIVATE: handleIncomingMessage()
// =============================================================================
void MqttManager::handleIncomingMessage(char *topic, uint8_t *payload, unsigned int length) {
    if (length == 0 || !payload) {
        return; // Ignore zero-byte retained clears
    }

    static char s_incomingMsgBuf[2048];
    unsigned int copyLen = (length < sizeof(s_incomingMsgBuf) - 1) ? length : (sizeof(s_incomingMsgBuf) - 1);
    memcpy(s_incomingMsgBuf, payload, copyLen);
    s_incomingMsgBuf[copyLen] = '\0';
    char *msg = s_incomingMsgBuf;

    Serial.printf("\n[mqtt] INCOMING MSG on topic '%s':\n%s\n", topic, msg);

    // 1. Remote command handler (/cmd)
    if (strcmp(topic, _topicCmd) == 0) {
        if (strstr(msg, "reboot") || strstr(msg, "restart")) {
            Serial.println("[mqtt] Command 'reboot' received. Saving energy & restarting in 500ms...");
            publishAck(0, 0, 0);
            publishEvent("reboot", "warning", "Reboot initiated via cloud");
            MeterCalculator.saveEnergyImmediate();
            delay(500);
            ESP.restart();
        }
        else if (strstr(msg, "factory_reset") || strstr(msg, "factory-reset") || strstr(msg, "rst")) {
            Serial.println("[mqtt] Command 'factory_reset' received. Erasing entire external memory (chip wipe)...");
            publishAck(0, 0, 0);
            publishEvent("factory_reset", "warning", "Full 16MB factory reset initiated via cloud");
            delay(500);
            FlashStorage.factoryReset();
        }
        else if (strstr(msg, "e-mem") || strstr(msg, "emem") || strstr(msg, "erase-mem")) {
            Serial.println("[mqtt] Command 'e-mem' received. Erasing Wi-Fi, calibration & energy (preserving certs)...");
            publishAck(0, 0, 0);
            publishEvent("e-mem", "warning", "Memory wipe (certs preserved) initiated via cloud");
            delay(500);
            FlashStorage.eraseAllMemory();
        }
    }
    // 2. Remote configuration (/data/config)
    else if (strcmp(topic, _topicConfig) == 0) {
        Serial.println("[mqtt] Remote configuration received.");
        StaticJsonDocument<512> doc;
        DeserializationError err = deserializeJson(doc, msg);
        if (!err) {
            bool intervalChanged = false;
            // Online telemetry publish interval (supports "publish_interval_ms" or "online_interval_ms")
            if (doc.containsKey("publish_interval_ms")) {
                uint32_t interval = doc["publish_interval_ms"].as<uint32_t>();
                if (interval >= 1000UL && interval <= 3600000UL) {
                    _telemetryIntervalMs = interval;
                    intervalChanged = true;
                    Serial.printf("[mqtt] Online interval updated to %u ms\n", _telemetryIntervalMs);
                }
            } else if (doc.containsKey("online_interval_ms")) {
                uint32_t interval = doc["online_interval_ms"].as<uint32_t>();
                if (interval >= 1000UL && interval <= 3600000UL) {
                    _telemetryIntervalMs = interval;
                    intervalChanged = true;
                    Serial.printf("[mqtt] Online interval updated to %u ms\n", _telemetryIntervalMs);
                }
            }

            // Offline external flash storage interval ("offline_interval_ms")
            if (doc.containsKey("offline_interval_ms")) {
                uint32_t offInterval = doc["offline_interval_ms"].as<uint32_t>();
                if (offInterval >= 1000UL && offInterval <= 3600000UL) {
                    _offlineIntervalMs = offInterval;
                    intervalChanged = true;
                    Serial.printf("[mqtt] Offline storage interval updated to %u ms\n", _offlineIntervalMs);
                }
            }

            // Persist updated intervals in Sector 6
            if (intervalChanged) {
                FlashStorage.saveIntervalConfig(_telemetryIntervalMs, _offlineIntervalMs);
                Serial.printf("[mqtt] Saved to Sector 6 flash -> Online: %u ms | Offline: %u ms\n",
                              _telemetryIntervalMs, _offlineIntervalMs);
            }

            publishAck(1, 0, 0);
            publishEvent("config_updated", "info", "Configuration updated and saved to flash");
        } else {
            Serial.println("[mqtt] Failed to parse config JSON");
        }
    }
    // 3. Remote OTA firmware notification (/data/ota)
    else if (strcmp(topic, _topicOta) == 0) {
        Serial.println("[mqtt] Remote OTA firmware push received.");
        StaticJsonDocument<512> doc;
        DeserializationError err = deserializeJson(doc, msg);
        if (!err && doc.containsKey("url")) {
            const char *otaUrl = doc["url"];
            const char *ver = doc["version"] | "";
            const char *sha = doc["sha256"] | "";
            publishAck(0, 1, 0);
            publishEvent("ota_started", "info", "OTA download started via cloud");
            OtaUpdater.startOta(otaUrl, ver, sha);
        } else {
            Serial.println("[mqtt] OTA payload missing 'url' key.");
        }
    }
    // 4. Remote Wi-Fi credentials update (/data/wifi)
    else if (strcmp(topic, _topicWifi) == 0) {
        Serial.println("[mqtt] Remote Wi-Fi update received.");
        String newSsid = "";
        String newPass = "";

        if (msg[0] == '{') {
            StaticJsonDocument<256> doc;
            DeserializationError err = deserializeJson(doc, msg);
            if (!err && doc.containsKey("ssid")) {
                newSsid = doc["ssid"].as<String>();
                newPass = doc["password"] | "";
            }
        } else {
            // Caret format: 1^ssid^password or ssid^password
            String s = String(msg);
            s.trim();
            int firstCaret = s.indexOf('^');
            if (firstCaret >= 0) {
                String part1 = s.substring(0, firstCaret);
                String remainder = s.substring(firstCaret + 1);
                int secondCaret = remainder.indexOf('^');
                if (secondCaret >= 0) {
                    newSsid = remainder.substring(0, secondCaret);
                    newPass = remainder.substring(secondCaret + 1);
                } else {
                    newSsid = part1;
                    newPass = remainder;
                }
            }
        }

        newSsid.trim();
        newPass.trim();

        if (newSsid.length() > 0) {
            publishAck(0, 0, 1);
            publishEvent("wifi_updated", "info", "Wi-Fi credentials updated via cloud");
            Serial.printf("[mqtt] Saving new Wi-Fi credentials: SSID='%s'...\n", newSsid.c_str());
            FlashStorage.saveWifiCredentials(newSsid.c_str(), newPass.c_str(), _deviceId);
            delay(500);
            Serial.println("[mqtt] Reconnecting to new Wi-Fi network...");
            WiFi.disconnect(true);
            WiFi.begin(newSsid.c_str(), newPass.length() > 0 ? newPass.c_str() : nullptr);
        }
    }
    // 5. Remote Calibration (/data/calibration OR /cmd)
    else if (strcmp(topic, _topicCalibration) == 0 ||
             (strcmp(topic, _topicCmd) == 0 && (strstr(msg, "cal") || strstr(msg, "v1") || strstr(msg, "^")))) {
        Serial.println("[mqtt] Remote Calibration command received.");
        bool calOk = false;

        const char *calPayload = msg;
        if (strncmp(calPayload, "cal ", 4) == 0) calPayload += 4;
        else if (strncmp(calPayload, "calibrate ", 10) == 0) calPayload += 10;

        if (calPayload[0] == '{') {
            StaticJsonDocument<384> doc;
            DeserializationError err = deserializeJson(doc, calPayload);
            if (!err) {
                if (doc.containsKey("v1") || doc.containsKey("i1")) {
                    float v1 = doc["v1"] | NAN;
                    float v2 = doc.containsKey("v2") ? doc["v2"].as<float>() : 0.0f;
                    float v3 = doc.containsKey("v3") ? doc["v3"].as<float>() : 0.0f;
                    float i1 = doc["i1"] | NAN;
                    float i2 = doc.containsKey("i2") ? doc["i2"].as<float>() : 0.0f;
                    float i3 = doc.containsKey("i3") ? doc["i3"].as<float>() : 0.0f;
                    calOk = Calibrator.calibrateDirect(v1, v2, v3, i1, i2, i3);
                } else if (doc.containsKey("v1Ref") || doc.containsKey("i1Scale")) {
                    CalibrationRecord cal;
                    memset(&cal, 0, sizeof(cal));
                    cal.magic = RECORD_MAGIC_NUMBER;
                    cal.v1RefRms = doc["v1Ref"] | 600.0f;
                    cal.v2RefRms = doc.containsKey("v2Ref") ? doc["v2Ref"].as<float>() : 0.0f;
                    cal.v3RefRms = doc.containsKey("v3Ref") ? doc["v3Ref"].as<float>() : 0.0f;
                    cal.vCalValid = true;
                    cal.i1Scale = doc["i1Scale"] | 1.0f;
                    cal.i2Scale = doc.containsKey("i2Scale") ? doc["i2Scale"].as<float>() : 0.0f;
                    cal.i3Scale = doc.containsKey("i3Scale") ? doc["i3Scale"].as<float>() : 0.0f;
                    cal.iCalValid = true;
                    calOk = FlashStorage.saveCalibration(cal);
                    if (calOk) {
                        MeterCalculator.reloadCalibration();
                    }
                }
            }
        } else {
            // Caret format: v1,v2,v3^i1,i2,i3
            String s = String(calPayload);
            s.trim();
            int caretIdx = s.indexOf('^');
            String vPart = (caretIdx >= 0) ? s.substring(0, caretIdx) : s;
            String iPart = (caretIdx >= 0) ? s.substring(caretIdx + 1) : "";

            float v1 = NAN, v2 = 0.0f, v3 = 0.0f;
            float i1 = NAN, i2 = 0.0f, i3 = 0.0f;
            if (vPart.length() > 0) sscanf(vPart.c_str(), "%f,%f,%f", &v1, &v2, &v3);
            if (iPart.length() > 0) sscanf(iPart.c_str(), "%f,%f,%f", &i1, &i2, &i3);

            calOk = Calibrator.calibrateDirect(v1, v2, v3, i1, i2, i3);
        }

        if (calOk) {
            publishAck(1, 0, 0);
            publishEvent("calibration_updated", "info", "Calibration parameters updated via cloud");
            Serial.println("[mqtt] Remote calibration applied and saved to Sector 3.");
        } else {
            Serial.println("[mqtt] Remote calibration failed or invalid format.");
        }
    }
    // 6. Cloud Time Sync (/data/time)
    else if (strcmp(topic, _topicTime) == 0) {
        uint32_t epoch = 0;
        StaticJsonDocument<128> doc;
        if (!deserializeJson(doc, msg) && doc.containsKey("timestamp")) {
            epoch = doc["timestamp"].as<uint32_t>();
        } else {
            epoch = (uint32_t)strtoul(msg, nullptr, 10);
        }

        if (epoch > 1700000000UL) {
            struct timeval tv = { .tv_sec = (time_t)epoch, .tv_usec = 0 };
            settimeofday(&tv, NULL);
            Serial.printf("[mqtt] System time synchronized via cloud: Epoch %lu\n", (unsigned long)epoch);
            publishEvent("time_synced", "info", "System clock synchronized via cloud");
        }
    }
}

// =============================================================================
// ACCESSORS
// =============================================================================
bool MqttManager::isConnected() {
    return _isConfigured && _mqttClient.connected();
}

const char *MqttManager::getDeviceId() const {
    return _deviceId;
}

uint32_t MqttManager::getTelemetryIntervalMs() const {
    return _telemetryIntervalMs;
}

uint32_t MqttManager::getOfflineIntervalMs() const {
    return _offlineIntervalMs;
}

void MqttManager::setTelemetryIntervalMs(uint32_t intervalMs) {
    if (intervalMs >= 1000UL) {
        _telemetryIntervalMs = intervalMs;
        FlashStorage.saveIntervalConfig(_telemetryIntervalMs, _offlineIntervalMs);
    }
}

void MqttManager::setOfflineIntervalMs(uint32_t intervalMs) {
    if (intervalMs >= 1000UL) {
        _offlineIntervalMs = intervalMs;
        FlashStorage.saveIntervalConfig(_telemetryIntervalMs, _offlineIntervalMs);
    }
}

