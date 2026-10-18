@echo off
setlocal

set "ENGINE_DIR=D:\git_repository\UnrealEngine"
set "UBT=%ENGINE_DIR%\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe"
set "UPROJECT=%~dp0Physic.uproject"

if not exist "%UBT%" (
    echo [ERROR] UnrealBuildTool.exe not found at: %UBT%
    exit /b 1
)

if not exist "%UPROJECT%" (
    echo [ERROR] Project file not found at: %UPROJECT%
    exit /b 1
)

echo Generating VS Code and Visual Studio project files for Physic...
"%UBT%" -projectfiles -vscode -project="%UPROJECT%" -game -engine

if %ERRORLEVEL% equ 0 (
    echo [SUCCESS] Project files generated successfully!
) else (
    echo [FAILED] Generation failed with error code %ERRORLEVEL%.
    exit /b %ERRORLEVEL%
)

endlocal

