@echo off
setlocal DisableDelayedExpansion

set "TUNNEL_CLIENT_EXE=%~dp0..\tunnel-client\tunnel-client.exe"
if not exist "%TUNNEL_CLIENT_EXE%" (
    set "TUNNEL_CLIENT_EXE=tunnel-client.exe"
    where tunnel-client.exe >nul 2>&1
    if errorlevel 1 (
        echo tunnel-client was not found.
        exit /b 1
    )
)

rem Run validates the profile and resolves env: or file: authentication itself.
rem Doctor also checks optional OAuth metadata, which this no-auth server lacks.
"%TUNNEL_CLIENT_EXE%" run --profile dx22-game %*
exit /b %ERRORLEVEL%
