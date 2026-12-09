#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\CloudProvisioning.cpp"
/**
 * @file CloudProvisioning.cpp
 * @brief 360watts Cloud Device Claiming Client Implementation
 */

#include "CloudProvisioning.h"
#include "WifiProvManager.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <esp_mac.h>

CloudProvisioning CloudProvisioner;

// =============================================================================
// VERIFIED AWS IOT DEVICE CREDENTIALS
// Optional pre-configured certificate and private key placeholder.
// Default is false: device provisions dynamically via initial HTTPS claim
// and stores certificates in external flash (Sectors 1 & 2).
// =============================================================================
#define USE_HARDCODED_CREDENTIALS   false

static const char kHardcodedMqttHost[] PROGMEM = "a3abbajlzutkd4-ats.iot.ap-south-1.amazonaws.com";

// VERIFIED AWS IOT CLIENT CERTIFICATE:
static const char kHardcodedCert[] PROGMEM =
R"rawpem(-----BEGIN CERTIFICATE-----
MIIDWTCCAkGgAwIBAgIUfLc+tfanJbLSu9b9vWY3fgo9t3AwDQYJKoZIhvcNAQEL
BQAwTTFLMEkGA1UECwxCQW1hem9uIFdlYiBTZXJ2aWNlcyBPPUFtYXpvbi5jb20g
SW5jLiBMPVNlYXR0bGUgU1Q9V2FzaGluZ3RvbiBDPVVTMB4XDTI2MTAyODEyMTcw
M1oXDTQ5MTIzMTIzNTk1OVowHjEcMBoGA1UEAwwTQVdTIElvVCBDZXJ0aWZpY2F0
ZTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAMqu+veuJ0Q3KmevO4I1
x5FqzkKBwpUuVKOyi5Pfjithc6Qb/uQNpzNka1AQcELzXYT8Xijvo/gjvWYtSmzf
oI5tUG/MeUde6WOR3wnc73J5wuaqrqM2mbG6yZ7zW/eH7vD6avs7pni13pERuAWz
LCVgek9Z2+mGYT23U6o55dtYI0wkwGuO4Au1yodZ0mW9DWXgIXOFTVpEKAWwmHaz
GABRmRGBcusE888A9qaQRx0cH4+zHSgCPhooB7e2WJvCuGUenZ9L9FCKc8MdCJeQ
iTgqViCRp9e10advJWILhvSwa34iOIT1YFbTTCA2toQwtfc9Zs01OE+pQ43v1p+t
m5UCAwEAAaNgMF4wHwYDVR0jBBgwFoAUdIDSqTR5sX4+LGTs8CXogJzy5pIwHQYD
VR0OBBYEFAv0MEWoiJheLtK8rY3qzW3wJ9xZMAwGA1UdEwEB/wQCMAAwDgYDVR0P
AQH/BAQDAgeAMA0GCSqGSIb3DQEBCwUAA4IBAQCe0vKA+0IaXysJvPe1NshbzEaL
S1bYmmBF9y8KLsPLImx62Ron6kE15CuRRrE/nSVGewO5xvD8ae+Hnqb0/3zUmmUi
K89XQsPYOWJZ0D7JWZDUh+02Suxr29D8CQhdoJ7FBXIA8195kF6YpFLjQoUkNtsb
9+qMxMItC0S9Dp7NIKMvXyT6CuTft2YUBAiYfIzBoAfFZiR2a/t9I/MkQmz07JGU
13GQPcbTfMRosnmYILs5hSDn9eE70uIH9ipNPyG8V6IzyBZF3RsXRYKdrBmon6cv
RCsiPGF/UhPo4nbXWCynMpt+zkbOOhzC0N651emd7kYja2etxZ5p0/fvgLs5
-----END CERTIFICATE-----
)rawpem";

