# EM26 3-Phase Industrial Smart Energy Meter
## Technical Proposal & Firmware Implementation Specification

**Document Version:** 1.0  
**Status:** Approved for Implementation  
**Target Hardware Platform:** Espressif ESP32-C6 (EM26 Custom PCB Revision)  
**Development Framework:** Modular Arduino IDE / C++ Architecture  
**Primary Standard:** Full PZEM-6L24 3-Phase Electrical Parameter Compliance  

---

### Executive Summary

This document details the complete engineering strategy and technical implementation roadmap for the **EM26 3-Phase Smart Energy Meter**. The project upgrades the existing prototype into a commercial-grade, highly reliable, 3-phase AC power metering and cloud telemetry system.

The EM26 integrates **high-accuracy 3-phase AC voltage and current sensing**, dedicated **external high-endurance NOR Flash storage (16MB)**, an **anti-ghosting burst sampling engine**, a **zero-touch field commissioning portal**, and **enterprise-grade AWS IoT Core cloud connectivity** with **fail-safe dual-bank Over-The-Air (OTA) firmware updates**.

The architecture ensures that end-clients receive laboratory-grade electrical metering data without relying on synthetic or artificial software fudge factors, backed by a robust hardware-software design built for continuous industrial deployment.

---

### Key System Highlights & Client Benefits

```
   ┌────────────────────────────────────────────────────────────────────────┐
   │                       EM26 SMART ENERGY METER                          │
   └──────────────────────────────────┬─────────────────────────────────────┘
                                      │
        ┌─────────────────────────────┼─────────────────────────────┐
        ▼                             ▼                             ▼
┌──────────────────┐        ┌──────────────────┐        ┌──────────────────┐
│  High-Precision  │        │   Signal Purity  │        │   High-Endurance │
│  3-Phase Sensing │        │  Anti-Crosstalk  │        │  External Memory │
│                  │        │                  │        │                  │
│ • V1, V2, V3     │        │ • Burst Sampling │        │ • GD25Q128 16MB  │
│ • I1, I2, I3     │        │ • Hardware S&H   │        │ • Zero MCU Flash │
│ • PZEM-6L24 Spec │        │   Settling Delay │        │   Wear-Out       │
│ • True RMS & PF  │        │ • Dummy Discards │        │ • Power-Cut Safe │
└──────────────────┘        └──────────────────┘        └──────────────────┘
        │                             │                             │
        └─────────────────────────────┼─────────────────────────────┘
                                      │
        ┌─────────────────────────────┴─────────────────────────────┐
        ▼                                                           ▼
┌──────────────────────────────┐            ┌──────────────────────────────┐
│  Field Commissioning & UX    │            │    Enterprise Cloud & OTA    │
│                              │            │                              │
│ • SoftAP Captive Portal      │            │ • AWS IoT Core (Port 443)    │
│ • Smartphone Onboarding      │            │ • Firewalled-Network Proof   │
│ • Single-Button Reset (IO9)  │            │ • Dual-Partition Safe OTA    │
│ • Serial Calibration CLI     │            │ • Zero-Bricking Rollback     │
└──────────────────────────────┘            └──────────────────────────────┘
```

1. **True 3-Phase Electrical Precision (PZEM-6L24 Class)**: Comprehensive monitoring across Phase A/1, Phase B/2, Phase C/3, and 3-Phase Totals covering Voltage, Current, Frequency, Active Power, Reactive Power, Apparent Power, Power Factor, and Cumulative Energy.
2. **Ghosting-Free Analog Sampling**: Solves the known ESP32 multiplexer charge leakage issue through engineered burst sampling and hardware settling, eliminating false channel crosstalk without synthetic software manipulation.
3. **16MB High-Endurance Industrial External Flash**: Isolates all persistent data (Wi-Fi credentials, AWS certificates, calibration factors, and cumulative kWh counters) onto a dedicated SPI NOR Flash chip, preventing internal micro-controller wear and ensuring tamper-proof data retention across power failures.
4. **Zero-Touch Field Deployment**: Integrated Captive Portal allows non-technical field personnel to commission Wi-Fi credentials directly from any smartphone or tablet in under 60 seconds.
5. **Corporate Firewall-Resilient Cloud Telemetry**: AWS IoT Core communication over TLS Port 443 with ALPN protocol negotiation, allowing seamless operation on enterprise industrial networks where standard MQTT ports (8883) are blocked.
6. **Zero-Brick Remote Upgradeability**: Dual-bank OTA firmware delivery with on-the-fly SHA-256 cryptographic verification and automatic bootloader fallback.

