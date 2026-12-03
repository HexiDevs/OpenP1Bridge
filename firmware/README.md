# OpenP1Bridge Firmware (ESP-IDF)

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
│   └── main.c
├── partitions.csv              # 4 MB layout (classic ESP32)
├── partitions_8mb.csv          # 8 MB layout (ESP32-S3)
├── sdkconfig.defaults          # shared defaults
├── sdkconfig.defaults.esp32    # 4 MB flash + partitions.csv
├── sdkconfig.defaults.esp32s3  # 8 MB flash + partitions_8mb.csv
├── scripts/
│   ├── flash_client.py         # upload to the OpenOCD tunnel
│   └── debug.sh                # target-aware GDB launcher
└── README.md
```

## Targets

The target selects both the flash size and the partition table via
`sdkconfig.defaults.<target>`. Switching targets regenerates `sdkconfig`, so
always use `set-target` (not just a rebuild) when changing boards:

| Board          | Flash | Partition table      | Storage (LittleFS) |
| -------------- | ----- | -------------------- | ------------------ |
| ESP32-S3       | 8 MB  | `partitions_8mb.csv` | 1.5 MB             |
| ESP32 (classic)| 4 MB  | `partitions.csv`     | 1.4 MB             |

Both layouts use dual OTA app slots plus the LittleFS `storage` partition that
holds the web UI. The SvelteKit build is ~1.1 MB, so it fits the storage
partition on either board.

## Build & Flash

Make sure your ESP-IDF environment is exported (e.g. `. $HOME/esp/espidf/export.sh`),
then run from `firmware/`:

```bash
# Pick the board once (regenerates sdkconfig):
idf.py set-target esp32s3      # or: idf.py set-target esp32

idf.py build

# Flash. This auto-detects how the board is connected:
#   app      -> just the application
#   storage  -> just the LittleFS web assets
#   all      -> bootloader + partition table + app + storage
bash scripts/flash.sh app
```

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
