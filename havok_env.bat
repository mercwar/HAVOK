
@echo off
set "HAVOK_HOME={{INSTALL_DIR}}"
set "PATH=%HAVOK_HOME%;%PATH%"
doskey havok="{{EXE_PATH}}" $*
echo [HAVOK] Environment initialized: %HAVOK_HOME%
