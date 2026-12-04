@echo off
setlocal EnableExtensions
cd /d "%~dp0"

if not exist "havok.exe" (
    echo [ERROR] Build havok.exe first using build.bat!
    pause
    exit /b 1
)

if not exist "build" mkdir "build"

rc.exe /nologo /fo"build\installer.res" installer.rc
if errorlevel 1 (
    echo [ERROR] Installer resource packing failed.
    pause
    exit /b 1
)

cl.exe /nologo /O2 /MT /W3 /Fo"build\\" ^
  installer.c "build\installer.res" ^
  /Fe:setup.exe ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTUAC:"level='requireAdministrator' uiAccess='false'" user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib

if errorlevel 1 (
    echo [ERROR] Installer compilation failed.
    pause
    exit /b 1
)

echo [OK] Installer created: setup.exe
endlocal
pause
