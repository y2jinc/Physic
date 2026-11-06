@echo off
setlocal
set "UE_ROOT=D:\git_repository\UnrealEngine"
set "UPROJECT_PATH=%~dp0Physic.uproject"
set "ARCHIVE_DIR=%~dp0Dist"

taskkill /F /IM Physic.exe /IM Physic-Win64-Development.exe /IM UnrealEditor.exe /IM LiveCodingConsole.exe >nul 2>&1
timeout /t 1 /nobreak >nul 2>&1

if not exist "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" (
    echo [ERROR] RunUAT.bat not found at "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat"
    exit /b 1
)

echo ============================================================================
echo [Physic] Building, Cooking and Packaging Standalone Win64 Executable...
echo Target Output Directory: "%ARCHIVE_DIR%\Windows"
echo ============================================================================

call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
    -project="%UPROJECT_PATH%" ^
    -noP4 ^
    -platform=Win64 ^
    -clientconfig=Development ^
    -serverconfig=Development ^
    -cook ^
    -allmaps ^
    -build ^
    -stage ^
    -pak ^
    -archive ^
    -archivedirectory="%ARCHIVE_DIR%" ^
    -nocompileuat

if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Packaging failed with code %ERRORLEVEL%.
    exit /b %ERRORLEVEL%
)

echo ============================================================================
echo [Physic] Packaging Complete!
echo Executable Location: "%ARCHIVE_DIR%\Windows\Physic.exe"
echo ============================================================================
exit /b 0
