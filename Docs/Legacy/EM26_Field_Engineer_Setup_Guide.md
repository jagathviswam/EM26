# EM26 Energy Meter: Field Engineer Setup & Commissioning Guide

> **Document Version**: v2.2-Field  
> **Target Audience**: Electrical Technicians, Field Commissioning Engineers, Site Installers  
> **Applies to**: EM26 3-Phase & Single-Phase Smart Energy Meter (ESP32-C6)

---

## 1. Quick Overview: The Commissioning Workflow

Setting up a brand-new EM26 meter involves **4 simple steps**:

```mermaid
flowchart TD
    Step1["Step 1: Wire Sensors & Power Up<br/>(Voltage Leads + Current Transformers)"] --> Step2["Step 2: Connect to SoftAP Hotspot<br/>(Wi-Fi: 'EM26-Setup' -> http://192.168.4.1)"]
    Step2 --> Step3["Step 3: Enter HWID & Calibration<br/>(Choose Single-Phase or Three-Phase)"]
    Step3 --> Step4["Step 4: Automatic Cloud Staging<br/>(Connects to '360Watts' -> HTTPS Claim)"]
    Step4 --> Step5["Step 5: Cloud Pushes Customer Wi-Fi<br/>(Permanently switches to Customer Network)"]
    
    style Step1 fill:#e1f5fe,stroke:#0288d1,stroke-width:2px;
    style Step2 fill:#e8f5e9,stroke:#388e3c,stroke-width:2px;
    style Step3 fill:#fff3e0,stroke:#f57c00,stroke-width:2px;
    style Step4 fill:#ede7f6,stroke:#512da8,stroke-width:2px;
    style Step5 fill:#e0f2f1,stroke:#00796b,stroke-width:2px;
```

---

## 2. Step 1: Physical Installation & Wiring

### 2.1 Voltage Transformer Wiring (ZMPT101B)
Connect the reference voltage sense leads directly to the distribution panel:

* **Three-Phase (3P4W)**:
  * **Phase A (R)** $\to$ Board Terminal `V1` (`IO0`)
  * **Phase B (Y)** $\to$ Board Terminal `V2` (`IO1`)
  * **Phase C (B)** $\to$ Board Terminal `V3` (`IO2`)
  * **Neutral (N)** $\to$ Board Terminal `GND / Neutral Reference`
* **Single-Phase (1P2W)**:
  * **Line (L)** $\to$ Board Terminal `V1` (`IO0`)
  * **Neutral (N)** $\to$ Board Terminal `GND / Neutral Reference`
  * Leave `V2` and `V3` unconnected.

---

### 2.2 Current Transformer Clamping (SCT-013-000: 100A / 50mA)

```
        Line Conductor (Phase A / B / C)
   ===================[ =========> ]===================> (To Load)
                      [ CT CLAMP  ]
                      [   Arrow   ]
                            |
                     Twisted Pair Cable
                            |
                            v
               EM26 Board CT Terminal (I1, I2, I3)
```

> [!IMPORTANT]
> **Check the Arrow Direction on the CT Clamp!**  
> The arrow printed on the plastic body of the SCT-013 clamp **MUST point towards the electrical load** (away from the grid/mains supply). Clamping in reverse will result in negative power readings.

* **CT Phase A** $\to$ Connect to `I1` (`IO3`)
* **CT Phase B** $\to$ Connect to `I2` (`IO4`) *(leave empty for Single-Phase)*
* **CT Phase C** $\to$ Connect to `I3` (`IO5`) *(leave empty for Single-Phase)*

---

## 3. Step 2: First Power-On & Connecting to SoftAP

When a brand-new or erased meter powers up, it automatically detects that no calibration or identity is present and creates its own setup Wi-Fi network.

```
       [Field Engineer's Phone / Laptop]
                      |
           (Connects to Wi-Fi Hotspot)
                      v
          +-----------------------+
          | Wi-Fi: EM26-Setup     |
          | Password: None (Open) |
          +-----------------------+
                      |
             (Open Web Browser)
                      v
          +-----------------------+
          | http://192.168.4.1    |
          +-----------------------+
```

