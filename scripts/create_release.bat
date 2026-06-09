@echo off
title ***RELEASE GENERATOR***DEVELOPED BY FOX IOT***
cls
@echo.
echo       =================================================================
echo       x                                                               x
echo       x                   ***RELEASE GENERATOR***                     x
echo       x                                                               x
echo       =================================================================
echo       x                                                               x
echo       x                   ***DEVELOPED BY FOX IOT***                  x
echo       x                                                               x
echo       =================================================================
@echo.
@REM Search last version in "app_defines.h"
cd ..
for /f "tokens=*" %%a in (%cd%\include\app_defines.h) do (
  for /f "tokens=1-3 delims= " %%b in ("%%a") do (
      if %%c==FIRMWARE_VERSION set firmware_version=%%d
  )
)
set firmware_version=v%firmware_version:"=%
echo Firmware Version: %firmware_version%
@REM =============================================================================================================

@REM Select options
:before_menu_config
@echo.
echo    * Open IDF nemuconfig !!!   (y/n)
set/p "Perm=-> "
if %Perm%==y goto menu_config
if %Perm%==Y goto menu_config
if %Perm%==n goto before_build_firmware
if %Perm%==N goto before_build_firmware
echo -- Letra Invalida.
goto before_menu_config
pause
exit

@REM Build new firmware version
:menu_config
"C:\Users\%username%\.platformio\penv\Scripts\platformio.exe" run --target menuconfig --environment esp32dev
@REM =============================================================================================================

@REM Select options
:before_build_firmware
@echo.
echo    * Start new build firmware!!!   (y/n)
set/p "Perm=-> "
if %Perm%==y goto build_firmware
if %Perm%==Y goto build_firmware
if %Perm%==n goto before_copy_files
if %Perm%==N goto before_copy_files
echo -- Letra Invalida.
goto before_build_firmware
pause
exit

@REM Build new firmware version
:build_firmware
"C:\Users\%username%\.platformio\penv\Scripts\platformio.exe" run
@REM =============================================================================================================

@REM Select options
:before_copy_files
@echo.
echo    * Create new release!!!   (y/n)
set/p "Perm=-> "
if %Perm%==y goto create_release_foders
if %Perm%==Y goto create_release_foders
if %Perm%==n goto end
if %Perm%==N goto end
echo -- Letra Invalida.
goto before_copy_files
pause
exit

@REM Create Release Folders
:create_release_foders
mkdir releases
cd releases
mkdir %firmware_version%
cd %firmware_version%
mkdir scripts tools bin
cd scripts
mkdir upload
cd ..
cd tools
mkdir esptool
cd ..
cd bin
@REM mkdir firmware bootloader boot_app0 partitions
mkdir firmware bootloader boot_app0 partitions
cd ../../..

@REM Select options
:before_flash_encryption_files
@echo.
echo    * Flash encryption files!!!   (y/n)
set/p "Perm=-> "
if %Perm%==y goto flash_encryption_files
if %Perm%==Y goto flash_encryption_files
if %Perm%==n goto copy_files
if %Perm%==N goto copy_files
echo -- Letra Invalida.
goto before_flash_encryption_files
pause
exit

@REM Flash Encryption files binary
:flash_encryption_files
set bootloader_offset=0x1000
set partition_offset=0x8000
cd partitions
for /f %%a in ('dir /b *.csv') do set partition_file=%%a
for /f "tokens=*" %%a in (%partition_file%) do (
  for /f "tokens=1-4 delims=," %%b in ("%%a") do (
      if %%b==otadata set ota_data_offset=%%e
      if %%b==app0 set firmware_offset=%%e
  )
)
cd..
echo    Encrypting file bootloader.bin
"tools\esptool\espsecure.exe" encrypt_flash_data --keyfile key\key.bin --address %bootloader_offset% --output "releases\%firmware_version%\bin\bootloader\bootloader_encrypted.bin" ".pio\build\esp32dev\bootloader.bin"
echo    Encrypting file boot_app0.bin
"tools\esptool\espsecure.exe" encrypt_flash_data --keyfile key\key.bin --address %ota_data_offset% --output "releases\%firmware_version%\bin\boot_app0\boot_app0_encrypted.bin" "C:\Users\%username%\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin"
echo    Encrypting file partitions.bin
"tools\esptool\espsecure.exe" encrypt_flash_data --keyfile key\key.bin --address %partition_offset% --output "releases\%firmware_version%\bin\partitions\partitions_encrypted.bin" ".pio\build\esp32dev\partitions.bin"
echo    Encrypting file firmware.bin
"tools\esptool\espsecure.exe" encrypt_flash_data --keyfile key\key.bin --address %firmware_offset% --output "releases\%firmware_version%\bin\firmware\firmware_encrypted.bin" ".pio\build\esp32dev\firmware.bin"

