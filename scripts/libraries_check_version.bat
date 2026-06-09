@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
@REM title ***LIBRARY CHECK VERSION***DEVELOPED BY FOX IOT***
@REM cls
@REM @echo.
@REM echo       ================================================================= 
@REM echo       x                                                               x
@REM echo       x                 ***LIBRARY CHECK VERSION***                   x
@REM echo       x                                                               x
@REM echo       =================================================================
@REM echo       x                                                               x
@REM echo       x                   ***DEVELOPED BY FOX IOT***                  x
@REM echo       x                                                               x
@REM echo       =================================================================
@echo.
REM Enable delayed variable expansion
setlocal enabledelayedexpansion

REM Initialize libCount
set libCount=0

REM Define the local files and their corresponding online URLs
cd..
set current_dir=%cd%
set "libs[%libCount%].name=Esp Modem"
set "libs[%libCount%].local=%current_dir%\components\esp_modem\idf_component.yml"
set "libs[%libCount%].online=https://raw.githubusercontent.com/espressif/esp-protocols/refs/heads/master/components/esp_modem/idf_component.yml"
set "libs[%libCount%].link=https://components.espressif.com/components/espressif/esp_modem"
set /a libCount+=1

set "libs[%libCount%].name=AsyncTCP"
set "libs[%libCount%].local=%current_dir%\lib\AsyncTCP\library.properties"
set "libs[%libCount%].online=https://raw.githubusercontent.com/ESP32Async/AsyncTCP/main/library.properties"
set "libs[%libCount%].link=https://github.com/ESP32Async/AsyncTCP"
set /a libCount+=1

set "libs[%libCount%].name=AsyncWebServer"
set "libs[%libCount%].local=%current_dir%\lib\ESPAsyncWebServer\library.properties"
set "libs[%libCount%].online=https://raw.githubusercontent.com/ESP32Async/ESPAsyncWebServer/main/library.properties"
set "libs[%libCount%].link=https://github.com/ESP32Async/ESPAsyncWebServer"
set /a libCount+=1

set "libs[%libCount%].name=WebSerial"
set "libs[%libCount%].local=%current_dir%\lib\MycilaWebSerial\library.properties"
set "libs[%libCount%].online=https://raw.githubusercontent.com/mathieucarbou/MycilaWebSerial/refs/heads/main/library.properties"
set "libs[%libCount%].link=https://github.com/mathieucarbou/MycilaWebSerial"

set "libs[%libCount%].name=ElegantOTA"
set "libs[%libCount%].local=%current_dir%\lib\ElegantOTA\library.properties"
set "libs[%libCount%].online=https://raw.githubusercontent.com/ayushsharma82/ElegantOTA/refs/heads/master/library.properties"
set "libs[%libCount%].link=https://github.com/ayushsharma82/ElegantOTA"

set /a libCount+=1

REM Calculate the last index
set /a lastIndex=libCount-1

REM Loop through each library
for /L %%I in (0,1,%lastIndex%) do (
    REM Validate the current index
    if defined libs[%%I].local (
        REM Get the local file and online URL for the current library
        set "localName=!libs[%%I].name!"
        set "localFile=!libs[%%I].local!"
        set "onlineURL=!libs[%%I].online!"
        set "onlineLink=!libs[%%I].link!"

        REM Check if the local file exists
        if exist "!localFile!" (
            REM Get the "version" fields from the local file
            for /f "tokens=*" %%A in ('type "!localFile!" ^| findstr /r "^version"') do (
                set "localVersion=%%A"
                @REM echo Local Version: !localVersion!
                set "localVersion=!localVersion:*version=!"
                REM Normalize versions (remove quotes and spaces)
                set "localVersion=!localVersion:~1!"
                set "localVersion=!localVersion:"=!"
                set "localVersion=!localVersion: =!"
            )
        ) else (
            echo ❌ Local file "!localFile!" not found.
        )

        REM Check if the online URL is valid
        if not "!onlineURL!"=="" (
            REM Get the "version" fields from the online file directly
            @REM for /f "tokens=*" %%B in ('curl --silent "!onlineURL!" ^| findstr /r "^version"') do (
            for /f "tokens=*" %%B in ('curl --silent "!onlineURL!" ^| findstr /v /r "^#" ^| findstr /r "^version"') do (
                set "onlineVersion=%%B"
                @REM echo Online Version: !onlineVersion!
                REM Check if the version contains ">="
                echo !onlineVersion! | find ">=" > nul
                if errorlevel 1 (
                    REM Update the variable only if no ">=" is present
                    set "finalOnlineVersion=!onlineVersion:*version=!"
                    REM Normalize versions (remove quotes and spaces)
                    set "finalOnlineVersion=!finalOnlineVersion:~1!"
                    set "finalOnlineVersion=!finalOnlineVersion:"=!"
                    set "finalOnlineVersion=!finalOnlineVersion: =!"
                )
            )

        ) else (
            echo ❌ Online URL not found for library index %%I.
        )

        REM Display the versions for comparison
        echo 🔹 Library: !localName!
        echo 🏠 Local Version: !localVersion!
        echo 🌍 Online Version: !finalOnlineVersion!
        echo 🔗 Online Link: !onlineLink!

        REM Compare the versions
        if not "!localVersion!"=="!finalOnlineVersion!" (
            echo ⚠️ A new version is available online for !localName! ⚠️
        ) else (
            echo ✅ Your local version of !localName! is up to date.
        )

        @REM REM Check if the library is a component
        @REM if "!libs[%%I].isComponent!"=="true" (
        @REM     echo isComponent: true
        @REM )

        echo.
    ) else (
        echo ❌ Library index %%I is not defined or invalid.
    )
)

pause
exit