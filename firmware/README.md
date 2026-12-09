# OpenP1Bridge Firmware (ESP-IDF)

<p align="center">
  <img src="../photos/openp1bridge-thumbnail.png" alt="OpenP1Bridge — works with P1, HomeWizard, Home Assistant, SlimmeMeter and SolarEdge" width="100%">
</p>

ESP-IDF firmware for the OpenP1Bridge. The production board is an
ESP32-S3-WROOM-1 (8 MB flash), but the same application also builds for the
classic ESP32 (4 MB flash) used for development.

## Project Structure

```text
firmware/
├── CMakeLists.txt
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild
│   ├── main.c                 # app_main: boot sequence only
│   ├── app_config.h           # shared constants (name, version, paths)
│   ├── wifi.{c,h}             # STA connect + retry, status getters, soft-AP
│   ├── captive_portal.{c,h}   # DNS hijack + AP IP for the captive portal
│   ├── mdns_service.{c,h}     # mDNS advertisement
│   ├── storage.{c,h}          # NVS + LittleFS (web assets)
│   ├── led.{c,h}              # priority-based status LED service
│   ├── led_status.{c,h}       # Wi-Fi/P1/ESP-NOW state -> LED policy
│   ├── app_mode.{c,h}         # single bridge runtime mode
│   ├── boot_button.{c,h}      # BOOT button factory-reset trigger
│   ├── espnow_link.{c,h}      # ESP-NOW LR link, encryption + pairing
│   ├── espnow_packet.{c,h}    # versioned P1/pairing wire format
│   ├── espnow_forward.{c,h}   # meter-node P1 forwarder
│   ├── power_input.{c,h}      # USB-C vs P1 power-source detection (ADC GPIO 16)
│   ├── rs485.{c,h}            # RS485 service + per-packet hex logging
│   ├── settings.{c,h}         # NVS-backed settings + RAM pending patch
│   ├── status.{c,h}           # shared status payload + periodic WS push
│   ├── hardware.{c,h}         # static board facts for get_hardware
│   ├── p1/                    # P1 manager, source plugins, parsers, HTTP helper
│   │   ├── p1.{c,h}           # P1 manager: active reading + plugin registry
│   │   ├── p1_source.h        # P1 source plugin interface (p1_reading_t, sink)
│   │   ├── p1_dsmr.{c,h}      # DSMR telegram parser (host-testable)
│   │   ├── p1_http.{c,h}      # shared HTTP GET/POST→JSON helper for HTTP sources
│   │   ├── p1_source_local.c  # plugin: DSMR UART (RX GPIO 12)
│   │   ├── p1_source_esphome.c # plugin: ESPHome / slimmelezer over MQTT
│   │   ├── p1_source_homewizard.c # plugin: HomeWizard local REST API (v1/v2)
│   │   ├── p1_source_homeassistant.c # plugin: Home Assistant REST API
│   │   └── p1_source_espnow.c # plugin: ESP-NOW receiver (inverter node)
│   ├── mqtt/                  # bridge MQTT client (two-way: status out, control in)
│   │   ├── mqtt.{c,h}         # core: connect, dispatch, publish, activation
│   │   ├── mqtt_types.h       # mqtt_setter_t / mqtt_handler_t extension points
│   │   ├── mqtt_setters.c     # setter registry (published values)
│   │   ├── mqtt_handlers.c    # handler registry (subscribed commands)
│   │   ├── mqtt_discovery.c   # Home Assistant discovery from setter metadata
│   │   ├── handlers/          # one file per subscribed topic
│   │   │   └── handler_activated.c
│   │   └── setters/           # one file per published value
│   │       ├── setter_status.c
│   │       ├── setter_power.c
│   │       ├── setter_energy_import.c
│   │       ├── setter_energy_export.c
│   │       ├── setter_gas.c
│   │       └── setter_activated.c
│   ├── http_server.{c,h}      # static/gzip SPA server + /ws registration
│   ├── ota.{c,h}              # POST /api/ota: combined app+LittleFS upload
│   ├── websocket.{c,h}        # /ws endpoint, send + broadcast queue
│   ├── jsonrpc.{c,h}          # JSON-RPC 2.0 builders/parser (cJSON)
│   └── commands/
│       ├── commands.{c,h}     # command_ctx_t + dispatch + method table
│       ├── cmd_status.c
│       ├── cmd_settings.c
│       └── cmd_restart.c
├── partitions.csv              # 4 MB layout (classic ESP32)
├── partitions_8mb.csv          # 8 MB layout (ESP32-S3)
├── sdkconfig.defaults          # shared defaults
├── sdkconfig.defaults.esp32    # 4 MB flash + partitions.csv
├── sdkconfig.defaults.esp32s3  # 8 MB flash + partitions_8mb.csv
├── scripts/
│   ├── build_webapp.sh      # build + stage the webapp (run by idf.py build)
│   ├── make_ota_image.sh    # bundle app + LittleFS into one OTA image
│   ├── flash_client.py         # upload to the OpenOCD tunnel
│   └── debug.sh                # target-aware GDB launcher
└── README.md
```

