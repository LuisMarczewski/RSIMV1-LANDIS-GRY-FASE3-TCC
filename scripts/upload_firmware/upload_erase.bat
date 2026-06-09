@echo off
title ***ESP32 FLASH ERASE***DEVELOPED BY FOX IOT***
cls
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                    ***ESP32 FLASH ERASE***                      =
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
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                     Erase flash started...                      =
echo       =                                                                 =
echo       ===================================================================
@echo.
"%esptool_dir%\esptool.exe" --chip esp32 --port "COM%comport%" erase-flash
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                       Erase flash Completed!                    =
echo       =                                                                 =
echo       ===================================================================
@echo.
pause
exit