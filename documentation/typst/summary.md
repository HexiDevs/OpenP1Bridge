# OpenP1Bridge — Technical Documentation Summary Against the Rubric

**Project analysed:** `/root/OpenP1Bridge-1`  
**Rubric:** `rubric_documentatie_technisch_ontwerp.md` (present in `/root/jaar1-user-interaction-verslag`, not in the project repository)  
**Revision analysed:** `0df5be5` (`v0.5.0`) plus 7 uncommitted webapp files in the working tree  
**Analysis date:** 2026-12-10  
**Report repository:** `/root/jaar1-user-interaction-verslag` (`main.typ`)

> **Important context:** the project itself is technically far along, but the formal report (`main.typ`) is still a 47-line skeleton: cover, empty table of contents, and bibliography. The existing `main.pdf` is a stale 19-page “Productverslag User Interaction” from 25 November 2026 about a different assignment, not the OpenP1Bridge technical design. The rubric assesses the report, so the source material is strong but the formal documentation is not yet submission-ready.

---

## 1. Executive summary

OpenP1Bridge is an ESP32-S3-based bridge between a Dutch P1/DSMR smart meter and a Modbus/SunSpec solar inverter. It reads the home’s actual grid import/export from the P1 port, normalises the measurement into a source-independent `p1_reading_t`, and emulates an energy meter on RS485 so the inverter can perform zero-export or export-limiting without an extra Modbus meter.

What is already realised:

- **Firmware:** ESP-IDF application for ESP32-S3 (8 MB) and classic ESP32 (4 MB), with Wi-Fi station/fallback AP, captive portal, mDNS, LittleFS web assets, dual OTA slots, rollback-safe combined OTA image, JSON-RPC over WebSocket, live logs, staged settings, PIN lock and factory reset.
- **P1 acquisition:** local DSMR UART, ESPHome/slimmelezer over MQTT, HomeWizard local REST API v1/v2, Home Assistant REST API, and ESP-NOW peer forwarding.
- **Inverter output:** SolarEdge SunSpec AC meter (Model 1 + 201/203), Growatt/Eastron SDM630 register emulation, generic SunSpec meter, Modbus RTU slave with CRC16, FC3/FC4 reads, FC6/FC16 writes accepted, auto-baud and automatic Modbus address.
- **Webapp:** SvelteKit PWA with dashboard, energy/gas charts, device discovery, settings, live logs, OTA upload, PIN login, Dutch source locale with English fallback.
- **Hardware:** KiCad 10 schematic/PCB, JLCPCB-ready Gerber/drill export flow, SolidCraft parametric enclosure (base + cap), 3MF/STEP release assets.
- **Process:** 121 commits, 8 pull requests, 5 release tags, CI for webapp and both firmware targets, host tests for DSMR, ESP-NOW packets and Modbus/SunSpec.

What is still missing for the rubric:

- The formal technical-design report body does not exist yet.
- Datasheets are referenced as URLs inside the KiCad schematic but are not collected, exported or cited in the report.
- The architecture diagram is the old MQTT/SolarEdge-centric project-plan drawing; it does not show the final web UI, multiple P1 sources, MQTT/HA discovery, SunSpec profiles or ESP-NOW.
- The activity diagram and sequence diagram are also from the earlier MQTT/SolarEdge design and are not embedded in the report.
- Code conventions are visible in the code but are not written down.
- There is no component overview table with design rationale; only the BOM, schematic and PCB files.
- The current `main.pdf` is not the current report.

**Rubric impact:** if the report were submitted exactly as it exists now, “Documentatie — Algemeen” would land at **Onvoldoende (4)** (cover/TOC exist, but the mandatory body and source criteria do not). For “Technische documentatie”, the result depends on what is submitted: **Onvoldoende (4)** if the existing project artefacts are counted as evidence, or **Slecht (2)** if the reviewer sees only the current report PDF because no designs are shown there. The underlying project evidence is strong enough to support **Voldoende (6)** and, with the actions in §11, **Goed (8)**. **Uitstekend (10)** is possible only if the report becomes detailed enough to rebuild the product from it.

---

## 2. Rubric verdict at a glance

| Rubric block | Weight | What exists in the repository | What is missing from the report | Current likely level |
|---|---:|---|---|---|
| **Documentatie — Algemeen** | 0 | Cover with title/author/student number/auto date, generated TOC, page-number footer, Typst theme, READMEs | Report body, numbered chapters, APA7 sources, figures/tables with captions, intro text under headings, current PDF | **Onvoldoende (4)** now |
| **Technische documentatie & gemaakte ontwerpen** | 0,3 | Product description, firmware manual, BOM, schematic, PCB, enclosure, diagrams, tests, PR rationale | Formal product/sensor/actuator sections, datasheets as sources, updated architecture diagram + description, formal algorithm section, code-conventions section, component overview, updated activity diagram | **Onvoldoende (4)** now; **Voldoende (6)** realistically reachable; **Goed (8)** achievable with the listed work |

The cover and theme are not the problem: the report currently has no chapters to assess. The project material is much stronger than the current report suggests. The “current likely level” for the technical block assumes the project artefacts (schematic, BOM, firmware README, diagrams) are at least available as evidence; if only the current PDF is assessed, the technical block would be **Slecht (2)** because no designs or schematics are visible in it.

---

## 3. Product overview

### 3.1 Problem and solution

Most Dutch homes already have a smart meter with a P1 port. Solar inverters that support export limiting often expect a Modbus energy meter to know how much power is flowing to or from the grid. Buying and installing a second meter is expensive and unnecessary if the P1 meter already measures the same thing.

OpenP1Bridge reuses the P1 meter:

1. The smart meter measures grid import/export and gas.
2. The ESP32 reads the P1 telegram (or an equivalent source such as HomeWizard or Home Assistant).
3. The firmware converts the reading into a SunSpec or SDM630 register file.
4. The inverter polls the bridge over RS485 as if it were a supported energy meter.
5. The inverter regulates its output based on the reported grid flow.

### 3.2 Main features

- **Local-first:** no cloud dependency for the core bridge function.
- **Multiple P1 sources:** wired DSMR, ESPHome/slimmelezer MQTT, HomeWizard REST, Home Assistant REST, and ESP-NOW forwarding from a second bridge node.
- **Multiple inverter profiles:** SolarEdge SunSpec, Growatt/Eastron SDM630, generic SunSpec, or disabled.
- **Web UI:** installable PWA with dashboard, energy flow, power/gas charts, device discovery, settings, logs, OTA and login.
- **Automation:** two-way MQTT bridge, Home Assistant MQTT discovery, retained status/last-will, remote activation/deactivation.
- **Wireless extension:** ESP-NOW long-range link with explicit pairing, encryption, channel scanning and dynamic meter/inverter role switching.
- **Safety:** watchdog-based fail-safe that reports 0 W when P1 data is stale or the bridge is deactivated.
- **Serviceability:** fallback access point + captive portal, mDNS, OTA updates, factory reset, live logs.