## Targets

The target selects both the flash size and the partition table via
`sdkconfig.defaults.<target>`. Switching targets regenerates `sdkconfig`, so
always use `set-target` (not just a rebuild) when changing boards:

| Board           | Flash | Partition table      | Storage (LittleFS) |
| --------------- | ----- | -------------------- | ------------------ |
| ESP32-S3        | 8 MB  | `partitions_8mb.csv` | 1.5 MB             |
| ESP32 (classic) | 4 MB  | `partitions.csv`     | 1.4 MB             |

Both layouts use dual OTA app slots plus the LittleFS `storage` partition that
holds the web UI. The SvelteKit build is ~1.1 MB, so it fits the storage
partition on either board.

## Build & Flash

Make sure your ESP-IDF environment is exported (e.g. `. $HOME/esp/espidf/export.sh`),
then run from `firmware/`:

```bash
# Pick the board once (regenerates sdkconfig):
idf.py set-target esp32s3      # or: idf.py set-target esp32

# Builds the webapp into firmware/www and then the firmware image:
idf.py build

# Flash. This auto-detects how the board is connected:
#   app      -> just the application
#   storage  -> just the LittleFS web assets
#   all      -> bootloader + partition table + app + storage
bash scripts/flash.sh app
```

`idf.py build` also builds the SvelteKit webapp (via
`scripts/build_webapp.sh`) and stages it into `firmware/www` before the LittleFS
image is generated, so a plain build/flash always produces a complete, current
image. The webapp step is skipped when `firmware/www` is already newer than the
webapp sources.

### OTA updates

Every build also produces a single uploadable OTA image at
`build/openp1bridge-ota.bin` (see `scripts/make_ota_image.sh`). It bundles the
app image and the LittleFS web-asset image in one file:

```text
"OP1B" | u16 version | u16 reserved | u32 app_len | u32 fs_len | app | fs
```

Upload it from the web UI (Instellingen → OTA-update) or with curl:

```bash
curl --data-binary @build/openp1bridge-ota.bin http://<device-ip>/api/ota
```

The device writes the app to the inactive OTA slot first (rollback-safe), then
the filesystem to the `storage` partition, and only then switches the boot
partition and restarts. If the upload fails before that final step the current
firmware keeps running. The endpoint is `POST /api/ota` (see `main/ota.c`).

### CI and releases

GitHub Actions runs three workflows:

- `.github/workflows/ci.yml` — on pushes to `main`, pull requests and manual
  dispatches: builds the webapp, runs `svelte-check`, compiles the firmware for
  ESP32-S3 and ESP32, builds the merged factory image, and runs the DSMR host
  test.
- `.github/workflows/hardware.yml` — on PCB/enclosure changes and manual
  dispatches: exports the KiCad Gerbers, drill files and PCB STEP, then exports
  the SolidCraft enclosure STEP and separate base/cap 3MF print files. The
  Gerbers and drill files are packaged as a JLCPCB-ready zip.
- `.github/workflows/release.yml` — on tags matching `v*.*.*`: reuses both
  build workflows and publishes a GitHub release with the firmware and
  hardware assets.

Create a release by pushing a tag:

```bash
git tag -a v0.2.0 -m "OpenP1Bridge v0.2.0"
git push origin v0.2.0
```

In Zed, run the **Release: Tag & Push (prompts for version)** task. It opens a
terminal tab, asks for the version, validates the tag and working tree, then
creates and pushes the tag. Zed task templates do not have a native input field
yet; the task uses a terminal `read` prompt instead. The same helper can be run
directly:

```bash
bash scripts/release.sh --version v0.2.0 --dry-run
bash scripts/release.sh
```

The release assets are named with the tag, for example:

```text
OpenP1Bridge-v0.2.0-esp32s3-ota.bin         # upload via web UI / POST /api/ota
OpenP1Bridge-v0.2.0-esp32s3-factory.bin     # merged image, flash at 0x0
OpenP1Bridge-v0.2.0-esp32s3-firmware.bin    # app image only
OpenP1Bridge-v0.2.0-esp32s3-storage.bin     # LittleFS web-UI image only
OpenP1Bridge-v0.2.0-pcb-jlcpcb.zip          # Gerbers + drill for JLCPCB
OpenP1Bridge-v0.2.0-pcb.step                # KiCad board with components
OpenP1Bridge-v0.2.0-enclosure.step          # SolidCraft base + cap assembly
OpenP1Bridge-v0.2.0-enclosure-base.3mf      # printable base
OpenP1Bridge-v0.2.0-enclosure-cap.3mf       # printable cap
SHA256SUMS.txt
BUILD_INFO.txt
```