### Quick Connection Steps:
1. Turn on electrical power to the EM26 meter.
2. On your mobile phone or laptop, open your **Wi-Fi Settings**.
3. Look for the Wi-Fi network named **`EM26-Setup`** and connect to it (No password required).
4. If your phone shows *"Wi-Fi has no internet access"*, select **"Keep Wi-Fi Connection"**.
5. Open Google Chrome, Safari, or Edge and go to:
   $$\mathbf{http://192.168.4.1}$$

---

## 4. Step 3: The Web Setup Portal (`http://192.168.4.1`)

When the page loads, you will see the **EM26 Commissioning Interface**:

### 4.1 Visual UI Mockup

```
+--------------------------------------------------------------+
|                     ⚡ EM26 ENERGY METER                      |
|  Configure Hardware Identity, Claim Token, and Calibration.  |
|  Connects via initial startup Wi-Fi (360Watts).              |
+--------------------------------------------------------------+
|                                                              |
|  HARDWARE ID *                                               |
|  [ 00001360wem26                                           ] |
|  ℹ Mandatory: Must contain "360wem26"                        |
|                                                              |
|  CLAIM TOKEN (OPTIONAL)                                      |
|  [ IM_YOUR_DEVICE                                          ] |
|  ℹ Leave blank to use default cloud claim token              |
|                                                              |
|  VOLTAGE CALIBRATION *                                       |
|  [ v1-230,v2-230,v3-230                                    ] |
|  ℹ 3P: v1-230,v2-230,v3-230 | 1P: v1-230                     |
|                                                              |
|  CURRENT CALIBRATION *                                       |
|  [ i1-3.2,i2-1.5,i3-2.8                                    ] |
|  ℹ 3P: i1-3.2,i2-1.5,i3-2.8 | 1P: i1-3.2                     |
|                                                              |
|  +--------------------------------------------------------+  |
|  |                   SAVE & CONNECT                       |  |
|  +--------------------------------------------------------+  |
|                                                              |
|  ESP32-C6 EM26  |  3-Phase Meter v2.2                        |
+--------------------------------------------------------------+
```

---

### 4.2 How to Fill Out the Form

#### 1. Hardware ID (Mandatory)
* Enter the barcode/serial number printed on the meter casing sticker.
* **Format Rule**: Must contain **`360wem26`** (case-insensitive).
* *Example*: `00001360wem26`, `0001360wem26`, `SITEA360WEM26`

#### 2. Claim Token (Optional)
* Leave as **`IM_YOUR_DEVICE`** unless your supervisor or deployment sheet specifies a custom customer security token.

---

### 4.3 Calibration Guide: Single-Phase vs. Three-Phase

Measure the actual voltage and current with a certified handheld multimeter (e.g. Fluke) or connect a reference calibrator, and enter the numbers as shown below:

#### Option A: Three-Phase Installation (3P)

| Field | What to Type | Meaning |
| :--- | :--- | :--- |
| **Voltage Calibration** | `v1-230,v2-230,v3-230` | Sets Phase A target to 230V, Phase B to 230V, Phase C to 230V. |
| **Current Calibration** | `i1-3.2,i2-1.5,i3-2.8` | Sets Phase A current to 3.2A, Phase B to 1.5A, Phase C to 2.8A. |

> *Tip: You can also use commas without prefixes, e.g. `230, 230, 230` and `3.2, 1.5, 2.8`.*

#### Option B: Single-Phase Installation (1P)

| Field | What to Type | Meaning |
| :--- | :--- | :--- |
| **Voltage Calibration** | `v1-230` *(or `v1-230,v2-0,v3-0`)* | Sets Phase A to 230V. **Automatically sets Phase B & C to 0V.** |
| **Current Calibration** | `i1-3.2` *(or `i1-3.2,i2-0,i3-0`)* | Sets Phase A to 3.2A. **Automatically sets Phase B & C to 0A.** |

> [!NOTE]
> In Single-Phase mode, the meter automatically disables Phase B and Phase C computations so they read 0V, 0A, 0W. All total power and kWh energy counters reflect Phase A accurately.

---

### 4.4 Clicking "Save & Connect"

1. Click the orange **Save & Connect** button.
2. The browser displays a green confirmation screen:
   ```
   ✔ Configuration Saved!
   The EM26 Energy Meter is restarting to connect to startup Wi-Fi 360Watts for cloud provisioning.
   Hardware ID: 00001360wem26
   ✔ Calibration applied and saved to flash
   ```
3. The meter will reboot automatically in **1.5 seconds**.

---

## 5. Step 4: Staging Wi-Fi & Automatic Cloud Provisioning

After rebooting, the meter needs internet access to perform its initial security handshake with AWS IoT Core.

```
       +-----------------------+
       |   EM26 Energy Meter   |
       +-----------+-----------+
                   |
     (Connects to Staging Hotspot)
                   v
       +-----------------------+
       | Mobile Phone Hotspot  |
       | SSID: 360Watts        |
       | Password: 12345678    |
       +-----------+-----------+
                   |
             (HTTPS Claim)
                   v
       +-----------------------+
       | api.360watts.com      |
       | Provisions AWS Certs  |
       +-----------------------+
```

### What the Field Engineer Must Do:
1. Turn on your phone's **Personal Hotspot** (or turn on the field staging router).
2. Set the Hotspot credentials to:
   * **Hotspot Name (SSID)**: `360Watts` *(Case-sensitive)*
   * **Hotspot Password**: `12345678`
   * **Band**: 2.4 GHz *(If your phone has "Maximize Compatibility", turn it ON)*.
3. Within **15 to 30 seconds**, the EM26 meter will connect to your hotspot.
4. The meter automatically communicates with `api.360watts.com`, registers its Hardware ID, downloads its AWS IoT certificates, and connects to the cloud.

---

## 6. Step 5: Transitioning to Permanent Customer Wi-Fi

Once the meter is connected to your `360Watts` staging hotspot and provisioned, it is ready to be switched to the customer's permanent Wi-Fi network.

### How the Cloud Backend Switches the Credentials:
The operations team or automated cloud backend sends an MQTT command to the device:
* **Topic**: `devices/{deviceId}/data/wifi`
* **Message**: `1^Customer_WiFi_SSID^Customer_WiFi_Password`

```mermaid
sequenceDiagram
    autonumber
    participant Tech as Field Tech (360Watts Hotspot)
    participant Device as EM26 Meter
    participant Cloud as Cloud Dashboard / Operator
    participant Customer as Customer's Wi-Fi Router

    Device->>Tech: Connected to 360Watts Staging Hotspot
    Device->>Cloud: Online on AWS IoT Core
    Cloud->>Device: Send Permanent Wi-Fi ("1^Customer_WiFi^SecretKey99")
    Note over Device: Firmware replaces '360Watts' with 'Customer_WiFi'.<br/>Hardware ID & Calibration are preserved!
    Device->>Cloud: Send ACK (0^0^1) & event ("wifi_updated")
    Device->>Device: Reboots after 5 seconds
    Device->>Customer: Connects permanently to Customer_WiFi
    Note over Device: Staging complete! Phone Hotspot can now be turned OFF.
```

### Verification:
1. Watch your mobile hotspot's connected devices screen. The EM26 meter will disconnect from your hotspot.
2. The meter will now connect directly to the customer's Wi-Fi router.
3. You can now turn off your phone's `360Watts` hotspot.
4. **Permanent Storage**: The customer's Wi-Fi is now stored permanently in external flash. Even if power goes off and on, the meter will always reconnect directly to the customer's Wi-Fi network.

---

## 7. Field Verification & Diagnostic Checklist

If you have a laptop with a USB-C cable, open the Serial Monitor (Baud rate: **115,200**) and type:

```text
status
```

### Expected Healthy Output:
```text
--- SYSTEM & STORAGE STATUS ---
External Flash Connected : YES
Flash JEDEC ID           : 0x00C84018
Wi-Fi Credentials        : SAVED (SSID: Customer_WiFi)
Wi-Fi Connection         : CONNECTED | IP: 192.168.1.50 | RSSI: -54 dBm (76%)
Hardware ID              : 00001360wem26
Claim Token              : IM_YOUR_DEVICE
Cloud Provisioning       : PROVISIONED (DeviceID: A07723DACAC4)
AWS MQTT Connection      : CONNECTED (Broker: a3abbajlzutkd4-ats.iot.ap-south-1.amazonaws.com)
Cloud Runtime Config     : SAVED (cfgId: default, ver: 1, interval: 5000 ms)
Offline Flash Queue      : 0 pending / 0 total saved records
Voltage Calibrated       : YES (Refs: A=230.0, B=230.0, C=230.0)
Current Calibrated       : YES (Scales: A=1.0421, B=1.0115, C=0.9984)
Cumulative Active Energy : 0.0412 kWh
Cumulative Reactive Energy: 0.0018 kVARh
-------------------------------
```

### Quick Diagnostic Table

| What You See | Meaning | What to Do |
| :--- | :--- | :--- |
| Wi-Fi is broadcasting `EM26-Setup` | Device is uncalibrated or needs identity setup. | Connect to `http://192.168.4.1` and complete Step 3. |
| Connects to `360Watts`, but doesn't reach Cloud | Phone hotspot has no mobile data or firewall active. | Check that your phone has mobile internet data active. |
| Negative Active Power ($-W$) | CT clamp is installed backwards on the cable. | Open the CT clamp, reverse it so the arrow points to the load. |
| Voltage reads ~0V on Phase B / C in Single-Phase | **Normal behavior!** | In Single-Phase mode, Phase B & C are intentionally turned off. |
| Customer Wi-Fi update fails | Wrong password sent or router is 5 GHz only. | Ensure the customer's Wi-Fi supports 2.4 GHz (802.11 b/g/n). |

---

## 8. Summary of Field Rules

1. **Hardware ID**: Always make sure it contains **`360wem26`**.
2. **CT Direction**: Always ensure the CT clamp arrow points toward the **Load**.
3. **Staging Wi-Fi**: Staging hotspot must be exactly **SSID: `360Watts`** and **Password: `12345678`**.
4. **Transition**: Customer credentials sent from the cloud permanently replace the temporary staging hotspot. No manual re-flashing is ever needed!
