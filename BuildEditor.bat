@echo off
setlocal
set ENGINE_DIR=D:\git_repository\UnrealEngine
set UPROJECT_PATH=%~dp0Physic.uproject

echo [Physic] Building PhysicEditor Win64 Development...
call "%ENGINE_DIR%\Engine\Build\BatchFiles\Build.bat" PhysicEditor Win64 Development "%UPROJECT_PATH%" -WaitMutex
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Build failed with code %ERRORLEVEL%.
    exit /b %ERRORLEVEL%
)
echo [SUCCESS] PhysicEditor Win64 Development build completed!
endlocal