### 3.3 Scope and limitations

- The project focuses on **Dutch P1/DSMR meters** and **Modbus-compatible inverters**; other meters/inverters are future work.
- The board has **no onboard current/voltage sensor**; it relies on the external smart meter (or another P1 source).
- P1 data is only as fresh and accurate as the meter’s telegram (typically ~1 s or 10 s depending on the meter/source).
- The PCB revision in the repository uses the `TD301D485H-A` RS485 module, while the firmware expects the `-E` variant with a CON direction pin on GPIO40. This is documented as a hardware note but is still a real inconsistency (see §4.6).
- The buzzer footprint is present in the BOM but there is no buzzer driver in the firmware.
- The board’s checked-in DRC report is not clean: 30 violations (19 errors, 11 warnings) in the 14 November 2026 snapshot. CI treats DRC/ERC as non-blocking.

Evidence: `README.md`, `firmware/README.md`, `webapp/README.md`, `pcbdesign/README.md`.

---

## 4. Hardware, sensors and actuators

### 4.1 Board-level block diagram

```text
P1 smart meter ──DSMR UART──► level shifting/protection ──► ESP32-S3 (RX GPIO12)
USB-C 5 V ──protection──► AP2112K-3.3 ──► 3.3 V rail
ESP32-S3 ──UART2 TX GPIO10 / RX GPIO11 / CON GPIO40──► TD301D485H ──RS485 A/B──► inverter
ESP32-S3 ──GPIO48──► WS2812B-2020 status LED
ESP32-S3 ──buzzer net──► MLT-5020 buzzer (hardware present, firmware not implemented)
ESP32-S3 ──Wi-Fi──► web UI / MQTT / Home Assistant / ESP-NOW peer
```

### 4.2 Sensors and physical inputs

| Input | Physical device | Interface | Data / purpose | Firmware evidence |
|---|---|---|---|---|
| P1 / DSMR smart meter | External Dutch smart meter | UART RX GPIO12, 115200 8N1, non-inverted, 4 KB RX buffer | Power import/export, energy import/export, gas, per-phase voltage/current | `firmware/main/p1/p1_source_local.c`, `p1_dsmr.c` |
| USB-C presence | D3/R10/R11 divider on `USB_ADC` (GPIO16, ADC2 channel 5) | ADC, ~2.5 V with USB-C, 0 V on P1-only power | Detects USB-C vs P1 power source; reports reconstructed USB voltage (ADC × 2) | `firmware/main/power_input.c`, Kconfig `POWER_INPUT_*` |
| BOOT button | `BOOT1`, active-low switch on GPIO0 | GPIO | Hold 10 s to trigger full factory reset; LED warns during hold | `firmware/main/boot_button.c`, Kconfig `BUTTON_*` |
| Reset button | `RST1` | Hardware reset | Manual reset | Schematic/BOM |

There is **no onboard energy metering sensor**. This is an important design choice: the bridge is an interface/converter, not a meter. The P1 port is the primary sensor interface; the USB-C divider is a power-source sensor, not a power measurement.

### 4.3 Actuators and outputs

| Output | Physical device | Interface | Function | Status |
|---|---|---|---|---|
| Status LED | `WS2812B-2020` | GPIO48, RMT driver | Boot, Wi-Fi, P1 health, pairing, OTA, error patterns; brightness setting | Implemented (`led.c`, `led_status.c`) |
| RS485 / Modbus output | `TD301D485H-A` on PCB; firmware expects `-E` | UART2 TX10/RX11, CON40 | Emulates a meter so the inverter can regulate export; this is the primary control output | Implemented (`rs485.c`, `sunspect/…`), with hardware variant mismatch |
| Buzzer | `MLT-5020` | Buzzer net in schematic | Audible alarm/status | **Not implemented in firmware** |
| Inverter behaviour | External inverter | Modbus RTU over RS485 | The real-world actuation: the inverter changes its export based on the emulated meter | Implemented indirectly |

For the rubric, the LED and RS485 interface are well documented in the firmware README. The buzzer is a gap: it is in the BOM/schematic but not described as an actuator and not driven by software.

### 4.4 Key realised components

| Designator | Component | Function |
|---|---|---|
| U2 | `ESP32-S3-WROOM-1` (8 MB) | Main MCU, Wi-Fi/BLE, native USB, RMT/ADC/UART |
| U3 | `TD301D485H-A` isolated RS485 module | RS485 transceiver to inverter |
| U4 | `AP2112K-3.3` | 3.3 V LDO |
| D2 | `WS2812B-2020` | Addressable RGB status LED |
| BUZZER1 | `MLT-5020` | Magnetic buzzer (unused by firmware) |
| J1 | USB-C receptacle | 5 V power / USB data |
| J2 | `P1_Meter` 4-pin port | P1/DSMR input |
| RS485 | `WJ15EDGRC-3.81-3P` | RS485 A/B/GND terminal |
| CN1 | `SM04B-SRSS-TB` | Small wire-to-board connector |
| D1, D3 | `MBR120VLSFT1G` | Power path/protection |
| D4 | `B140` | Power path/protection |
| TV2 | `SMBJ5.0A-E3/52` | TVS protection |
| Q1, Q2 | `BSS138` | Level shifting |
| R4 | `120R` | RS485 termination |
| BOOT1, RST1 | Push buttons | Factory reset / reset |

The full machine-readable BOM is `pcbdesign/OpenP1Bridge/production/bom.csv`; the schematic and PCB are `OpenP1Bridge.kicad_sch` and `OpenP1Bridge.kicad_pcb`. The enclosure is `design/OpenP1Bridge.sc` (SolidCraft base + cap).

### 4.5 Datasheets: present as URLs, not as report sources

The KiCad schematic stores datasheet URLs in component properties for the major parts, including:

- ESP32-S3-WROOM-1: Espressif datasheet URL
- TD301D485H-A: LCSC part page `C2992416`
- WS2812B-2020: Adafruit datasheet PDF
- AP2112K-3.3: Diodes datasheet PDF
- BSS138: onsemi datasheet PDF
- MBR120VLSFT1G: LCSC datasheet PDF
- SMBJ5.0A: Vishay/LCSC page
- USB-C: USB Type-C specification ZIP
- MLT-5020: LCSC part page `C94598`
- Connectors: LCSC part pages

However:

- Many `Datasheet` fields in the schematic are empty (78 empty fields in the schematic text); passives mostly have no datasheet, which is normal, but the major-part links are not exported into the report.
- `Productverslag jaar1.bib` currently contains only the cover-image reference (`coverafbeelding`). No datasheets or standards are cited.
- The report has no in-text citations (APA7) yet.

Therefore the rubric bullet **“Datasheets zijn opgenomen als bron”** is **not met in the documentation**, even though the design files contain useful URLs.

### 4.6 Hardware risks and findings

1. **RS485 module mismatch:** the checked-in PCB uses `TD301D485H-A` (no CON pin) and IO40 is unconnected, but firmware drives CON on GPIO40 and expects the `-E` variant. The firmware README documents this, but the board revision and firmware assumptions do not match.
2. **Buzzer unused:** `MLT-5020` is in the BOM and schematic, but there is no driver or documented behaviour.
3. **DRC not clean:** `pcbdesign/OpenP1Bridge/OpenP1Bridge_drc_violations.json` reports 30 violations (19 errors, 11 warnings) from 2026-11-14: hole clearance, drill range, starved thermal, dangling vias, silk-edge/silk-over-copper and 2 unconnected items. The README says DRC/ERC are non-blocking CI artifacts until the board is clean.
4. **No hardware test report:** there is no documented bring-up, measurement, thermal, isolation or EMC test evidence.
5. **No collected datasheets:** the links exist, but the report cannot be rebuilt from a datasheet appendix yet.

---

## 5. System architecture

### 5.1 Firmware architecture

The firmware is a single ESP-IDF application with a boot sequence in `firmware/main/main.c`:

```text
log_buffer_init()
→ storage_init() / nvs_init() / settings_init()
→ pin_lock_init() / led_init() / boot_button_init() / led_status_start()
→ app_mode_set(APP_MODE_BRIDGE)
→ wifi_init() (station + fallback AP)
→ espnow_link_attach() / espnow_forward_start()
→ p1_init_source("auto")
→ start_web_stack():
     mdns_service_start()
     power_input_start()
     sunspec_start()
     websocket_init()
     http_server_start()
     status_push_start()
     p1_push_start()
     mqtt_start()
     log_push_start()
```

Important design characteristics:

- **Single runtime mode:** Wi-Fi, web UI and ESP-NOW all run on the same radio; there is no meter/inverter mode switch.
- **Dynamic ESP-NOW role:** the node with fresh local P1 data becomes the meter and forwards to the peer; the node without local P1 becomes the inverter. Roles swap automatically after `ESPNOW_ROLE_SWITCH_MS` (default 3 s).
- **Plugin registries:** P1 sources, SunSpec profiles, MQTT setters and MQTT handlers are registered in tables, so adding one is “one new file + one registry row”.
- **Staged settings:** `set_settings` writes a RAM pending patch; `restart` merges it into NVS and reboots. Live settings do not change until restart.
- **Rollback-safe OTA:** the combined `OP1B` image contains app + LittleFS. The app is written to the inactive OTA slot, the filesystem to `storage`, and only then is the boot partition switched.

Key modules:

| Area | Files / modules | Responsibility |
|---|---|---|
| Boot / mode | `main.c`, `app_mode.c` | Startup order, single bridge mode |
| Networking | `wifi.c`, `captive_portal.c`, `mdns_service.c` | STA/AP, captive portal, `openp1bridge.local` |
| P1 | `p1/p1.c`, `p1_source_*.c`, `p1_dsmr.c`, `p1_http.c` | Source plugins, DSMR parser, HTTP helper, trend buffers |
| Inverter output | `sunspec/…`, `rs485.c` | SunSpec register builder, Modbus slave, RS485 direction control |
| MQTT | `mqtt/…` | Two-way bridge, Home Assistant discovery, setters/handlers |
| ESP-NOW | `espnow_link.c`, `espnow_packet.c`, `espnow_forward.c` | Pairing, encryption, packet codec, forwarding |
| API / UI | `websocket.c`, `http_server.c`, `jsonrpc.c`, `commands/…` | JSON-RPC, static PWA, command dispatch |
| Status / UX | `status.c`, `led.c`, `led_status.c`, `log_buffer.c` | Status snapshots, LED policy, live logs |
| Storage / OTA | `storage.c`, `settings.c`, `ota.c` | LittleFS, NVS, combined OTA |
| Hardware facts | `hardware.c`, `power_input.c`, `boot_button.c`, `pin_lock.c` | `get_hardware`, USB-C detect, factory reset, PIN |

### 5.2 Web application architecture

- SvelteKit + `adapter-static`, built into `webapp/build`, precompressed and staged into `firmware/www`, then packed into LittleFS.
- `webapp/src/lib/ws.ts` implements the `BridgeClient`: JSON-RPC calls, server notifications, reconnect with exponential backoff.
- `webapp/src/lib/stores/bridge.svelte.ts` holds status, P1 readings, history, source plugins, SunSpec status, MQTT/ESP-NOW state.
- Routes: dashboard (`/`), devices (`/apparaten`), settings (`/instellingen`, `/instellingen/[setting]`), logs (`/instellingen/logs`), access code (`/instellingen/toegangscode`), login (`/login`).
- UI primitives: shadcn-svelte/bits-ui, Tailwind, LayerChart, Phosphor icons.
- PWA: `manifest.webmanifest`, service worker, icons.
- i18n: Wuchale, Dutch source locale, English catalog extracted but intentionally empty so untranslated entries fall back to Dutch.
- Settings metadata: `webapp/src/lib/settings.ts` uses `getSettings()` so labels/descriptions/placeholders/options are extractable by Wuchale.

### 5.3 Build, OTA and release pipeline

- `firmware/CMakeLists.txt`: ESP-IDF `MINIMAL_BUILD`, custom `ota_image` target.
- `firmware/main/CMakeLists.txt`: registers all sources, builds the webapp via `scripts/build_webapp.sh`, creates the LittleFS `storage` image.
- `idf.py build` produces `firmware.bin`, `storage.bin` and `openp1bridge-ota.bin`.
- CI (`.github/workflows/ci.yml`) builds webapp (`i18n:check`, `svelte-check`, build), stages it, builds firmware for ESP32-S3 and ESP32, and runs host DSMR + ESP-NOW tests.
- Hardware workflow exports KiCad Gerbers/drill/STEP and SolidCraft enclosure STEP/base/cap 3MF.
- Release workflow attaches firmware, PCB, enclosure and `SHA256SUMS.txt`/`BUILD_INFO.txt` to tagged releases.
- Tags present: `v0.1.0`, `v0.3.0`, `v0.4.0`, `v0.4.1`, `v0.5.0`; `v0.2.0` is missing.

