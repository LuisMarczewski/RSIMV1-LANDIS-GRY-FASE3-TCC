@echo off
title ***WRITE PROTECT EFUSE***DEVELOPED BY FOX IOT***
cls
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                  ***WRITE PROTECT EFUSE***                      =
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
"%esptool_dir%\espefuse.exe" --port "COM%comport%" write_protect_efuse FLASH_CRYPT_CNT
@echo.
pause
exit