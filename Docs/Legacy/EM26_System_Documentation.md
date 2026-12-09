# EM26 3-Phase Energy Meter: Complete System & Protocol Manual

---

## 1. System Overview & Hardware Architecture

The **EM26** is an enterprise-grade 3-phase multifunction energy meter based on the **ESP32-C6** RISC-V 32-bit MCU (160 MHz, 2.4 GHz Wi-Fi 6, BLE 5.3) paired with external SPI NOR Flash, high-precision current/voltage transducers, and dual-band hardened networking.

```
                      +---------------------------------------+
                      |               ESP32-C6                |
                      |          (160 MHz, 32-bit)            |
                      +-------------------+-------------------+
                                          |
        +---------------------------------+---------------------------------+
        | (ADC1 Channels)                 | (Custom SPI Bus)                | (RF Radio)
        v                                 v                                 v
+---------------+                 +---------------+                 +---------------+
| 3x ZMPT101B   |                 | 16 MB NOR     |                 | 2.4 GHz /     |
| Voltage (P1-3)|                 | GD25Q128      |                 | Dual-Band     |
| 3x SCT-013-000|                 | External      |                 | Wi-Fi 6 Radio |
| Current (P1-3)|                 | Flash Memory  |                 | (Station/AP)  |
+---------------+                 +---------------+                 +---------------+
```

### 1.1 Pin Mapping Reference

| Pin / GPIO | Hardware Peripheral | Functional Description | Electrical Characteristics |
| :--- | :--- | :--- | :--- |
| **IO0** | ZMPT101B Phase A (1) | Voltage Phase A Analog Input | 0–3.3V (1.65V DC midpoint offset) |
| **IO1** | ZMPT101B Phase B (2) | Voltage Phase B Analog Input | 0–3.3V (1.65V DC midpoint offset) |
| **IO2** | ZMPT101B Phase C (3) | Voltage Phase C Analog Input | 0–3.3V (1.65V DC midpoint offset) |
| **IO3** | SCT-013 Phase A (1) | Current Phase A (100A:50mA) | $50\,\Omega$ Burden Resistor, 1.65V bias |
| **IO4** | SCT-013 Phase B (2) | Current Phase B (100A:50mA) | $50\,\Omega$ Burden Resistor, 1.65V bias |
| **IO5** | SCT-013 Phase C (3) | Current Phase C (100A:50mA) | $50\,\Omega$ Burden Resistor, 1.65V bias |
| **IO18** | SPI Chip Select (CS) | GD25Q128 Flash Select | Active Low, pulled high |
| **IO19** | SPI MOSI | Flash Serial Data In | 40 MHz SPI Bus |
| **IO20** | SPI MISO | Flash Serial Data Out | 40 MHz SPI Bus |
| **IO21** | SPI SCK | Flash Serial Clock | 40 MHz SPI Bus |

---

## 2. External Flash Memory Map (16 MB GD25Q128)

The 16 MB flash is partitioned into a **1 MB Reserved System Space** (Sectors 0–255) and a **15 MB Offline Telemetry Queue** (Sectors 256–4095).

```
0x000000 +-----------------------------------------------------+ Sector 0 (4 KB)
         | Sector 0: Wi-Fi Credentials, Hardware ID & Token    |
0x001000 +-----------------------------------------------------+ Sectors 1-2 (8 KB)
         | Sector 1-2: AWS IoT TLS Certificates & Private Key   |
0x003000 +-----------------------------------------------------+ Sector 3 (4 KB)
         | Sector 3: 3-Phase Voltage & Current Calibration     |
0x004000 +-----------------------------------------------------+ Sector 4 (4 KB)
         | Sector 4: Cumulative kWh / kVARh Energy Counters    |
0x005000 +-----------------------------------------------------+ Sector 5 (4 KB)
         | Sector 5: Cloud Modbus Runtime Config & Log State   |
0x006000 +-----------------------------------------------------+ Sector 6 (4 KB)
         | Sector 6: Scratch Sector for 'test-flash' CLI       |
0x007000 +-----------------------------------------------------+ Sectors 7-255 (996 KB)
         | Sectors 7-255: Reserved for Expansion               |
0x100000 +=====================================================+ Sector 256
         |                                                     |
         |                                                     |
         |         15 MB OFFLINE TELEMETRY RING BUFFER         |
         |     (3,840 Sectors = 122,880 Records @ 128 Bytes)   |
         |           Capacity: 85.3 Days @ 1-Min Interval      |
         |                                                     |
         |                                                     |
0xFFFFFF +=====================================================+ Sector 4095
```

