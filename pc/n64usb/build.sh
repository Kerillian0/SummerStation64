#!/bin/sh
# Builds n64usb.exe (builds, logs and pictures over the USB cable) for Windows
# in the dev container: sh pc/n64usb/build.sh
# Needs the mingw-w64 cross-compiler (sudo apt-get install mingw-w64).
set -e
cd "$(dirname "$0")"
mkdir -p ../../tools/sc64
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -Werror -Wno-format-truncation -std=gnu11 -static -D__USE_MINGW_ANSI_STDIO=1 \
    main.c card.c ../ra_bridge/sc64_link.c -lsetupapi -o ../../tools/sc64/n64usb.exe
ls -l ../../tools/sc64/n64usb.exe
