#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\WifiProvManager.h"
/**
 * @file WifiProvManager.h
 * @brief Enterprise Dual-Band Compatible Wi-Fi Station & SoftAP Captive Portal
 *
 * Designed for ESP32-C6 to connect reliably to modern dual-band (2.4GHz/5GHz),
 * Wi-Fi 6 (802.11ax), and mesh routers with band steering.
 *
 * Key Capabilities:
 *   1. Full Channel Scan & Signal Sort:
 *      Scans all 2.4GHz channels and automatically locks onto the strongest
 *      2.4GHz BSSID for the given SSID, ignoring incompatible 5GHz bands.
 *   2. WPA3-SAE & PMF Support:
 *      Connects seamlessly to modern WPA2/WPA3 mixed and transitional networks.
 *   3. Disabled Modem Sleep:
 *      Keeps radio active to prevent dropped beacons and DHCP negotiation timeouts.
 *   4. Clean SoftAP Captive Portal:
 *      Fast, lightweight setup page with direct SSID/Password entry (no heavy
 *      in-portal scanning or listing of area networks).
 *   5. Disconnect Diagnostics:
 *      Logs detailed disconnect reason codes (e.g. Auth Fail, AP Not Found).
 */

#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "Config.h"
#include "ExternalFlashManager.h"

// SoftAP Hotspot Configuration
#define AP_SSID                 "ESP32-EnergyMeter-Setup"
#define AP_IP                   "192.168.4.1"

// Station Connection Settings
#define WIFI_CONNECT_TIMEOUT_MS  30000UL   // 30 seconds overall timeout (10s per attempt)
#define WIFI_MAX_CONNECT_RETRY   3         // Initial attempts at boot
#define WIFI_RETRY_DELAY_MS      3000UL    // 3s delay between attempts for slow-booting routers

// SoftAP In-Between Background Reconnection
#define AP_STA_RETRY_INTERVAL_MS 25000UL   // While in SoftAP, attempt station reconnect every 25 seconds

// NTP Configuration
#define NTP_SERVER              "pool.ntp.org"
#define NTP_SYNC_TIMEOUT_MS     25000UL

// Captive Portal DNS Port
#define DNS_PORT                53

class WifiProvManager {
public:
    WifiProvManager();

    /**
     * @brief Initialize Wi-Fi subsystem.
     * Loads credentials from external flash and connects.
     * If unconfigured or connection fails, launches SoftAP captive portal.
     */
    void begin();

    /**
     * @brief Called in loop() to handle captive portal web requests and auto-reconnect.
     */
    void update();

    /**
     * @brief Manually connect with new credentials and save to flash.
     * Can be invoked from Serial CLI command or SoftAP form.
     */
    bool configureAndConnect(const char *ssid, const char *password,
                             const char *hardwareId = nullptr, const char *claimToken = nullptr);

    /** @brief True if connected to Wi-Fi in station mode. */
    bool isConnected() const;

    /** @brief True if currently running SoftAP provisioning mode. */
    bool isAPMode() const;

    /** @brief Returns device IP string when in STA mode. */
    String getIPAddress() const;

    /** @brief Returns Wi-Fi signal strength percentage (0-100%). */
    uint8_t getRSSIPercent() const;

    /** @brief Returns configured Hardware ID. */
    String getHardwareId() const;

    /** @brief Returns configured Claim Token. */
    String getClaimToken() const;

private:
    bool       _isConnected;
    bool       _isAPMode;
    bool       _hasSavedCredentials;
    char       _savedSsid[33];
    char       _savedPass[65];
    uint8_t    _savedBssid[6];
    int32_t    _savedChannel;
    uint32_t   _lastApRetryMs;
    uint32_t   _lastStaRetryMs;
    char       _hardwareId[33];
    char       _claimToken[65];
    WebServer *_webServer;
    DNSServer *_dnsServer;

    bool attemptStationConnect(const char *ssid, const char *password, const uint8_t *bssid = nullptr, int32_t channel = 0);
    void configureRadioForDualBand();
    void launchAPMode();
    void exitAPMode();
    void setupCaptivePortalRoutes();
    void syncNTPTime(bool waitForSync = true);

    // Captive Portal HTTP Handlers
    void handleRootPage();
    void handleScan();
    void handleVerify();
    void handleSavePage();
    void handleNotFound();
    void handleRedirect();

    String buildSetupPage(bool showError, const String &errorMsg);
    static const char *getDisconnectReasonStr(uint8_t reason);
};

extern WifiProvManager WifiManager;