### 5.4 Existing architecture diagrams and their currency

`documentation/architectoverview.excalidraw` is the project-plan architecture drawing. Its text labels are:

- RS485 / “Communicatie teruglevering instellen”
- Status-LED
- Alarmgeluid
- P1 meter / “Uitlezen van stroomlevering”
- “Status versturen via MQTT”
- “beheren op telefoon”
- zonnestralen / zonne-energie / stroom / meterkast
- MQTT topics: `p1bridge/power`, `p1bridge/activated`, `p1bridge/status`

This is the **old MQTT/SolarEdge-centric concept**. It does not show the final web UI, multiple P1 sources, Home Assistant discovery, ESP-NOW, SunSpec profiles or the settings/OTA architecture. It is also not embedded in the report and there is no evidence in the repository that it is the “goedgekeurd” project-plan version.

`documentation/activitydiagram.md` contains two Mermaid flowcharts:

1. Initialisation: Wi-Fi → MQTT → subscribe `p1bridge/activated` → init P1 UART + RS485.
2. Runtime loop: poll activation → read wired P1 → watchdog < 5 s → fail-safe 0 W → Modbus request from SolarEdge → send SunSpec → publish power/status.

`documentation/sequencediagram.md` shows P1 → ESP → SolarEdge → MQTT → phone.

These are useful concept-level diagrams, but they are **not the final program**: they omit ESP-NOW, the web UI, HomeWizard/HA/ESPHome sources, the SunSpec profile registry, OTA, settings lifecycle and much of the actual `app_main` flow.

---

## 6. Control algorithm and data

### 6.1 Data acquisition and normalisation

Every P1 source produces a `p1_reading_t` (`firmware/main/p1/p1_source.h`):

```c
typedef struct {
  bool valid;
  double power_w;              // + import, − export
  double energy_import_kwh;
  double energy_export_kwh;
  double gas_m3;
  double voltage_v, current_a; // L1
  double voltage_l2_v, voltage_l3_v;
  double current_l2_a, current_l3_a;
  char source[16];             // "local", "homewizard", "espnow", ...
  int64_t last_update_ms;
} p1_reading_t;
```

DSMR parsing (`p1_dsmr.c`) validates the CRC-16/ARC over the telegram, then maps OBIS fields:

| OBIS code | Meaning | Normalisation |
|---|---|---|
| `1-0:1.7.0` | Power import (kW) | `power_w += value * 1000` |
| `1-0:2.7.0` | Power export (kW) | `power_w -= value * 1000` |
| `1-0:1.8.1`, `1-0:1.8.2` | Imported energy (kWh) | summed |
| `1-0:2.8.1`, `1-0:2.8.2` | Exported energy (kWh) | summed |
| `0-1:24.2.1` | Gas (m³) | value from last parenthesis group (skip timestamp) |
| `1-0:32.7.0`, `52.7.0`, `72.7.0` | L1/L2/L3 voltage | V |
| `1-0:31.7.0`, `51.7.0`, `71.7.0` | L1/L2/L3 current | A |

Formula:

```text
power_w = (import_kW - export_kW) × 1000
energy_import_kwh = 1.8.1 + 1.8.2
energy_export_kwh = 2.8.1 + 2.8.2
```

### 6.2 Freshness and fail-safe

- `watchdogSec` default **5 s**.
- The P1 manager keeps the latest reading and two device-side histories:
  - `power_history`: last ~20 s, one sample per second.
  - `gas_history`: last ~10 min, one sample per 30 s, relative to the start of the window.
- `sunspec_poll_task` runs every **250 ms**.
- If the reading is invalid or older than `watchdogSec`, the SunSpec output reports **0 W** so the inverter cannot export.
- If the bridge is deactivated (`activated=false` via MQTT or web UI), the output also reports 0 W.
- SunSpec state is `disabled`, `p1Error`, `waiting` or `running`. `running` requires a recent inverter request within `SUNSPEC_REQUEST_TIMEOUT_MS` (default **15 s**).
- The LED switches from green to orange when P1 is older than `LED_P1_STALE_MS` (default **15 s**).

### 6.3 SunSpec / Modbus register generation

`sunspec_model.c` builds a standard SunSpec over Modbus chain:

```text
"SunS" marker (2 registers)
Model 1  (Common)      header 2 + body 65
Model 201/203 (Meter)  header 2 + body 105
End marker (2 registers: 0xFFFF, 0)
Total: 178 registers
```

- Model 201 is single-phase; Model 203 is three-phase wye. `sunspecPhases` can force `single`, `three`, or `auto`.
- Manufacturer/model = `OpenP1Bridge`; serial = `OPB` + MAC; device address = detected/fixed Modbus address.
- Scale factors: current/voltage **-1**, frequency **-2**, W/VA/VAR **0**, power factor **-3**, total Wh **0**.
- `raw = round(engineering × 10^(-SF))`, clamped to signed 16-bit.
- Active power is signed: negative means export.
- Energy accumulators are `acc32` in Wh (`kWh × 1000`).
- Frequency is reported as nominal **50 Hz** because DSMR does not provide it.
- Power factor is derived from `W / |W|` (or 1.0 when near zero).
- Three-phase phase-to-phase voltages are `V_phase × √3`.

For Growatt, `profile_growatt.c` emulates an Eastron SDM630 with 346 registers and 32-bit big-endian floats: per-phase V/A/W/VA/VAR/PF, average voltage/current, total power, frequency, import/export kWh and total energy.

### 6.4 Modbus RTU server

`modbus_slave.c`:

- CRC16 (poly `0xA001`, init `0xFFFF`).
- Accepts FC3 (read holding) and FC4 (read input), max 125 registers per read.
- Accepts FC6/FC16 writes and ignores them (echo response).
- Returns standard exception codes for bad quantity/address/function.
- Uses a 6 ms frame gap to detect end-of-frame.
- Auto address: if `sunspecId=0`, the first valid FC3/FC4 request address (1–247) is adopted.
- Auto baud: `rs485_detect_baudrate()` uses the ESP32-S3 UART auto-baud hardware, then `probe_modbus_frame()` confirms a real Modbus frame with valid CRC before locking. Candidates: measured value, 9600, 19200, 38400, 57600, 115200, 4800, 2400, 1200.
- Parity is manual (`none` default, `even` optional); the peripheral cannot detect parity.

### 6.5 Timing and defaults

