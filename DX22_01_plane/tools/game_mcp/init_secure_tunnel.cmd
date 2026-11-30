@echo off
setlocal DisableDelayedExpansion

set "TUNNEL_CLIENT_EXE=%~dp0..\tunnel-client\tunnel-client.exe"
if not exist "%TUNNEL_CLIENT_EXE%" (
    set "TUNNEL_CLIENT_EXE=tunnel-client.exe"
    where tunnel-client.exe >nul 2>&1
    if errorlevel 1 (
        echo tunnel-client was not found.
        echo Download it from OpenAI Platform tunnel settings.
        exit /b 1
    )
)

if not defined CONTROL_PLANE_API_KEY (
    echo CONTROL_PLANE_API_KEY is not set.
    exit /b 1
)

if not defined GAME_MCP_TUNNEL_ID (
    echo GAME_MCP_TUNNEL_ID is not set.
    exit /b 1
)

"%TUNNEL_CLIENT_EXE%" init ^
    --sample sample_mcp_remote_no_auth ^
    --profile dx22-game ^
    --tunnel-id "%GAME_MCP_TUNNEL_ID%" ^
    --mcp-server-url "http://127.0.0.1:8765/mcp"
if not "%ERRORLEVEL%"=="0" exit /b %ERRORLEVEL%

echo Profile initialized. Start it with start_secure_tunnel.cmd.
exit /b 0