// VERIFIED AWS IOT RSA PRIVATE KEY:
static const char kHardcodedKey[] PROGMEM =
R"rawpem(-----BEGIN RSA PRIVATE KEY-----
MIIEpQIBAAKCAQEAyq76964nRDcqZ687gjXHkWrOQoHClS5Uo7KLk9+OK2FzpBv+
5A2nM2RrUBBwQvNdhPxeKO+j+CO9Zi1KbN+gjm1Qb8x5R17pY5HfCdzvcnnC5qqu
ozaZsbrJnvNb94fu8Ppq+zumeLXekRG4BbMsJWB6T1nb6YZhPbdTqjnl21gjTCTA
a47gC7XKh1nSZb0NZeAhc4VNWkQoBbCYdrMYAFGZEYFy6wTzzwD2ppBHHRwfj7Md
KAI+GigHt7ZYm8K4ZR6dn0v0UIpzwx0Il5CJOCpWIJGn17XRp28lYguG9LBrfiI4
hPVgVtNMIDa2hDC19z1mzTU4T6lDje/Wn62blQIDAQABAoIBAQC/A9G6AwM2otbw
CJGI0a5XOdVRkIEVnyhdbjNlFVcjQyB9FXVO8B8XrBgGyLdEIZ+NaVpEMjTR8rzY
wu5VVRw3noYkFwxlWumR0TPmU7XGqUIpqcoUP6zxdxv1FV0jF5T0vsx8IWduc9hh
19UaahW81APxLLq4htC2HURYNWCPKf+8oxPSXweMLzhb7GgjRFtwwO6BaWgDIg1e
5HhxXZ6qZodgFyloim5Ns3TLQ2mB7HIPHfx0gZpm9B3z7Lt6+DkiqCglMu98qWT0
XzIc6kDcgMWz4d/0s0uhvKNb+nSpizEkbpRAZbBSLsXTpzWqgZrliLeNk48Un6+n
cofN7V6xAoGBAO2ptJjJqf6wobQpZG3wC+uH+WgDLUxneYvLtnjstXt6d1kJEq0q
Bz0r0MpwIzbb0USUDqyAp9oOg8GFwCXGfx2+8p7p+brdTngBLPNRHv+u0iAVr9TM
AWGtlc6z8dXVlB0VO6oaAGx6oamd002MbQVNcIC6l6uQhm/GJ20Sx//7AoGBANpS
XYSR0SSe+b2fNhWX+cmxndhZcr13+wDCUSq9LcYi/FAnV6vf+nO9XAfxSi12TgFq
W7msyFUON7WoPlIaTR7B0hc5Lf7100difZObxntdzPxxiuIwP6KjSaRNL+wHDgD8
fXlqiMlieQ7gtAvE0cbRFATmjS7wx4Y1sbOsm62vAoGBAINNAcBzkZ5rGTs+rwRp
3TwHyEulja4rcKRCLJKMPAt28l7XO2E92ff6sARXhaz2LpxTq/OztIgtAq+05B46
ltnpN4OCQnzxbTuxcpMOmzCo9d/R+212M8EyNJSZJ596urSCmY71hIxqB8x8rFOo
pEaMrP4BmG+pjgxMjlWdTa9nAoGBALvxn/QaG3NtMA1fXA3m0PAi6YFwL2iQOxKC
NaGXTip9v7u4wq6BmHe+kdV8kKDmcWyihOgoqCUgojDN7yh6390UeanoXYJZWVLg
pL5Hoexd6bOAg1EIvB9kdmbs085anGGY+uNlJPBIx3JZWmWvP+/p2VQGrY+1U+5j
luDYPQSdAoGASLGy/5SIbdL9LRK/qRzSK/5pBO3gUEfLuPM3GBWJ9Vtux+cvb+P5
+O5X6L85Ny0huZvcU0KJWR3MVcaqng0UvuxiPPv1aQi+4oNXIN8VdOzjtRtBzDrI
ssnmPZnIvBnJKvV9FYU6Mbt6Lo8TVQgto8xuGvzci8GGDkZw3+4vip0=
-----END RSA PRIVATE KEY-----
)rawpem";

CloudProvisioning::CloudProvisioning()
    : _isProvisioned(false)
{
    memset(&_record, 0, sizeof(_record));
}