| Parameter | Default | Meaning |
|---|---:|---|
| `watchdogSec` | 5 s | P1 stale threshold for fail-safe |
| `SUNSPEC_REQUEST_TIMEOUT_MS` | 15 s | Inverter considered connected within this window |
| `SUNSPEC_AUTOBAUD_TIMEOUT_MS` | 10 s | Wait per auto-baud attempt |
| `LED_P1_STALE_MS` | 15 s | LED changes to orange breathe |
| `ESPNOW_ROLE_SWITCH_MS` | 3 s | Local P1 stale → become inverter |
| `ESPNOW_TX_INTERVAL_MS` | 1 s | P1 heartbeat even without change |
| SunSpec poll | 250 ms | Rebuild register file from latest reading |
| Modbus frame gap | 6 ms | End-of-frame detection approximation |
| P1 push | ~1 s | WebSocket `p1` notification / status snapshot |

### 6.6 Other outputs

- **WebSocket JSON-RPC:** `get_status`, `get_hardware`, `get_settings`, `set_settings`, `wifi_scan`, `get_p1_sources`, `discover_p1`, `list_ha_entities`, `espnow_start_pairing`, `espnow_clear_pairing`, `restart`, `unlock`, `locked`, `ping`, `factory_reset`, `get_sunspec_types`.
- **MQTT:** `<base>/status` (retained, last-will `offline`), `<base>/power`, `<base>/energy_import`, `<base>/energy_export`, `<base>/gas`, `<base>/activated/state`, subscribe `<base>/activated`.
- **Home Assistant discovery:** retained `homeassistant/<component>/<node>/<object>/config` built from MQTT setter metadata.
- **ESP-NOW:** 44-byte CRC-protected versioned packet with parsed `p1_reading_t`, not raw DSMR; pairing frames and encrypted unicast after pairing.

---

## 7. Code structure and conventions

### 7.1 Firmware conventions observed

The code is consistent and readable, even though the conventions are not written down:

- `#pragma once` in every header.
- 2-space indentation, K&R-style braces.
- `snake_case` for functions and variables; `PascalCase` for types (`p1_reading_t`, `meter_profile_t`).
- File-static state prefixed `s_` (`s_active`, `s_lock`, `s_task`).
- Constants/tables prefixed `k_` (`k_profiles`, `k_commands`, `k_local`).
- Module-prefixed public functions (`p1_dsmr_parse`, `sunspec_start`, `modbus_slave_start`, `rs485_send`).
- `TAG` + `ESP_LOGI/W/E` logging.
- `esp_err_t` return codes; `bool` for parse/validation.
- Comments explain **why**, not just what (e.g. 4 KB P1 buffer, 3.5-character Modbus gap, fail-safe rationale).
- One file per command / profile / setter / handler, plus one registry row.
- Pure logic modules (`p1_dsmr.c`, `modbus_crc.c`, `sunspec_model.c`, `espnow_packet.c`) are ESP-IDF-free and host-testable.
- Tests use plain `assert`/`CHECK` macros with no framework dependency.

The gap for the rubric is that none of this is written in a **“Gebruikte codeconventies”** section. There is no `CONTRIBUTING.md`, `CODE_CONVENTIONS.md`, ADR folder or architecture-decision log.

### 7.2 Webapp conventions observed

- TypeScript interfaces in `src/lib/types.ts` mirror the JSON payloads.
- Svelte 5 components split by responsibility (`EnergyFlow`, `PowerChart`, `UsageChart`, `SettingsRow`, `DiscoveryList`, etc.).
- Shared UI primitives under `components/ui/…` (shadcn-svelte style).
- Stores under `lib/stores/` (`bridge`, `locale`, `theme`).
- JSON-RPC client isolated in `lib/ws.ts`; UI does not talk to the socket directly.
- Settings metadata centralised in `lib/settings.ts`; i18n extraction depends on it.
- Prettier/ESLint config present; `svelte-check` in CI.
- i18n source is Dutch; English is intentionally incomplete and falls back to Dutch.

### 7.3 Tests and CI coverage

| Test | What it covers | Run by CI? |
|---|---|---|
| `firmware/test/test_dsmr.c` | CRC, OBIS parsing, gas timestamp group, per-phase fields, stream framing | **Yes** |
| `firmware/test/test_espnow_packet.c` | P1 round-trip, corruption/length rejection, pairing frames | **Yes** |
| `firmware/test/test_modbus.c` | CRC, scaling/clamping, SunSpec layout, signed power, energy, end marker | **No** — exists and is documented, but not wired into CI |
| Webapp | `i18n:check`, `svelte-check`, production build | **Yes** |
| Firmware builds | ESP32-S3 and classic ESP32 | **Yes** |
| Hardware | KiCad Gerber/drill/STEP + SolidCraft export | Workflow exists; DRC/ERC non-blocking |

The missing Modbus CI step is worth fixing: it is a one-line addition and strengthens the “test/verification” story.

---

## 8. Existing documentation inventory

| Path | Content | Rubric relevance |
|---|---|---|
| `README.md` | Product pitch, why, how it works, device support, integrations, release assets | Product description; high-level architecture |
| `firmware/README.md` | Very detailed firmware manual: structure, targets, build/flash, OTA, JSON-RPC API, PIN lock, RS485, power input, LED, ESP-NOW, P1 sources, SunSpec/Modbus, MQTT, settings, captive portal | Strongest technical source; almost a code/algorithm chapter already |
| `webapp/README.md` | SvelteKit setup, Wuchale i18n, settings metadata | Web UI architecture |
| `pcbdesign/README.md` | KiCad/SolidCraft sources, release exports, local export commands, known LED STEP limitation | Hardware design/reproduction |
| `documentation/activitydiagram.md` | Two Mermaid flowcharts (init + runtime) | Activity diagram, but outdated |
| `documentation/sequencediagram.md` | Mermaid sequence diagram (P1/ESP/SolarEdge/MQTT/phone) | Sequence diagram, but outdated |
| `documentation/architectoverview.excalidraw` | Project-plan architecture with embedded PNG | Architecture diagram, but old/not described |
| `pcbdesign/OpenP1Bridge/…` | KiCad schematic, PCB, 2D view, DRC report, production BOM | Electrical design + component overview source |
| `design/OpenP1Bridge.sc` | SolidCraft enclosure (base + cap) | Mechanical design |
| `.github/workflows/*` | CI, hardware, release | Build/release architecture |
| `main.typ` / `main.pdf` | Report skeleton / stale old report | Formal deliverable (not ready) |

The formal report is the weak link. `main.typ` compiles to only 4 pages: cover, contents, and bibliography; there is no technical body yet.

---

## 9. Detailed rubric mapping

### 9.1 Documentatie — Algemeen

Legend: ✅ met · ◐ gedeeltelijk/te verifiëren · ✗ niet aanwezig · — nog niet van toepassing (geen body)