---

## 3. Step 1: Initial Power-Up & SoftAP Field Setup

### 3.1 Uncalibrated Device Startup Behavior
When the meter powers on for the first time or after a memory wipe (`e-mem`):
1. The firmware checks Sector 3 for valid 3-phase calibration (`vCalValid` or `iCalValid`).
2. The firmware checks Sector 0 for a valid Hardware ID containing the mandatory string `"360wem26"` (case-insensitive).
3. If **either** check fails, normal station mode is blocked and the meter **force-launches SoftAP setup mode**.

```
[wifi] Initial setup required (Calibrated=NO, ValidHWID=NO).
[wifi] Starting SoftAP Captive Portal for Calibration, Hardware ID & Claim Token...
[wifi] SoftAP Active: SSID='EM26-Setup' | IP=192.168.4.1
[wifi] Captive portal running at http://192.168.4.1
```

### 3.2 Connecting to SoftAP
* **SSID**: `EM26-Setup` (Open network, no password).
* **Setup URL**: `http://192.168.4.1` (Captive portal redirects automatically on iOS, Android, and Windows).

### 3.3 SoftAP Setup Form Fields

The SoftAP interface intentionally has **no Wi-Fi SSID or Password fields**. It focuses solely on hardware identification and calibration:

| Form Field | Mandatory? | Format / Pattern | Description |
| :--- | :--- | :--- | :--- |
| **Hardware ID** | **Yes** | Must contain `"360wem26"` (e.g. `00001360wem26`) | Unique physical meter hardware serial identifier. |
| **Claim Token** | No | Any string (Default: `IM_YOUR_DEVICE`) | One-time claim token provided by the tenant. |
| **Voltage Calibration** | **Yes** | `v1-230,v2-230,v3-230` *(or `v1-230` for 1-Phase)* | True RMS target voltage reference from reference calibrator. |
| **Current Calibration** | **Yes** | `i1-3.2,i2-1.5,i3-2.8` *(or `i1-3.2` for 1-Phase)* | True RMS target current reference from reference load. |

#### Single-Phase vs. Three-Phase Configuration:
* **Single-Phase (1P)**:
  * Enter: `v1-230,v2-0,v3-0` and `i1-3.2,i2-0,i3-0` *(or simply `v1-230` and `i1-3.2`)*.
  * Phases B and C reference constants are set to `0`. The engine automatically ignores Phases B and C and computes all energy/power calculations strictly from **Phase A**.
* **Three-Phase (3P)**:
  * Enter all three values: `v1-230,v2-230,v3-230` and `i1-3.2,i2-2.1,i3-4.5`.
  * All 3 channels are calibrated independently and full 3-phase vector parameters (including $V_{AB}, V_{BC}, V_{CA}$ line-to-line voltages and total active/reactive power) are computed.

### 3.4 Form Submission & Automatic Factory Wi-Fi
When the field engineer clicks **Save & Connect**:
1. Calibration parameters are calculated and saved to **Sector 3**.
2. Hardware ID and Claim Token are saved to **Sector 0**.
3. Initial **Temporary Factory Wi-Fi credentials** are automatically written to Sector 0:
   * **SSID**: `360Watts`
   * **Password**: `12345678`
4. Any stale cloud certificate sectors are wiped.
5. The device displays a confirmation page and **restarts after 1.5 seconds**.

---

## 4. Step 2: Cloud Provisioning Handshake (HTTPS)

On reboot following SoftAP setup, the device connects to the factory staging Wi-Fi hotspot (`360Watts` / `12345678`):

