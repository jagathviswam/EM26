# EM26 Firmware: Beginner-Friendly Architecture & Code Guide

Welcome to the complete code guide for the **EM26 3-Phase Energy Meter**. This document is written so that anyone, even someone new to embedded systems or ESP32 development, can understand how the code is organized, what each file does, and how the entire program executes from the moment the power switch is turned on.

---

## 1. What is the EM26?

The **EM26** is an intelligent digital electricity meter built around the **ESP32-C6** microcontroller.
It does three main jobs:
1. **Measures Electricity**: Reads AC voltage and current on 3 separate phases (Phase A, B, and C) 1,000 times every second.
2. **Calculates Power**: Computes True RMS Voltage, RMS Current, Active Power (Watts), Reactive Power (VAR), Power Factor, Frequency (Hz), and cumulative Energy (kWh).
3. **Sends Data to Cloud**: Transmits readings to **AWS IoT Core** every 5 seconds. If the internet goes down, it safely logs readings to an external **16 Megabyte Flash chip** for up to **85 days**, and uploads them in paced chunks once the connection returns.

---

## 2. File Inventory: All 20 Files at a Glance

The project consists of **1 main Arduino sketch (`.ino`)**, **10 header files (`.h`)**, and **9 source files (`.cpp`)**.

```
EM26_Arduino/
│
├── EM26_Arduino.ino          <-- The "Boss" / Main program entry point (setup & loop)
├── Config.h                  <-- The "Blueprint" / All pin numbers, timings & memory maps
│
├── SystemWatchdog.h/.cpp     <-- The "Security Guard" / Prevents freezes & monitors RAM
├── AdcSampler.h/.cpp         <-- The "Eyes" / Reads analog voltage & current pins
├── PowerCalculator.h/.cpp    <-- The "Mathematician" / Calculates RMS, Watts & kWh
├── CalibrationManager.h/.cpp <-- The "Tuner" / Calibrates sensors for accurate readings
├── ExternalFlashManager.h/.cpp<-- The "Hard Drive" / Saves data to 16MB SPI Flash chip
├── WifiProvManager.h/.cpp    <-- The "Navigator" / Manages Wi-Fi, SoftAP & auto-reconnect
├── CloudProvisioning.h/.cpp  <-- The "Keymaster" / Claims device & gets AWS certificates
├── MqttManager.h/.cpp        <-- The "Messenger" / Sends telemetry & receives cloud commands
└── OtaManager.h/.cpp         <-- The "Mechanic" / Downloads firmware updates over the air
```

### File Responsibility Table

| Module / Files | Role in Plain English | Key Responsibilities |
| :--- | :--- | :--- |
| **`EM26_Arduino.ino`** | **Main Orchestrator** | Contains `setup()` and `loop()`. Starts all subsystems in order, controls timing, and handles Serial CLI commands. |
| **`Config.h`** | **Central Settings** | Defines hardware pins (`IO0`–`IO5`, `IO18`–`IO21`), flash memory sector addresses, packet formats, and data structures. |
| **`SystemWatchdog`**<br>(`.h` / `.cpp`) | **Watchdog & Memory Guard** | Feeds hardware watchdog timer (30s) so device resets if frozen. Monitors free RAM (heap) to prevent crashes. |
| **`AdcSampler`**<br>(`.h` / `.cpp`) | **Analog Signal Sampler** | Samples the 6 ADC pins (3 voltages + 3 currents) at 100 µs intervals with settling delays to avoid electrical crosstalk. |
| **`PowerCalculator`**<br>(`.h` / `.cpp`) | **3-Phase Math Engine** | Converts raw ADC waves into RMS Volts, RMS Amps, Watts, VAR, VA, Power Factor, and integrates kWh energy counters. |
| **`CalibrationManager`**<br>(`.h` / `.cpp`) | **Calibration Engine** | Calculates calibration factors so the meter matches high-precision reference meters. Handles 1-Phase & 3-Phase modes. |
| **`ExternalFlashManager`**<br>(`.h` / `.cpp`) | **16 MB Flash Driver** | Communicates with the GD25Q128 SPI NOR flash chip. Stores Wi-Fi creds, certs, calibration, and 15 MB offline telemetry queue. |
| **`WifiProvManager`**<br>(`.h` / `.cpp`) | **Wi-Fi & SoftAP Portal** | Runs SoftAP mode (`EM26-Setup`) for initial field setup. Connects to dual-band 2.4/5GHz Wi-Fi with non-blocking auto-reconnect. |
| **`CloudProvisioning`**<br>(`.h` / `.cpp`) | **HTTPS Cloud Claiming** | Sends Hardware ID (`00001360wem26`) via HTTPS to `api.360watts.com` and securely downloads AWS IoT certificates. |
| **`MqttManager`**<br>(`.h` / `.cpp`) | **AWS IoT MQTT Engine** | Connects to AWS IoT (Port 443 ALPN). Publishes telemetry (`^` format), handles remote commands, and syncs offline records. |
| **`OtaManager`**<br>(`.h` / `.cpp`) | **Over-The-Air Updater** | Downloads new firmware from HTTPS URLs, verifies SHA-256 checksums, and flashes partition safely without bricking. |

