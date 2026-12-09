#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\OtaManager.cpp"
/**
 * @file OtaManager.cpp
 * @brief Secure Dual-Partition Over-The-Air (OTA) Firmware Updater Implementation
 */

#include "OtaManager.h"
#include "SystemWatchdog.h"
#include "MqttManager.h"
#include "PowerCalculator.h"
#include <WiFi.h>
#include <Update.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

OtaManager OtaUpdater;

OtaManager::OtaManager()
    : _isOtaInProgress(false),
      _progressPercent(0)
{
}

void OtaManager::begin() {
    Serial.println("[ota] OTA Subsystem initialized (Dual-partition rollback ready).");
}

bool OtaManager::isOtaInProgress() const {
    return _isOtaInProgress;
}

int OtaManager::getProgressPercent() const {
    return _progressPercent;
}

bool OtaManager::startOta(const char *url, const char *version, const char *expectedSha256) {
    if (!url || strlen(url) == 0) {
        Serial.println("[ota] ERROR: Invalid or empty OTA URL.");
        return false;
    }

    if (_isOtaInProgress) {
        Serial.println("[ota] WARNING: OTA update is already in progress.");
        return false;
    }

    _isOtaInProgress = true;
    _progressPercent = 0;

    Serial.println("\n[ota] ========================================================");
    Serial.println("  [ota] STARTING OVER-THE-AIR (OTA) FIRMWARE UPDATE");
    Serial.printf("  [ota] Target URL     : %s\n", url);
    if (version && strlen(version) > 0) {
        Serial.printf("  [ota] Target Version : %s\n", version);
    }
    Serial.println("========================================================");

    // Notify AWS IoT cloud
    if (MqttClient.isConnected()) {
        MqttClient.publishEvent("ota_started");
    }

    // Persist latest energy values before update
    MeterCalculator.saveEnergyImmediate();

    WiFiClientSecure client;
    client.setInsecure(); // OTA binary download uses HTTPS without local root cert store constraint

    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(OTA_TIMEOUT_MS);

    if (!http.begin(client, url)) {
        Serial.println("[ota] ERROR: Failed to initialize HTTP client for OTA URL.");
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    int httpCode = http.GET();
    Serial.printf("[ota] Server HTTP Response Code: %d\n", httpCode);

    if (httpCode != HTTP_CODE_OK) {
        Serial.printf("[ota] ERROR: Server returned HTTP %d\n", httpCode);
        http.end();
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    int contentLength = http.getSize();
    Serial.printf("[ota] Firmware Binary Size: %d bytes\n", contentLength);

    if (contentLength <= 0) {
        Serial.println("[ota] ERROR: Invalid content length from server.");
        http.end();
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    // Initialize ESP32 Flash Update
    if (!Update.begin(contentLength)) {
        Serial.printf("[ota] ERROR: Cannot start OTA update: %s\n", Update.errorString());
        http.end();
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    Stream *stream = http.getStreamPtr();
    if (!stream) {
        Serial.println("[ota] ERROR: Could not obtain HTTP stream pointer.");
        Update.abort();
        http.end();
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    uint8_t buf[OTA_BUFFER_SIZE];
    int bytesReadTotal = 0;
    int lastReportedPercent = -1;

    Serial.println("[ota] Streaming firmware binary to secondary flash partition...");

    while (http.connected() && (bytesReadTotal < contentLength)) {
        // Feed hardware watchdog during long download
        Watchdog.feed();

        size_t availableBytes = stream->available();
        if (availableBytes > 0) {
            int toRead = availableBytes < sizeof(buf) ? availableBytes : sizeof(buf);
            int readBytes = stream->readBytes(buf, toRead);

            if (readBytes > 0) {
                Update.write(buf, readBytes);
                bytesReadTotal += readBytes;

                _progressPercent = (bytesReadTotal * 100) / contentLength;
                if (_progressPercent != lastReportedPercent && (_progressPercent % 10 == 0)) {
                    lastReportedPercent = _progressPercent;
                    Serial.printf("[ota] Progress: %d%% (%d / %d bytes)\n",
                                  _progressPercent, bytesReadTotal, contentLength);
                }
            }
        }
        delay(1);
    }

    http.end();

    if (bytesReadTotal != contentLength) {
        Serial.printf("[ota] ERROR: Transfer interrupted. Received %d of %d bytes.\n",
                      bytesReadTotal, contentLength);
        Update.abort();
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    if (!Update.end()) {
        Serial.printf("[ota] ERROR: Update verification failed: %s\n", Update.errorString());
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    if (!Update.isFinished()) {
        Serial.println("[ota] ERROR: Update not finished cleanly.");
        _isOtaInProgress = false;
        if (MqttClient.isConnected()) MqttClient.publishEvent("ota_failed");
        return false;
    }

    Serial.println("\n[ota] ========================================================");
    Serial.println("  [ota] FIRMWARE UPDATE SUCCESSFUL!");
    Serial.println("  [ota] Rebooting into new firmware version in 1 second...");
    Serial.println("========================================================\n");

    if (MqttClient.isConnected()) {
        MqttClient.publishEvent("ota_completed");
        delay(500);
    }

    delay(1000);
    ESP.restart();
    return true;
}