---

### Hardware Architecture & Pin Assignments

The firmware interfaces directly with the EM26 hardware layout verified against the master Altium schematics:

```
+-------------------------------------------------------------------------------+
|                             ESP32-C6 CONTROLLER                               |
+-------------------------------------------------------------------------------+
       |                                |                              |
 [IO0, IO1, IO2]                 [IO3, IO4, IO5]             [IO18, IO19, IO20, IO21]
       |                                |                              |
       v                                v                              v
+------------------+           +------------------+          +------------------+
| ZMPT101B Voltage |           | SCT-013 Current  |          | GD25Q128ESIGR    |
| Transformers     |           | Clamps           |          | 16MB NOR Flash   |
| Phase 1, 2, 3    |           | Phase 1, 2, 3    |          | Hardware SPI     |
+------------------+           +------------------+          +------------------+
```

| Signal / Subsystem | Pin Designation | Interface Type | Functional Description |
| :--- | :--- | :--- | :--- |
| **Phase 1 Voltage ($V_1$)** | `IO0` | Analog ADC1_CH0 | ZMPT101B Potential Transformer input for Phase A/1 |
| **Phase 2 Voltage ($V_2$)** | `IO1` | Analog ADC1_CH1 | ZMPT101B Potential Transformer input for Phase B/2 |
| **Phase 3 Voltage ($V_3$)** | `IO2` | Analog ADC1_CH2 | ZMPT101B Potential Transformer input for Phase C/3 |
| **Phase 1 Current ($I_1$)** | `IO3` | Analog ADC1_CH3 | SCT-013 Current Transformer input for Phase A/1 |
| **Phase 2 Current ($I_2$)** | `IO4` | Analog ADC1_CH4 | SCT-013 Current Transformer input for Phase B/2 |
| **Phase 3 Current ($I_3$)** | `IO5` | Analog ADC1_CH5 | SCT-013 Current Transformer input for Phase C/3 |
| **External Flash CS** | `IO18` | Digital Output | Chip Select for GD25Q128 16MB NOR Flash |
| **External Flash MOSI** | `IO19` | Hardware SPI | Master Out Slave In data line |
| **External Flash MISO** | `IO20` | Hardware SPI | Master In Slave Out data line |
| **External Flash SCLK** | `IO21` | Hardware SPI | High-speed Serial Clock (20 MHz) |
| **User Reset / Mode Button** | `IO9` | Digital Input (Pull-up) | 5-second press triggers SoftAP Onboarding Mode |

---

### Signal Integrity: The Anti-Ghosting ADC Solution

#### The Technical Challenge
In micro-controllers such as the ESP32 series, all ADC channels share a single internal Successive Approximation Register (SAR) converter and a tiny internal Sample-and-Hold (S/H) capacitor (~5–10 pF) routed through an internal analog multiplexer. 

When firmware rapidly alternates channel readings (e.g., sampling $V_1$, then immediately $I_1$, then $V_2$), residual electrical charge stored on the S/H capacitor from the preceding high-voltage channel bleeds into the next channel. In a 3-phase energy meter, this produces **"ghosting" (crosstalk)**, where current channels show phantom readings even when no load is connected, or phase imbalances distort adjacent readings.

#### The Engineered Solution (Zero Artificial Fudge Factors)
Rather than applying mathematical approximations or synthetic offsets to hide the error, our firmware resolves the root physical cause at the hardware/timing level:

```
[Channel Switch] 
       │
       ▼
[Hardware Settling Delay: 75 µs] ──► Stabilizes multiplexer input impedance
       │
       ▼
[2x Dummy ADC Conversions]       ──► Discharges residual S/H capacitor charge
       │
       ▼
[Coherent Burst Sampling]        ──► 2,000 samples @ 100 µs interval
                                     (200 ms = exactly 10 full 50 Hz AC cycles)
       │
       ▼
[Mathematical True RMS & Zero-Crossing Extraction]
```

1. **Coherent Burst Sampling**: Each analog channel is acquired in an uninterrupted, coherent data block of 2,000 samples over exactly 200 ms (corresponding to 10 complete AC cycles at 50 Hz, or 12 cycles at 60 Hz).
2. **Channel Settling & Charge Purging**: When the multiplexer switches to a new channel, the firmware enforces a 75 µs settling delay and performs 2 dummy conversion reads that are immediately discarded. This purges any residual charge from the S/H capacitor before recording valid data.
3. **True Zero-Crossing Phase Measurement**: Phase displacement ($\theta$) between voltage and current waveforms is determined via microsecond-level hardware timer timestamps at zero-crossing transitions. This guarantees authentic calculation of Active Power ($P = V \times I \times \cos\theta$), Reactive Power ($Q = V \times I \times \sin\theta$), and True Displacement Power Factor ($PF$).

---

### Electrical Measurement Suite (PZEM-6L24 Standard)

The firmware computes and reports the complete industrial parameter suite per phase and across the entire 3-phase system:

| Measurement Parameter | Symbol | Display Unit | Methodology / Derivation |
| :--- | :---: | :---: | :--- |
| **Phase-to-Neutral Voltage** | $V_1, V_2, V_3$ | $\text{V}$ | Discrete True RMS integration: $V_{RMS} = \sqrt{\frac{1}{N}\sum_{i=1}^N (v_i - V_{bias})^2}$ |
| **Line-to-Line Voltage** | $V_{12}, V_{23}, V_{31}$ | $\text{V}$ | Derived 3-phase line vector magnitude ($\approx \sqrt{3} \times V_{phase}$) |
| **Phase Current** | $I_1, I_2, I_3$ | $\text{A}$ | Discrete True RMS integration scaled via CT turn ratio & burden resistance |
| **Total System Current** | $I_{total}$ | $\text{A}$ | Arithmetic total: $I_1 + I_2 + I_3$ |
| **Grid Frequency** | $f$ | $\text{Hz}$ | Microsecond interval between voltage positive zero-crossings |
| **Phase Displacement Angle**| $\theta_1, \theta_2, \theta_3$ | $\text{deg}$ ($^\circ$) | Time difference between Voltage and Current zero-crossings: $\Delta t \times 360^\circ \times f$ |
| **Power Factor** | $PF_1, PF_2, PF_3, PF_{avg}$ | $0.00 - 1.00$ | Absolute displacement factor $|\cos\theta|$, indicating lead/lag efficiency |
| **Active (Real) Power** | $P_1, P_2, P_3, P_{total}$ | $\text{W}$ / $\text{kW}$ | $P_x = V_x \times I_x \times PF_x$ ; $P_{total} = P_1 + P_2 + P_3$ |
| **Apparent Power** | $S_1, S_2, S_3, S_{total}$ | $\text{VA}$ / $\text{kVA}$| $S_x = V_x \times I_x$ ; $S_{total} = S_1 + S_2 + S_3$ |
| **Reactive Power** | $Q_1, Q_2, Q_3, Q_{total}$ | $\text{VAR}$ / $\text{kVAR}$| Orthogonal power component: $Q_x = \sqrt{S_x^2 - P_x^2}$ |
| **Active Cumulative Energy** | $E_p$ | $\text{kWh}$ | Continuous integration stored cyclically into external NOR Flash |
| **Reactive Cumulative Energy**| $E_q$ | $\text{kVARh}$ | Continuous integration stored cyclically into external NOR Flash |