```mermaid
sequenceDiagram
    autonumber
    participant Device as EM26 Device
    participant Hotspot as 360Watts Hotspot
    participant Cloud as Cloud Provision API
    participant AWS as AWS IoT Core

    Device->>Hotspot: Connect (SSID: 360Watts, Pass: 12345678)
    Hotspot-->>Device: IP Assigned
    Device->>Cloud: POST /api/devices/provision {"hwId":"00001360wem26","model":"esp32-energymeter","claimNonce":"IM_YOUR_DEVICE"}
    Note over Cloud: Validates hwId & nonce.<br/>Provisions AWS IoT Thing.<br/>Generates TLS X.509 Certs & Keys.
    Cloud-->>Device: 200 OK: {"deviceId":"...","credentials":{"mqttEndpoint":"...","mqttCert":"...","mqttKey":"...","secret":"..."}}
    Device->>Device: Save certs to Flash (Sectors 1 & 2)
    Device->>AWS: Connect Port 443 (ALPN: x-amzn-mqtt-ca, Mutual TLS)
    AWS-->>Device: CONNACK (Accepted)
    Device->>AWS: PUB devices/{id}/data/event {"event":"mqtt_connected",...}
```

---

## 5. Step 3: MQTT Topics & Caret-Delimited Protocol

All MQTT communication uses TLS over **Port 443** with ALPN protocol negotiation (`x-amzn-mqtt-ca`).

### 5.1 Topic Architecture Reference

| Topic Pattern | Direction | QoS | Description |
| :--- | :---: | :---: | :--- |
| `devices/{deviceId}/data/energymeter` | Device $\to$ Cloud | 0 | 3-Phase electrical telemetry (Default: 5-second interval). |
| `devices/{deviceId}/data/status` | Device $\to$ Cloud | 0 | Heartbeat status packet (Default: 60-second interval). |
| `devices/{deviceId}/data/event` | Device $\to$ Cloud | 1 | Lifecycle and error events (JSON format). |
| `devices/{deviceId}/data/ack` | Device $\to$ Cloud | 1 | Configuration / OTA / Wi-Fi action acknowledgements. |
| `devices/{deviceId}/cmd` | Cloud $\to$ Device | 1 | Remote operational commands (`reboot`, `reset`, `log`, `rollback`). |
| `devices/{deviceId}/data/config` | Cloud $\to$ Device | 1 | Runtime polling, slave IDs, and UART configurations. |
| `devices/{deviceId}/data/wifi` | Cloud $\to$ Device | 1 | Permanent customer Wi-Fi replacement command. |
| `devices/{deviceId}/data/ota` | Cloud $\to$ Device | 1 | Firmware upgrade command with SHA-256 verification. |
| `devices/{deviceId}/data/time` | Cloud $\to$ Device | 1 | Server time synchronization timestamp. |

---

### 5.2 Payload Specifications

#### 1. Telemetry (`devices/{deviceId}/data/energymeter`)
* **Format**: Caret-delimited string (`^`).
* **Rate**: Every **5 seconds** when online; logged every **60 seconds** when offline.
```text
deviceId^unixTs^nodeId^V:a,b,c^I:a,b,c^F:a,b,c^PA:a,b,c,tot^QA:a,b,c,tot^SA:a,b,c,tot^PF:a,b,c,tot
```
* **Example**:
```text
A07723DACAC4^1717660800^1^V:230.1,229.8,231.0^I:2.345,1.890,2.110^F:50.02,50.02,50.02^PA:539.6,434.3,487.4,1461.3^QA:12.1,8.4,10.2,30.7^SA:539.7,434.4,487.5,1461.6^PF:0.98,0.98,0.98,0.98
```