| Criterion | Status | Evidence / gap |
|---|---|---|
| **Voorblad met titel, naam auteur, studentnummer en datum (eventueel versienummer)** | ✅ | `main.typ` sets title “OpenP1Bridge Product documentatie”, author “Youri Oldenzeel”, details include student number `5807247`, study year, class, education, institution, attempt. Theme auto-fills date; version is optional. |
| **Correcte paginanummering in inhoudsopgave en in de tekst aanwezig** | ◐ | Theme footer shows page/total and `outline` generates TOC page numbers. Cannot verify until the body exists. |
| **Correct gebruik van genummerde hoofdstuktitels en (sub)paragraaftitels** | ◐ | Theme sets heading numbering (`1.`, `1.1`, …), but there are no headings yet. |
| **Correct gebruik van bronnen in tekst en in bronnenlijst (APA7)** | ✗ | `Productverslag jaar1.bib` contains only `coverafbeelding`; no in-text citations. Datasheets/standards are not cited. |
| Lay-out: alle hoofdstukken starten op een nieuwe pagina | ✗ | No chapters. Need explicit `#pagebreak()` before each chapter (the theme does not auto-break). |
| Hoofdstukken bevatten tekst (niet alleen afbeeldingen/tabellen/figuren) en figuren zijn benoemd in de tekst | ✗ | No chapters/figures yet. |
| Onder ieder titel (hoofdstuk en paragraaf) staat een inleidende tekst | ✗ | No headings yet. |
| **Nauwelijks taalfouten (spellingscontrole is gebruikt)** | — | No body to check. The project READMEs use English; the report is Dutch. Run a Dutch spellchecker. |
| Zinsconstructies zijn goed leesbaar en uitdrukkingen kloppen | — | No body to check. |
| **Zakelijk taalgebruik (geen “ik/wij/onze” buiten reflectie/voorwoord)** | — | No body to check. Avoid first person in technical chapters. |
| **Correcte inhoudsopgave** | ◐ | `contents-page()` uses `outline`; it is correct but empty until headings exist. |
| **Afbeeldingen, tabellen en figuren zijn genummerd en hebben een bijschrift** | ✗ | None in the report yet. Use Typst `figure` with `caption` and `numbering`. |
| **Document ingeleverd als pdf-bestand** | ✗ | `main.pdf` is a stale 19-page “Productverslag User Interaction” from 25 November 2026, not the current OpenP1Bridge report. Compile `main.typ` and submit the new PDF. |

**Conclusion for this block:** cover/theme are good, but the mandatory criteria for numbering and APA7 sources are not met, and there is no body. Current level: **Onvoldoende (4)**. This is fixable because the theme already supports numbering, TOC and page numbers.

### 9.2 Technische documentatie & gemaakte ontwerpen

| Criterion | Status | Evidence / gap |
|---|---|---|
| **Product is beschreven** | ◐ | `README.md` explains the problem, solution, flow and features; `firmware/README.md` adds detail. Still needs a formal “Product” chapter with scope, target user, requirements and limitations. |
| **Gebruikte sensor(en) is (zijn) beschreven** | ◐ | P1/DSMR input and USB-C ADC presence are documented in `firmware/README.md` and code. No formal sensor section, no DSMR standard citation, no measurement ranges/accuracy. |
| **Gebruikte actuator(en) is (zijn) beschreven** | ◐ | WS2812B LED and RS485 output are documented. Buzzer is present in hardware but not described/driven. The inverter’s export regulation is the real actuation and should be explained. |
| **Datasheets zijn opgenomen als bron** | ✗ | URLs exist in KiCad properties for major parts, but the report/bibliography contains none. Collect PDFs/links and cite them (APA7). |
| **Algoritme van aansturing is beschreven inclusief gebruikte data** | ◐ | `firmware/README.md` and code describe acquisition, fail-safe, SunSpec, Modbus, auto-baud/ID, MQTT. Needs a formal algorithm chapter with data table, formulas, timing and state machine. |
| **Goedgekeurd architectuurschema is opgenomen** | ◐ | `documentation/architectoverview.excalidraw` exists, but it is the old MQTT/SolarEdge concept, not embedded, and no approval record is visible. Include the approved project-plan version and a current final version. |
| Architectuurschema is beschreven | ✗ | Only labels exist; there is no explanatory text. |
| **Werking code is in hoofdlijnen uitgelegd** | ◐ | `firmware/README.md` is an excellent technical manual; PR #2/#4/#7 bodies add rationale. Needs to become a “Code” chapter with module responsibilities, data flow and extension points. |
| **Activiteitendiagram van het programma opgenomen** | ◐ | `documentation/activitydiagram.md` exists but is outdated (MQTT/SolarEdge only). It is not embedded in the report. |
| Gebruikte codeconventies zijn beschreven | ✗ | Conventions are visible in code but not documented. |
| Overzicht van gerealiseerde componenten (score criterion for Goed) | ◐ | BOM, schematic, PCB, 3D and enclosure exist; no readable overview table with rationale/function. |
| Aanvullende ontwerpen van gerealiseerde onderdelen (score criterion) | ✅ | KiCad schematic/PCB, 2D view, SolidCraft enclosure, activity/sequence diagrams. |
| Detail enough to rebuild the product (score criterion for Uitstekend) | ◐ | Build/flash/release docs are strong, but pinout, schematic explanation, BOM rationale, enclosure assembly, test evidence and failure modes are not consolidated. |

**Conclusion for this block:** the raw material supports a strong chapter, but the report currently has none of it. Current level: **Onvoldoende (4)**. With the existing material integrated and the diagrams updated, **Voldoende (6)** is realistic; **Goed (8)** is achievable by adding the component overview and all 8 criteria; **Uitstekend (10)** needs rebuild-level detail and all criteria.

---

## 10. GitHub history: what the commits and PRs reveal

### 10.1 Repository statistics

| Metric | Value |
|---|---|
| Commits analysed | 121 |
| First commit | 2026-11-12 (`fe974fd`, “first commit”) |
| Last commit | 2026-12-10 (`0df5be5`, “Fix ESP32 build without RS485 config”) |
| Contributors | yoldenzeel 51, dandanthedev 38, Youri-anet-a8 14, HexiDev 11, Youri 6, Danny 1 |
| Pull requests | 8 (all closed; most merged) |
| Issues | 0 |
| Tags | `v0.1.0`, `v0.3.0`, `v0.4.0`, `v0.4.1`, `v0.5.0` (`v0.2.0` absent) |
| Tracked non-generated files | 328 |
| Firmware C/H lines | ~11,068 |
| Webapp TS/Svelte/CSS lines | ~6,700 |
| Commit concentration | 96 of 121 commits in the last two weeks (W49–W50), ~79% |

### 10.2 Development timeline

