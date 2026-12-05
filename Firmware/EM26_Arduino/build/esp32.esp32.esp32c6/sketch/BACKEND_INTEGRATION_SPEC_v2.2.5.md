#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\BACKEND_INTEGRATION_SPEC_v2.2.5.md"
# EM26 Smart Energy Meter — Backend Integration & Control Specification
**Firmware Version:** v2.2.5  
**Target Hardware:** ESP32-C6 (RISC-V 32-bit Single-Core, 160MHz)  
**Storage:** 16MB SPI NOR Flash (GD25Q128ESIGR)  
**Communication Protocol:** AWS IoT Core MQTT over TLS (Port 443 ALPN `x-amzn-mqtt-ca`)  
**Document Classification:** Technical Integration Guide for Backend & Cloud Engineers  

---

## 1. Executive Summary

This specification provides the backend and cloud infrastructure team with complete, authoritative documentation for provisioning, monitoring, and remotely managing the **EM26 3-Phase / 1-Phase Smart Energy Meter**.

The device communicates asynchronously with AWS IoT Core. All inbound control operations (Wi-Fi credential updates, single/three-phase dynamic calibration, sampling interval adjustments, OTA updates, and system commands) support **two-way handshaking** and **cryptographic / memory read-back verification** to eliminate race conditions and data corruption.

---

## 2. MQTT Architecture & Topic Matrix

### 2.1 Device Identity Convention
Every physical device is addressed via a unique string `<deviceId>`:
* **Production Format:** 12-character Hardware ID (MAC-derived or assigned, e.g., `A07723DACAC4` or `0001360wem26`).
* **DHCP / Hostname:** The meter registers on local Wi-Fi networks using its `<deviceId>` as its hostname.

### 2.2 Complete Topic Routing Table

| Direction | Topic Name | QoS | Function / Purpose |
| :--- | :--- | :---: | :--- |
| **Inbound** | `devices/<deviceId>/data/wifi` | 1 | Push updated Wi-Fi SSID and password |
| **Inbound** | `devices/<deviceId>/data/calibration` | 1 | Push voltage references & current CT scales |
| **Inbound** | `devices/<deviceId>/cmd` | 1 | General commands (`reboot`, `factory_reset`, `calibrate`) |
| **Inbound** | `devices/<deviceId>/data/config` | 1 | Dynamic telemetry publishing interval |
| **Inbound** | `devices/<deviceId>/data/ota` | 1 | Trigger HTTPS OTA firmware download & flash |
| **Inbound** | `devices/<deviceId>/data/time` | 1 | NTP/epoch real-time clock synchronization |
| **Outbound** | `devices/<deviceId>/data/energymeter` | 0/1 | Live 3-phase / 1-phase electrical telemetry stream |
| **Outbound** | `devices/<deviceId>/data/status` | 1 | Periodic heartbeat (IP, RSSI, die temp, uptime) |
| **Outbound** | `devices/<deviceId>/data/event` | 1 | Real-time JSON structured event logs |
| **Outbound** | `devices/<deviceId>/ack` | 1 | 3-flag numerical acknowledgment vector |

---

## 3. Remote Command Schemas & Execution Details

### 3.1 Remote Wi-Fi Credential Update
* **Topic:** `devices/<deviceId>/data/wifi`
* **Purpose:** Updates router credentials remotely. If credentials change, the device commits them to external flash, closes current network sockets, and switches to the new router without entering AP mode.

#### JSON Payload:
```json
{
  "ssid": "Production_Factory_WiFi",
  "password": "SecurePassword#2026"
}
```

#### Alternative Caret Payload:
```text
1^Production_Factory_WiFi^SecurePassword#2026
```

---

### 3.2 Dynamic Calibration: Single-Phase vs Three-Phase
Calibration can be published to **either** `devices/<deviceId>/data/calibration` OR `devices/<deviceId>/cmd`.

#### A. Single-Phase Mode (Zeroing Phases B and C)
When configured as a single-phase meter, Phases B and C are set to `0.0`. The internal calculation engine forces Phase B and C voltages, currents, and powers to zero. Total power and energy registers match Phase A exclusively.

##### JSON Payload:
```json
{
  "v1": 230.0,
  "v2": 0.0,
  "v3": 0.0,
  "i1": 5.0,
  "i2": 0.0,
  "i3": 0.0
}
```

