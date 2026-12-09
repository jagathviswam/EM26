#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\WifiProvManager.cpp"
/**
 * @file WifiProvManager.cpp
 * @brief Enterprise Dual-Band Compatible Wi-Fi Station & SoftAP Captive Portal
 */

#include "WifiProvManager.h"
#include "SystemWatchdog.h"
#include <esp_wifi.h>
#include <esp_mac.h>
#include <time.h>
#include <vector>

WifiProvManager WifiManager;

// Track last disconnect reason for diagnostics
static volatile uint8_t s_lastDisconnectReason = 0;

// =============================================================================
// TWO-STEP CAPTIVE PORTAL HTML (Wi-Fi Scan & Verify -> Hardware ID & Claim Token)
// =============================================================================
static const char HTML_SETUP_PAGE[] PROGMEM = R"rawhtml(<!DOCTYPE html>
<html>
<head>
  <meta charset='utf-8'>
  <meta name='viewport' content='width=device-width,initial-scale=1'>
  <title>EM26 Setup</title>
  <style>
    *{box-sizing:border-box;margin:0;padding:0}
    body{font-family:-apple-system,BlinkMacSystemFont,Segoe UI,Roboto,Helvetica,Arial,sans-serif;background:#f0f2f5;display:flex;align-items:center;justify-content:center;min-height:100vh;padding:16px}
    .card{background:#fff;border-radius:12px;padding:24px 20px;max-width:440px;width:100%;box-shadow:0 4px 24px rgba(0,0,0,0.08)}
    h2{color:#e55d2b;font-size:20px;font-weight:700;margin-bottom:4px}
    .sub{color:#666;font-size:13px;line-height:1.4;margin-bottom:18px}
    .step-box{background:#f8f9fa;border:1px solid #e9ecef;border-radius:10px;padding:16px;margin-bottom:18px}
    .step-title{font-size:14px;font-weight:700;color:#212529;margin-bottom:12px;display:flex;align-items:center;justify-content:space-between}
    label{display:block;font-size:11px;font-weight:700;color:#495057;margin-bottom:5px;text-transform:uppercase;letter-spacing:.4px}
    select,input[type=text],input[type=password]{width:100%;padding:10px 12px;border:1px solid #ced4da;border-radius:8px;font-size:14px;margin-bottom:12px;outline:none;background:#fff;transition:border-color .2s}
    select:focus,input:focus{border-color:#e55d2b;box-shadow:0 0 0 3px rgba(229,93,43,0.15)}
    .hint{color:#6c757d;font-size:11px;margin-top:-8px;margin-bottom:12px;display:block}
    .err-hint{color:#dc3545;font-size:11px;margin-top:-8px;margin-bottom:12px;display:none;font-weight:600}
    .btn{width:100%;padding:12px;background:#e55d2b;color:#fff;border:none;border-radius:8px;font-size:14px;font-weight:700;cursor:pointer;transition:all .2s}
    .btn:hover:enabled{background:#c94d22}
    .btn:disabled{opacity:0.45;cursor:not-allowed}
    .btn-secondary{background:#6c757d;font-size:12px;padding:6px 12px;width:auto}
    .btn-secondary:hover:enabled{background:#5a6268}
    .btn-green{background:#28a745}
    .btn-green:hover:enabled{background:#218838}
    .status-box{padding:10px 12px;border-radius:8px;font-size:13px;line-height:1.4;margin-top:10px;display:none}
    .status-info{background:#cce5ff;color:#004085;border:1px solid #b8daff;display:block}
    .status-ok{background:#d4edda;color:#155724;border:1px solid #c3e6cb;display:block}
    .status-err{background:#f8d7da;color:#721c24;border:1px solid #f5c6cb;display:block}
    .spinner{display:inline-block;width:12px;height:12px;border:2px solid currentColor;border-right-color:transparent;border-radius:50%;animation:rot .75s linear infinite;margin-right:6px;vertical-align:middle}
    @keyframes rot{to{transform:rotate(360deg)}}
    .badge{display:inline-block;padding:2px 6px;border-radius:4px;font-size:10px;font-weight:700;text-transform:uppercase}
    .badge-ok{background:#28a745;color:#fff}
  </style>
</head>
<body>
  <div class='card'>
    <h2>&#x26A1; EM26 Energy Meter</h2>
    <p class='sub'>One-Time Setup: Verify Wi-Fi connection and assign Hardware ID.</p>

    <!-- STEP 1: WI-FI SELECTION & VERIFY -->
    <div class='step-box'>
      <div class='step-title'>
        <span>Step 1: Wi-Fi Verification</span>
        <button type='button' class='btn btn-secondary' onclick='scanNetworks()'>&#x27F3; Rescan</button>
      </div>

      <label>Select 2.4 GHz Network *</label>
      <select id='netSelect' onchange='onNetSelect()'>
        <option value=''>-- Scanning for networks... --</option>
      </select>

      <div id='manualSsidDiv' style='display:none'>
        <label>Manual SSID *</label>
        <input type='text' id='manualSsid' maxlength='32' placeholder='Enter hidden or custom SSID'>
      </div>

      <label>Wi-Fi Password</label>
      <input type='password' id='pass' maxlength='64' placeholder='Enter Wi-Fi password (blank if open)'>

      <button type='button' id='verifyBtn' class='btn' onclick='verifyConnection()'>Verify Connection</button>
      <div id='statusBox' class='status-box'></div>
    </div>

    <!-- STEP 2: HARDWARE ID & CLAIM TOKEN (Revealed after verification) -->
    <form id='saveForm' method='POST' action='/save'>
      <input type='hidden' id='f_ssid' name='ssid'>
      <input type='hidden' id='f_pass' name='pass'>
      <input type='hidden' id='f_bssid' name='bssid'>
      <input type='hidden' id='f_ch' name='ch'>

      <div id='step2Box' class='step-box' style='display:none'>
        <div class='step-title'>
          <span>Step 2: Device Identity</span>
          <span class='badge badge-ok'>Verified</span>
        </div>

        <label>Hardware ID</label>
        <input type='text' id='hwid' name='hwid' maxlength='32' required placeholder='e.g. ACD2419CBD11' autocomplete='off' oninput='validateHwid()' value='{{DEFAULT_HWID}}'>
        <span class='hint'>Factory MAC detected: <strong>{{FACTORY_MAC}}</strong>. Used for router hostname and cloud identity.</span>
        <span id='hwErr' class='err-hint'>&#x26A0; Hardware ID must be at least 6 characters.</span>

        <label>Claim Token (Optional)</label>
        <input type='text' id='token' name='token' maxlength='64' placeholder='Optional (Not needed for existing/restored devices)' autocomplete='off' value='{{DEFAULT_TOKEN}}'>
        <span class='hint'>Only required when claiming a brand-new device without cloud backup.</span>

        <button type='submit' id='submitBtn' class='btn btn-green' style='margin-top:8px'>Save &amp; Activate Device</button>
      </div>
    </form>
    <p style='text-align:center;color:#adb5bd;font-size:11px;margin-top:12px'>ESP32-C6 EM26 &nbsp;|&nbsp; Dual-Band Hardened</p>
  </div>

  <script>
    var currentNetworks = [];

    function scanNetworks() {
      var sel = document.getElementById('netSelect');
      sel.innerHTML = "<option value=''>-- Scanning nearby 2.4 GHz networks... --</option>";
      fetch('/scan')
        .then(function(r){ return r.json(); })
        .then(function(nets){
          currentNetworks = nets;
          sel.innerHTML = "<option value=''>-- Choose your Wi-Fi network --</option>";
          for (var i = 0; i < nets.length; i++) {
            var n = nets[i];
            var sig = Math.min(100, Math.max(0, 2 * (n.rssi + 100)));
            var opt = document.createElement('option');
            opt.value = i;
            opt.textContent = n.ssid + ' (' + sig + '% | Ch ' + n.ch + (n.secure ? ' \uD83D\uDD12' : '') + ')';
            sel.appendChild(opt);
          }
          var man = document.createElement('option');
          man.value = 'manual';
          man.textContent = '[ + Enter SSID Manually ]';
          sel.appendChild(man);
        })
        .catch(function(){
          sel.innerHTML = "<option value='manual'>-- Scan failed. Click to enter manually --</option>";
          document.getElementById('manualSsidDiv').style.display = 'block';
        });
    }

    function onNetSelect() {
      var val = document.getElementById('netSelect').value;
      var manDiv = document.getElementById('manualSsidDiv');
      if (val === 'manual') {
        manDiv.style.display = 'block';
      } else {
        manDiv.style.display = 'none';
      }
    }

    function verifyConnection() {
      var selVal = document.getElementById('netSelect').value;
      var ssid = '';
      var bssid = '';
      var ch = 0;

      if (selVal === 'manual') {
        ssid = document.getElementById('manualSsid').value.trim();
      } else if (selVal !== '' && currentNetworks[parseInt(selVal)]) {
        var n = currentNetworks[parseInt(selVal)];
        ssid = n.ssid;
        bssid = n.bssid || '';
        ch = n.ch || 0;
      }

      if (!ssid) {
        showStatus('err', 'Please select or enter a Wi-Fi network.');
        return;
      }

      var pass = document.getElementById('pass').value;
      var btn = document.getElementById('verifyBtn');
      btn.disabled = true;
      showStatus('info', "<span class='spinner'></span>Testing connection to <strong>" + ssid + "</strong>... Please wait (up to 12s)");

      var fd = new FormData();
      fd.append('ssid', ssid);
      fd.append('pass', pass);
      fd.append('bssid', bssid);
      fd.append('ch', ch);

      fetch('/verify', { method: 'POST', body: fd })
        .then(function(r){ return r.json(); })
        .then(function(res){
          btn.disabled = false;
          if (res.success) {
            showStatus('ok', '&#x2714; <strong>Wi-Fi Verified!</strong> Connected to router (IP: ' + res.ip + ', Signal: ' + (res.rssi ? res.rssi + ' dBm' : 'OK') + ')');
            document.getElementById('f_ssid').value = ssid;
            document.getElementById('f_pass').value = pass;
            document.getElementById('f_bssid').value = res.bssid || bssid;
            document.getElementById('f_ch').value = res.ch || ch;
            document.getElementById('step2Box').style.display = 'block';
            validateHwid();
            document.getElementById('step2Box').scrollIntoView({ behavior: 'smooth' });
          } else {
            showStatus('err', '&#x2716; ' + (res.message || 'Verification failed.'));
            document.getElementById('step2Box').style.display = 'none';
          }
        })
        .catch(function(){
          btn.disabled = false;
          showStatus('err', '&#x2716; Connection verification request timed out.');
        });
    }

    function showStatus(type, html) {
      var sb = document.getElementById('statusBox');
      sb.className = 'status-box status-' + type;
      sb.innerHTML = html;
    }

    function validateHwid() {
      var hwid = document.getElementById('hwid').value.trim();
      var btn = document.getElementById('submitBtn');
      var err = document.getElementById('hwErr');
      var valid = (hwid.length >= 6);
      err.style.display = (hwid.length > 0 && !valid) ? 'block' : 'none';
      btn.disabled = !valid;
    }

    window.onload = function() { scanNetworks(); };
  </script>
</body>
</html>)rawhtml";

static const char HTML_SAVED_PAGE[] PROGMEM = R"rawhtml(<!DOCTYPE html>
<html>
<head>
  <meta charset='utf-8'>
  <meta name='viewport' content='width=device-width,initial-scale=1'>
  <title>Saved</title>
  <style>
    body{font-family:sans-serif;background:#f0f2f5;display:flex;align-items:center;justify-content:center;min-height:100vh}
    .card{background:#fff;border-radius:12px;padding:32px 24px;max-width:380px;width:90%;text-align:center;box-shadow:0 4px 20px rgba(0,0,0,0.1)}
    h2{color:#28a745;font-size:20px;margin-bottom:12px}
    p{color:#555;font-size:14px;line-height:1.5}
  </style>
</head>
<body>
  <div class='card'>
    <h2>&#x2714; Configuration Saved!</h2>
    <p>The EM26 Energy Meter is restarting to connect to <strong>{{SSID}}</strong>.</p>
    <p style='margin-top:14px;color:#888;font-size:12px'>Connected Device Name: <strong>{{HWID}}</strong></p>
  </div>
</body>
</html>)rawhtml";

// =============================================================================
// CONSTRUCTOR
// =============================================================================
WifiProvManager::WifiProvManager()
    : _isConnected(false), _isAPMode(false), _hasSavedCredentials(false),
      _savedChannel(0), _lastApRetryMs(0), _lastStaRetryMs(0),
      _webServer(nullptr), _dnsServer(nullptr)
{
    memset(_hardwareId, 0, sizeof(_hardwareId));
    memset(_claimToken, 0, sizeof(_claimToken));
    memset(_savedSsid, 0, sizeof(_savedSsid));
    memset(_savedPass, 0, sizeof(_savedPass));
    memset(_savedBssid, 0, sizeof(_savedBssid));

    // Default Hardware ID to the ESP32-C6 physical factory MAC address
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(_hardwareId, sizeof(_hardwareId), "%02X%02X%02X%02X%02X%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else {
        strncpy(_hardwareId, DEFAULT_HARDWARE_ID, sizeof(_hardwareId) - 1);
    }
    strncpy(_claimToken, DEFAULT_CLAIM_TOKEN, sizeof(_claimToken) - 1);
}

// =============================================================================
// RADIO HARDENING FOR DUAL-BAND / MESH / WPA3 ROUTERS
// =============================================================================
void WifiProvManager::configureRadioForDualBand() {
    WiFi.setSleep(false);
    esp_wifi_set_ps(WIFI_PS_NONE);

    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);

    wifi_config_t conf;
    if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK) {
        conf.sta.pmf_cfg.capable = true;
        conf.sta.pmf_cfg.required = false;
        conf.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
        esp_wifi_set_config(WIFI_IF_STA, &conf);
    }
}

// =============================================================================
// PUBLIC: begin() - Called in setup()
// =============================================================================
void WifiProvManager::begin() {
    Serial.println("\n[wifi] ===== Initializing Wi-Fi Subsystem =====");

    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
            s_lastDisconnectReason = info.wifi_sta_disconnected.reason;
        }
    });

    // 1. Load credentials + identity from external GD25Q128 flash
    WifiRecord rec;
    bool hasSaved = FlashStorage.loadWifiCredentials(rec);

    if (hasSaved && strlen(rec.ssid) > 0) {
        _hasSavedCredentials = true;
        strncpy(_hardwareId, rec.hardwareId, sizeof(_hardwareId) - 1);
        strncpy(_claimToken, rec.claimToken, sizeof(_claimToken) - 1);
        strncpy(_savedSsid, rec.ssid, sizeof(_savedSsid) - 1);
        strncpy(_savedPass, rec.password, sizeof(_savedPass) - 1);
        memcpy(_savedBssid, rec.bssid, 6);
        _savedChannel = rec.channel;

        Serial.printf("[wifi] Saved Config: SSID='%s', HWID='%s', Token='%s'\n",
                      rec.ssid, _hardwareId, _claimToken);

        // Connect as Station using Hardware ID as DHCP hostname
        _isConnected = attemptStationConnect(_savedSsid, _savedPass, _savedBssid, _savedChannel);

        if (!_isConnected) {
            Serial.printf("[wifi] Could not connect to '%s' on boot (Router off/unreachable).\n", _savedSsid);
            Serial.println("[wifi] One-time provisioning complete: Will NOT launch SoftAP. Background retries active.");
            _isAPMode = false;
        } else {
            syncNTPTime();
        }
    } else {
        Serial.println("[wifi] No Wi-Fi credentials stored in memory.");
        _hasSavedCredentials = false;
        memset(_savedSsid, 0, sizeof(_savedSsid));
        memset(_savedPass, 0, sizeof(_savedPass));
        memset(_savedBssid, 0, sizeof(_savedBssid));
        _savedChannel = 0;
        _isConnected = false;

        Serial.println("[wifi] Device unprovisioned. Starting SoftAP Captive Portal for One-Time Setup...");
        launchAPMode();
        return;
    }

    Serial.println("[wifi] ===== Wi-Fi Subsystem Ready =====\n");
}

// =============================================================================
// PUBLIC: update() - Called in loop()
// =============================================================================
void WifiProvManager::update() {
    if (_isAPMode) {
        if (_dnsServer) _dnsServer->processNextRequest();
        if (_webServer) _webServer->handleClient();
        return;
    }

    // Operational Station Mode:
    // If router was powered down or connection lost, retry periodically in background
    if (_hasSavedCredentials && strlen(_savedSsid) > 0) {
        if (WiFi.status() == WL_CONNECTED) {
            if (!_isConnected) {
                _isConnected = true;
                Serial.printf("[wifi] Reconnected to '%s'! IP: %s | Signal: %d%%\n",
                              _savedSsid, WiFi.localIP().toString().c_str(), getRSSIPercent());
                syncNTPTime(false);
            }
        } else {
            _isConnected = false;
            uint32_t now = millis();
            if (now - _lastStaRetryMs >= OFFLINE_WIFI_RETRY_MS) { // Retry every 10 seconds (3x per 30s storage cycle)
                _lastStaRetryMs = now;
                Serial.printf("[wifi] Background reconnecting to '%s'...\n", _savedSsid);
                configureRadioForDualBand();
                if (strlen(_hardwareId) > 0) {
                    WiFi.setHostname(_hardwareId);
                }
                bool hasBssid = (_savedBssid[0] != 0 || _savedBssid[1] != 0 || _savedBssid[2] != 0);
                if (hasBssid && _savedChannel > 0) {
                    WiFi.begin(_savedSsid, strlen(_savedPass) > 0 ? _savedPass : nullptr, _savedChannel, _savedBssid);
                } else {
                    WiFi.begin(_savedSsid, strlen(_savedPass) > 0 ? _savedPass : nullptr);
                }
            }
        }
    }
}

// =============================================================================
// PUBLIC: configureAndConnect()
// =============================================================================
bool WifiProvManager::configureAndConnect(const char *ssid, const char *password,
                                         const char *hardwareId, const char *claimToken) {
    if (!ssid || strlen(ssid) == 0) return false;

    if (hardwareId && strlen(hardwareId) > 0) {
        strncpy(_hardwareId, hardwareId, sizeof(_hardwareId) - 1);
    }
    if (claimToken && strlen(claimToken) > 0) {
        strncpy(_claimToken, claimToken, sizeof(_claimToken) - 1);
    }

    strncpy(_savedSsid, ssid, sizeof(_savedSsid) - 1);
    strncpy(_savedPass, password ? password : "", sizeof(_savedPass) - 1);
    _hasSavedCredentials = true;

    Serial.printf("[wifi] Applying Wi-Fi configuration: SSID='%s', HWID='%s'...\n", ssid, _hardwareId);
    FlashStorage.saveWifiCredentials(ssid, password, _hardwareId, _claimToken);

    if (_isAPMode) {
        if (_webServer) { delete _webServer; _webServer = nullptr; }
        if (_dnsServer) { delete _dnsServer; _dnsServer = nullptr; }
        _isAPMode = false;
    }

    _isConnected = attemptStationConnect(ssid, password);
    if (_isConnected) {
        syncNTPTime();
    }
    return _isConnected;
}

// =============================================================================
// PRIVATE: attemptStationConnect()
// =============================================================================
bool WifiProvManager::attemptStationConnect(const char *ssid, const char *password, const uint8_t *bssid, int32_t channel) {
    if (!ssid || strlen(ssid) == 0) return false;

    WiFi.persistent(false);
    WiFi.disconnect(true);
    delay(100);

    WiFi.mode(WIFI_STA);
    configureRadioForDualBand();

    // Set DHCP Hostname to Hardware ID so router / mobile hotspot displays it
    if (strlen(_hardwareId) > 0) {
        WiFi.setHostname(_hardwareId);
        esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if (netif) {
            esp_netif_set_hostname(netif, _hardwareId);
        }
        Serial.printf("[wifi] DHCP Hostname set to Hardware ID: '%s'\n", _hardwareId);
    }

    bool hasBssid = (bssid != nullptr && (bssid[0] != 0 || bssid[1] != 0 || bssid[2] != 0));
    uint32_t perAttemptTimeoutMs = WIFI_CONNECT_TIMEOUT_MS / WIFI_MAX_CONNECT_RETRY;
    if (perAttemptTimeoutMs < 8000UL) perAttemptTimeoutMs = 10000UL;

    for (int attempt = 1; attempt <= WIFI_MAX_CONNECT_RETRY; attempt++) {
        Serial.printf("[wifi] Connecting to '%s' (Attempt %d/%d)", ssid, attempt, WIFI_MAX_CONNECT_RETRY);

        s_lastDisconnectReason = 0;
        if (hasBssid && channel > 0) {
            WiFi.begin(ssid, (password && strlen(password) > 0) ? password : nullptr, channel, bssid);
        } else {
            WiFi.begin(ssid, (password && strlen(password) > 0) ? password : nullptr);
        }
        configureRadioForDualBand();

        uint32_t startMs = millis();
        while (WiFi.status() != WL_CONNECTED) {
            Watchdog.feed();
            if (millis() - startMs > perAttemptTimeoutMs) {
                break;
            }
            Serial.print(".");
            delay(500);

            if (s_lastDisconnectReason == 202) {
                Serial.printf("\n[wifi] Authentication Failed: Invalid password.\n");
                WiFi.disconnect(true);
                return false;
            }
        }

        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf(" CONNECTED! IP: %s\n", WiFi.localIP().toString().c_str());
            return true;
        }

        Serial.printf(" FAILED (%s)\n", getDisconnectReasonStr(s_lastDisconnectReason));

        // If pinned BSSID failed, fall back to general scan on next attempt
        if (hasBssid && attempt == 1) {
            Serial.println("[wifi] BSSID pinning failed - falling back to all-channel 2.4 GHz scan...");
            hasBssid = false;
        }

        if (attempt < WIFI_MAX_CONNECT_RETRY) {
            delay(1000);
        }
    }

    WiFi.disconnect(true);
    return false;
}

// =============================================================================
// PRIVATE: launchAPMode()
// =============================================================================
void WifiProvManager::launchAPMode() {
    _isAPMode = true;
    _isConnected = false;

    // Use AP_STA mode so we can scan and verify client connections without dropping SoftAP
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID);

    IPAddress apIP(192, 168, 4, 1);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));

    Serial.printf("[wifi] SoftAP Active: SSID='%s' | IP=%s\n", AP_SSID, AP_IP);

    _dnsServer = new DNSServer();
    _dnsServer->setErrorReplyCode(DNSReplyCode::NoError);
    _dnsServer->start(DNS_PORT, "*", apIP);

    _webServer = new WebServer(80);
    setupCaptivePortalRoutes();
    _webServer->begin();

    Serial.printf("[wifi] Captive portal running at http://%s\n", AP_IP);
}

// =============================================================================
// PRIVATE: exitAPMode()
// =============================================================================
void WifiProvManager::exitAPMode() {
    Serial.println("\n[wifi] Provisioning complete. Shutting down SoftAP...");
    if (_webServer) {
        _webServer->stop();
        delete _webServer;
        _webServer = nullptr;
    }
    if (_dnsServer) {
        _dnsServer->stop();
        delete _dnsServer;
        _dnsServer = nullptr;
    }

    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    configureRadioForDualBand();

    _isAPMode = false;
    _isConnected = true;

    Serial.println("[wifi] ===== SoftAP Closed & Wi-Fi Station Active =====\n");
}

// =============================================================================
// CAPTIVE PORTAL ROUTING
// =============================================================================
void WifiProvManager::setupCaptivePortalRoutes() {
    _webServer->on("/", HTTP_GET, [this]() { handleRootPage(); });
    _webServer->on("/scan", HTTP_GET, [this]() { handleScan(); });
    _webServer->on("/verify", HTTP_POST, [this]() { handleVerify(); });
    _webServer->on("/save", HTTP_POST, [this]() { handleSavePage(); });

    _webServer->on("/generate_204", HTTP_GET, [this]() { handleRedirect(); });
    _webServer->on("/gen_204", HTTP_GET, [this]() { handleRedirect(); });
    _webServer->on("/hotspot-detect.html", HTTP_GET, [this]() { handleRootPage(); });
    _webServer->on("/library/test/success.html", HTTP_GET, [this]() { handleRootPage(); });
    _webServer->on("/connecttest.txt", HTTP_GET, [this]() { handleRedirect(); });
    _webServer->on("/fwlink", HTTP_GET, [this]() { handleRedirect(); });

    _webServer->onNotFound([this]() { handleNotFound(); });
}

void WifiProvManager::handleRedirect() {
    _webServer->sendHeader("Location", String("http://") + AP_IP, true);
    _webServer->send(302, "text/plain", "");
}

void WifiProvManager::handleRootPage() {
    String page = buildSetupPage(false, "");
    _webServer->send(200, "text/html", page);
}

// =============================================================================
// ROUTE: /scan (Asynchronous 2.4 GHz Network Discovery)
// =============================================================================
void WifiProvManager::handleScan() {
    Serial.println("[wifi] SoftAP scanning nearby 2.4 GHz networks...");
    int n = WiFi.scanNetworks(false, false, false, 250);

    String json = "[";
    if (n > 0) {
        struct ScannedNet {
            String ssid;
            int32_t rssi;
            uint8_t encType;
            uint8_t bssid[6];
            int32_t channel;
        };
        std::vector<ScannedNet> list;

        for (int i = 0; i < n; i++) {
            String s = WiFi.SSID(i);
            s.trim();
            if (s.length() == 0) continue;

            bool found = false;
            for (auto &item : list) {
                if (item.ssid == s) {
                    found = true;
                    if (WiFi.RSSI(i) > item.rssi) {
                        item.rssi = WiFi.RSSI(i);
                        memcpy(item.bssid, WiFi.BSSID(i), 6);
                        item.channel = WiFi.channel(i);
                    }
                    break;
                }
            }

            if (!found && list.size() < 25) {
                ScannedNet sn;
                sn.ssid = s;
                sn.rssi = WiFi.RSSI(i);
                sn.encType = WiFi.encryptionType(i);
                memcpy(sn.bssid, WiFi.BSSID(i), 6);
                sn.channel = WiFi.channel(i);
                list.push_back(sn);
            }
        }
        WiFi.scanDelete();

        for (size_t i = 0; i < list.size(); i++) {
            if (i > 0) json += ",";
            char bssidBuf[18];
            snprintf(bssidBuf, sizeof(bssidBuf), "%02X:%02X:%02X:%02X:%02X:%02X",
                     list[i].bssid[0], list[i].bssid[1], list[i].bssid[2],
                     list[i].bssid[3], list[i].bssid[4], list[i].bssid[5]);

            json += "{\"ssid\":\"" + list[i].ssid +
                    "\",\"rssi\":" + String(list[i].rssi) +
                    ",\"ch\":" + String(list[i].channel) +
                    ",\"bssid\":\"" + String(bssidBuf) +
                    "\",\"secure\":" + String(list[i].encType != WIFI_AUTH_OPEN ? "true" : "false") + "}";
        }
    }
    json += "]";
    _webServer->send(200, "application/json", json);
}

// =============================================================================
// ROUTE: /verify (Live Connection Verification Without Dropping SoftAP)
// =============================================================================
void WifiProvManager::handleVerify() {
    String testSsid = _webServer->arg("ssid");
    String testPass = _webServer->arg("pass");
    String bssidStr = _webServer->arg("bssid");
    int32_t ch     = _webServer->arg("ch").toInt();

    testSsid.trim();
    testPass.trim();

    Serial.printf("[wifi] SoftAP Verification Request: SSID='%s', BSSID='%s', ch=%d\n",
                  testSsid.c_str(), bssidStr.c_str(), (int)ch);

    if (testSsid.length() == 0) {
        _webServer->send(400, "application/json", "{\"success\":false,\"message\":\"SSID cannot be empty.\"}");
        return;
    }

    uint8_t bssidBytes[6];
    memset(bssidBytes, 0, sizeof(bssidBytes));
    bool hasBssid = false;
    if (bssidStr.length() == 17) {
        int parsed = sscanf(bssidStr.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
                            &bssidBytes[0], &bssidBytes[1], &bssidBytes[2],
                            &bssidBytes[3], &bssidBytes[4], &bssidBytes[5]);
        if (parsed == 6) hasBssid = true;
    }

    // Reset Station link only (keep SoftAP active so client phone doesn't disconnect!)
    s_lastDisconnectReason = 0;
    WiFi.disconnect(false);
    delay(50);

    configureRadioForDualBand();
    WiFi.setHostname("EM26-Setup");

    if (hasBssid && ch > 0) {
        WiFi.begin(testSsid.c_str(), testPass.length() > 0 ? testPass.c_str() : nullptr, ch, bssidBytes);
    } else {
        WiFi.begin(testSsid.c_str(), testPass.length() > 0 ? testPass.c_str() : nullptr);
    }

    // Monitor for connection up to 12s
    uint32_t startMs = millis();
    bool connected = false;
    while (millis() - startMs < 12000UL) {
        Watchdog.feed();
        if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
            connected = true;
            break;
        }
        delay(200);

        if (s_lastDisconnectReason == 202 || s_lastDisconnectReason == 2 || s_lastDisconnectReason == 204) {
            break; // Auth failure
        }
    }

    if (connected) {
        IPAddress ip = WiFi.localIP();
        int32_t rssi = WiFi.RSSI();
        uint8_t *b = WiFi.BSSID();
        int32_t finalCh = WiFi.channel();
        char finalBssidStr[18] = "";
        if (b) {
            snprintf(finalBssidStr, sizeof(finalBssidStr), "%02X:%02X:%02X:%02X:%02X:%02X",
                     b[0], b[1], b[2], b[3], b[4], b[5]);
        }

        Serial.printf("[wifi] Verification SUCCESS: IP=%s, RSSI=%d, BSSID=%s, Ch=%d\n",
                      ip.toString().c_str(), rssi, finalBssidStr, finalCh);

        String res = "{\"success\":true,\"ip\":\"" + ip.toString() +
                     "\",\"rssi\":" + String(rssi) +
                     ",\"ch\":" + String(finalCh) +
                     ",\"bssid\":\"" + String(finalBssidStr) + "\"}";
        _webServer->send(200, "application/json", res);
    } else {
        Serial.printf("[wifi] Verification FAILED (Reason: %s, code %d)\n",
                      getDisconnectReasonStr(s_lastDisconnectReason), s_lastDisconnectReason);

        String reasonCode = "failed";
        String msg = "Connection failed. Check router and try again.";

        if (s_lastDisconnectReason == 202 || s_lastDisconnectReason == 2 || s_lastDisconnectReason == 204) {
            reasonCode = "auth_failed";
            msg = "Incorrect password or authentication failed. Please re-enter password.";
        } else if (s_lastDisconnectReason == 201) {
            reasonCode = "not_found";
            msg = "Network not found. Please verify router is in range.";
        } else if (WiFi.status() == WL_CONNECTED && WiFi.localIP() == IPAddress(0, 0, 0, 0)) {
            reasonCode = "dhcp_failed";
            msg = "Connected to router, but IP assignment (DHCP) failed.";
        } else {
            reasonCode = "timeout";
            msg = "Connection timed out. Check router distance and password.";
        }

        String res = "{\"success\":false,\"reason\":\"" + reasonCode + "\",\"message\":\"" + msg + "\"}";
        _webServer->send(200, "application/json", res);
    }
}

// =============================================================================
// ROUTE: /save (Commit Verified Credentials to Sector 0 and Activate)
// =============================================================================
void WifiProvManager::handleSavePage() {
    String newSsid = _webServer->arg("ssid");
    String newPass = _webServer->arg("pass");
    String newHwid = _webServer->arg("hwid");
    String newToken= _webServer->arg("token");
    String bssidStr= _webServer->arg("bssid");
    int32_t ch     = _webServer->arg("ch").toInt();

    newSsid.trim();
    newHwid.trim();
    newToken.trim();
    bssidStr.trim();

    if (newSsid.length() == 0) {
        _webServer->send(400, "text/html", buildSetupPage(true, "Please enter a valid Wi-Fi SSID."));
        return;
    }

    bool validHw = (newHwid.length() >= 6);

    if (!validHw) {
        _webServer->send(400, "text/html", buildSetupPage(true,
            "Invalid Hardware ID! Must be at least 6 characters."));
        return;
    }

    if (newToken.length() == 0) {
        newToken = DEFAULT_CLAIM_TOKEN;
    }

    uint8_t bssidBytes[6];
    memset(bssidBytes, 0, sizeof(bssidBytes));
    bool hasBssid = false;
    if (bssidStr.length() == 17) {
        int parsed = sscanf(bssidStr.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
                            &bssidBytes[0], &bssidBytes[1], &bssidBytes[2],
                            &bssidBytes[3], &bssidBytes[4], &bssidBytes[5]);
        if (parsed == 6) hasBssid = true;
    }

    Serial.printf("[wifi] Committing credentials to Sector 0: SSID='%s', HWID='%s', Token='%s'\n",
                  newSsid.c_str(), newHwid.c_str(), newToken.c_str());

    Watchdog.feed();
    bool saved = FlashStorage.saveWifiCredentials(newSsid.c_str(), newPass.c_str(),
                                                  newHwid.c_str(), newToken.c_str(),
                                                  hasBssid ? bssidBytes : nullptr, ch);
    Watchdog.feed();

    if (!saved) {
        _webServer->send(500, "text/html", buildSetupPage(true, "Flash write failed. Please try again."));
        return;
    }

    String confirm = String(HTML_SAVED_PAGE);
    confirm.replace("{{SSID}}", newSsid);
    confirm.replace("{{HWID}}", newHwid);
    _webServer->send(200, "text/html", confirm);

    Serial.println("[wifi] Configuration saved! Restarting into operational Station mode with Hardware ID hostname...");
    for (int k = 0; k < 15; k++) {
        Watchdog.feed();
        delay(100);
    }
    ESP.restart();
}

void WifiProvManager::handleNotFound() {
    _webServer->sendHeader("Location", String("http://") + AP_IP, true);
    _webServer->send(302, "text/plain", "Redirecting to setup");
}

String WifiProvManager::buildSetupPage(bool showError, const String &errorMsg) {
    String page = String(HTML_SETUP_PAGE);
    if (showError) {
        page.replace("{{ERROR_BLOCK}}", "<div class='err'>&#x26A0; " + errorMsg + "</div>");
    } else {
        page.replace("{{ERROR_BLOCK}}", "");
    }
    uint8_t mac[6];
    char macStr[13] = {0};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(macStr, sizeof(macStr), "%02X%02X%02X%02X%02X%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else {
        strncpy(macStr, DEFAULT_HARDWARE_ID, sizeof(macStr) - 1);
    }
    page.replace("{{FACTORY_MAC}}", String(macStr));
    page.replace("{{DEFAULT_HWID}}", String(_hardwareId));
    page.replace("{{DEFAULT_TOKEN}}", String(_claimToken));
    return page;
}

// =============================================================================
// PRIVATE: NTP Time Synchronization
// =============================================================================
void WifiProvManager::syncNTPTime(bool waitForSync) {
    configTime(19800, 0, NTP_SERVER);

    if (!waitForSync || time(nullptr) >= 1700000000UL) {
        Serial.println("[wifi] NTP sync triggered in background.");
        return;
    }

    Serial.print("[wifi] Synchronizing clock via NTP (pool.ntp.org)");
    uint32_t startMs = millis();
    uint32_t maxWaitMs = 8000UL;
    while (time(nullptr) < 1700000000UL) {
        Watchdog.feed();
        if (millis() - startMs > maxWaitMs) {
            Serial.println("\n[wifi] NTP timeout! (Continuing in background)");
            return;
        }
        Serial.print(".");
        delay(500);
    }

    time_t now = time(nullptr);
    struct tm ti;
    localtime_r(&now, &ti);
    Serial.printf("\n[wifi] NTP Synchronized: %02d:%02d:%02d %02d/%02d/%04d\n",
                  ti.tm_hour, ti.tm_min, ti.tm_sec,
                  ti.tm_mday, ti.tm_mon + 1, ti.tm_year + 1900);
}

// =============================================================================
// STATUS ACCESSORS
// =============================================================================
bool WifiProvManager::isConnected() const {
    return _isConnected && (WiFi.status() == WL_CONNECTED);
}

bool WifiProvManager::isAPMode() const {
    return _isAPMode;
}

String WifiProvManager::getIPAddress() const {
    return _isConnected ? WiFi.localIP().toString() : "0.0.0.0";
}

uint8_t WifiProvManager::getRSSIPercent() const {
    if (!_isConnected) return 0;
    int rssi = WiFi.RSSI();
    if (rssi <= -100) return 0;
    if (rssi >= -40)  return 100;
    return (uint8_t)((rssi + 100) * 100 / 60);
}

String WifiProvManager::getHardwareId() const {
    return String(_hardwareId);
}

String WifiProvManager::getClaimToken() const {
    return String(_claimToken);
}

// =============================================================================
// DIAGNOSTIC DISCONNECT REASON INTERPRETER
// =============================================================================
const char *WifiProvManager::getDisconnectReasonStr(uint8_t reason) {
    switch (reason) {
        case 0:   return "Timed out";
        case 1:   return "UNSPECIFIED";
        case 2:   return "AUTH_EXPIRE (Band Steering)";
        case 3:   return "AUTH_LEAVE";
        case 4:   return "ASSOC_EXPIRE";
        case 5:   return "ASSOC_TOOMANY";
        case 6:   return "NOT_AUTHED";
        case 7:   return "NOT_ASSOCED";
        case 8:   return "ASSOC_LEAVE";
        case 9:   return "ASSOC_NOT_AUTHED";
        case 15:  return "4WAY_HANDSHAKE_TIMEOUT";
        case 200: return "BEACON_TIMEOUT";
        case 201: return "NO_AP_FOUND (Check 2.4GHz SSID)";
        case 202: return "AUTH_FAIL (Wrong Password)";
        case 203: return "ASSOC_FAIL";
        case 204: return "HANDSHAKE_TIMEOUT";
        case 205: return "CONNECTION_FAIL";
        default:  return "DISCONNECTED";
    }
}
