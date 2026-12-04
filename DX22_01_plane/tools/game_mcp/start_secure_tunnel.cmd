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

rem Run はプロファイルを検証し、env: または file: の認証情報を自身で解決する。
rem Doctor は任意の OAuth メタデータも検査するが、この認証なしのサーバーには含まれない。
"%TUNNEL_CLIENT_EXE%" run --profile dx22-game %*
exit /b %ERRORLEVEL%
