@echo off
setlocal
set "UE_ROOT=D:\git_repository\UnrealEngine"
set "UPROJECT_PATH=%~dp0Physic.uproject"
set "ARCHIVE_DIR=%~dp0Dist"

taskkill /F /IM Physic.exe /IM Physic-Win64-Shipping.exe /IM Physic-Win64-Development.exe >nul 2>&1
timeout /t 1 /nobreak >nul 2>&1

if not exist "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" (
    echo [ERROR] RunUAT.bat not found at "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat"
    exit /b 1
)

if exist "%ARCHIVE_DIR%\Windows" (
    echo [Physic] Cleaning previous Dist\Windows folder to remove stale debug files...
    rmdir /s /q "%ARCHIVE_DIR%\Windows"
)

echo ============================================================================
echo [Physic] Building, Cooking and Packaging Lightweight Win64 Shipping Build...
echo Target Output Directory: "%ARCHIVE_DIR%\Windows"
echo ============================================================================

call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" Physic Win64 Shipping "%UPROJECT_PATH%" -WaitMutex -distribution
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Shipping C++ build failed with code %ERRORLEVEL%.
    exit /b %ERRORLEVEL%
)

call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
    -project="%UPROJECT_PATH%" ^
    -noP4 ^
    -platform=Win64 ^
    -clientconfig=Shipping ^
    -serverconfig=Shipping ^
    -nodebuginfo ^
    -distribution ^
    -compressed ^
    -map=/Engine/Maps/Entry ^
    -nobuild ^
    -cook ^
    -stage ^
    -pak ^
    -archive ^
    -archivedirectory="%ARCHIVE_DIR%" ^
    -nocompileuat

if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Shipping packaging failed with code %ERRORLEVEL%.
    exit /b %ERRORLEVEL%
)

echo ============================================================================
echo [Physic] Lightweight Shipping Packaging Complete!
echo Executable Location: "%ARCHIVE_DIR%\Windows\Physic.exe"
echo ============================================================================
exit /b 0
