@echo off
@REM title ***CLEAR FULL BUILD***DEVELOPED BY FOX IOT***
@REM cls
@REM @echo.
@REM echo       ================================================================= 
@REM echo       x                                                               x
@REM echo       x                    ***CLEAR FULL BUILD***                     x 
@REM echo       x                                                               x
@REM echo       =================================================================
@REM echo       x                                                               x 
@REM echo       x                   ***DEVELOPED BY FOX IOT***                  x 
@REM echo       x                                                               x
@REM echo       =================================================================
@REM @echo.
set esp_target=esp32dev
cd ..
echo Remove Files
if exist .pio (
    rmdir /s /q .pio
	echo Removed .pio
)

if exist .vscode\c_cpp_properties.json (
    del .vscode\c_cpp_properties.json
    echo Removed c_cpp_properties.json
)

if exist .vscode\extensions.json (
    del .vscode\extensions.json
	echo Removed extensions.json
)

if exist .vscode\launch.json (
    del .vscode\launch.json
	echo Removed launch.json
)

if exist dependencies.lock (
    del dependencies.lock
	echo Removed dependencies.lock
)

@REM if exist sdkconfig.%esp_target% (
@REM     del sdkconfig.%esp_target%
@REM 	echo Removed sdkconfig.%esp_target%
@REM )

if exist sdkconfig.%esp_target%.old (
    del sdkconfig.%esp_target%.old
	echo Removed sdkconfig.%esp_target%.old
)
@echo.
pause
exit