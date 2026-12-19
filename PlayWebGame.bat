@echo off
setlocal
set "WEB_DIR=%~dp0Web"
set "PORT=8080"

echo ============================================================================
echo [Physic] Starting Local Web Server for Physic Smasher (Web Edition)...
echo URL: http://localhost:%PORT%/
echo (Close this console window to stop the server)
echo ============================================================================

start "" "http://localhost:%PORT%/"
python -m http.server %PORT% --directory "%WEB_DIR%"
endlocal