---

## 3. The 5-Layer Software Architecture

To keep the code clean and reliable, each file belongs to a specific "layer". Lower layers do the hardware work; upper layers handle cloud logic.

```
+--------------------------------------------------------------------------+
| LAYER 5: APPLICATION ORCHESTRATION                                       |
|   EM26_Arduino.ino  |  Config.h                                          |
+--------------------------------------------------------------------------+
| LAYER 4: CLOUD COMMUNICATION & UPDATES                                   |
|   CloudProvisioning  |  MqttManager  |  OtaManager                       |
+--------------------------------------------------------------------------+
| LAYER 3: NETWORKING & CAPTIVE PORTAL                                     |
|   WifiProvManager (SoftAP Web Server + Background Station Reconnect)     |
+--------------------------------------------------------------------------+
| LAYER 2: ELECTRICAL MATH & CALIBRATION                                   |
|   PowerCalculator  |  CalibrationManager                                 |
+--------------------------------------------------------------------------+
| LAYER 1: HARDWARE DRIVERS & SAFETY                                       |
|   AdcSampler (ADC1)  |  ExternalFlashManager (SPI)  |  SystemWatchdog    |
+--------------------------------------------------------------------------+
```

* **Rule of Clean Code**: Layer 1 and 2 don't know or care about Wi-Fi or MQTT. They only focus on accurate measurement and storage. This makes the code modular, easy to test, and bug-resistant.

---

## 4. How the Program Executes: Step-by-Step

When power is applied to the board, execution begins inside **`EM26_Arduino.ino`**.

### 4.1 The Boot Phase (`setup()`)

```
Power On / Reset
       |
       v
Step 1: Serial CLI @ 115,200 baud
       |
       v
Step 2: Start Watchdog (30s hardware protection)
       |
       v
Step 3: Initialize 16 MB External SPI Flash (GD25Q128)
       |
       v
Step 4: Initialize ADC Inputs & Load Calibration from Flash
       |
       v
Step 5: Check Wi-Fi & Calibration in Flash
       |
       +---> [Not Calibrated or No HWID?] ---> Start SoftAP Mode ('EM26-Setup')
       |                                       (Waits for user configuration)
       |
       +---> [Calibrated & Configured?]   ---> Connect to Wi-Fi Station
                                               (360Watts staging or permanent Wi-Fi)
                                                      |
                                                      v
Step 6: If Connected, Perform HTTPS Claim & Start AWS IoT MQTT (Port 443)
       |
       v
Step 7: Initialize Dual-Partition OTA Updater
       |
       v
Enter infinite loop()
```

---

### 4.2 The Normal Running Phase (`loop()`)

Inside `loop()`, the MCU never "sleeps" with blocking delays. Instead, it checks the clock (`millis()`) and performs 4 parallel tasks smoothly:

```
+-------------------------------------------------------------------------------+
|                             MAIN EXECUTION LOOP                               |
+-------------------------------------------------------------------------------+
  Task 1: Watchdog & Safety Check
          Feeds watchdog timer and checks free RAM every 5 seconds.
          If OTA update is downloading, temporarily suspends telemetry.
     |
     v
  Task 2: Network & Cloud Processing
          - If in SoftAP mode: handles web requests on http://192.168.4.1
          - If disconnected: retries Wi-Fi in background every 10 seconds.
          - If connected: calls MqttClient.update() to keep broker connection alive.
          - If offline records exist in flash: delivers them in paced chunks.
     |
     v
  Task 3: User Commands (Serial CLI)
          Reads incoming text from USB (e.g. 'status', 'read', 'rst', 'e-mem').
     |
     v
  Task 4: Measurement & Telemetry Logging (Every 100 ms & Every 5s / 60s)
          - Every 100 ms: Samples 3-phase waveforms and calculates V, I, W, VAR.
          - If Online: Publishes live reading to AWS MQTT every 5 seconds.
          - If Offline: Writes reading into 15 MB External Flash every 60 seconds.
     |
     +--> (Small 10ms yield to FreeRTOS, then repeats immediately)
```

---

## 5. Deep-Dive: How Each Core Feature Works

### 5.1 Accurate ADC Waveform Sampling (`AdcSampler.cpp`)
Electricity changes direction 50 times per second (50 Hz). A single snapshot is not enough; you must sample the continuous wave:
* **Interleaved Sampling**: For each phase, the code samples Voltage and Current together every **100 microseconds** ($10\,\text{kHz}$ sample rate).
* **Anti-Crosstalk Settling**: When switching ADC pins, internal capacitors hold charge. The code inserts a tiny settling delay (`MUX_SETTLE_DELAY_US = 100 µs`) and discards 2 dummy conversions so Phase A current never bleeds into Phase B voltage.
* **Burst Window**: Each burst lasts **100 ms**, which equals exactly 5 full 50 Hz cycles. This eliminates mathematical rounding errors (spectral leakage).

