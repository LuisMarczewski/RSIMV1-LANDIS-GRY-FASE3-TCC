@echo off
title ***ESP32 FIRMWARE***DEVELOPED BY FOX IOT***
cls
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                     ***ESP32 FIRMWARE***                        =
echo       =                                                                 =
echo       ===================================================================
echo       =                                                                 =
echo       =                   ***DEVELOPED BY FOX IOT***                    =
echo       =                                                                 =
echo       ===================================================================
@echo.
cd ../..
set /p comport=Porta serial: COM
set esptool_dir=tools\esptool
set device_chip=esp32
set device_baud=921600
set device_flash_mode=dio
set device_flash_freq=40m
set bootloader_offset=0x1000
set partition_offset=0x8000

:: Get offsets from partition CSV
set current_dir=%cd%
cd bin\partitions
for /f %%a in ('dir /b *.csv') do set partition_file=%%a
for /f "tokens=*" %%a in (%partition_file%) do (
  for /f "tokens=1-4 delims=," %%b in ("%%a") do (
      if %%b==otadata set ota_data_offset=%%e
      if %%b==app0 set firmware_offset=%%e
  )
)
cd../..
cd bin\bootloader
for /f %%a in ('dir /b *.bin') do set name_bootloader=%%a
cd../..
cd bin\boot_app0
for /f %%a in ('dir /b *.bin') do set name_boot_app0=%%a
cd../..
cd bin\partitions
for /f %%a in ('dir /b *.bin') do set name_partitions=%%a
cd../..
cd bin\firmware
for /f %%a in ('dir /b *.bin') do set name_firmware=%%a
cd../..
:loop
cls
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                  Firmware upload started...                     =
echo       =                                                                 =
echo       ===================================================================
@echo.
"%esptool_dir%\esptool.exe" --chip %device_chip% --port "COM%comport%" --baud %device_baud% --before default-reset --after hard-reset write-flash -z --flash-mode %device_flash_mode% --flash-freq %device_flash_freq% --flash-size detect %bootloader_offset% "%current_dir%\bin\bootloader\%name_bootloader%" %partition_offset% "%current_dir%\bin\partitions\%name_partitions%" %ota_data_offset% "%current_dir%\bin\boot_app0\%name_boot_app0%" %firmware_offset% "%current_dir%\bin\firmware\%name_firmware%"
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =             Firmware upload completed successfully!             =
echo       =                                                                 =
echo       ===================================================================
@echo.
choice /m "Do you want to flash another board using COM%comport%?"
if errorlevel 2 goto end
goto loop
:end
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                    Firmware Process finished!                   =
echo       =                                                                 =
echo       ===================================================================
@echo.
pause
exit