| Week | Main work |
|---|---|
| 2026-W46 (12–15 Nov) | First commit, KiCad project structure, components/footprints, PCB layout, design rules, production BOM/netlist |
| 2026-W47 (18–19 Nov) | LCSC footprints/symbols, production file updates, PlatformIO/Wokwi experiment |
| 2026-W48 (24 Nov) | Activity/sequence/architecture diagrams and documentation iteration |
| 2026-W49 (2–6 Dec) | ESP-IDF scaffold, SvelteKit webapp, P1 source plugins, OTA + live logs, mDNS, captive portal, RS485/power-input detection, CI/release workflows, priority LED service, ESP-NOW link/pairing |
| 2026-W50 (7–10 Dec) | Two-way MQTT + HA discovery, PIN lock, UI updates, factory reset + login page, SunSpec auto-baud/auto-ID, hardware release assets, Wuchale i18n |

### 10.3 Pull requests and design rationale

| PR | Title | What it shows |
|---|---|---|
| #1 | `feat(firmware): migrate ESP32-S3 firmware scaffold to ESP-IDF` | Migration from PlatformIO/Wokwi to ESP-IDF; Wi-Fi, mDNS, HTTP, WS2812, Zed/clangd, remote flashing/debug |
| #2 | `feat: ESP-IDF rewrite with pluggable P1 sources, OTA updates and SvelteKit PWA` | The central architecture decision: plugin P1 sources, manager, host-tested DSMR parser, HTTP/WS/JSON-RPC, OTA, staged settings, SvelteKit PWA |
| #3 | `feat(firmware): priority-based status LED service` | LED arbitration engine, patterns, TTLs, live brightness, status payload |
| #4 | `feat(firmware): single-mode Wi-Fi + ESP-NOW bridge` | Collapsed mode switch; ESP-NOW always-on when paired; dynamic meter/inverter roles; pairing/unpair RPC; simple/advanced UI |
| #5 | `feat(mqtt): two-way MQTT bridge with extensible setters/handlers` | MQTT setters/handlers, HA discovery, retained status/LWT, activation; present in `main` via `43ee263` |
| #6 | `Feat/UI updates` | Splash, WS invalid-char fix, PIN lock, bottom info, minify, backwards-compat cleanup |
| #7 | `feat: BOOT factory reset, dedicated login page, and flatter UI` | Factory-reset behaviour + staged LED feedback, passcode lock, login route, UI flattening, font trimming, build verification |
| #8 | `Feat/UI updates` | Final UI merge to `main` |

The PR descriptions are valuable “design thinking” artefacts: especially #2, #4 and #7 contain checklists, rationale and verification evidence. They should be mined for the report, not just the commit titles.

### 10.4 Branches and workstreams

Branches present locally/remotely include:

- `feat/esp-idf`
- `feature/webapp`
- `feat/led-implementation`
- `feature/espnow`
- `feat/ui-updates`
- `feat/factory-reset-login`
- `feat/mqtt`
- `test/ch32v203` (separate hardware exploration, not merged into `main`)

This confirms parallel workstreams (hardware, firmware, web UI, connectivity, security) and a feature-branch/PR workflow.

### 10.5 What the history says about “our thinking”

Strong points:

- The team consistently used feature branches and PRs, with review-fix commits (`fix(review): address PR #6 review comments`).
- Commit messages often follow a useful convention: `feat(firmware): …`, `fix(lock): …`, `chore: …`, `perf: …`.
- PR bodies record **why** a design changed, not just what changed. Examples:
  - `8b0affa feat(firmware): add detached ESP-NOW long-range link`
  - `1d9d98d refactor(firmware): merge ESP-NOW into single bridge mode`
  - `43ee263 feat(mqtt): two-way MQTT bridge with extensible setters/handlers`
  - `dc23e19 Add SunSpec auto-baud and auto Modbus ID`
  - `e37dfa1 feat: add button factory reset and dedicated login page`
  - `8315c0e Add Wuchale i18n with Dutch source locale`
- The history shows a clear architectural evolution: PlatformIO → ESP-IDF; fixed MQTT/SolarEdge bridge → plugin P1 sources + SunSpec profile registry; separate modes → single bridge mode with dynamic ESP-NOW roles; manual UI → staged settings + PIN + OTA.

Weak points for traceability:

- Several commits are too vague to reconstruct intent: `fix`, `changes`, `mooi spul`, `basis omvormer`, `meer mooi spul;`, `conf`, `debug`.
- There are **no GitHub issues**, so there is no issue-based requirements/acceptance trail.
- There are no ADRs (architecture decision records) or `CHANGELOG.md`.
- The working tree currently has 7 uncommitted webapp files (`EnergyFlow.svelte`, `settings.ts`, `en.po`, `nl.po`, `+page.svelte`, `apparaten/+page.svelte`, `instellingen/+page.svelte`), so the on-disk UI/i18n state is slightly ahead of HEAD.
- ~79% of commits are in the final two weeks, which suggests an intense integration phase; this is worth acknowledging in the process/reflection section.

---

## 11. Prioritised action list

### P0 — required to reach “Voldoende” in the report

1. **Write the report body** with numbered chapters and an introductory paragraph under every heading.
2. **Add APA7 sources**: DSMR/P1 standard, ESP32-S3 datasheet, TD301D485H datasheet, WS2812B datasheet, AP2112K datasheet, Modbus/SunSpec specification, BSS138/MBR120/SMBJ5.0A datasheets, plus the project’s own repository/PRs where relevant. Cite them in the text.
3. **Include the approved architecture diagram** from the project plan, mark it as approved, and add a **current final architecture diagram** if the design changed.
4. **Describe the architecture** in text: P1 sources → manager → SunSpec builder → Modbus slave → inverter, plus web/MQTT/ESP-NOW side paths.
5. **Write the product, sensor and actuator sections** (including the fact that the P1 meter is the sensor and the RS485 output is the control path).
6. **Write the algorithm chapter** with the data table, formulas, fail-safe, auto-baud/ID and timing.
7. **Explain the code in outline**: boot sequence, modules, plugin registries, settings/OTA, webapp.
8. **Update and embed the activity diagram** so it matches the final program (web UI, multiple sources, SunSpec, ESP-NOW, OTA).
9. **Add the component overview table**: designator, part, function, interface, datasheet, rationale.
10. **Add figure/table numbering and captions**, and refer to every figure/table in the text.
11. **Compile the current `main.typ` to PDF** and remove/replace the stale `main.pdf`.
12. Verify TOC and page numbers after the body exists.

### P1 — required for “Goed”