##### Caret Payload:
```text
230,0,0^5,0,0
```

#### B. Three-Phase Mode (Full 3-Phase Measurement)
To switch to 3-phase at any time, supply reference voltages and currents for all three channels. The meter immediately samples all ZMPT and SCT-013 ADC channels, calculates individual phase scalers, and resumes balanced 3-phase calculations.

##### JSON Payload:
```json
{
  "v1": 230.0,
  "v2": 230.0,
  "v3": 230.0,
  "i1": 5.0,
  "i2": 5.0,
  "i3": 5.0
}
```

##### Caret Payload:
```text
230,230,230^5,5,5
```

---

### 3.3 Dynamic Telemetry Interval Configuration
* **Topic:** `devices/<deviceId>/data/config`
* **Purpose:** Sets the cadence of telemetry uploads without rebooting.

```json
{
  "publish_interval_ms": 5000
}
```
* Minimum: `1000` (1 second). Default: `5000` (5 seconds). Maximum: `3600000` (1 hour).

---

### 3.4 Over-The-Air (OTA) Firmware Upgrade
* **Topic:** `devices/<deviceId>/data/ota`
* **Purpose:** Directs the device to download and verify signed firmware via HTTPS.

```json
{
  "url": "https://firmware-repo.s3.amazonaws.com/EM26_Arduino.ino.bin",
  "version": "v2.2.6",
  "sha256": "c2107a9e1fad05accfe993b617e6bc6105d649ce5a0a1c64457830eb19891e63"
}
```

---

### 3.5 System Control Commands
* **Topic:** `devices/<deviceId>/cmd`

| Command String | Description | Behavior |
| :--- | :--- | :--- |
| `reboot` | Soft restart | Commits cumulative energy to Sector 4 and restarts in 500 ms. |
| `factory_reset` | Wipe credentials | Clears Sector 0 (Wi-Fi) and reopens setup SoftAP. |

---

## 4. Back-Verification & Observability Protocol

To confirm that remote operations have executed successfully on the device, the backend pipeline should observe the following four response channels:

### 4.1 Channel 1: The Acknowledgment Vector (`/ack`)
Immediately upon command ingestion and memory validation, the device publishes a lightweight vector to `devices/<deviceId>/ack`:
$$\text{Payload Format: } \mathbf{C\text{\textasciicircum}O\text{\textasciicircum}W}$$
* **$C$ (Config/Calibration):** `1` = Calibration or Interval successfully validated and committed to flash.
* **$O$ (OTA):** `1` = OTA download commenced.
* **$W$ (Wi-Fi):** `1` = Wi-Fi credentials committed to flash; reconnection in progress.

### 4.2 Channel 2: Structured JSON Event Logs (`/data/event`)
When an internal state transition occurs, a human- and machine-readable JSON log is dispatched:

```json
{
  "deviceId": "0001360wem26",
  "timestamp": 1729581045,
  "event": "calibration_updated",
  "type": "info",
  "message": "Calibration parameters updated via cloud"
}
```

#### Event Catalog:
* `wifi_updated`: Wi-Fi credentials stored; connecting to router.
* `calibration_updated`: Flash read-back passed; new scalers active.
* `config_updated`: Reporting interval adjusted.
* `ota_started`: HTTPS stream initialized.
* `reboot`: Reboot sequence triggered.
* `factory_reset`: External flash credentials wiped.

---

### 4.3 Channel 3: Heartbeat & Network Health (`/data/status`)
Published periodically (and immediately after network events) to `devices/<deviceId>/data/status`:

$$\text{deviceId\text{\textasciicircum}unixTs\text{\textasciicircum}fwVer\text{\textasciicircum}configId\text{\textasciicircum}cfgVer\text{\textasciicircum}linkCode\text{\textasciicircum}ip\text{\textasciicircum}rssi\text{\textasciicircum}tempC\text{\textasciicircum}uptimeSec}$$

#### Example:
```text
0001360wem26^1729581050^v2.2.5^^1^1^192.168.1.150^-62^41.8^1240
```
* **Back-Verification Use:** When changing Wi-Fi credentials, verify that the `ip` matches the new subnet and `rssi` reflects good signal strength ($>-75\text{ dBm}$).

