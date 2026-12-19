@echo off
setlocal
set "UE_ROOT=D:\git_repository\UnrealEngine"
set "PROJ_DIR=%~dp0"
set "UPROJECT=%PROJ_DIR%Physic.uproject"
set "OUT_DIR=%PROJ_DIR%Dist"
set "WASM_STAGE=%OUT_DIR%\Wasm"
set "UE_PYTHON=%UE_ROOT%\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe"

if not defined WASM_EMSDK_ROOT (
    if exist "D:\emsdk" (
        set "WASM_EMSDK_ROOT=D:\emsdk"
    )
)

echo ============================================================================
echo [Physic] Building, Cooking and Packaging UE 5.9 Wasm (WebAssembly + WebGPU)
echo Target Output Directory: "%WASM_STAGE%"
echo EMSDK Root: "%WASM_EMSDK_ROOT%"
echo ============================================================================

if exist "%WASM_STAGE%" (
    echo [Physic] Cleaning previous Dist\Wasm folder...
    rmdir /s /q "%WASM_STAGE%"
)
if exist "%OUT_DIR%\Wasm-Debug" (
    rmdir /s /q "%OUT_DIR%\Wasm-Debug"
)

echo [Physic] Step 1/3: Building Physic Wasm Shipping binary...
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" Physic Wasm Shipping "%UPROJECT%" -WaitMutex -distribution
if errorlevel 1 (
    echo [ERROR] Physic Wasm Shipping build failed with code %errorlevel%.
    exit /b %errorlevel%
)

echo.
echo [Physic] Step 2/3: Cooking, Staging, Packing and Archiving Wasm...
call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="%UPROJECT%" ^
  -noP4 ^
  -platform=Wasm ^
  -clientconfig=Shipping ^
  -serverconfig=Shipping ^
  -map=/Engine/Maps/Entry ^
  -nobuild ^
  -cook ^
  -stage ^
  -pak ^
  -iostore ^
  -compressed ^
  -distribution ^
  -nodebuginfo ^
  -package ^
  -archive ^
  -archivedirectory="%OUT_DIR%" ^
  -unattended ^
  -utf8output ^
  -WaitForUATMutex ^
  -AdditionalCookerOptions="-unattended -nopause -nosplash -nullrhi"

if errorlevel 1 (
    echo [ERROR] Wasm Shipping packaging failed with code %errorlevel%.
    exit /b %errorlevel%
)

echo.
echo [Physic] Step 3/3: Verifying Wasm stage with check_stage.py...
"%UE_PYTHON%" "%UE_ROOT%\Engine\Platforms\Wasm\Build\Tools\deploy\check_stage.py" "%WASM_STAGE%"
if errorlevel 1 (
    echo [ERROR] Wasm stage verification failed!
    exit /b %errorlevel%
)

echo.
echo [SUCCESS] UE 5.9 Wasm Shipping package ready at: "%WASM_STAGE%"
echo Run PlayWasmGame.bat to test locally in Chrome/Edge with WebGPU!
endlocal