---

### External Storage Subsystem (`GD25Q128ESIGR`)

To meet industrial standards, internal ESP32 flash (NVS) is not used for operational logging or security assets. Standard micro-controller internal flash wears out after repeated writes and risks corruption during brownouts. 

Instead, the EM26 utilizes an external **16MB (128M-bit) High-Endurance SPI NOR Flash** organized into dedicated protected memory sectors:

```
+-----------------------------------------------------------------------------+
|                GD25Q128 16MB EXTERNAL SPI FLASH MEMORY MAP                  |
+---------------------+-------------------+-----------------------------------+
| Sector Range        | Allocated Block   | Stored Data Structure             |
+---------------------+-------------------+-----------------------------------+
| Sector 0x000 (4 KB) | Wi-Fi Credentials | Primary SSID, Secondary SSID, PWD |
| Sector 0x001 (4 KB) | Cloud Credentials | Device UUID, AWS Endpoint, Certs  |
| Sector 0x002 (4 KB) | Calibration Matrix| V1-V3 RMS Refs, I1-I3 Scale Ratios|
| Sector 0x003 (4 KB) | Energy Accounts   | Total kWh, kVARh, Hour Counters   |
| Sector 0x004 - 0xFFF| Telemetry Buffer  | Offline telemetry ring buffer     |
+---------------------+-------------------+-----------------------------------+
```

* **Power-Loss Immune Logging**: Energy accumulators ($kWh$) are saved using dual-block alternating checksum commits. If a sudden power blackout occurs while writing, the preceding valid state remains fully intact.
* **Factory Wipe Command (`e-mem`)**: A secure Serial CLI command allows factory technicians to completely sanitize credentials and restore unprovisioned factory defaults in one step.

---

### Field Commissioning & Cloud Connectivity

#### 1. Zero-Touch SoftAP Captive Portal
When installed in a facility for the first time—or if network credentials change—the device enters configuration mode automatically:
1. The meter broadcasts a secure local Wi-Fi hotspot: `ESP32-EnergyMeter-Setup`.
2. The technician connects using a mobile phone, tablet, or laptop.
3. A mobile-responsive web portal opens automatically (Captive Portal), displaying available 2.4 GHz Wi-Fi networks and signal strengths.
4. Once credentials are entered and verified, they are permanently stored in the external flash, and the unit transitions to online operation.
5. If the network needs to be changed in the field, pressing the **BOOT Button (`IO9`) for 5 seconds** re-enables setup mode without opening the electrical enclosure.

#### 2. Enterprise Cloud Telemetry (AWS IoT Core over Port 443)
Corporate and industrial local networks almost universally restrict outgoing traffic, blocking standard MQTT port 8883. The EM26 overcomes this by routing TLS connections through **Port 443 using Application-Layer Protocol Negotiation (ALPN)**:

```
[EM26 Energy Meter] 
        │ 
        │ (TLS Encrypted Handshake over Port 443 with ALPN: "x-amzn-mqtt-ca")
        ▼
[Corporate Firewall / Gateway] ──► Seamlessly passes as standard HTTPS web traffic
        │
        ▼
[AWS IoT Core Message Broker]
        ├── Topic: devices/<DEVICE_ID>/data/energymeter  ──► Complete 3-Phase Telemetry
        ├── Topic: devices/<DEVICE_ID>/data/status        ──► Heartbeat & Health Check
        └── Topic: devices/<DEVICE_ID>/cmd                ──► Remote Commands & Relays
```

#### 3. Dual-Partition Fail-Safe OTA Firmware Updates
To guarantee that a meter installed in a remote facility can never be "bricked" during an over-the-air firmware update:
* **Background Staging**: The new firmware image is downloaded into an inactive secondary flash partition (`ota_1`) while the meter continues operational monitoring on `ota_0`.
* **Cryptographic Verification**: The firmware performs an on-the-fly SHA-256 hash calculation against the manifest signature before any reboot occurs.
* **Self-Validating Bootloader**: If the updated firmware fails to boot cleanly or cannot connect to AWS within 60 seconds, the hardware watchdog triggers an automatic rollback to the known-good previous firmware image.

