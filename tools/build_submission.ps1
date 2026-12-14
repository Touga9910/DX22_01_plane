param(
    [ValidatePattern('^[0-9]+\.[0-9]+\.[0-9]+$')][string]$ToolsetVersion,
    [ValidateRange(1, 16)][int]$CompileProcesses = 4
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe') | Select-Object -First 1
if (-not $msbuild) { throw 'Visual Studio with Desktop development with C++ was not found.' }
$outputRoot = Join-Path $repoRoot 'x64\SubmissionRelease'
$logRoot = Join-Path $repoRoot 'logs\build'
New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
$logPath = Join-Path $logRoot ('SubmissionRelease_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff') + '.log')
$arguments = @((Join-Path $repoRoot 'DX22_01_plane.sln'), '/t:Build',
    '/p:Configuration=Release', '/p:Platform=x64', '/p:TargetName=CAROMINO',
    '/p:IntDir=x64\SubmissionRelease\obj\', '/p:OutDir=..\x64\SubmissionRelease\',
    "/p:Dx22MaxCompileProcesses=$CompileProcesses",
    ('/p:ForceImportAfterCppTargets=' + (Join-Path $PSScriptRoot 'submission_release.targets')),
    '/m', '/v:normal', '/nologo')
if ($ToolsetVersion) { $arguments += "/p:VCToolsVersion=$ToolsetVersion" }
Push-Location -LiteralPath $repoRoot
try { & $msbuild @arguments *> $logPath; $buildExit = $LASTEXITCODE }
finally { Pop-Location }
Get-Content -LiteralPath $logPath -Tail 15
if ($buildExit -ne 0) { throw "Release build failed. See $logPath" }

# The distribution executable resolves files relative to its own folder.
# Copy runtime resources beside it so this build is directly launchable.
Copy-Item -LiteralPath (Join-Path $repoRoot 'DX22_01_plane\assets') -Destination $outputRoot -Recurse -Force
$shaderRoot = Join-Path $outputRoot 'shader'
New-Item -ItemType Directory -Path $shaderRoot -Force | Out-Null
Get-ChildItem -LiteralPath $outputRoot -Filter '*.cso' -File | Copy-Item -Destination $shaderRoot -Force
$licenseRoot = Join-Path $outputRoot 'licenses'
New-Item -ItemType Directory -Path $licenseRoot -Force | Out-Null
Copy-Item -Path (Join-Path $PSScriptRoot 'submission_licenses\*') -Destination $licenseRoot -Recurse -Force
$bridgePath = Join-Path $outputRoot 'assets\data\game_mcp_bridge.json'
$bridge = Get-Content -LiteralPath $bridgePath -Raw | ConvertFrom-Json
$bridge.enabled = $false
$bridge.allow_write_actions = $false
$bridge | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $bridgePath -Encoding UTF8
Write-Output ('Executable: ' + (Join-Path $outputRoot 'CAROMINO.exe'))
Write-Output ('Build log: ' + $logPath)