The tag version (without the leading `v`) is passed to the build as
`-DAPP_VERSION_STRING=…`, so `get_status`/the web UI report the same version as
the release. The release job needs `contents: write`, which is granted locally
in the workflow; if the repository restricts workflow permissions, enable
**Read and write permissions** under Settings → Actions → General.

The firmware CI job pulls the ~3.4 GB `espressif/idf` Docker image. The
hardware job pulls the ~1.45 GB `kicad/kicad:10.0.8-full` image. Both jobs free
unused runner disk space and retry the pull up to three times. If a run is
canceled while pulling an image, a newer run with the same ref may have
replaced it via the workflow concurrency rule; check the latest run.

Build caching is enabled for Bun packages, the ESP-IDF `ccache` directory, the
managed components and the SolidCraft CLI download, so subsequent runs reuse
downloaded packages and compiled objects. Docker images themselves are not
cached across GitHub-hosted runners because each job starts on a fresh VM; a
self-hosted runner with a persistent Docker cache is the way to avoid that pull
entirely.

### How flashing is routed

`scripts/flash.sh` supports two setups and picks one automatically:

- **OpenOCD tunnel** (the shared rig): if `127.0.0.1:4445` accepts a
  connection — i.e. a teammate is running `scripts/flash_receiver.py` — the
  image is uploaded over that tunnel with `scripts/flash_client.py`.
- **Directly attached board** (your own USB-serial): otherwise it flashes the
  local board with `idf.py`/`esptool`. Pass the serial port explicitly if
  auto-detection is ambiguous:

```bash
PORT=/dev/ttyUSB0 bash scripts/flash.sh all
```

Handy overrides: `FLASH_MODE=direct` (or `tunnel`) forces a path,
`FLASH_TUNNEL_HOST` / `FLASH_TUNNEL_PORT` change the tunnel endpoint. The
`storage` offset is resolved from the built partition table, so it is correct
for whichever target is active.

The equivalent editor tasks live in `.zed/tasks.json` (set target, build,
flash app, flash storage, build+flash all, debug, monitor).

### Monitoring serial output

`scripts/monitor.sh` mirrors the flash routing: it streams the shared-rig
serial tunnel if `127.0.0.1:5555` is reachable, otherwise it runs
`idf.py monitor` on the directly attached board.

```bash
bash scripts/monitor.sh            # auto-detect
bash scripts/monitor.sh local      # force the locally attached board
bash scripts/monitor.sh tunnel     # force the shared-rig tunnel
PORT=/dev/ttyUSB0 MONITOR_BAUD=115200 bash scripts/monitor.sh local
```

Overrides: `MONITOR_TUNNEL_HOST` / `MONITOR_TUNNEL_PORT` for the tunnel
endpoint, and `PORT` / `MONITOR_BAUD` for local monitoring.

Build artifacts (such as `build/firmware.bin` and `build/firmware.elf`) are
written to `firmware/build/`.

## WebSocket / JSON-RPC API

The HTTP server serves the Svelte web app and exposes a WebSocket endpoint at
`ws://<host>/ws`. Messages are JSON-RPC 2.0 (built with cJSON; see
`main/jsonrpc.c`).

```jsonc
// request
{"jsonrpc":"2.0","id":1,"method":"get_status","params":{}}
// success
{"jsonrpc":"2.0","id":1,"result":{"version":"0.1.0","uptime_ms":1234,
  "wifi":{"connected":true,"ssid":"…","ip":"…","rssi":-58},
  "led":{"brightness":30},
  "power_input":{"valid":true,"source":"usb_c",
                 "usb_present":true,"usb_voltage_mv":4958}}}
// error
{"jsonrpc":"2.0","id":1,"error":{"code":-32601,"message":"Method not found"}}
// unsolicited push (notification, no id)
{"jsonrpc":"2.0","method":"settings","params":{…}}
{"jsonrpc":"2.0","method":"status","params":{…}}
```

Besides `settings`, the firmware pushes a `status` notification to every
connected client every few seconds (and once to each client as it connects), so
the UI gets live uptime/RSSI without polling `get_status`. Both `get_status` and
the push are built by the single `status_snapshot()` helper in `main/status.c`.

