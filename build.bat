@echo off
setlocal
set ROOT=%~dp0
set BUILD_TMP=%ROOT%_build_tmp
set TEMP=%BUILD_TMP%
set TMP=%BUILD_TMP%
if not exist "%BUILD_TMP%" mkdir "%BUILD_TMP%"

where cl >nul 2>nul
if errorlevel 1 (
    if defined VCVARS64 (
        call "%VCVARS64%"
    ) else if exist "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
        call "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    ) else if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" (
        call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
    ) else if exist "D:\visual cpp\VC\Auxiliary\Build\vcvars64.bat" (
        call "D:\visual cpp\VC\Auxiliary\Build\vcvars64.bat"
    ) else (
        echo ERROR: cl.exe not found. Run from x64 Native Tools Command Prompt or set VCVARS64.
        exit /b 1
    )
    if errorlevel 1 exit /b 1
)

set SRC=%ROOT%gold_weapon_customizer.cpp
set INC=%ROOT%include
set OUT=%ROOT%gold-weapon-customizer.asi
set OBJ=%BUILD_TMP%\gold_weapon_customizer.obj
set IMPLIB=%BUILD_TMP%\gold_weapon_customizer.lib

cl /nologo /O2 /EHsc /std:c++20 /W4 /WX /MD /DUNICODE /D_UNICODE ^
   /I"%INC%" /Fo"%OBJ%" "%SRC%" ^
   /link /DLL /OUT:"%OUT%" /IMPLIB:"%IMPLIB%" /OPT:REF /OPT:ICF
if errorlevel 1 exit /b 1

echo === Export check ===
dumpbin /EXPORTS "%OUT%" | findstr /I "vise_plugin_init"
if errorlevel 1 (
    echo ERROR: missing export vise_plugin_init
    exit /b 1
)
dumpbin /EXPORTS "%OUT%" | findstr /I "vise_plugin_shutdown"
if errorlevel 1 (
    echo ERROR: missing export vise_plugin_shutdown
    exit /b 1
)

rmdir /s /q "%BUILD_TMP%" 2>nul
echo === Build and Export Verification PASSED ===
endlocal
