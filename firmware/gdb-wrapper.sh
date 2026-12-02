#!/usr/bin/env bash

export IDF_PATH=$HOME/esp/espidf

. "$IDF_PATH/export.sh" >/dev/null 2>&1

exec xtensa-esp32s3-elf-gdb "$@"