// =============================================================================
// PUBLIC: applyHardcodedCredentials() - Save pre-configured certs to GD25Q128 Flash
// =============================================================================
bool CloudProvisioning::applyHardcodedCredentials(const char *targetDeviceId) {
    String idToUse = "";
    if (targetDeviceId && strlen(targetDeviceId) > 0) {
        idToUse = targetDeviceId;
    } else {
        idToUse = WifiManager.getHardwareId();
        if (idToUse.length() == 0 || (uint8_t)idToUse[0] == 0xFF || (uint8_t)idToUse[0] < 32) {
            uint8_t mac[6];
            if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
                char macBuf[13];
                snprintf(macBuf, sizeof(macBuf), "%02X%02X%02X%02X%02X%02X",
                         mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
                idToUse = String(macBuf);
            } else {
                idToUse = DEFAULT_DEVICE_ID;
            }
        }
    }

    Serial.printf("[cloud] Applying verified credentials for Device ID: %s\n", idToUse.c_str());
    memset(&_record, 0, sizeof(_record));
    _record.magic = RECORD_MAGIC_NUMBER;
    strncpy(_record.deviceId, idToUse.c_str(), sizeof(_record.deviceId) - 1);
    strncpy(_record.mqttHost, kHardcodedMqttHost, sizeof(_record.mqttHost) - 1);
    strncpy(_record.mqttCert, kHardcodedCert, sizeof(_record.mqttCert) - 1);
    strncpy(_record.mqttKey, kHardcodedKey, sizeof(_record.mqttKey) - 1);
    _record.provisioned = true;

    Serial.printf("[cloud] Prepared cert len: %d, key len: %d\n",
                  (int)strlen(_record.mqttCert), (int)strlen(_record.mqttKey));
    Serial.printf("[cloud] Saving credentials to external flash (Device ID: %s)...\n", _record.deviceId);
    if (FlashStorage.saveCloudCredentials(_record)) {
        _isProvisioned = true;
        Serial.println("[cloud] Credentials successfully saved to external flash!");
        Serial.printf("[cloud] Connected Device ID: %s | Broker: %s\n", _record.deviceId, _record.mqttHost);
        Serial.println("[cloud] ===== Cloud Credentials Ready =====\n");
        return true;
    } else {
        Serial.println("[cloud] ERROR: Failed to write credentials to external flash!");
        return false;
    }
}

// Legacy alias
bool CloudProvisioning::applyFactoryCredentials() {
    return applyHardcodedCredentials();
}

// =============================================================================
// PUBLIC: forceFactoryCredentials() - Callable via Serial CLI
// =============================================================================
bool CloudProvisioning::forceFactoryCredentials() {
    return applyFactoryCredentials();
}

// =============================================================================
// PUBLIC: begin() - Load from flash, fallback to backup, or claim via HTTPS
// =============================================================================
bool CloudProvisioning::begin() {
    Serial.println("\n[cloud] ===== Cloud Provisioning Subsystem =====");

    // 1. Check GD25Q128 external flash first: If certificates & key exist, continue as usual!
    if (FlashStorage.loadCloudCredentials(_record)) {
        if (_record.provisioned && strlen(_record.deviceId) > 0 &&
            strlen(_record.mqttCert) > 500 && strlen(_record.mqttKey) > 500) {

            _isProvisioned = true;
            Serial.printf("[cloud] Loaded provisioned credentials from flash: DeviceID='%s'\n", _record.deviceId);
            Serial.printf("[cloud] Broker Endpoint: %s\n", _record.mqttHost);
            Serial.printf("[cloud] Stored Cert len: %d | Key len: %d\n",
                          (int)strlen(_record.mqttCert), (int)strlen(_record.mqttKey));
            Serial.println("[cloud] ===== Cloud Credentials Ready =====\n");
            return true;
        } else {
            Serial.println("[cloud] Stored credentials in flash were incomplete or empty.");
        }
    }

    Serial.println("[cloud] Device not provisioned in flash.");

    // 2. Resolve Hardware ID (entered in webpage or factory chip MAC)
    String hwId = WifiManager.getHardwareId();
    String claimToken = WifiManager.getClaimToken();

    if (hwId.length() == 0 || (uint8_t)hwId[0] == 0xFF || (uint8_t)hwId[0] < 32) {
        uint8_t mac[6];
        if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
            char macBuf[13];
            snprintf(macBuf, sizeof(macBuf), "%02X%02X%02X%02X%02X%02X",
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            hwId = String(macBuf);
        } else {
            hwId = DEFAULT_HARDWARE_ID;
        }
    }

    // If Claim Token is empty, default to "IM_YOUR_DEVICE"
    if (claimToken.length() == 0 || (uint8_t)claimToken[0] == 0xFF || (uint8_t)claimToken[0] < 32) {
        claimToken = DEFAULT_CLAIM_TOKEN; // "IM_YOUR_DEVICE"
    }

    // 3. Check Cloud Backup Vault: If device was previously registered, restore certs and resume!
    Serial.printf("[cloud] Checking cloud backup path for Hardware ID '%s'...\n", hwId.c_str());
    if (restoreFromCloudBackup(hwId.c_str())) {
        Serial.println("[cloud] SUCCESS: Credentials restored from backup vault! Resuming operation.");
        return true;
    }

    // 4. Check Hardcoded Credentials Placeholder (if explicitly enabled)
    if (USE_HARDCODED_CREDENTIALS && strlen(kHardcodedCert) > 100 && strlen(kHardcodedKey) > 100) {
        Serial.println("[cloud] Hardcoded AWS IoT credentials active. Restoring into flash to resume device...");
        const char *idToUse = (hwId.length() > 0) ? hwId.c_str() : nullptr;
        return applyHardcodedCredentials(idToUse);
    }

    // 5. Dynamic HTTPS Claim Handshake: download certs & private key into external flash
    Serial.printf("[cloud] Initiating provisioning with HWID='%s', Token='%s'...\n", hwId.c_str(), claimToken.c_str());
    return performClaimHttps(hwId.c_str(), claimToken.c_str());
}

