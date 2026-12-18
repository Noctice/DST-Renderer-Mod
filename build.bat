@echo off
setlocal DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "STARVEJIT_REPORTS=0"
set "result=1"
set "mode=--test"
if /i "%~1"=="--unit-only" set "mode=--unit-only"
if not "%~2"=="" goto usage
if not "%~1"=="" if "%mode%"=="--test" goto usage

echo DST Renderer Mod - Win64 local build
echo This does not install, load or package the plugin.
echo A previous DLL triggered a Kaspersky alert. Keep protection enabled.
set "python=py -3"
%python% -V >nul 2>&1
if errorlevel 1 set "python=python"
%python% -V
if errorlevel 1 (
    echo Python 3 x64 with pip is required.
    goto done
)

set "client=..\..\bin64\dontstarve_steam_x64.exe"
if not exist "%client%" (
    echo Client not found. Place the project in the DST mods folder or use build.py --client.
    goto done
)
if not exist "build\toolchain\" (
    echo Preparing Zig and pefile in build\toolchain using pinned wheel hashes...
    %python% -m pip --disable-pip-version-check install --only-binary=:all: --no-deps --require-hashes --target build\toolchain -r tools\requirements-win64.txt
    if errorlevel 1 goto done
)
set "PYTHONPATH=%CD%\build\toolchain"
set "zig=build\toolchain\ziglang\zig.exe"
if not exist "%zig%" goto missing
if not exist "build\toolchain\pefile.py" goto missing
%python% -u build.py %mode% --cc "%zig%" --client "%client%"
set "result=%errorlevel%"
if not "%result%"=="0" (
    echo Build failed. Check the messages above and your security software's event log.
    goto done
)
if "%mode%"=="--unit-only" echo Checks passed. No plugin DLL was built.
if "%mode%"=="--test" echo Static checks passed. The earlier security alert still needs review before use.
goto done

:missing
echo Incomplete toolchain. Check build\toolchain and the security event log.
goto done

:usage
echo Usage: build.bat [--unit-only]
set "result=2"

:done
popd
if "%~1"=="" pause
exit /b %result%