- Add an explicit **“Gebruikte codeconventies”** section (naming, file layout, logging, error handling, registry pattern, host-testable modules, Svelte/TS conventions).
- Add a **test/verification chapter**: DSMR, ESP-NOW, Modbus, webapp checks, CI matrix, build targets, release assets, DRC status.
- Add a **risk/limitations section**: RS485 `-A` vs `-E` mismatch, buzzer unused, DRC violations, no onboard metering, P1 source accuracy/latency, Wi-Fi/ESP-NOW channel constraints, PIN plain-text rationale.
- Add a **build/reproduction section**: pinout table, flash/OTA steps, enclosure assembly, BOM alternatives, JLCPCB order files.
- Add **sequence diagrams** for startup, P1 acquisition, inverter poll, OTA, ESP-NOW pairing.
- Add the **Modbus host test to CI** (currently only DSMR and ESP-NOW are run).
- Add **figure references** and a source list for the diagrams.

### P2 — required for “Uitstekend”

- Add net-level explanation of the schematic (power paths, protection, level shifting, RS485 termination, P1 interface) and PCB layout considerations.
- Add enclosure assembly/print settings and mechanical fit notes.
- Add failure-mode analysis (stale P1, inverter silence, Wi-Fi loss, broker loss, ESP-NOW peer loss, OTA failure, factory reset).
- Add measured/verification evidence (bench measurements, inverter compatibility tests, range tests).
- Add a complete rebuild guide: exact BOM, pinout, flashing, provisioning, calibration, test procedure.
- Resolve or explicitly document every DRC/ERC violation.
- Add datasheet excerpts/links and calculations for critical values.

---

## 12. Suggested report structure mapped to the rubric

| Chapter | Content | Rubric coverage |
|---|---|---|
| 1. Inleiding | Problem, context, goal, scope, reading guide | Documentation general, product context |
| 2. Product | What OpenP1Bridge is, target user, requirements, features, limitations | Product is described |
| 3. Hardware en interfacing | Block diagram, P1 sensor, USB-C sense, LED, RS485, buzzer, BOM, datasheets | Sensors, actuators, datasheets, component overview |
| 4. Architectuur | Approved project-plan architecture, final architecture, module overview, data flow, web/MQTT/ESP-NOW | Architecture diagram + description |
| 5. Algoritme en data | P1 normalisation, fail-safe, SunSpec register map, Modbus, auto-baud/ID, timing | Algorithm + data |
| 6. Software en code | Boot sequence, module responsibilities, plugin registries, settings/OTA, webapp, code conventions | Code operation + conventions |
| 7. Realisatie | PCB, enclosure, build/flash, release pipeline, CI, component overview | Realised designs + components |
| 8. Test en verificatie | Host tests, CI, build targets, hardware checks, DRC/ERC, known issues | Verification / rebuild confidence |
| 9. Conclusie en aanbevelingen | Rubric reflection, limitations, next steps | Closing |
| Bronnen | APA7 bibliography | Sources |
| Bijlagen | Pinout, BOM, schematic, datasheets, code snippets, commit/PR overview, measurement data | Rebuild-level detail |

Practical Typst notes:

- Put `#pagebreak()` before every chapter.
- Use `#figure(..., caption: [...])` so figures/tables are numbered automatically.
- Use `@fig:...` / `@tbl:...` references in the text.
- Keep `main.typ` body in Dutch for consistency with the theme and rubric.
- Add a version/date line to the cover if desired (theme already auto-fills the date).

---

## 13. Evidence appendix

### 13.1 Key project files

| Purpose | Path |
|---|---|
| Product pitch | `README.md` |
| Firmware manual | `firmware/README.md` |
| Webapp manual | `webapp/README.md` |
| Hardware/release manual | `pcbdesign/README.md` |
| Architecture drawing | `documentation/architectoverview.excalidraw` |
| Activity diagram | `documentation/activitydiagram.md` |
| Sequence diagram | `documentation/sequencediagram.md` |
| P1 parser | `firmware/main/p1/p1_dsmr.c` |
| P1 source interface | `firmware/main/p1/p1_source.h` |
| SunSpec model | `firmware/main/sunspec/sunspec_model.c` |
| SunSpec manager | `firmware/main/sunspec/sunspec.c` |
| Modbus slave | `firmware/main/sunspec/modbus_slave.c` |
| RS485 driver | `firmware/main/rs485.c` |
| Settings | `firmware/main/settings.c` |
| WebSocket/JSON-RPC | `firmware/main/websocket.c`, `firmware/main/jsonrpc.c` |
| Webapp RPC client | `webapp/src/lib/ws.ts` |
| Webapp bridge store | `webapp/src/lib/stores/bridge.svelte.ts` |
| Schematic | `pcbdesign/OpenP1Bridge/OpenP1Bridge.kicad_sch` |
| PCB | `pcbdesign/OpenP1Bridge/OpenP1Bridge.kicad_pcb` |
| BOM | `pcbdesign/OpenP1Bridge/production/bom.csv` |
| Enclosure | `design/OpenP1Bridge.sc` |
| CI | `.github/workflows/ci.yml` |
| Hardware/release workflows | `.github/workflows/hardware.yml`, `release.yml` |
| Report skeleton | `/root/jaar1-user-interaction-verslag/main.typ` |
| Bibliography | `/root/jaar1-user-interaction-verslag/Productverslag jaar1.bib` |

### 13.2 Useful commands

```bash
# DSMR host test
cd firmware
gcc -I main/p1 -I managed_components/espressif__cjson/cJSON \
    test/test_dsmr.c main/p1/p1_dsmr.c -o /tmp/test_dsmr && /tmp/test_dsmr

# ESP-NOW packet host test
gcc -I main test/test_espnow_packet.c main/espnow_packet.c -lm \
    -o /tmp/test_espnow && /tmp/test_espnow

# Modbus/SunSpec host test (exists, but not in CI yet)
gcc -I main -I main/p1 -I main/sunspec \
    -I managed_components/espressif__cjson/cJSON \
    test/test_modbus.c main/sunspec/modbus_crc.c \
    main/sunspec/sunspec_model.c -o /tmp/test_modbus && /tmp/test_modbus

# Firmware build
idf.py set-target esp32s3
idf.py build

# Webapp checks
cd webapp
bun run i18n:check
bun run check
bun run build

# Current report compile
cd /root/jaar1-user-interaction-verslag
typst compile main.typ main.pdf
```


---

**Bottom line:** the engineering work is substantial and well structured, and the existing READMEs/PRs/code already contain most of the technical content the rubric asks for. The missing piece is the **formal, rubric-shaped report**: chapters, sources, updated diagrams, component overview, code conventions and a current PDF. Once that is written, the project can credibly move from the current “Onvoldoende (4) document” to **Voldoende (6)** and, with the P1/P2 work above, **Goed (8)**.