// =============================================================================
// PUBLIC: forceClaim() - Force re-claim (triggered via Serial CLI)
// =============================================================================
bool CloudProvisioning::forceClaim(const char *hwId, const char *claimToken) {
    const char *h = (hwId && strlen(hwId) > 0) ? hwId : DEFAULT_HARDWARE_ID;
    const char *t = (claimToken && strlen(claimToken) > 0) ? claimToken : DEFAULT_CLAIM_TOKEN;
    return performClaimHttps(h, t);
}

// =============================================================================
// PRIVATE: performClaimHttps()
// =============================================================================
bool CloudProvisioning::performClaimHttps(const char *hwId, const char *claimToken) {
    if (!WifiManager.isConnected()) {
        Serial.println("[cloud] ERROR: Cannot claim device without active Wi-Fi connection!");
        return false;
    }

    Serial.println("[cloud] Starting HTTPS Claim Handshake...");
    Serial.printf("[cloud] Target URL  : %s\n", PROVISION_URL);
    Serial.printf("[cloud] Hardware ID : %s\n", hwId);
    Serial.printf("[cloud] Claim Token : %s\n", claimToken);

    WiFiClientSecure client;
    client.setInsecure(); // Bypass CA verification for claiming endpoint to save flash

    HTTPClient https;
    https.setTimeout(15000);

    if (!https.begin(client, PROVISION_URL)) {
        Serial.println("[cloud] ERROR: Failed to initialize HTTPS connection to provision API.");
        return false;
    }

    https.addHeader("Content-Type", "application/json");
    https.addHeader("X-Claim-Token", claimToken);

    // Build JSON request payload
    char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"hwId\":\"%s\",\"model\":\"esp32-energymeter\",\"claimNonce\":\"%s\"}",
             hwId, claimToken);

    Serial.printf("[cloud] Sending POST payload: %s\n", payload);

    int httpCode = https.POST((uint8_t *)payload, strlen(payload));
    Serial.printf("[cloud] Server response HTTP code: %d\n", httpCode);

    // If "IM_YOUR_DEVICE" is rejected with 403 (No valid claim), try registered tenant token
    if (httpCode == 403 && strcmp(claimToken, "IM_YOUR_DEVICE") == 0) {
        https.end();
        Serial.println("[cloud] 'IM_YOUR_DEVICE' rejected with 403. Trying registered device claim token...");
        return performClaimHttps(hwId, "gp3MU9bY33Nx3uV4HImuafszsS26E8DFMjuWTWPvj0Q");
    }

    // HTTP 200 (Success) or HTTP 409 (Already registered, returns credentials)
    if (httpCode != 200 && httpCode != 409) {
        Serial.printf("[cloud] ERROR: Claim failed with HTTP code %d\n", httpCode);
        String response = https.getString();
        if (response.length() > 0) {
            Serial.printf("[cloud] Error response: %.200s\n", response.c_str());
        }
        https.end();
        memset(&_record, 0, sizeof(_record));
        return false;
    }

    // Read full response string (certs can be ~4KB)
    String responseBody = https.getString();
    https.end();

    if (responseBody.length() == 0) {
        Serial.println("[cloud] ERROR: Received empty response from provision API.");
        memset(&_record, 0, sizeof(_record));
        return false;
    }

    Serial.printf("[cloud] Response received (%d bytes). Parsing certificates...\n", responseBody.length());

    // Parse JSON