@REM Create dirs encryption
cd "releases\%firmware_version%"
mkdir key
cd scripts
mkdir encryption
cd ../../..
@REM Copy files encryption
echo    Copying file espefuse.exe
copy "tools\esptool\espefuse.exe" "releases\%firmware_version%\tools\esptool"
echo    Copying file key.bin
copy "key\key.bin" "releases\%firmware_version%\key"
echo    Copying file espefuse_summary.bat
copy "scripts\flash_encryption\espefuse_summary.bat" "releases\%firmware_version%\scripts\encryption"
echo    Copying file espefuse_flash_burn_key.bat
copy "scripts\flash_encryption\espefuse_flash_burn_key.bat" "releases\%firmware_version%\scripts\encryption"
echo    Copying file espefuse_write_protect_efuse.bat
copy "scripts\flash_encryption\espefuse_write_protect_efuse.bat" "releases\%firmware_version%\scripts\encryption"
goto copy_othe_files

@REM Copy files binary build
:copy_files
echo    Copying file bootloader.bin
copy ".pio\build\esp32dev\bootloader.bin" "releases\%firmware_version%\bin\bootloader"
echo    Copying file boot_app0.bin
copy "C:\Users\%username%\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin" "releases\%firmware_version%\bin\boot_app0"
echo    Copying file partitions.bin
copy ".pio\build\esp32dev\partitions.bin" "releases\%firmware_version%\bin\partitions"
echo    Copying file firmware.bin
copy ".pio\build\esp32dev\firmware.bin" "releases\%firmware_version%\bin\firmware"

@REM Copy partitions.csv and esptool 
:copy_othe_files
echo    Copying file partitions.csv
copy "partitions\partitions.csv" "releases\%firmware_version%\bin\partitions\partitions.csv"
echo    Copying file version.txt
copy "tools\esptool\version.txt" "releases\%firmware_version%\tools\esptool"
echo    Copying file esptool.exe
copy "tools\esptool\esptool.exe" "releases\%firmware_version%\tools\esptool"
echo    Copying file upload_erase.bat
copy "scripts\upload_firmware\upload_erase.bat" "releases\%firmware_version%\scripts\upload"
echo    Copying file upload_firmware.bat
copy "scripts\upload_firmware\upload_firmware.bat" "releases\%firmware_version%\scripts\upload"

@REM Copy files docs
@REM xcopy /s /i /e docs\api releases\%firmware_version%\docs\api /y
@REM xcopy /s /i /e docs\schematic releases\%firmware_version%\docs\schematic /y
@REM xcopy /s /i /e docs\mqtt releases\%firmware_version%\docs\mqtt /y
@REM =============================================================================================================

@REM Zip files
@REM cd releases\%firmware_version%
@REM echo Zipping...
@REM "%ProgramFiles%\WinRAR\Rar.exe" a -r %firmware_version%.rar
@REM =============================================================================================================

@echo.
echo       =================================================================
echo       x                                                               x
echo       x                       Release completed!                      x 
echo       x                                                               x
echo       ================================================================= 
@echo.
pause
exit
:end
@echo.
echo       =================================================================
echo       x                                                               x
echo       x                      Release canceled!                        x
echo       x                                                               x
echo       =================================================================
@echo.
pause
exit