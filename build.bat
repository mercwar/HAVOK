@echo off
setlocal EnableExtensions
cd /d "%~dp0"

set "CURL_DIR=%~dp0curl"
if not exist "%CURL_DIR%\include\curl\curl.h" (
    for /d %%D in ("%~dp0curl\*") do (
        if exist "%%~fD\include\curl\curl.h" set "CURL_DIR=%%~fD"
    )
)

if not exist "%CURL_DIR%\include\curl\curl.h" (
    echo [ERROR] Missing "%CURL_DIR%\include\curl\curl.h"
    pause
    exit /b 1
)

if not exist "build" mkdir "build"

rc.exe /nologo /fo"build\havok.res" havok.rc
if errorlevel 1 (
    echo [ERROR] Resource compilation failed.
    pause
    exit /b 1
)

set "CURL_LIB=libcurl.lib"
if exist "%CURL_DIR%\lib\libcurl.dll.a" set "CURL_LIB=libcurl.dll.a"

set "CURL_DEFS="
if exist "%CURL_DIR%\lib\libcurl_a.lib" (
    set "CURL_LIB=libcurl_a.lib"
    set "CURL_DEFS=/DCURL_STATICLIB"
)

cl.exe /nologo /O2 /W3 %CURL_DEFS% /Fo"build\\" ^
  /I"%CURL_DIR%\include" ^
  main.c app_window.c app_ui.c starmap_3d.c starmap_node.c http_client.c json_codec.c "build\havok.res" ^
  /Fe:havok.exe ^
  /link /LIBPATH:"%CURL_DIR%\lib" %CURL_LIB% ws2_32.lib wldap32.lib crypt32.lib normaliz.lib user32.lib gdi32.lib comdlg32.lib shell32.lib

if errorlevel 1 (
    echo [ERROR] C compilation or linking failed.
    pause
    exit /b 1
)

if exist "%CURL_DIR%\bin\*.dll" (
    copy /Y "%CURL_DIR%\bin\*.dll" ".\" >nul
)

echo [OK] Build succeeded: havok.exe
endlocal
pause