#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(8192);
#endif

    DeserializationError err = deserializeJson(doc, responseBody);
    if (err) {
        Serial.printf("[cloud] ERROR: JSON deserialization failed: %s\n", err.c_str());
        memset(&_record, 0, sizeof(_record));
        return false;
    }

    const char *deviceId = doc["deviceId"] | "";
    JsonObject creds = doc["credentials"];
    const char *mqttEp   = creds["mqttEndpoint"] | "";
    const char *mqttCert = creds["mqttCert"] | "";
    const char *mqttKey  = creds["mqttKey"] | "";

    if (strlen(deviceId) == 0 || strlen(mqttEp) == 0 ||
        strlen(mqttCert) == 0 || strlen(mqttKey) == 0) {
        Serial.println("[cloud] ERROR: Response is missing required MQTT credentials or deviceId!");
        memset(&_record, 0, sizeof(_record));
        return false;
    }

    // Populate CloudRecord
    memset(&_record, 0, sizeof(_record));
    _record.magic = RECORD_MAGIC_NUMBER;
    strncpy(_record.deviceId, deviceId, sizeof(_record.deviceId) - 1);
    strncpy(_record.mqttHost, mqttEp, sizeof(_record.mqttHost) - 1);
    strncpy(_record.mqttCert, mqttCert, sizeof(_record.mqttCert) - 1);
    strncpy(_record.mqttKey, mqttKey, sizeof(_record.mqttKey) - 1);
    _record.provisioned = true;

    // Save into GD25Q128 external flash (Sectors 1 & 2)
    Serial.println("[cloud] Saving certificates to external flash (Sectors 1 & 2)...");
    bool saved = FlashStorage.saveCloudCredentials(_record);
    if (!saved) {
        Serial.println("[cloud] ERROR: Failed to write certificates to flash!");
        memset(&_record, 0, sizeof(_record));
        return false;
    }

    _isProvisioned = true;
    Serial.printf("[cloud] SUCCESS: Device '%s' provisioned and credentials saved.\n", deviceId);
    Serial.printf("[cloud] AWS Broker: %s\n", _record.mqttHost);
    Serial.println("[cloud] ===== Cloud Provisioning Complete =====\n");

    // Automatically synchronize newly created credentials to Cloud Backup Vault
    backupToCloudVault(deviceId);

    return true;
}

// =============================================================================
// PUBLIC: restoreFromCloudBackup() - Restore credentials & state for replacement board
// =============================================================================
bool CloudProvisioning::restoreFromCloudBackup(const char *hwId) {
    if (!WifiManager.isConnected() || !hwId || strlen(hwId) == 0) {
        return false;
    }

    Serial.println("[backup] Querying cloud backup vault for existing registration...");
    Serial.printf("[backup] Target URL  : %s\n", PROVISION_BACKUP_URL);
    Serial.printf("[backup] Hardware ID : %s\n", hwId);

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient https;
    https.setTimeout(15000);

    if (!https.begin(client, PROVISION_BACKUP_URL)) {
        Serial.println("[backup] Failed to connect to backup endpoint.");
        return false;
    }

    https.addHeader("Content-Type", "application/json");

    char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"hwId\":\"%s\",\"action\":\"restore\"}", hwId);

    int httpCode = https.POST((uint8_t *)payload, strlen(payload));
    Serial.printf("[backup] HTTP response code: %d\n", httpCode);

    if (httpCode != 200) {
        https.end();
        Serial.println("[backup] No backup found or unauthorized for this Hardware ID.");
        return false;
    }

    String responseBody = https.getString();
    https.end();

    if (responseBody.length() == 0) {
        return false;
    }