#### 2. Status / Heartbeat (`devices/{deviceId}/data/status`)
* **Format**: Caret-delimited string (`^`) with 10 fields.
* **Rate**: Every **60 seconds**.
```text
deviceId^unixTs^fwVer^configId^cfgVer^linkCode^ip^rssi^tempC^uptimeSec
```
* **Field Details**:
  1. `deviceId`: Provisioned device string.
  2. `unixTs`: Epoch timestamp in seconds.
  3. `fwVer`: Firmware version string (e.g. `v2.2.3-3P`).
  4. `configId`: Persisted runtime config ID (or empty if unconfigured).
  5. `cfgVer`: Persisted config version number (integer).
  6. `linkCode`: `1` (online).
  7. `ip`: Current station IP address (e.g. `192.168.1.105`).
  8. `rssi`: Wi-Fi signal strength in **dBm** (e.g. `-58`).
  9. `tempC`: Internal ESP32-C6 die temperature in **°C** (e.g. `42.5`).
  10. `uptimeSec`: Continuous uptime in seconds.

#### 3. Events (`devices/{deviceId}/data/event`)
* **Format**: JSON object containing event name, severity type, and human-readable message.
```json
{
  "deviceId": "A07723DACAC4",
  "timestamp": 1717660800,
  "event": "wifi_updated",
  "type": "info",
  "message": "Wi-Fi credentials updated via cloud"
}
```
* **Standard Events**:
  * `"mqtt_connected"` (type: `info`): Published upon broker connection.
  * `"config_updated"` (type: `info`): Published when runtime config is applied.
  * `"wifi_updated"` (type: `info`): Published when Wi-Fi is replaced from cloud.
  * `"offline_sync_completed"` (type: `info`): Published when all offline flash records are delivered.
  * `"factory_reset"` (type: `warning`): Published before remote reset.
  * `"reboot"` (type: `warning`): Published before remote restart.
  * `"ota_started"` / `"ota_completed"` / `"ota_failed"`.

#### 4. Action Acknowledgement (`devices/{deviceId}/data/ack`)
* **Format**: `configFlag^otaFlag^wifiFlag` (binary caret format).
  * `1^0^0`: Config update succeeded.
  * `0^1^0`: OTA update downloaded, verified, and partition flashed successfully.
  * `0^0^1`: Wi-Fi credentials updated and saved to flash.
  * `0^0^0`: General NACK / rejection.

---

## 6. Step 4: Permanent Customer Wi-Fi Replacement

Once the device is online and provisioned via the initial staging hotspot (`360Watts`), the cloud backend pushes the customer's permanent Wi-Fi network.

### 6.1 Publishing Command
* **Topic**: `devices/{deviceId}/data/wifi`
* **Format**: `1^ssid^password` *(also accepts `ssid^password` or JSON `{"ssid":"...","password":"..."}`)*
* **Example**:
```text
1^Factory_Guest_WiFi^SecurePass2026!
```

### 6.2 Firmware Handling Sequence
```mermaid
sequenceDiagram
    autonumber
    participant Cloud as Backend (MQTT)
    participant Device as EM26 Firmware
    participant Flash as External Flash (Sector 0)

    Cloud->>Device: PUB devices/{id}/data/wifi "1^Factory_Guest_WiFi^SecurePass2026!"
    Device->>Flash: Read existing Hardware ID & Claim Token
    Device->>Flash: Write Sector 0: SSID='Factory_Guest_WiFi', Pass='SecurePass2026!', HWID (Preserved), Token (Preserved)
    Device->>Cloud: PUB devices/{id}/data/ack "0^0^1"
    Device->>Cloud: PUB devices/{id}/data/event {"event":"wifi_updated",...}
    Device->>Device: Wait 5s for network flush
    Device->>Device: ESP.restart()
    Note over Device: Device reboots and connects permanently to 'Factory_Guest_WiFi'.
```

> [!IMPORTANT]
> The saved **Hardware ID (`00001360wem26`)** and **Claim Token** are automatically preserved during this write. The temporary credentials (`360Watts` / `12345678`) are permanently replaced in flash and will **not** be used on subsequent boots.

---

## 7. Step 5: Remote Cloud Command Control (`/cmd`)

* **Topic**: `devices/{deviceId}/cmd`
* **Format**: `reboot^reset^log^rollback` (4 binary flags: `0` or `1`)
* **Example**: `0^0^1^0` (Trigger diagnostic log upload)

