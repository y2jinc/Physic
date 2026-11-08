@echo off
setlocal
set "ENGINE_DIR=D:\git_repository\UnrealEngine"
set "UPROJECT_PATH=%~dp0Physic.uproject"
set "PACKAGED_EXE=%~dp0Dist\Windows\Physic.exe"

echo [Physic] Launching Physic Smasher in Standalone 2D Window...
if exist "%PACKAGED_EXE%" (
    start "" "%PACKAGED_EXE%" -ResX=1600 -ResY=900 -Windowed
) else (
    start "" "%ENGINE_DIR%\Engine\Binaries\Win64\UnrealEditor.exe" "%UPROJECT_PATH%" -game -ResX=1600 -ResY=900 -Windowed
)
endlocal