#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(8192);
#endif
    DeserializationError err = deserializeJson(doc, responseBody);
    if (err) {
        Serial.printf("[backup] Failed to parse backup JSON: %s\n", err.c_str());
        return false;
    }

    const char *deviceId = doc["deviceId"] | hwId;
    JsonObject creds = doc["credentials"];
    const char *mqttEp   = creds["mqttEndpoint"] | "";
    const char *mqttCert = creds["mqttCert"] | "";
    const char *mqttKey  = creds["mqttKey"] | "";

    if (strlen(deviceId) == 0 || strlen(mqttEp) == 0 ||
        strlen(mqttCert) == 0 || strlen(mqttKey) == 0) {
        Serial.println("[backup] Backup response missing required credentials.");
        return false;
    }

    memset(&_record, 0, sizeof(_record));
    _record.magic = RECORD_MAGIC_NUMBER;
    strncpy(_record.deviceId, deviceId, sizeof(_record.deviceId) - 1);
    strncpy(_record.mqttHost, mqttEp, sizeof(_record.mqttHost) - 1);
    strncpy(_record.mqttCert, mqttCert, sizeof(_record.mqttCert) - 1);
    strncpy(_record.mqttKey, mqttKey, sizeof(_record.mqttKey) - 1);
    _record.provisioned = true;

    Serial.println("[backup] Writing restored certificates to external flash (Sectors 1 & 2)...");
    if (!FlashStorage.saveCloudCredentials(_record)) {
        Serial.println("[backup] ERROR: Failed to write restored certificates to flash!");
        memset(&_record, 0, sizeof(_record));
        return false;
    }

    // If backup also includes last known cumulative energy, restore it into Sector 4!
    if (doc.containsKey("lastKwh")) {
        double lastKwh = doc["lastKwh"].as<double>();
        double lastKvarh = doc["lastKvarh"] | 0.0;
        if (lastKwh > 0.0) {
            FlashStorage.saveEnergy(lastKwh, lastKvarh);
            Serial.printf("[backup] Restored cumulative energy state: %.4f kWh\n", lastKwh);
        }
    }

    _isProvisioned = true;
    Serial.printf("[backup] SUCCESS: Replaced board successfully restored as '%s'!\n", deviceId);
    return true;
}

// =============================================================================
// PUBLIC: backupToCloudVault() - Archives credentials in cloud vault
// =============================================================================
bool CloudProvisioning::backupToCloudVault(const char *hwId) {
    if (!WifiManager.isConnected() || !_isProvisioned) return false;

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient https;
    https.setTimeout(10000);

    if (!https.begin(client, PROVISION_BACKUP_URL)) {
        return false;
    }

    https.addHeader("Content-Type", "application/json");

    // Send backup sync payload
    char payload[384];
    snprintf(payload, sizeof(payload),
             "{\"hwId\":\"%s\",\"action\":\"backup_sync\",\"deviceId\":\"%s\"}",
             hwId ? hwId : _record.deviceId, _record.deviceId);

    int httpCode = https.POST((uint8_t *)payload, strlen(payload));
    https.end();
    return (httpCode == 200 || httpCode == 204);
}

// =============================================================================
// GETTERS
// =============================================================================
bool CloudProvisioning::isProvisioned() const {
    return _isProvisioned;
}

const char *CloudProvisioning::getDeviceId() const {
    return _isProvisioned ? _record.deviceId : "(unprovisioned)";
}

const char *CloudProvisioning::getMqttHost() const {
    return _isProvisioned ? _record.mqttHost : "none";
}

const char *CloudProvisioning::getMqttCert() const {
    return _isProvisioned ? _record.mqttCert : "";
}

const char *CloudProvisioning::getMqttKey() const {
    return _isProvisioned ? _record.mqttKey : "";
}
