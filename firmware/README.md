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

# Flash over the OpenOCD tunnel. "storage" is resolved from the built
# partition table, so the offset is correct for whichever target is active.
python3 scripts/flash_client.py 0x10000            # app
python3 scripts/flash_client.py storage build/storage.bin  # web UI (LittleFS)
```

The equivalent editor tasks live in `.zed/tasks.json` (set target, build,
flash, flash storage, build+flash all, debug, monitor).

Build artifacts (such as `build/firmware.bin` and `build/firmware.elf`) are
written to `firmware/build/`.
