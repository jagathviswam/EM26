# EM26 3-Phase Smart Energy Meter (ESP32-C6)

Organized project repository for **EM26 Hardware, Firmware v3.0.0, Security Certificates, and Technical Documentation**.

## Directory Structure

- `Docs/v3.0.0/` — Official **Firmware v3.0.0** Documentation (Orange & Green Theme):
  - [EM26_Provisioning_Manual_v3.0.0.pdf](Docs/v3.0.0/EM26_Provisioning_Manual_v3.0.0.pdf) — Field Engineer Provisioning & Commissioning Manual
  - [EM26_Backend_DevOps_Spec_v3.0.0.pdf](Docs/v3.0.0/EM26_Backend_DevOps_Spec_v3.0.0.pdf) — Backend & DevOps Integration Specification (APIs, MQTT Topics, Cadence, Offline Storage)
  - [EM26_Firmware_Engineering_Guide_v3.0.0.pdf](Docs/v3.0.0/EM26_Firmware_Engineering_Guide_v3.0.0.pdf) — Firmware Engineering & Architecture Guide
- `Docs/Legacy/` — Historical specifications, drafts, and v2.2.5 docs
- `Firmware/EM26_Arduino/` — Active **v3.0.0** ESP32-C6 Arduino firmware (`EM26_Arduino.ino` + 10 modules)
- `Firmware/Old_Programs/` — Archived legacy firmware releases (`v1`–`v2.8.4`)
- `Hardware/EM26_PCB/` — Altium Designer schematics & PCB layout (`EM26.PrjPcb`)
- `Hardware/Datasheets/` — Component datasheets (ESP32-C6, GD25Q128, ZMPT101B/K, HLK-PM03, MAX485, etc.)
- `Hardware/Footprints/` — Altium PCB footprints & schematic libraries
- `Hardware/3D_Step/` — 3D STEP CAD models
- `Hardware/Sample_Images/` — Reference screenshots
- `Security/Pem_Files/` — AWS IoT Root CA (`AmazonRootCA1.pem`), device certificate, and private key
