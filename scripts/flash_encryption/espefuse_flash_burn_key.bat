@echo off
title ***FLASH BURN KEY***DEVELOPED BY FOX IOT***
cls
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                     ***FLASH BURN KEY***                        =
echo       =                                                                 =
echo       ===================================================================
echo       =                                                                 =
echo       =                   ***DEVELOPED BY FOX IOT***                    =
echo       =                                                                 =
echo       ===================================================================
@echo.
cd../..
set /p comport=Porta serial: COM
set esptool_dir=tools\esptool
@echo.
"%esptool_dir%\espefuse.exe" --port "COM%comport%" burn_key flash_encryption key\key.bin
@echo.
pause
exit