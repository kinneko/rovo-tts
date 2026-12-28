#!/bin/sh
# ビルドして書き込む: tools/flash.sh [PORT]   (先に ESP-IDF の export.sh を読み込む)
# ATOM S3R は idf.py flash の再起動では書き込みモードに留まることがあるため、watchdog で再起動する
set -e
cd "$(dirname "$0")/.."
PORT=${1:-$(ls /dev/ttyACM* | head -n 1)}
idf.py build
cd build
esptool --chip esp32s3 -p "$PORT" -b 460800 --after watchdog-reset write-flash @flash_args
