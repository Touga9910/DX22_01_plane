param(
    [ValidatePattern('^[0-9]{8}$')][string]$ReleaseDate = '20261213',
    [string]$Destination,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$projectRoot = Join-Path $repoRoot 'DX22_01_plane'
$buildName = 'Submission' + $ReleaseDate
$buildRoot = Join-Path $repoRoot ('x64\' + $buildName)
if (-not $Destination) { $Destination = Join-Path (Split-Path $repoRoot -Parent) ('提出用_' + $ReleaseDate) }
$Destination = [IO.Path]::GetFullPath($Destination)
if (Test-Path -LiteralPath $Destination) { throw "Destination already exists: $Destination. Use a new directory." }

$logRoot = Join-Path $repoRoot ('logs\submission_' + $ReleaseDate)
New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
$buildLog = Join-Path $logRoot 'release_build.log'
if (-not $SkipBuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $msbuild = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe') | Select-Object -First 1
    if (-not $msbuild) { throw 'Visual Studio MSBuild was not found.' }
    $arguments = @((Join-Path $repoRoot 'DX22_01_plane.sln'), '/t:Build',
        '/p:Configuration=Release', '/p:Platform=x64', '/p:VCToolsVersion=14.44.35207',
        '/p:TargetName=CAROMINO', "/p:IntDir=x64\$buildName\obj\", "/p:OutDir=..\x64\$buildName\",
        '/p:Dx22MaxCompileProcesses=4',
        ('/p:ForceImportAfterCppTargets=' + (Join-Path $PSScriptRoot 'submission_release.targets')),
        '/m', '/v:normal', '/nologo')
    Push-Location -LiteralPath $repoRoot
    try { & $msbuild @arguments *> $buildLog; $buildExit = $LASTEXITCODE }
    finally { Pop-Location }
    if ($buildExit -ne 0) { throw "Release build failed. See $buildLog" }
}

$archiveRoot = Join-Path $Destination '01_提出用ZIP'
$packageRoot = Join-Path $Destination '02_実行環境\CAROMINO'
$recordRoot = Join-Path $Destination '03_作成記録'
foreach ($folder in @($archiveRoot, $packageRoot, $recordRoot, (Join-Path $packageRoot 'docs'), (Join-Path $packageRoot 'licenses'), (Join-Path $packageRoot 'shader'))) {
    New-Item -ItemType Directory -Path $folder -Force | Out-Null
}
Copy-Item -LiteralPath (Join-Path $buildRoot 'CAROMINO.exe'), (Join-Path $buildRoot 'assimp-vc143-mt.dll') -Destination $packageRoot
$shaders = @('billiardBallPS', 'billiardBallVS', 'feltPS', 'feltVS', 'litTexturePS', 'litTextureVS', 'solidWhitePS', 'unlitTexturePS', 'unlitTextureVS')
foreach ($shader in $shaders) {
    Copy-Item -LiteralPath (Join-Path $buildRoot ($shader + '.cso')) -Destination (Join-Path $packageRoot 'shader')
}

$excluded = [Collections.Generic.List[object]]::new()
$toolJson = @('auto_balance_loop.json', 'balance_adjustment_policy.json', 'balance_ai_openai.json', 'balance_history.json', 'balance_targets.json')
$assetRoot = Join-Path $projectRoot 'assets'
foreach ($file in Get-ChildItem -LiteralPath $assetRoot -Recurse -File | Sort-Object FullName) {
    $relative = $file.FullName.Substring($assetRoot.Length + 1).Replace('\', '/')
    if ($relative -like '*.editor.bak' -or $relative -like 'UI/Lounge/*.svg' -or
        $relative -like 'audio/combat/source/*.wav' -or $relative -eq 'audio/combat/README.txt' -or
        ($relative -like 'data/*' -and $toolJson -contains $file.Name)) {
        $excluded.Add([ordered]@{ path = 'assets/' + $relative; bytes = $file.Length })
        continue
    }
    $target = Join-Path $packageRoot ('assets/' + $relative)
    New-Item -ItemType Directory -Path (Split-Path $target -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $file.FullName -Destination $target
}
$bridgePath = Join-Path $packageRoot 'assets\data\game_mcp_bridge.json'
$bridgeConfig = Get-Content -LiteralPath $bridgePath -Raw | ConvertFrom-Json
$bridgeConfig.enabled = $false
$bridgeConfig.allow_write_actions = $false
$bridgeConfig | ConvertTo-Json -Depth 20 | Set-Content -LiteralPath $bridgePath -Encoding utf8
foreach ($name in @('balance_autoplay', 'balance_validation')) {
    $path = Join-Path $packageRoot ('assets/data/' + $name + '.json')
    $config = Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
    if ($config.enabled) { throw "Unexpected enabled automation: $path" }
}

$licenseRoot = Join-Path $packageRoot 'licenses'
Copy-Item -Path (Join-Path $PSScriptRoot 'submission_licenses\*') -Destination $licenseRoot -Recurse

$date = [datetime]::ParseExact($ReleaseDate, 'yyyyMMdd', [Globalization.CultureInfo]::InvariantCulture)
$stamp = '作成日：' + $date.ToString('yyyy年MM月dd日')
$prefix = $date.ToString('MMdd')
@"
$stamp
CAROMINO — ビリヤード × ローグライク
Windows x64 / Release

始め方
1. ZIPを右クリックして「すべて展開」し、フォルダー全体を展開してください。
2. 展開したCAROMINOフォルダー内のCAROMINO.exeを開いてください。
3. タイトルのSTARTでゲームを開始します。操作はF1のプレイガイドでも確認できます。

Visual Studio・Python・インストール作業は不要です。
保存できる任意のフォルダーへ展開し、EXEだけを移動せず、各フォルダーをまとめて保管してください。
基本操作と実行環境の詳細はdocsフォルダーを参照してください。

フォルダー
assets    ゲームに必要な画像・モデル・音声・データ・フォント
shader    コンパイル済みシェーダー
docs      操作説明と動作環境
licenses  使用ライブラリとフォントのライセンス
saves     初回の保存時に作成されるセーブ・設定
logs      実行時に作成される動作記録
"@ | Set-Content -LiteralPath (Join-Path $packageRoot ($prefix + '_はじめに.txt')) -Encoding utf8BOM
@"
$stamp
CAROMINO 操作説明

タイトル：STARTで新しく開始、CONTINUEで中断ランを再開、SETTINGSで設定、QUITで終了。
メニュー：マウス、または上下キー / W・Sで選択し、Enterで決定。
球の選択：提示された球をクリック、または数字キー1～7。
ショット：マウスで方向を合わせ、左ボタンを押して方向を固定。押したままドラッグして威力を調整し、離すと発射。
やり直し：右クリックで照準や球選択を戻す。
報酬・ショップ：左クリックで確認・取得・購入。右クリックで球の詳細を確認。
休憩所：回復または球強化を選んでから次へ進む。
Esc：ポーズ / 設定。
F1：プレイガイド。
F6：マップ・休憩所・ショップ等の保存可能な画面で手動保存。
F11：全画面 / ウィンドウ切替。

提示される球とレリックでビルドを組み、角度・壁反射・ポケット・敵配置を読んで連鎖を狙うゲームです。
安全な画面遷移時に自動保存します。戦闘途中で再開すると、その戦闘の開始時点に戻ります。
終了はタイトルのQUITまたはウィンドウの閉じるボタンから行えます。
"@ | Set-Content -LiteralPath (Join-Path $packageRoot ('docs/' + $prefix + '_操作説明.txt')) -Encoding utf8BOM
@"
$stamp
CAROMINO 動作環境と保存

対象：Windows 10 / 11 の64bit環境。
描画：Direct3D 11対応GPU（Feature Level 11_0）。
入力：キーボードとマウス。初期ウィンドウサイズ1280×720。
実行形式：Release x64。必要なAssimp DLLを同梱し、C/C++ランタイムは静的リンク。
別途Visual Studio、Python、DirectX SDKをインストールする必要はありません。
本作の検証は作成者PCでの確認です。全GPU・全Windows環境の動作保証ではありません。

ZIP内から直接実行せず、必ず全ファイルを展開してください。
CAROMINO.exe、assimp-vc143-mt.dll、assets、shaderは一緒に保管してください。
セーブと設定はCAROMINO.exeと同じ場所のsavesへ保存します。
run_save.json：途中のラン、profile_progress.json：進行度、settings.json：設定。
書き込みできるフォルダーへ展開してください。
作品フォルダーを移動するときはsavesも一緒に移動してください。
"@ | Set-Content -LiteralPath (Join-Path $packageRoot ('docs/' + $prefix + '_動作環境と保存.txt')) -Encoding utf8BOM

if (Test-Path -LiteralPath $buildLog) { Copy-Item -LiteralPath $buildLog -Destination $recordRoot }
$manifest = @(Get-ChildItem -LiteralPath $packageRoot -Recurse -File | Sort-Object FullName | ForEach-Object {
    [ordered]@{ path = $_.FullName.Substring($packageRoot.Length + 1).Replace('\', '/'); bytes = $_.Length; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash }
})
$manifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $recordRoot 'package_manifest.json') -Encoding utf8
$excluded | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $recordRoot 'excluded_assets.json') -Encoding utf8
$zipPath = Join-Path $archiveRoot ('CAROMINO_Windows_x64_Release_' + $ReleaseDate + '.zip')
[IO.Compression.ZipFile]::CreateFromDirectory($packageRoot, $zipPath, [IO.Compression.CompressionLevel]::Optimal, $true)
$zip = [IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $entries = @($zip.Entries | Where-Object { $_.Name })
    if ($entries.Count -ne $manifest.Count) { throw 'ZIP file count mismatch.' }
    foreach ($file in $manifest) {
        $entry = $zip.GetEntry('CAROMINO/' + $file.path)
        if (-not $entry) { $entry = $zip.GetEntry(('CAROMINO/' + $file.path).Replace('/', '\')) }
        if (-not $entry) { throw ('Missing ZIP entry: ' + $file.path) }
        $stream = $entry.Open()
        $sha = [Security.Cryptography.SHA256]::Create()
        try { $actual = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $stream.Dispose(); $sha.Dispose() }
        if ($actual -ne $file.sha256) { throw ('ZIP hash mismatch: ' + $file.path) }
    }
}
finally { $zip.Dispose() }
$summary = [ordered]@{
    release_date = $ReleaseDate; zip = $zipPath; package = $packageRoot
    files = $manifest.Count; uncompressed_bytes = ($manifest | ForEach-Object { [long]$_.bytes } | Measure-Object -Sum).Sum
    zip_bytes = (Get-Item -LiteralPath $zipPath).Length; zip_sha256 = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash
    all_zip_entry_hashes_match = $true; font_license_source = 'https://raw.githubusercontent.com/googlefonts/morisawa-biz-ud-gothic/main/OFL.txt'
}
$summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $recordRoot 'package_summary.json') -Encoding utf8
($summary.zip_sha256 + '  ' + [IO.Path]::GetFileName($zipPath)) | Set-Content -LiteralPath (Join-Path $recordRoot ($prefix + '_SHA256.txt')) -Encoding ascii
$summary | ConvertTo-Json -Depth 8
