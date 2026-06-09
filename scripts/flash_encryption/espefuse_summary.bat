@echo off
title ***ESPEFUSE SUMMARY***DEVELOPED BY FOX IOT***
cls
@echo.
echo       ===================================================================
echo       =                                                                 =
echo       =                    ***ESPEFUSE SUMMARY***                       =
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
"%esptool_dir%\espefuse.exe" --port "COM%comport%" summary
@echo.
pause
exit