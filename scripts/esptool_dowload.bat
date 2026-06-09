@echo off
title ***ESPTOOL DOWNLOAD***DEVELOPED BY FOX IOT***
cls
@echo.
echo       =================================================================
echo       x                                                               x
echo       x                    ***ESPTOOL DOWNLOAD***                     x
echo       x                                                               x
echo       =================================================================
echo       x                                                               x
echo       x                   ***DEVELOPED BY FOX IOT***                  x
echo       x                                                               x
echo       =================================================================
@echo.
@REM Set esptool version https://github.com/espressif/esptool
set esptool_version=v5.0.2
echo Esptool Version: %esptool_version%
cd ..
mkdir tools
cd tools
mkdir esptool
cd esptool
echo %esptool_version% > version.txt
cd ..
curl -LJO https://github.com/espressif/esptool/releases/download/%esptool_version%/esptool-%esptool_version%-windows-amd64.zip
"%ProgramFiles%\WinRAR\winrar.exe" x "%cd%\esptool-%esptool_version%-windows-amd64.zip"
del "esptool-%esptool_version%-windows-amd64.zip"
xcopy /s /i /e esptool-windows-amd64 esptool /y
rmdir /s /q "esptool-windows-amd64"
@echo.
pause
exit