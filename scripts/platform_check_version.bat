@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
@echo.
REM Enable delayed variable expansion
setlocal enabledelayedexpansion

REM Define the local files and their corresponding online URLs
cd..
set current_dir=%cd%
set "platformName=pioarduino"
set "platformLocalFile=%current_dir%\platformio.ini"
set "platformOnlineUrl=https://api.github.com/repos/pioarduino/platform-espressif32/releases/latest"
set "platformOnlineLink=https://github.com/pioarduino/platform-espressif32/releases"

REM Make an HTTP request with curl and filter only the line containing "browser_download_url"
for /f "tokens=*" %%A in ('curl -s %platformOnlineUrl% ^| findstr /i "browser_download_url"') do (
    for /f "tokens=7 delims=/" %%B in ("%%A") do (
        set "platformOnlineVersion=%%B"
    )
)

REM Remove unnecessary spaces from the extracted version
set "platformOnlineVersion=!platformOnlineVersion: =!"
set "platformOnlineVersion=!platformOnlineVersion:"=!"

REM Extract the line containing the platform URL from platformio.ini
for /f "tokens=*" %%A in ('findstr /i "platform =" "!platformLocalFile!"') do (
    for /f "tokens=7 delims=/" %%B in ("%%~A") do (
        set "platformlocalVersion=%%B"
    )
)

REM Remove unnecessary spaces from the extracted version
set "platformlocalVersion=!platformlocalVersion: =!"

REM Display the versions for comparison
echo 🔹 Platform: !platformName!
echo 🏠 Local Version: !platformlocalVersion!
echo 🌍 Online Version: !platformOnlineVersion!
echo 🔗 Online Link: !platformOnlineLink!

REM Compare the versions
if not "!platformlocalVersion!"=="!platformOnlineVersion!" (
    echo ⚠️ A new version is available online ⚠️
) else (
    echo ✅ Your local version is up to date.
)
echo.

pause
exit