| Flag Position | Name | When set to `1` |
| :---: | :--- | :--- |
| **Token 1** | `reboot` | Saves energy counters to flash, sends event, and restarts MCU after 3 seconds. |
| **Token 2** | `reset` | Triggers **Factory Reset**: wipes Sectors 0, 1, 2, 5, and offline queue, then reboots into SoftAP mode. Calibration is kept. |
| **Token 3** | `log` | Enables cloud logging and uploads a diagnostic telemetry snapshot via HTTPS (`POST /api/devices/{id}/logs`). |
| **Token 4** | `rollback` | Rolls back the active boot partition to the previous OTA firmware release (`esp_ota_set_boot_partition`). |

---

## 8. Step 6: 15 MB Offline Storage & Paced Chunk Synchronization

When Wi-Fi disconnects, the router loses power, or the AWS IoT broker becomes unreachable, the EM26 logs readings into external flash.

```
+-------------------------------------------------------------------------------+
|                             OFFLINE DATA LIFECYCLE                            |
+-------------------------------------------------------------------------------+
  Device Goes Offline
         |
         v
  Log every 60s into 15 MB Flash  <---+
  (1,440 records / 45 sectors per day) |
         |                             |
         v                             |  (Simultaneous background retry
  Storage reaches 95% (116,736 recs)? -+   every 10s on all 2.4GHz channels)
         |
         +--> YES: Automatically erase oldest 1 day of data
         |         (45 sectors = 1,440 records) to free space for Day 86+
         v
  Internet & MQTT Reconnect!
         |
         v
  Send records in paced chunks:
  - 5 packets per chunk
  - 40 ms pacing between packets
  - 1000 ms pause between chunks
  - Exact data/energymeter caret format with original timestamps
         |
         v
  All offline records delivered?
         |
         v
  Erase used sectors (clearOfflineData) & publish "offline_sync_completed" event.
```

### 8.1 Offline Storage Metrics
* **Total Dedicated Space**: **15 Megabytes** (`0x100000` to `0xFFFFFF`, 3,840 sectors).
* **Record Structure**: 128 bytes fixed size (with monotonic sequence number and CRC16).
* **Storage Capacity**: **122,880 records** = **85.3 days** of continuous offline logging at 1-minute intervals.
* **95% Circular Watermark**: At `116,736` records (95%), the device automatically clears the oldest 1st day of data (45 sectors = 1,440 records) to create space for Day 86, Day 87, etc.
* **Background Wi-Fi Retry**: In the 60-second gap between offline flash writes, the radio scans and retries connecting every 10 seconds across all 2.4 GHz channels (`WIFI_ALL_CHANNEL_SCAN`, `WPA3_SAE_PWE_BOTH`).

---

## 9. Serial Monitor CLI Diagnostic Reference

Connected via USB-UART at **115,200 baud**:

| Command | Action / Response |
| :--- | :--- |
| **`status`** | Displays complete diagnostic summary (Wi-Fi, IP, RSSI, HWID, Claim Token, Cloud Device ID, MQTT status, Config ID, Offline queue count, Calibration refs, Cumulative kWh). |
| **`read`** | Displays instant 3-phase live electrical readings table (V, I, P, Q, S, PF, F, Line-to-Line V). |
| **`stream on` / `stream off`** | Enables / disables real-time live terminal streaming of 3-phase readings. |
| **`mqtt-status`** | Shows AWS IoT connection state, broker endpoint, client ID, and publish interval. |
| **`offline-clear`** | Clears and erases all 15 MB offline telemetry data from external flash. |
| **`rst`** | **Factory Reset**: Erases Wi-Fi credentials, cloud certs, config, and offline queue, then restarts. Calibration is preserved. |
| **`e-mem`** | **Full 16 MB Chip Erase**: Sends hardware opcode `0xC7` to completely wipe all 16 MB of external flash. |
| **`reset-cal`** | Resets voltage reference to 600.0V and current scales to 1.000. |
| **`reset-energy`** | Resets cumulative kWh and kVARh counters to 0.0000. |
| **`test-flash`** | Performs a diagnostic sector program and read-back verification on Sector 6. |
| **`ota <url>`** | Initiates an immediate manual HTTPS OTA firmware update from the provided URL. |
