@echo off
title ***GENERATE FLASH ENCRYPTION KEY***DEVELOPED BY FOX IOT***
cls
@echo.
echo       =================================================================
echo       x                                                               x
echo       x             ***GENERATE FLASH ENCRYPTION KEY***               x
echo       x                                                               x
echo       =================================================================
echo       x                                                               x
echo       x                   ***DEVELOPED BY FOX IOT***                  x
echo       x                                                               x
echo       =================================================================
@echo.
cd ../..
set esptool_dir=tools\esptool
echo Generate Flash Encryption Key
if exist key\key.bin (
	echo key.bin exists, doesn't generate
) else (
    echo key.bin doesn't exist, generate
    mkdir key
    "%esptool_dir%\espsecure.exe" generate_flash_encryption_key key\key.bin
)
@echo.
pause
exit