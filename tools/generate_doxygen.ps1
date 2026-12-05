<#
.SYNOPSIS
Doxygenの再生成、総索引の補正、HTML/XML検証を一括で実行します。
.DESCRIPTION
整備済みの自作ヘッダーから通常版とDebug API版を生成します。
実行ごとにlogs配下へ新しい出力を保存し、成功時だけlatest.jsonを更新します。
ゲーム本体・文字列・外部ライブラリ・既存ビルド設定は読み取り対象です。
.PARAMETER Mode
Both（既定）、Release、Debugから生成する構成を選択します。
.PARAMETER DoxygenPath
doxygen.exeを明示します。省略時は環境変数、PATH、前回成功の実行パス等から探します。
.PARAMETER PythonPath
Python 3.10以降のpython.exeを明示します。省略時は利用可能なPythonを探します。
.PARAMETER OutputRoot
実行結果の保存先です。リポジトリーのlogs配下に限定します。
.EXAMPLE
.\tools\generate_doxygen.ps1
.EXAMPLE
.\tools\generate_doxygen.ps1 -Mode Release -OutputRoot '.\logs\doxygen_review'
.NOTES
使い方の詳細はdocs/1205_Doxygen一括生成の使い方.txtに記載しています。
#>
[CmdletBinding()]
param(
    [ValidateSet('Both', 'Release', 'Debug')]
    [string]$Mode = 'Both',
    [string]$DoxygenPath,
    [string]$PythonPath,
    [string]$OutputRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Find-DocumentationPython {
    param([string]$RequestedPath, [string[]]$LatestResults)
    if ($RequestedPath) {
        if (-not (Test-Path -LiteralPath $RequestedPath -PathType Leaf)) {
            throw "Pythonが見つかりません: $RequestedPath"
        }
        return (Resolve-Path -LiteralPath $RequestedPath).Path
    }
    $pythonCandidates = @()
    foreach ($latestResult in ($LatestResults | Select-Object -Unique)) {
        if (Test-Path -LiteralPath $latestResult -PathType Leaf) {
            try {
                $latestDocumentation = Get-Content -LiteralPath $latestResult -Raw -Encoding UTF8 | ConvertFrom-Json
                if ($latestDocumentation.PSObject.Properties.Name -contains 'python') {
                    $pythonCandidates += $latestDocumentation.python
                }
            }
            catch { }
        }
    }
    foreach ($pythonName in @('python3', 'python')) {
        $pythonCommand = Get-Command $pythonName -CommandType Application -ErrorAction SilentlyContinue
        if ($pythonCommand) { $pythonCandidates += $pythonCommand.Source }
    }
    # Storeのエイリアスは起動せず、Codex同梱ランタイムがあれば候補に加える。
    $runtimePattern = Join-Path $env:ProgramFiles 'WindowsApps\OpenAI.CodexPrimaryRuntime.*\dependencies\python\python.exe'
    $pythonCandidates += @(Get-ChildItem -Path $runtimePattern -File -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending | ForEach-Object { $_.FullName })
    # 現在のCodexランタイムの既知パスから辿れば、WindowsApps全体の列挙を必要としない。
    $runtimeHint = [Environment]::GetEnvironmentVariable('CODEX_TECTONIC_PATH', 'Process')
    if ($runtimeHint) {
        $runtimeAncestor = [IO.Path]::GetDirectoryName($runtimeHint)
        while ($runtimeAncestor) {
            foreach ($runtimeRelative in @('python\python.exe', 'dependencies\python\python.exe')) {
                $runtimePython = Join-Path $runtimeAncestor $runtimeRelative
                if (Test-Path -LiteralPath $runtimePython -PathType Leaf) { $pythonCandidates += $runtimePython }
            }
            $runtimeAncestor = [IO.Path]::GetDirectoryName($runtimeAncestor)
        }
    }
    foreach ($pythonCandidate in ($pythonCandidates | Select-Object -Unique)) {
        if ($pythonCandidate -match '\\Microsoft\\WindowsApps\\python(?:3)?\.exe$') { continue }
        try {
            $pythonProbe = & $pythonCandidate -c 'import sys; print(sys.executable); sys.exit(0 if sys.version_info >= (3, 10) else 1)' 2>$null
            if ($LASTEXITCODE -eq 0 -and $pythonProbe) { return $pythonCandidate }
        }
        catch { continue }
    }
    throw 'Python 3.10以降がありません。-PythonPathでpython.exeを指定してください。'
}

$savedPythonUtf8 = [Environment]::GetEnvironmentVariable('PYTHONUTF8', 'Process')
$savedBytecode = [Environment]::GetEnvironmentVariable('PYTHONDONTWRITEBYTECODE', 'Process')
$savedConsoleEncoding = [Console]::OutputEncoding
$documentationExitCode = 1
try {
    $latestOutputRoot = if ($OutputRoot) { $OutputRoot } else { Join-Path $PSScriptRoot '..\logs\doxygen' }
    $latestResults = @((Join-Path $latestOutputRoot 'latest.json'), (Join-Path $PSScriptRoot '..\logs\doxygen\latest.json'))
    $documentationPython = Find-DocumentationPython -RequestedPath $PythonPath -LatestResults $latestResults
    $env:PYTHONUTF8 = '1'
    $env:PYTHONDONTWRITEBYTECODE = '1'
    [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
    $documentationArguments = @((Join-Path $PSScriptRoot 'doxygen\generate.py'), '--mode', $Mode.ToLowerInvariant())
    if ($DoxygenPath) { $documentationArguments += @('--doxygen', $DoxygenPath) }
    if ($OutputRoot) { $documentationArguments += @('--output-root', $OutputRoot) }
    & $documentationPython @documentationArguments
    $documentationExitCode = $LASTEXITCODE
}
catch {
    Write-Error -ErrorRecord $_ -ErrorAction Continue
}
finally {
    [Environment]::SetEnvironmentVariable('PYTHONUTF8', $savedPythonUtf8, 'Process')
    [Environment]::SetEnvironmentVariable('PYTHONDONTWRITEBYTECODE', $savedBytecode, 'Process')
    [Console]::OutputEncoding = $savedConsoleEncoding
}
exit $documentationExitCode