| Method           | Params         | Result                                        |
| ---------------- | -------------- | --------------------------------------------- |
| `get_status`     | –              | version, uptime, Wi-Fi, LED, power input, P1 |
| `get_hardware`   | –              | chip, flash, framework, partitions, LittleFS, LED/P1 wiring |
| `get_settings`   | –              | `{active, pending, has_pending}`              |
| `set_settings`   | partial object | updated settings state + push                 |
| `wifi_scan`      | –              | `{networks:[{ssid,rssi,secure}]}`             |
| `get_p1_sources` | –              | `[{id,label}]` (source plugins)               |
| `discover_p1`    | –              | `[{name,host,ip,port,url,type}]` (mDNS: HomeWizard `_hwenergy._tcp`, Home Assistant `_home-assistant._tcp`; `url` is HA's advertised base URL) |
| `list_ha_entities` | –            | `{using_pending, entities:[{entity_id,name,unit,device_class}]}` (HA `sensor.*`; `using_pending` is true when the staged host/token were used) |
| `espnow_start_pairing` | –        | `{pairing:true}`                               |
| `espnow_clear_pairing` | –        | `{paired:false}`                               |
| `restart`        | –              | `{restarting:true}`                           |
| `unlock`         | `{pin}`        | `{unlocked:true}` or `{unlocked:false, reason, …}` |
| `locked`         | –              | `{locked, retry_s}` (`retry_s` -1 when a code may be tried, else seconds to wait) |
| `ping`           | –              | `{pong:true}` (liveness probe)                |
| `factory_reset`  | –              | `{reset:true}` (unlocked socket only; wipes all user data, reboots) |

`get_settings` redacts every secret key (`wifiPassword`, `apPassword`,
`mqttPassword`, `p1Token`, `espnowKey`, `pin`) to a boolean: `true` when a value
is stored, `false` otherwise. The value is never sent back over the socket;
`set_settings` still accepts the real strings to write them.

#### Passcode lock

An optional 4–6 digit passcode can gate the WebSocket UI. When enabled, every
connection starts unauthenticated: it receives no status/settings data and every
method except `unlock`, `locked` and `ping` is refused with
error code `-32001`. The passcode lives in the settings blob (`pin` +
`pinEnabled`) and is staged like every other setting, so a change only takes
effect after a restart; `get_settings` redacts it to a set/not-set boolean and
never exposes it. It is stored in plain text on purpose: the passcode only gates
the UI at runtime, the other stored credentials (Wi-Fi/MQTT/HA) are already
plain text in the same blob, and a 4–6 digit code cannot be protected by hashing
anyway. Five wrong attempts lock further tries out for one minute. On connect the
webapp asks `locked` once; `ping` carries the liveness heartbeat while the UI
sits on the login page, so the server no longer pushes a frame every few
seconds. `factory_reset` is only accepted on an authenticated socket, so a
locked device cannot be wiped remotely; hold the physical BOOT button for 10
seconds to recover a forgotten passcode.


Adding a command: drop a new `commands/cmd_<name>.c` defining a
`void cmd_<name>(command_ctx_t *)` and add one row to `k_commands[]` in
`commands/commands.c`.

### RS485 service

`main/rs485.c` drives the TD301D485H-E isolated RS485 module. It uses UART2 by
default and can be configured in `idf.py menuconfig` under
**OpenP1Bridge Configuration**:

| Option           | Default | Meaning                                      |
| ---------------- | ------- | -------------------------------------------- |
| `RS485_ENABLED`  | y (S3)  | Compile/start the service                    |
| `RS485_UART_PORT`| 2       | UART peripheral                              |
| `RS485_TX_GPIO`  | 10      | Module TXD input                             |
| `RS485_RX_GPIO`  | 11      | Module RXD output                            |
| `RS485_CON_GPIO` | 40      | Direction control (CON), active-low transmit |
| `RS485_BAUD`     | 9600    | Fallback speed while auto-baud waits         |
| `SUNSPEC_AUTOBAUD_TIMEOUT_MS` | 10000 | Wait per auto-baud attempt        |
| `SUNSPEC_REQUEST_TIMEOUT_MS` | 15000 | Inverter considered connected within this |

The module transmits when CON is low. The service idles in receive mode, drives
CON low around each write, waits for the UART to finish, and releases the bus
after a short delay. The SunSpec service measures the inverter's baud rate with
the UART auto-baud hardware, then starts the Modbus slave. Parity remains a
manual setting because the peripheral cannot detect it. With no SunSpec profile
active the line is left idle; nothing is transmitted.

> **Hardware note:** the checked-in PCB uses the `TD301D485H-A` symbol/footprint,
> which has no CON pin, and IO40 is unconnected in that netlist. The `-E`
> module needs its CON pin (pin 5) wired to GPIO40 (and ideally pulled up to
> 3.3 V) for the firmware to switch it between transmit and receive.

### Power input detection

The board senses USB-C presence through the D3/R10/R11 network: USB VBUS feeds
a 5.1k/5.1k divider on `USB_ADC` (GPIO16). With USB-C connected the ADC reads
roughly half of VBUS (~2.5 V); with only P1/external power the diode blocks the
P1 rail and the divider sits at 0 V.

`main/power_input.c` samples the ADC every 2 seconds, applies calibration and
hysteresis, and adds the result to the status payload:

```json
"power_input": {
  "valid": true,
  "source": "usb_c",
  "usb_present": true,
  "usb_voltage_mv": 4958
}
```

The divider is 1:1, so the firmware reports the reconstructed USB-C voltage
(`usb_voltage_mv`) as twice the measured ADC pin voltage. With USB-C connected
this is around 5000 mV; `source` is `usb_c`, `p1`, or `unknown`. Threshold and
hysteresis are Kconfig options (`POWER_INPUT_THRESHOLD_MV`, default 1000 mV at
the ADC pin; hysteresis 100 mV). The webapp shows the detected source on the
Status page, the Apparaten page and in the device detail dialog.

### Status LED

`main/led.c` is a small indicator service rather than a fixed animation. The
WS2812 strip is driven by an RMT task that renders the highest-priority status
published by other modules; `main/led_status.c` translates Wi-Fi and P1 state
into the default "health" status.

| State                     | Colour | Pattern          |
| ------------------------- | ------ | ---------------- |
| Boot / Wi-Fi connect      | blue   | blink            |
| Pairing                   | purple | breathe          |
| Pairing success           | green  | double blink, 3s |
| Fallback / AP mode        | amber  | blink            |
| P1 waiting for data       | amber  | blink            |
| P1 healthy                | green  | solid            |
| P1 stale                  | orange | breathe          |
| OTA upload                | cyan   | fast blink       |
| Error                     | red    | blink            |

The global `ledBrightness` setting scales every pattern and is previewed live
when changed from the web UI (it is persisted on restart like the other
settings).

Publishing a status from a module:

```c
led_status_set_color("mqtt", LED_PRIO_ALERT, 255, 0, 0,
                     LED_PATTERN_BLINK, 500);
led_status_clear("mqtt");
```

`led_status_set()` takes a full `led_style_t` (colour, pattern, period, duty)
and `led_status_set_for()` adds an automatic expiry. Priorities are defined in
`led.h`; higher values win and ties go to the newest status. Available patterns
are solid, blink, breathe, pulse, double-blink and rainbow. The current status
is also exposed in the `status` JSON payload as `led.state`, `led.pattern` and
`led.rgb`.

### ESP-NOW link (always on when paired)

The firmware has a single runtime mode: Wi-Fi, the web UI and ESP-NOW all run on
the same radio. A device with saved Wi-Fi credentials joins that network; a
device without credentials starts its setup/fallback access point. The dashboard
stays reachable in both cases, and HTTP P1 sources such as HomeWizard keep
working. There is no fixed meter/inverter assignment.

Both nodes run their configured P1 input and the ESP-NOW receiver at the same
time. The role is dynamic:

- The node with **fresh local P1 data** becomes the meter: it uses its local
  readings and transmits them to the peer.
- The node **without local P1 data** becomes the inverter: it accepts the
  peer's readings.
- If P1 moves to the other node, the roles swap automatically without
  re-pairing.
- If neither node has P1, both stay paired as inverters; the first one to
  receive a valid P1 reading becomes the meter.
- If both have P1, each keeps its own local reading (local wins) and ignores
  the peer's P1 data.

ESP-NOW is idle until a peer is paired. Once paired, the link is active
immediately after boot; there is no mode switch. Local P1 is considered stale
after `CONFIG_ESPNOW_ROLE_SWITCH_MS` (default 3 s), which is when the node
switches to the inverter role.

The `auto` P1 source uses the configured `p1Source` as its local input. This
means a node can poll **HomeWizard** (or Home Assistant/ESPHome) over Wi-Fi and
forward those readings over ESP-NOW to the other node. If the configured source
cannot start or has no data, the node stays in the inverter/receive role. A node
without Wi-Fi credentials continues to use the local DSMR UART.

Both nodes must use the same ESP-NOW radio mode. Standard ESP-NOW is the
default; enable the `espnowLr` setting on both nodes if long-range rates are
needed. ESP-NOW attaches to the active Wi-Fi/AP channel.

#### Pairing and clearing the pair

Pairing is explicit; the device no longer opens a pairing window automatically
on boot.

- Press **Koppelen** in the web UI. The BOOT button is reserved for factory
  reset and no longer starts pairing.
- A pairing window stays open for `CONFIG_ESPNOW_PAIR_TIMEOUT_SEC` (purple
  breathe).
- **Koppeling wissen** in the web UI removes the stored peer and key. Wi-Fi and
  the dashboard keep running.
- Successful pairing shows a green double-blink for 3 seconds.

Hold BOOT for `CONFIG_BUTTON_FACTORY_RESET_MS` (10 seconds by default) and
release to perform a full factory reset: all settings, credentials, the passcode
and the ESP-NOW pairing are erased, then the device reboots. The LED stays off
for the first 20% of the hold (2 seconds with the default), then blinks amber,
shifts to orange and then red while blinking faster, and shows a red
confirmation when the reset runs. Releasing early cancels it.

#### Pairing details

- One node generates a random 16-byte key and sends it in a pairing response;
  the peer confirms receipt. Both sides store the peer MAC and key in NVS and
  switch to encrypted unicast.
- Pairing uses unencrypted broadcast frames (the window is short). The normal
  P1 link is encrypted with the generated key.
- A node that is not a connected Wi-Fi station during pairing hops through
  channels 1–13 and locks onto the first channel that delivers a valid pairing
  frame. The discovered channel is stored in `espnowChannel`.
- If the router later changes channel, re-pair the nodes or configure the
  router to use a fixed channel.

#### Long range

Standard ESP-NOW is the default: normal 802.11b/g/n plus the driver's 1 Mbps
ESP-NOW rate. Set `espnowLr=true` on **both** nodes to enable Espressif's
`WIFI_PROTOCOL_LR` mode and the LR peer rate instead. The maximum TX power is
`CONFIG_ESPNOW_TX_POWER` (default 84 = 21 dBm). LR is an Espressif-only 802.11
mode; the AP interface stays on b/g/n so phones/laptops can still join the
fallback access point.

#### LED indication in link mode

| State | Colour | Pattern |
| ----- | ------ | ------- |
| Pairing window | purple | breathe |
| Pairing success | green | double blink, 3s |
| Meter: waiting for P1 | amber | blink |
| Meter: P1 stale | orange | breathe |
| Meter: last send OK | green | solid |
| Meter: send failing | orange | breathe |
| Inverter: waiting for P1 | amber | blink |
| Inverter: P1 fresh | green | solid |
| Inverter: P1 stale | orange | breathe |
| BOOT hold: warning (after 2 s) | amber | blink (0.8 s) |
| BOOT hold: getting closer | orange | blink (0.5 s) |
| BOOT hold: almost armed | red | blink (0.25 s) |
| BOOT hold: armed / reset running | red | double blink / solid |
| Fatal init error | red | blink |

When no peer is paired, the LED shows the normal Wi-Fi/P1 indication (amber while
connecting, amber in AP mode or while waiting for P1, green when healthy).
While paired, the ESP-NOW link indication above is used; the Wi-Fi connection
state is shown in the web UI.

#### Wire format

Only the parsed `p1_reading_t` is sent, never a raw DSMR telegram, so a packet
always fits in one ESP-NOW frame. `main/espnow_packet.c` defines a versioned,
CRC-protected 44-byte packet plus the pairing frames; the codec is host-testable
(`test/test_espnow_packet.c`).

The ESP-NOW receiver publishes a normal `p1_reading_t`, so the status, web UI,
LED, MQTT bridge and the SunSpec/Modbus output consume it unchanged, without
knowing whether the reading came from a wired meter or a remote node.

### P1 sources (plugins)

P1 data is acquired through a small plugin interface (`p1_source.h`). Every
source implements the same `p1_source_t` (`id`, `label`, `start`, `stop`) and
pushes a source-agnostic `p1_reading_t` to a sink; the manager (`p1.c`), the
`status` payload and the webapp never see anything source-specific. The active
source is the `p1Source` setting:

| `p1Source`      | Transport | Configuration                                                                                                  |
| --------------- | --------- | -------------------------------------------------------------------------------------------------------------- |
| `local`         | DSMR UART | RX GPIO 12, 115200 8N1 (no inversion), `baudRate`                                                              |
| `esphome`       | MQTT      | `mqttBroker`, `p1PowerTopic`, `p1GasTopic`, … (covers slimmelezer)                                             |
| `homewizard`    | HTTP      | `p1Host` → auto-detects via `GET /api`: v1 `GET /api/v1/data`, or v2 `POST /api/user` + `GET /api/measurement` |
| `homeassistant` | HTTP      | `p1Host`, `p1Token`, `p1PowerEntity`, `p1GasEntity`, … (each entity field is an array of entity IDs; its values are summed) |

The manager broadcasts a `p1` notification about once a second and includes the
latest reading in `get_status`. Each `p1` payload also carries two device-side
trend buffers as `[t_ms, value]` pairs (oldest first): `power_history` (last
~20 s, one sample per second) and `gas_history` (last ~10 min, one sample every
30 s, values relative to the start of the window so the chart rises from zero).

The reading itself includes per-phase values: `voltage_l1_v`, `voltage_l2_v`,
`voltage_l3_v`, `current_l1_a`, `current_l2_a` and `current_l3_a`. On a
single-phase meter the L2/L3 fields are 0.
Adding a source is one new `p1_source_*.c` file, one row in the registry in
`p1.c`, and one entry in the webapp's `p1SourceFields` map.

The DSMR parser (`p1_dsmr.c`) has no ESP-IDF dependencies and is unit-tested on
the host:

```bash
gcc -I main/p1 -I managed_components/espressif__cjson/cJSON \
    test/test_dsmr.c main/p1/p1_dsmr.c -o /tmp/test_dsmr && /tmp/test_dsmr
```

### SunSpec / Modbus meter output

On the RS485 port the bridge emulates a Modbus meter that an inverter polls.
Each supported inverter/brand is a *profile* under `main/sunspec/` (one file per
type) selected with the `sunspecType` setting; adding a profile is one new
`profile_*.c` file, one registry row in `sunspec.c` and one entry in the
webapp's `sunspecTypeFields` map.

| `sunspecType` | Emulation | Register map |
| ------------- | --------- | ------------ |
| `solaredge`   | SunSpec AC meter (Model 1 + 201/203) | `sunspec_model.c` |
| `growatt`     | Eastron SDM630 meter | `profile_growatt.c` (float32) |
| `generic`     | SunSpec AC meter (Model 1 + 201/203) | `sunspec_model.c` |
| `none`        | disabled (RS485 idle) | — |

The generic `modbus_slave.c` handles Modbus RTU framing (CRC16, FC3/FC4 reads,
FC6/FC16 writes accepted and ignored, standard exceptions) and serves whichever
register file the active profile exposes, so it is independent of the emulated
device. The SunSpec profiles build the chain `"SunS"` + Model 1 + Model 201/203
+ end marker from the latest `p1_reading_t`; the phase model follows
`sunspecPhases` (`auto` picks 201 for a single-phase meter and 203 when L2/L3
are present). The baud rate is measured with the UART auto-baud hardware when
`sunspecBaud` is `0` (automatic). The measured rate is only accepted after a
real Modbus frame with a valid CRC arrives; otherwise the firmware scans the
standard rates (9600, 19200, 38400, 57600, 115200, …). A non-zero
`sunspecBaud` selects a fixed rate. `sunspecParity` remains manual (default
`none`). The Modbus address is auto-detected when `sunspecId` is `0`; a value
from 1 to 247 selects a fixed address.

Every 250 ms the manager rebuilds the registers from the latest reading. If the
bridge is deactivated (`activated`) or the reading is older than `watchdogSec`,
it reports 0 W so the inverter cannot export (fail-safe). The `status` payload
carries a `sunspec` object (`state` = `running`/`waiting`/`disabled`/`p1Error`,
the detected baud/address and the age of the last inverter request). `running`
requires a recent request within `CONFIG_SUNSPEC_REQUEST_TIMEOUT_MS`.

The Modbus CRC and the SunSpec register layout are unit-tested on the host:

```bash
gcc -I main -I main/p1 -I main/sunspec \
    -I managed_components/espressif__cjson/cJSON \
    test/test_modbus.c main/sunspec/modbus_crc.c \
    main/sunspec/sunspec_model.c -o /tmp/test_modbus && /tmp/test_modbus
```

### MQTT bridge (two-way)

`main/mqtt/` is a small, two-way MQTT client that is independent of the P1
source plugins (the `esphome` source keeps its own client; both may point at the
same broker). It is opt-in: enable the **MQTT** toggle in the advanced settings
(`mqttEnabled`) and set a broker (`mqttBroker`, optionally `mqttUsername` /
`mqttPassword`). The topic prefix is `mqttBaseTopic` (default `p1bridge`).

Topics (under the configured base topic):

| Topic                       | Direction       | Payload                                          |
| --------------------------- | --------------- | ------------------------------------------------ |
| `<base>/status`             | out (retained)  | `running` / `disabled` / `p1Error`               |
| `<base>/power`              | out             | signed watts                                     |
| `<base>/energy_import`      | out             | kWh                                              |
| `<base>/energy_export`      | out             | kWh                                              |
| `<base>/gas`                | out             | m³                                               |
| `<base>/activated/state`    | out (retained)  | `true` / `false`                                 |
| `<base>/activated`          | in              | `true` / `false` (also `1`/`0`, `on`/`off`)      |

The device publishes a retained last-will `offline` on `<base>/status`, so a
broker or consumer can detect a dropped connection. `disabled` is reported while
the bridge is deactivated, `p1Error` when no valid P1 reading has arrived within
`watchdogSec`, and `running` otherwise. The separate SunSpec output reports its
own `waiting`/`running`/`p1Error` state in the `status.sunspec` object.

Bridge activation is runtime state (default on, not persisted). It is set by the
`<base>/activated` MQTT topic or by the web UI's power toggle through the
`set_activated` JSON-RPC command, and echoed on `<base>/activated/state` and in
the `status` payload.

When `mqttHomeAssistant` is on (default), the device also publishes retained
Home Assistant MQTT discovery messages on
`homeassistant/<component>/<node>/<object>/config`, derived entirely from the
setter metadata, so the entities (power, status, energy, gas and an activation
switch) appear automatically.

#### Extending it

The client is built from two registries, mirroring the P1 source plugins:

- **Setters** (`mqtt/setters/`) publish one value each and optionally declare
  its Home Assistant discovery metadata. A setter either polls (`read`) or is
  pushed to with `mqtt_set_double/bool/str("id", …)`; the core owns the topic,
  the payload format and the discovery message.
- **Handlers** (`mqtt/handlers/`) react to one subscribed topic suffix.

Adding a metric or a command is one new file plus one registry row in
`mqtt_setters.c` / `mqtt_handlers.c`; nothing else in the firmware needs to
change. `mqtt_get_status()` feeds the `mqtt` object in the `status` payload.

### Settings lifecycle

`set_settings` only stages a RAM **pending** patch; live behaviour does not
change. `restart` merges pending into the active set, writes it to NVS and then
reboots. On boot the active settings are applied: `name`/`hostname` (mDNS +
netif), `wifiSsid`/`wifiPassword`, `apMode` (soft-AP instead of station),
`ipMode`/`ipAddress` (static IP vs DHCP) and `ledBrightness`. If no Wi-Fi
network is configured (empty SSID), or the
station fails to connect **5** times, the firmware automatically starts a
fallback access point (SSID from `apSsid`, default `OpenP1Bridge-XXXX` where the
suffix is derived from the device MAC) so the device stays reachable. The AP
name (`apSsid`) and optional password (`apPassword`) are independent of the
station credentials and editable in the UI. This fallback is runtime-only: it is
not written to `apMode`, so the next boot tries the station again.

### Simple and advanced settings

The web UI shows a simplified settings page by default. Low-level options such
as ESP-NOW, MQTT, IP configuration, AP mode, watchdog tuning, SunSpec/Modbus
addressing and the ESPHome/Home Assistant P1 sources are hidden behind an
**advanced settings** gate.

- The toggle is under **Technische informatie**.
- Clicking it shows a short confirmation dialog; confirm to show the advanced
  sections.
- The state is stored in `localStorage`, so it survives reloads until you press
  **Vergrendelen**.
- This is a UI convenience only, not a security boundary: the JSON-RPC API
  remains reachable to anyone who can access the device.
- The advanced ESP-NOW section has **Koppelen** and **Koppeling wissen** buttons
  for pairing and clearing the stored peer.

Simple mode keeps the everyday settings visible: device name, hostname, Wi-Fi
network/password, P1 source (local DSMR or HomeWizard), bridge on/off, LED
brightness, OTA updates and restart.

### Captive portal

Whenever the soft AP is up (either because `apMode` is set or via the fallback
above), the device runs a captive portal. A small DNS server
(`captive_portal.c`) answers every A lookup with the AP address, so a joining
client believes it has connectivity and runs its OS connectivity probe. The
HTTP server intercepts the usual probe endpoints (`/generate_204`,
`/hotspot-detect.html`, `/connecttest.txt`, …) and any request whose `Host` is
not the device itself, replying with a `302` to `http://<ap-ip>/`. The OS then
shows its "sign in to network" sheet and opens the device's web UI
automatically. Requests to the device directly (by IP, hostname or
`<hostname>.local`) are served normally.

The browser client
lives in `webapp/src/lib/ws.ts` (`BridgeClient`) and is wired into
`webapp/src/lib/stores/bridge.svelte.ts`; it no longer stores settings in
localStorage.
