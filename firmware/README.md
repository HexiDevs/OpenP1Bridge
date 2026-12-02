# OpenP1Bridge Firmware (ESP-IDF)

ESP-IDF firmware for the OpenP1Bridge (ESP32-S3).

## Project Structure

```text
firmware/
├── CMakeLists.txt
├── main/
│   ├── CMakeLists.txt
│   └── main.c
├── sdkconfig
└── README.md
```

## Build & Flash

Make sure your ESP-IDF environment is exported (e.g. `. $HOME/esp/espidf/export.sh`), then run from `firmware/`:

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

Build artifacts (such as `build/firmware.bin` and `build/firmware.elf`) are written to `firmware/build/`.