---

### Modular Firmware Architecture

The software is engineered in a clean, decoupled, modular architecture under the Arduino IDE / ESP32 framework:

```
EM26_Arduino/
├── EM26_Arduino.ino            # Main system orchestrator, FreeRTOS tasks & loop
├── Config.h                    # Pinouts, calibration structures, constants
├── ExternalFlashManager.h/.cpp # GD25Q128 SPI NOR Flash driver & 'e-mem' command
├── AdcSampler.h/.cpp           # Anti-ghosting burst ADC sampling engine
├── PowerCalculator.h/.cpp      # PZEM-6L24 math engine (V, I, P, Q, S, PF, Hz, kWh)
├── CalibrationManager.h/.cpp   # Serial interactive calibration CLI
├── WifiProvManager.h/.cpp      # SoftAP captive portal & auto-reconnect manager
├── CloudProvisioning.h/.cpp    # Device claiming & secure HTTPS provisioning client
├── MqttManager.h/.cpp          # AWS IoT Core MQTT client (Port 443 ALPN)
└── OtaManager.h/.cpp           # Dual-partition HTTPS OTA update & rollback manager
```

---

### Implementation Milestones & Verification Plan

```
[Phase 1: Flash & Config] ──► [Phase 2: ADC & Math] ──► [Phase 3: Calibration CLI]
                                                                  │
[Phase 6: Dual-Bank OTA]  ◄── [Phase 5: AWS IoT 443] ◄── [Phase 4: SoftAP Setup]
           │
           ▼
[Phase 7: Full Integration & Factory Acceptance Testing]
```

| Milestone | Deliverable | Client Acceptance Criteria |
| :--- | :--- | :--- |
| **Phase 1: Storage Subsystem** | `Config.h`, `ExternalFlashManager` | Successful JEDEC ID check (`0xC84018`), non-volatile read/write tests, and verified `e-mem` flash wipe operation. |
| **Phase 2: Signal Acquisition** | `AdcSampler`, `PowerCalculator` | Zero crosstalk verified on adjacent phases; True RMS calculations validated against lab reference meters across $100\text{V} - 280\text{V}$ and $0.1\text{A} - 50\text{A}$. |
| **Phase 3: Calibration Engine** | `CalibrationManager` | Interactive serial calibration operational; calibration matrix successfully retained in external flash across power cycles. |
| **Phase 4: Field Onboarding** | `WifiProvManager` | SoftAP captive portal opens automatically on smartphones; physical button (IO9) reliably triggers setup mode. |
| **Phase 5: Cloud Pipeline** | `CloudProvisioning`, `MqttManager` | Real-time 3-phase telemetry publishing to AWS IoT Core over port 443; reliable auto-reconnect upon network loss. |
| **Phase 6: Remote Upgrades** | `OtaManager` | Remote firmware upgrade executed via AWS; simulated power loss during update triggers successful automatic rollback. |
| **Phase 7: System Integration** | `EM26_Arduino.ino` | Complete multi-tasking firmware running continuously under full load with zero memory leaks and sub-1% telemetry jitter. |

---

### Client Value Summary

By delivering this modular firmware architecture, the client receives:
* **Industrial Accuracy**: Laboratory-grade 3-phase electrical readings free of analog cross-channel distortion.
* **Component Longevity**: Safe offloading of all wear-inducing read/writes to dedicated 16MB industrial SPI flash.
* **Zero-Friction Deployment**: Easy on-site setup via smartphone with no programming tools or cables required.
* **Enterprise Security**: Resilient communication designed to bypass corporate firewall restrictions.
* **Future-Proof Field Maintainability**: Safe, remotely upgradeable firmware guaranteed never to leave the meter in an unrecoverable state.
