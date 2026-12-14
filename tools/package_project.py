"""Export current project sources and vendored build dependencies, without local outputs."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
NS = {'m': 'http://schemas.microsoft.com/developer/msbuild/2003'}


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


def write_json(path: Path, value) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')


def copy_file(source: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


def walk_sources(folder: Path, extensions: set[str] | None = None):
    for directory, names, files in os.walk(folder, followlinks=False):
        names[:] = sorted(name for name in names if not name.startswith('.') and
            name.lower() not in {'__pycache__', 'logs', 'log', 'saves', 'runtime', 'x64',
                'x86', 'debug', 'release', 'tunnel-client', 'node_modules', 'obj', 'bin'} and
            not name.startswith('runtime_tests') and not (Path(directory) / name).is_symlink())
        for name in sorted(files):
            source = Path(directory) / name
            if source.is_symlink() or name in {'imgui.ini', 'desktop.ini'}:
                continue
            if source.suffix.lower() in {'.bak', '.user', '.pyc', '.pdb', '.log', '.tmp', '.zip', '.jsonl'}:
                continue
            if name in {'build_shot_live_verification.json', 'run_map_live_verification.json'}:
                continue
            if extensions is not None and source.suffix.lower() not in extensions:
                continue
            yield source


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--delivery', type=Path, default=ROOT.parent / '提出用_20261213')
    parser.add_argument('--date', default='20261213')
    args = parser.parse_args()
    delivery = args.delivery.resolve(strict=True)
    project = delivery / '04_プロジェクト一式/CAROMINO_Project'
    archive_path = delivery / f'01_提出用ZIP/CAROMINO_Project_{args.date}.zip'
    records = delivery / '03_作成記録'
    if project.exists() or archive_path.exists():
        raise FileExistsError('Project output already exists; preserve it and use a fresh destination.')
    project.mkdir(parents=True)
    for name in ('DX22_01_plane.sln', '.gitattributes', '.gitignore'):
        copy_file(ROOT / name, project / name)
    game_root = ROOT / 'DX22_01_plane'
    for source in game_root.iterdir():
        if source.is_file() and source.suffix.lower() in {'.cpp', '.h', '.hpp', '.inl', '.vcxproj', '.filters', '.rc', '.ico'}:
            copy_file(source, project / source.relative_to(ROOT))
    code_extensions = {'.cpp', '.h', '.hpp', '.inl', '.py', '.ps1', '.cmd', '.vcxproj', '.filters',
                       '.targets', '.props', '.json', '.md', '.txt', '.toml', '.ini', '.css', '.html'}
    for name in ('assets', 'shader', 'imgui', 'json', 'tools'):
        for source in walk_sources(game_root / name, code_extensions if name == 'tools' else None):
            copy_file(source, project / source.relative_to(ROOT))
    # Both configurations need their vendor libraries; these are build inputs,
    # unlike game-generated binaries or object files.
    for library in ('assimp', 'DirectXTK'):
        for source in walk_sources(ROOT / f'third_party/{library}/include'):
            copy_file(source, project / source.relative_to(ROOT))
        copy_file(ROOT / f'third_party/{library}/LICENSE.txt', project / f'third_party/{library}/LICENSE.txt')
    vendor_binaries = (
        'assimp/bin/assimp-vc143-mt.dll', 'assimp/bin/assimp-vc143-mtd.dll',
        'assimp/lib/assimp-vc143-mt.lib', 'assimp/lib/assimp-vc143-mtd.lib',
        'DirectXTK/lib/x64/Debug/DirectXTK.lib', 'DirectXTK/lib/x64/Release/DirectXTK.lib')
    for name in vendor_binaries:
        copy_file(ROOT / 'third_party' / name, project / 'third_party' / name)
    for source in walk_sources(ROOT / 'tools', code_extensions):
        if source.name in {'measure_clean_build.ps1', 'measure_cpp_build.ps1'}:
            continue
        copy_file(source, project / source.relative_to(ROOT))
    license_source = ROOT / 'tools/submission_licenses'
    # License/UNLICENSE files can have no extension. Preserve the complete
    # originals used by both runtime-build and runtime-packaging helpers.
    shutil.copytree(license_source, project / 'tools/submission_licenses', dirs_exist_ok=True)
    shutil.copytree(license_source, project / 'licenses')
    modified_configs = []
    for name in ('game_mcp_bridge', 'auto_balance_loop'):
        path = project / f'DX22_01_plane/assets/data/{name}.json'
        config = json.loads(path.read_text(encoding='utf-8-sig'))
        config['enabled'] = False
        if name == 'game_mcp_bridge':
            config['allow_write_actions'] = False
        write_json(path, config)
        modified_configs.append(path.relative_to(project).as_posix())

    readme = r'''作成日：2026年12月13日
CAROMINO プロジェクト一式 — ソース確認・再ビルド用

このフォルダーは、実行環境ZIPとは別の制作プロジェクトです。
ソース、素材、Visual Studio設定、Debug/Release依存ライブラリ、テストと開発ツールのソース、ライセンスを含みます。
ソースを読む場合はDX22_01_plane.slnをVisual Studioで開いてください。

ビルド環境
Windows 10/11 x64、Visual Studio 2022またはBuild Tools 2022。
「C++によるデスクトップ開発」、MSVC v143、Windows 10/11 SDKを使用します。
必要なDirectXTKとAssimpはthird_partyに同梱済みです。
PythonとMCPはゲームのビルド・手動プレイには不要です。

提出版と同じ設定のReleaseを作る
このフォルダーでPowerShellを開いて以下を実行します。
  & .\tools\build_submission.ps1
成功するとx64/SubmissionRelease/CAROMINO.exeと必要素材が生成されます。
使用するMSVCバージョンを指定する場合：
  & .\tools\build_submission.ps1 -ToolsetVersion 14.44.35207
初期状態でMCP接続は無効です。

Visual Studioから通常の開発ビルドを行う
DX22_01_plane.slnを開き、x64 / ReleaseまたはDebugを選択してビルドします。
通常出力はx64/Release/DX22_01_plane.exeまたはx64/Debug/DX22_01_plane.exeです。
起動時の作業フォルダーは内側のDX22_01_plane（assetsとshaderのある場所）にします。
標準のtools/build.ps1も利用できます。詳細はdocs内の説明を参照してください。

除外済み
Git履歴、VSキャッシュ、ゲームのEXE/CSO、中間物、ログ、計測・キャプチャ、個人セーブ、仮想環境、トンネル実行ファイルと実設定、過去ZIP。
third_partyのLIB/DLLは再ビルドの入力なので保持しています。
assets/modelにあるOBJはモデル素材なので保持しています。
'''
    (project / '1213_はじめに_プロジェクト一式.txt').write_text(readme, encoding='utf-8-sig')
    docs = project / 'docs'
    docs.mkdir()
    for name in ('1205_DoxygenAPI案内.txt', '1205_Doxygen一括生成の使い方.txt', '1205_Doxygenコメント記載規約.txt'):
        copy_file(ROOT / 'docs' / name, docs / name)
    (docs / '1213_プロジェクト構成とビルド手順.txt').write_text(r'''作成日：2026年12月13日
CAROMINO プロジェクト構成と補助ツール

構成
DX22_01_plane.sln：Visual Studioの入口。
DX22_01_plane/*.cpp, *.h：ゲーム・物理・予測・演出・保存・UI・MCPブリッジの実装。
DX22_01_plane/assets：ゲームデータ・画像・音声・モデル・フォントと再生成用素材。
DX22_01_plane/shader：HLSLソース。CSOはビルド時に生成。
DX22_01_plane/imgui, json：同梱する外部ソース。
third_party：ビルドに必要なDirectXTKとAssimpのヘッダー・x64 Debug/ReleaseライブラリとDLL。
tools：ビルド・テスト・提出用作成スクリプト、ライセンス原本。
DX22_01_plane/tools：テスト、バランス解析、ゲームMCP等の補助ソース。
licenses：依存ライブラリ・フォント・モデルのライセンスとクレジット。

実装を読む入口
main.cpp / Application.cpp：起動とウィンドウ・メインループ。
GameRuntime.cpp / Game.cpp / GameWorld.cpp：実行時の管理。
BattleController.cpp / BallPhysicsWorld.cpp：戦闘進行と物理。
BallShotPrediction.cpp / BallTrajectoryPreview.cpp：ショット予測。
GameMcpBridge.cpp / tools/game_mcp：ゲーム状態の公開とAI検証補助。
GameSaveManager.cpp / SettingsManager.cpp：保存と設定。
TitleScene.cpp / GamePresentation*.cpp / BallCardPresentation.cpp：画面・演出・カード表示。

通常ビルドの補助
  & .\tools\build.ps1 -Configuration Release
出力はx64/VerifiedReleaseです。通常の開発EXEはassetsとshaderのある作業フォルダーから起動します。
PDB環境でC1902が発生する場合の診断用経路：
  & .\tools\build.ps1 -Configuration Release -EmbeddedDebugInfo -ToolsetVersion 14.44.35207
指定するバージョンは実際にインストールされているMSVCに合わせてください。

テスト（ゲーム本体とは別にPython 3.11以降が必要）
  python -m unittest discover -s DX22_01_plane/tools -p "test_*.py"
個別のC++テストはtools/run_native_tests.pyでローカルthird_partyへ依存を補正できます。
  python tools/run_native_tests.py --label sample --tests test_run_save_runtime --embedded-debug-info --discard-intermediates
MCPサーバーは任意機能です。専用の環境作成と依存パッケージはDX22_01_plane/tools/game_mcp/README.mdとrequirements.txtを参照してください。
MCPテストにはその依存パッケージが必要です。
  python -m unittest discover -s DX22_01_plane/tools/game_mcp -p "test_*.py"
過去の計測・解析用CLIの一部は過去ログやbaseline素材を前提にします。これらの生成物は配布対象外です。
ゲームの再ビルドに過去ログは不要です。

作成された実行ファイル、ログ、セーブは初期ZIPにはありません。ビルド・実行後に各フォルダーへ生成されます。
''', encoding='utf-8-sig')
    # Verify every explicit main-project source/data reference, including None items.
    tree = ET.parse(project / 'DX22_01_plane/DX22_01_plane.vcxproj')
    references = []
    missing = []
    for tag in ('ClCompile', 'ClInclude', 'FxCompile', 'None', 'Content', 'ResourceCompile'):
        for item in tree.findall(f'.//m:{tag}', NS):
            name = item.get('Include')
            if not name or '$(' in name or '*' in name:
                continue
            target = project / 'DX22_01_plane' / name.replace('\\', '/')
            references.append(name)
            if not target.is_file():
                missing.append(name)
    if missing:
        raise FileNotFoundError(f'Project references were excluded: {missing}')
    manifest = [{'path': path.relative_to(project).as_posix(), 'bytes': path.stat().st_size,
                 'sha256': digest(path)} for path in sorted(project.rglob('*')) if path.is_file()]
    write_json(records / 'project_manifest.json', manifest)
    with zipfile.ZipFile(archive_path, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for item in manifest:
            archive.write(project / item['path'], 'CAROMINO_Project/' + item['path'])
    with zipfile.ZipFile(archive_path) as archive:
        assert len(archive.infolist()) == len(manifest)
        for item in manifest:
            data = archive.read('CAROMINO_Project/' + item['path'])
            assert hashlib.sha256(data).hexdigest().upper() == item['sha256'], item['path']
    summary = {'zip': str(archive_path), 'project': str(project), 'files': len(manifest),
               'bytes': sum(item['bytes'] for item in manifest), 'zip_bytes': archive_path.stat().st_size,
               'zip_sha256': digest(archive_path), 'explicit_project_references': len(references),
               'missing_project_references': missing, 'all_zip_hashes_match': True,
               'modified_configs': modified_configs}
    write_json(records / 'project_summary.json', summary)
    (records / '1213_プロジェクトZIP_SHA256.txt').write_text(summary['zip_sha256'] + '  ' + archive_path.name + '\n', encoding='ascii')
    print(json.dumps(summary, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
