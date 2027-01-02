@echo off
setlocal

:: Builds, logs and pictures over the USB cable, with the N64 on and the menu
:: showing; "build" works with the N64 off too. Run it by itself for the list.
:: The program is made by "sh pc/n64usb/build.sh" in the dev container.

cd /d "%~dp0"
if not exist "tools\sc64\n64usb.exe" (
    echo tools\sc64\n64usb.exe was not found. Build it with: sh pc/n64usb/build.sh
    exit /b 1
)
"tools\sc64\n64usb.exe" %*
if not "%errorlevel%"=="3" exit /b %errorlevel%

:: 3 = a build to send, but no menu to take it: write the card straight from
:: the PC instead. deploy-sd.bat has the N64 turned off first.
call "%~dp0deploy-sd.bat"
if errorlevel 1 exit /b 1
if /i "%~2"=="/d" "tools\sc64\n64usb.exe" log
