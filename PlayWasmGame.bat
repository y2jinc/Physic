@echo off
setlocal
set "UE_ROOT=D:\git_repository\UnrealEngine"
set "WASM_STAGE=%~dp0Dist\Wasm"
set "UE_PYTHON=%UE_ROOT%\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe"
set "PORT=8800"

if not exist "%WASM_STAGE%\index.html" (
    echo [ERROR] Packaged Wasm build not found at "%WASM_STAGE%".
    echo Please run PackageWasmShipping.bat first!
    pause
    exit /b 1
)

echo ============================================================================
echo [Physic] Starting UE 5.9 Wasm Local Server (COOP/COEP + Brotli + Ranges)...
echo URL: http://127.0.0.1:%PORT%/
echo (Open in Chrome or Edge with WebGPU enabled; close window to stop server)
echo ============================================================================

start "" "http://127.0.0.1:%PORT%/"
"%UE_PYTHON%" "%UE_ROOT%\Engine\Platforms\Wasm\Build\Tools\web\serve.py" --root "%WASM_STAGE%" --port %PORT% --bind 127.0.0.1
endlocal