---

### 4.4 Channel 4: Live Telemetry Stream (`/data/energymeter`)
Published at the configured interval (default: 5 seconds) to `devices/<deviceId>/data/energymeter`:

$$\text{deviceId\text{\textasciicircum}unixTs\text{\textasciicircum}1\text{\textasciicircum}V:... \text{\textasciicircum}I:... \text{\textasciicircum}F:... \text{\textasciicircum}PA:... \text{\textasciicircum}QA:... \text{\textasciicircum}SA:... \text{\textasciicircum}PF:...}$$

#### Example — Single-Phase Mode:
```text
0001360wem26^1729581055^1^V:230.1,0.0,0.0^I:5.120,0.000,0.000^F:50.00,50.00,50.00^PA:1178.1,0.0,0.0,1178.1^QA:0.0,0.0,0.0,0.0^SA:1178.1,0.0,0.0,1178.1^PF:1.000,1.000,1.000,1.000
```
* *Notice:* Phases B and C report strictly `0.0`. Total power equals Phase A.

#### Example — Three-Phase Mode:
```text
0001360wem26^1729581060^1^V:230.4,229.8,230.1^I:5.110,4.982,5.045^F:50.00,50.00,50.00^PA:1177.3,1144.8,1160.8,3482.9^QA:...^SA:...^PF:...
```
* *Notice:* All three phases calculate balanced live power, and total active power reflects the 3-phase aggregate.

---

## 5. Storage Architecture & Zero-Corruption Guarantee

The device utilizes an external **16MB GigaDevice GD25Q128** SPI NOR Flash memory. All sectors are strictly segregated:

```
[0x000000] Sector 0: Wi-Fi Credentials, HWID, Claim Token, BSSID (4 KB)
[0x001000] Sector 1-2: AWS IoT TLS Certificates & Private Key (8 KB)
[0x003000] Sector 3: 1-Phase / 3-Phase Calibration Constants (4 KB)
[0x004000] Sector 4: Cumulative Energy Counters (kWh & kVARh) (4 KB)
[0x005000] Sector 5+: Ring Buffers & Reserved Application Memory
```

### Flash Overwrite & Read-Back Safeguard:
1. **Dedicated Sector 3**: Updating calibration modifies only `0x003000`. Wi-Fi credentials and SSL certificates remain unwritten and safe.
2. **Erase-Before-Write**: Sector 3 is wiped to `0xFF` prior to writing, preventing bit-flip errors inherent to NOR flash.
3. **Hardware Read-Back Verification**: After writing, the microcontroller reads the sector back into RAM and executes a byte-level `memcmp()` and magic number check (`0x55AA1234`). Only upon a 100% match does the device publish the success ACK.

---

## 6. Backend Integration Decision Matrix

| Action Desired | Backend Sends | Expected Verification Response |
| :--- | :--- | :--- |
| **Change Router** | JSON to `.../data/wifi` | Event `"wifi_updated"`, then new IP on `.../data/status` |
| **Switch to 1-Phase** | `{"v1":230, "v2":0, "v3":0, "i1":5, "i2":0, "i3":0}` | Event `"calibration_updated"`, `V` & `I` zero on Phase B/C |
| **Switch to 3-Phase** | `{"v1":230, "v2":230, "v3":230, "i1":5, "i2":5, "i3":5}` | Event `"calibration_updated"`, all 3 phases live |
| **Change Interval** | `{"publish_interval_ms": 10000}` | Event `"config_updated"`, telemetry frequency shifts to 10s |
| **Verify Connectivity** | None (Passive Listener) | Heartbeat every 60s on `.../data/status` |

---

## 7. Firmware Release Metadata

* **Target Microcontroller:** ESP32-C6 (RISC-V single-core, 160MHz)
* **Firmware Version:** `v2.2.5`
* **Binary Location:** `build/esp32.esp32.esp32c6/EM26_Arduino.ino.bin`
* **Binary Size:** 1,281,549 bytes (97% Flash utilization, 18% RAM utilization, 261 KB Free Heap)
* **SHA-256 Checksum:** `C2107A9E1FAD05ACCFE993B617E6BC6105D649CE5A0A1C64457830EB19891E63`
* **MD5 Checksum:** `D803439525FA9F9203B4C6B2D0B01F1C`
