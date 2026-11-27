@echo off
setlocal

set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
    echo [ERROR] Visual Studio 2022 vcvars64.bat not found at: %VCVARS%
    exit /b 1
)

call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

if not exist build mkdir build

echo Compiling version resource...
rc /nologo /fo build\resource.res src\resource.rc
if errorlevel 1 (
    echo [ERROR] Resource compilation failed!
    exit /b 1
)

echo Building WinDiskWatch.exe v0.1 (Release x64, static CRT, native Win32)...
cl /nologo /std:c++20 /O2 /GL /MT /W4 /EHsc /DUNICODE /D_UNICODE /DNOMINMAX /utf-8 ^
    /Fo:build\ ^
    src\main.cpp src\i18n.cpp src\config.cpp src\monitor.cpp src\logger.cpp src\ui.cpp ^
    build\resource.res ^
    /Fe:WinDiskWatch.exe ^
    /link /LTCG /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /MANIFEST:EMBED ^
    user32.lib gdi32.lib shell32.lib comctl32.lib advapi32.lib shlwapi.lib

if errorlevel 1 (
    echo [ERROR] Build failed!
    exit /b 1
)

echo [OK] Build succeeded: %CD%\WinDiskWatch.exe
endlocal