### 5.2 3-Phase Math Calculation (`PowerCalculator.cpp`)
From the sampled points, the mathematics engine calculates:
1. **RMS Voltage & Current**: Root-Mean-Square calculation ($\sqrt{\frac{1}{N}\sum x^2}$).
2. **Active Power ($P$, Watts)**: Real work being done ($\frac{1}{N}\sum (V \times I)$).
3. **Apparent Power ($S$, Volt-Amps)**: $V_{\text{RMS}} \times I_{\text{RMS}}$.
4. **Reactive Power ($Q$, VAR)**: Vector math: $\sqrt{S^2 - P^2}$.
5. **Power Factor ($\text{PF}$)**: Efficiency metric: $\frac{P}{S}$ (ranges from 0.00 to 1.00).
6. **Energy Accumulation ($\text{kWh}$)**: Integrates Watts over time and saves to external flash every 5 minutes and upon reboot.

### 5.3 15 MB Offline Storage & 95% Day-by-Day Rollover (`ExternalFlashManager.cpp`)
* **Size**: 15 MB = 3,840 sectors = **122,880 records**.
* **Duration**: At 1 record every 60 seconds, it holds **85.3 days** of continuous data.
* **Power-Fail Safe**: Each record is 128 bytes with a unique sequence number and a `deliveredMarker` byte. If power cuts off midway, no data is corrupted.
* **Automatic 95% Rollover**: When the memory gets 95% full (`116,736` records), it automatically erases the **oldest 1 day of data** (45 sectors = 1,440 records). This opens up space for Day 86, Day 87, etc., so the meter never stops recording!
* **Paced Reconnection Upload**: When the internet returns, sending 122,880 records at once would crash AWS IoT throttling. The meter sends **5 packets per chunk**, pauses **1 second**, and puts **40 ms** between packets. Once all records are acknowledged, it erases the offline sectors.

### 5.4 Wi-Fi Lifecycle: SoftAP $\to$ Staging Hotspot $\to$ Permanent Network (`WifiProvManager.cpp` & `MqttManager.cpp`)
1. **Uncalibrated State**: Device opens `EM26-Setup` access point. User inputs Hardware ID (e.g. `00001360wem26`) and calibration targets at `http://192.168.4.1`.
2. **Factory Staging**: Device connects automatically to temporary hotspot `360Watts` / `12345678` and registers with the 360watts cloud.
3. **Permanent Transition**: The backend sends `devices/<id>/data/wifi` with `1^NewSSID^NewPassword`. The meter saves the new Wi-Fi into flash, preserves the Hardware ID, and reboots permanently into the customer's network.

---

## 6. Serial Console CLI Command Guide

Connect a USB-C cable to your PC and open Serial Monitor at **115,200 baud**:

| Command | What it does |
| :--- | :--- |
| `status` | Prints system health, Wi-Fi status, IP, signal (dBm), Hardware ID, MQTT state, and offline queue size. |
| `read` | Prints a live table of V, I, Watts, VAR, PF, and Hz for all 3 phases. |
| `stream on` | Starts continuously printing real-time readings every measurement cycle. |
| `stream off` | Stops continuous printing. |
| `mqtt-status` | Displays AWS IoT broker connection status and topic paths. |
| `offline-clear`| Erases only the offline telemetry storage (15 MB) if you want to reset the queue. |
| `rst` | **Factory Reset**: Erases Wi-Fi and Cloud credentials, then reboots into SoftAP mode. Keeps calibration. |
| `e-mem` | **Full Chip Erase**: Completely wipes the entire 16 MB flash chip. |
| `ota <url>` | Manually triggers a firmware upgrade from an HTTPS `.bin` file URL. |

---

## 7. Summary for New Developers

If you want to modify this codebase in the future, follow these simple rules:
1. **Need to change pins or timers?** $\to$ Edit [Config.h](file:///c:/Users/jagath/Documents/Kaveon/EM26/EM26_Arduino/Config.h).
2. **Need to adjust measurement algorithms?** $\to$ Edit [PowerCalculator.cpp](file:///c:/Users/jagath/Documents/Kaveon/EM26/EM26_Arduino/PowerCalculator.cpp).
3. **Need to change MQTT topics or packet formatting?** $\to$ Edit [MqttManager.cpp](file:///c:/Users/jagath/Documents/Kaveon/EM26/EM26_Arduino/MqttManager.cpp).
4. **Need to adjust SoftAP setup web pages?** $\to$ Edit [WifiProvManager.cpp](file:///c:/Users/jagath/Documents/Kaveon/EM26/EM26_Arduino/WifiProvManager.cpp).
5. **Never allocate large buffers (>512 bytes) inside functions on the stack** $\to$ Mark them `static` or allocate dynamically to prevent ESP32 stack overflows.
