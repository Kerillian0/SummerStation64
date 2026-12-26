@echo off
setlocal

:: Builds, logs and pictures over the USB cable, with the N64 on and the menu
:: showing. Run it by itself for the list. The program is made by
:: "sh pc/n64usb/build.sh" in the dev container.

cd /d "%~dp0"
if not exist "tools\sc64\n64usb.exe" (
    echo tools\sc64\n64usb.exe was not found. Build it with: sh pc/n64usb/build.sh
    exit /b 1
)
"tools\sc64\n64usb.exe" %*
