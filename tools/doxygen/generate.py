"""既存設定を変更せず、Doxygen生成・索引補正・検証をまとめて実行する。"""
from __future__ import annotations

import argparse
from datetime import datetime, timedelta, timezone
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid
import xml.etree.ElementTree as ET
from html.parser import HTMLParser

sys.dont_write_bytecode = True
from index_repair import repair_indexes
from verify_html import verify_html

REPO = Path(__file__).resolve().parents[2]
JST = timezone(timedelta(hours=9))
INPUT_NAMES = (
    "FixedStepClock.h", "GameObject.h", "GameWorld.h", "BallCcdGeometry.h",
    "ContinuousBallStepper.h", "BallTrajectoryPreview.h", "Camera.h",
    "Component.h", "TransformComponent.h", "Scene.h", "SceneManager.h",
    "RenderViewOverride.h", "BattleViewportLayout.h",
    "BallStatus.h", "BallStatusComponent.h", "BallMechanics.h", "BallPhysicsRules.h",
    "SynchronizedBallStepper.h", "BallPhysicsWorld.h", "BallPhysicsComponent.h",
    "BallComponent.h", "BallCollisionComponent.h", "Collision.h", "SphereColliderComponent.h",
    "Pocket.h", "TableFrame.h",
    "input.h", "SceneTransition.h", "SceneTransitionTiming.h", "StatusEffect.h",
    "BallAbilityReadiness.h", "Texture.h", "Shader.h", "Material.h",
    "BallShotPrediction.h", "Renderer.h", "GameRuntime.h", "SceneObjectFactory.h",
    "AnchorStackRules.h", "AxisSupportRules.h", "CushionChargeRules.h",
    "HeavyCollisionRules.h", "PierceTraceRules.h", "ShotRelicRules.h",
    "BossCombatRules.h", "BossEncounterRules.h", "EnemyBoardAbilityRules.h",
    "AreaImpactRules.h", "EnemyGimmickRules.h", "PocketReturnRules.h",
)
DOC_INPUTS = (
    "docs/1205_DoxygenAPI案内.txt", "docs/1205_Doxygen一括生成の使い方.txt",
    "docs/1205_Doxygenコメント記載規約.txt",
)
PRIMARY_COMPOUNDS = {
    "FixedStepClock", "GameObject", "GameWorld", "BallCcdGeometry",
    "ContinuousBallStepper", "BallTrajectoryPreview", "Camera",
    "Component", "TransformComponent", "Scene", "SceneManager",
    "RenderViewOverride", "BattleViewportLayout",
    "BallAbilities", "BallStatus", "BallStatusComponent", "BallMechanics", "BallPhysicsRules",
    "SynchronizedBallStepper", "BallPhysicsWorld", "BallPhysicsWorldContext", "BallPhysicsComponent",
    "BallComponent", "BallCollisionComponent", "Collision", "SphereColliderComponent", "Pocket", "TableFrame",
    "Input", "SceneTransition", "SceneTransitionTiming", "StatusEffectCollection",
    "BallAbilityReadiness", "Texture", "Shader", "Material",
    "BallShotPrediction", "Renderer", "VERTEX_3D", "LIGHT", "SUBSET", "MATERIAL",
    "GameRuntime", "SceneObjectFactory",
    "AnchorStackRules", "AxisSupportRules", "CushionChargeRules",
    "HeavyCollisionRules", "PierceTraceRules", "ShotRelicRules",
    "BossCombatRules", "BossEncounterRules", "EnemyBoardAbilityRules",
    "AreaImpactRules", "EnemyGimmickRules", "PocketReturnRules",
}
# 整備済みの入力を固定し、公開APIの欠落を生成成功と取り違えない。
EXPECTED_COUNTS = {
    "release": {"compounds": 99, "functions": 507, "variables": 444, "typedefs": 2},
    "debug": {"compounds": 100, "functions": 511, "variables": 449, "typedefs": 2},
}
NO_WINDOW = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
EXTERNAL_FORWARD_NAMESPACES = {"DirectX", "DirectX::SimpleMath"}
EXPECTED_EXTRA_COUNTS = {"enums": 5, "enum_values": 22, "defines": 52}


def save_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def snapshot(repo: Path) -> dict[str, str]:
    """Git管理対象と非無視ファイルを読み取り、ゲーム・設定・資源の不変確認に使う。"""
    result = subprocess.run(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
        cwd=repo, capture_output=True, check=True, creationflags=NO_WINDOW,
    )
    paths = sorted(set(part.decode("utf-8") for part in result.stdout.split(b"\0") if part))
    return {name: sha256(repo / name) for name in paths if (repo / name).is_file()}


def audit_snapshot(repo: Path, before: dict[str, str]) -> dict:
    changed = []
    unreadable = []
    for name, digest in before.items():
        try:
            if not (repo / name).is_file() or sha256(repo / name) != digest:
                changed.append(name)
        except OSError as exc:
            unreadable.append({"file": name, "error": str(exc)})
    return {"ok": not changed and not unreadable, "protected_files": len(before),
            "changed_files": changed, "unreadable_files": unreadable}


def find_doxygen(explicit: str | None, repo: Path, output_root: Path | None = None) -> Path:
    requested = explicit or os.environ.get("DOXYGEN_PATH")
    if requested:
        candidate = Path(requested).expanduser().resolve()
        if not candidate.is_file():
            raise FileNotFoundError(f"Doxygenが見つかりません: {candidate}")
        return candidate
    on_path = shutil.which("doxygen")
    if on_path:
        return Path(on_path).resolve()
    for cache_root in dict.fromkeys((output_root or repo / "logs/doxygen", repo / "logs/doxygen")):
        try:
            cached = json.loads((cache_root / "latest.json").read_text(encoding="utf-8-sig"))
            saved_path = cached.get("doxygen") if isinstance(cached, dict) else None
            if isinstance(saved_path, str) and saved_path:
                candidate = Path(saved_path).resolve()
                if candidate.is_file():
                    return candidate
        except (OSError, ValueError):
            continue
    # 以前の検証で展開済みの実行ファイルを使用する。ダウンロードや変更は行わない。
    candidates = sorted((repo / "logs/build").glob("Doxygen*/tool/doxygen.exe"))
    if candidates:
        return candidates[-1].resolve()
    raise FileNotFoundError("Doxygenがありません。-DoxygenPathで実行ファイルを指定してください。")


def quote(value: Path | str) -> str:
    text = str(value).replace("\\", "/")
    if any(char in text for char in ('"', "\r", "\n")):
        raise ValueError("Doxygen設定へ書けない文字がパスに含まれています。")
    return '"' + text + '"'


def config(repo: Path, directory: Path, mode: str) -> str:
    inputs = [repo / "DX22_01_plane" / name for name in INPUT_NAMES]
    inputs.extend(repo / name for name in DOC_INPUTS)
    for path in inputs:
        if not path.is_file():
            raise FileNotFoundError(path)
    values = {
        "DOXYFILE_ENCODING": "UTF-8", "INPUT_ENCODING": "UTF-8",
        "PROJECT_NAME": quote("DX22 自作コード API" + (" (Debug)" if mode == "debug" else "")),
        "OUTPUT_DIRECTORY": quote(directory), "OUTPUT_LANGUAGE": "Japanese",
        "INPUT": " ".join(quote(path) for path in inputs),
        "RECURSIVE": "NO", "FILE_PATTERNS": "*.h *.txt", "EXTENSION_MAPPING": "txt=md",
        "MARKDOWN_SUPPORT": "YES", "USE_MDFILE_AS_MAINPAGE": quote(repo / DOC_INPUTS[0]),
        "EXTRACT_ALL": "NO",
        "EXTRACT_PRIVATE": "NO", "EXTRACT_STATIC": "YES", "EXTRACT_LOCAL_CLASSES": "NO",
        "HIDE_UNDOC_MEMBERS": "NO", "HIDE_UNDOC_CLASSES": "NO",
        "GENERATE_HTML": "YES", "HTML_OUTPUT": "html", "GENERATE_XML": "YES",
        "XML_OUTPUT": "xml", "XML_PROGRAMLISTING": "NO", "GENERATE_LATEX": "NO",
        "GENERATE_RTF": "NO", "GENERATE_MAN": "NO", "GENERATE_DOCBOOK": "NO",
        "ENABLE_PREPROCESSING": "YES", "MACRO_EXPANSION": "NO", "SEARCH_INCLUDES": "NO",
        "INCLUDE_PATH": "", "PREDEFINED": "_DEBUG" if mode == "debug" else "",
        "CLANG_ASSISTED_PARSING": "NO", "HAVE_DOT": "NO", "CLASS_GRAPH": "NO",
        "COLLABORATION_GRAPH": "NO", "INCLUDE_GRAPH": "NO", "INCLUDED_BY_GRAPH": "NO",
        "CALL_GRAPH": "NO", "CALLER_GRAPH": "NO", "WARNINGS": "YES",
        "WARN_IF_UNDOCUMENTED": "YES", "WARN_IF_DOC_ERROR": "YES",
        "WARN_IF_INCOMPLETE_DOC": "YES", "WARN_NO_PARAMDOC": "YES",
        "WARN_AS_ERROR": "FAIL_ON_WARNINGS", "WARN_LOGFILE": quote(directory / "warnings.log"),
        "SOURCE_BROWSER": "NO", "VERBATIM_HEADERS": "NO", "STRIP_CODE_COMMENTS": "NO",
        "TIMESTAMP": "NO", "QUIET": "YES",
    }
    return "\n".join(f"{key} = {value}" for key, value in values.items()) + "\n"


def verify_xml(directory: Path, mode: str) -> dict:
    """対象APIの抽出、公開説明、通常版とDebug版の分離を確認する。"""
    xml_dir = directory / "xml"
    index = ET.parse(xml_dir / "index.xml").getroot()
    compounds = {}
    counts = {"compounds": 0, "functions": 0, "variables": 0, "typedefs": 0}
    errors = []
    seen_members = set()
    file_members = []
    file_members_by_header = {}
    input_files = set()
    external_forward_namespaces = []
    private_compounds = []
    extra_counts = {"enums": 0, "enum_values": 0, "defines": 0}
    references = []
    refids = sorted((item.get("refid", "") for item in index.findall("compound")), key=len, reverse=True)

    def check_description(member: ET.Element, label: str) -> None:
        text = "".join("".join(member.find(tag).itertext())
                       for tag in ("briefdescription", "detaileddescription")
                       if member.find(tag) is not None).strip()
        if not text:
            errors.append(f"公開説明がありません: {label}")
        for tag in ("briefdescription", "detaileddescription"):
            description = member.find(tag)
            if description is not None:
                for paragraph in description.findall(".//para"):
                    if ("".join(paragraph.itertext()).strip() == "<"
                            and paragraph.find(".//programlisting") is None):
                        errors.append(f"公開説明に余分な末尾注釈記号があります: {label}")

    for item in index.findall("compound"):
        kind = item.get("kind")
        if kind not in ("class", "struct", "namespace", "file"):
            continue
        name = item.findtext("name", "")
        if name.startswith("@"):
            continue
        node = ET.parse(xml_dir / (item.attrib["refid"] + ".xml")).getroot().find("compounddef")
        if node is None:
            errors.append(f"XMLのcompoundがありません: {name}")
            continue
        if kind in ("class", "struct") and node.get("prot") == "private":
            private_compounds.append(name)
            continue
        # 自作ヘッダーにある外部数学型の前方宣言は、公開対象の定義と区別する。
        if kind == "namespace" and name in EXTERNAL_FORWARD_NAMESPACES and not node.findall("sectiondef/memberdef"):
            external_forward_namespaces.append(name)
            continue
        if kind == "file":
            input_files.add(Path(name).name)
        else:
            compounds[name] = node
            counts["compounds"] += 1
            check_description(node, name)
            references.append((item.attrib["refid"], "", name))
        for member in node.findall("sectiondef/memberdef"):
            if member.get("prot") != "public":
                continue
            identifier = member.get("id")
            if identifier in seen_members:
                continue
            seen_members.add(identifier)
            key = {"function": "functions", "variable": "variables", "typedef": "typedefs"}.get(member.get("kind"))
            if key: counts[key] += 1
            member_name = member.findtext("name", "")
            check_description(member, name + "::" + member_name)
            if member.get("kind") == "enum": extra_counts["enums"] += 1
            if member.get("kind") == "define": extra_counts["defines"] += 1
            owner = next((refid for refid in refids if identifier and identifier.startswith(refid + "_1")), None)
            if owner:
                references.append((owner, identifier[len(owner) + 2:], name + "::" + member_name))
            else:
                errors.append(f"HTML参照元のIDを解決できません: {name}::{member_name}")
            for value in member.findall("enumvalue"):
                extra_counts["enum_values"] += 1
                check_description(value, name + "::" + member_name + "::" + value.findtext("name", ""))
                value_id = value.get("id", "")
                if owner and value_id.startswith(owner + "_1"):
                    references.append((owner, value_id[len(owner) + 2:], name + "::" + value.findtext("name", "")))
            if kind == "file":
                file_members.append(member_name)
                file_members_by_header.setdefault(Path(name).name, []).append(member_name)
    missing = PRIMARY_COMPOUNDS - compounds.keys()
    errors.extend(f"対象APIが抽出されていません: {name}" for name in sorted(missing))
    errors.extend(f"入力ヘッダーが抽出されていません: {name}" for name in sorted(set(INPUT_NAMES) - input_files))
    if "BallStatus.h" in INPUT_NAMES and "NormalizeBallStatus" not in file_members_by_header.get("BallStatus.h", []):
        errors.append("ファイル直下のNormalizeBallStatusが抽出されていません。@fileと関数説明を確認してください。")
    if "StatusEffect.h" in INPUT_NAMES:
        required = {"StatusEffectType", "AllStatusEffectTypes", "ToString", "TryParseStatusEffectType",
                    "IsAttackStatusEffect", "IsPositiveStatusEffect"}
        errors.extend(f"状態効果のファイル直下APIが抽出されていません: {name}"
                      for name in sorted(required - set(file_members_by_header.get("StatusEffect.h", []))))
    if "EnemyBoardAbilityRules.h" in INPUT_NAMES:
        required = {"EnemyBoardAbilityType", "ToString", "EnemyBoardAbilityTypeFromString"}
        errors.extend(f"敵盤面能力のファイル直下APIが抽出されていません: {name}"
                      for name in sorted(required - set(file_members_by_header.get("EnemyBoardAbilityRules.h", []))))
    camera = compounds.get("Camera")
    debug_names = {"GetDebugBattleAngles", "SetDebugBattleAngles", "ResetDebugBattleAngles", "HasDebugBattleAngles",
                   "DebugPitchLimit", "DebugRotationLimit"}
    actual = set() if camera is None else {m.findtext("name") for m in camera.findall("sectiondef/memberdef") if m.get("prot") == "public"}
    has_debug_type = "Camera::BattleCameraAngles" in compounds
    if mode == "debug" and (not debug_names <= actual or not has_debug_type):
        errors.append("Debug専用APIの抽出が不足しています。")
    if mode == "release" and (debug_names & actual or has_debug_type):
        errors.append("通常版へDebug専用APIが混入しています。")
    if counts != EXPECTED_COUNTS[mode]:
        errors.append(f"公開API件数が期待値と一致しません: expected={EXPECTED_COUNTS[mode]}, actual={counts}")
    if extra_counts != EXPECTED_EXTRA_COUNTS:
        errors.append(f"列挙型・定義の件数が期待値と一致しません: expected={EXPECTED_EXTRA_COUNTS}, actual={extra_counts}")

    class AnchorParser(HTMLParser):
        def __init__(self, text: str) -> None:
            super().__init__(convert_charrefs=True)
            self.anchors = set()
            self.feed(text)
        def handle_starttag(self, tag: str, attributes) -> None:
            attrs = dict(attributes)
            for key in ("id", "name"):
                if attrs.get(key): self.anchors.add(attrs[key])

    html_anchors = {}
    for owner, anchor, label in references:
        page = directory / "html" / (owner + ".html")
        if page not in html_anchors:
            html_anchors[page] = AnchorParser(page.read_text(encoding="utf-8")).anchors if page.is_file() else None
        if html_anchors[page] is None or (anchor and anchor not in html_anchors[page]):
            errors.append(f"XMLの公開APIに対応するHTMLがありません: {label}")
    return {"ok": not errors, "counts": counts, "expected_counts": EXPECTED_COUNTS[mode],
            "file_members": file_members, "file_members_by_header": file_members_by_header,
            "external_forward_namespaces": external_forward_namespaces,
            "private_compounds": private_compounds, "extra_counts": extra_counts,
            "expected_extra_counts": EXPECTED_EXTRA_COUNTS, "html_api_references_checked": len(references),
            "errors": errors}


def run_mode(repo: Path, run_dir: Path, doxygen: Path, mode: str) -> dict:
    directory = run_dir / mode
    directory.mkdir()
    (directory / "Doxyfile").write_text(config(repo, directory, mode), encoding="utf-8")
    started = time.monotonic()
    warnings = directory / "warnings.log"
    details = {"ok": False, "mode": mode, "stage": "doxygen", "doxygen_exit": None,
               "warnings_bytes": None,
               "generation_log": str(directory / "generation.log"), "warnings_log": str(warnings),
               "html_index": str(directory / "html/index.html")}
    try:
        with (directory / "generation.log").open("wb") as log:
            # 日本語を含む絶対パスをDoxygenのargvへ渡さず、UTF-8設定を相対名で開く。
            result = subprocess.run([str(doxygen), "Doxyfile"], cwd=directory, stdout=log,
                                    stderr=subprocess.STDOUT, timeout=300, creationflags=NO_WINDOW)
        details["generation_seconds"] = round(time.monotonic() - started, 3)
        details["doxygen_exit"] = result.returncode
        details["warnings_bytes"] = warnings.stat().st_size if warnings.exists() else None
        if result.returncode or not warnings.is_file() or warnings.stat().st_size:
            raise RuntimeError(f"生成ログ: {directory / 'generation.log'} / 警告: {warnings}")
        details["stage"] = "index_repair"
        details["index_repair"] = repair_indexes(directory / "html")
        if not details["index_repair"]["ok"]:
            raise RuntimeError("総索引の補正結果が不合格です。")
        details["stage"] = "xml_validation"
        details["xml_validation"] = verify_xml(directory, mode)
        if not details["xml_validation"]["ok"]:
            raise RuntimeError("XMLの公開API検証が不合格です。")
        details["stage"] = "html_validation"
        details["html_validation"] = verify_html(directory / "html")
        if not details["html_validation"]["ok"]:
            raise RuntimeError("HTMLの参照先または表示内容の検証が不合格です。")
        details["stage"] = "complete"
        details["ok"] = True
        return details
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError, ET.ParseError) as exc:
        details["error"] = str(exc)
        raise RuntimeError(f"{mode}: {details['stage']}に失敗しました。{directory / 'report.json'}") from exc
    finally:
        save_json(directory / "report.json", details)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--doxygen")
    parser.add_argument("--output-root", type=Path, default=REPO / "logs/doxygen")
    parser.add_argument("--mode", choices=("both", "release", "debug"), default="both")
    args = parser.parse_args()
    output_root = args.output_root.expanduser().resolve()
    allowed = (REPO / "logs").resolve()
    if not output_root.is_relative_to(allowed) or output_root == allowed:
        parser.error("出力先はリポジトリーのlogs配下の専用フォルダーを指定してください。")
    run_dir = output_root / "runs" / (datetime.now(JST).strftime("%Y%m%d_%H%M%S") + "_" + uuid.uuid4().hex[:8])
    run_dir.mkdir(parents=True)
    report = {"ok": False, "started_at": datetime.now(JST).isoformat(),
              "run_directory": str(run_dir), "inputs": list(INPUT_NAMES),
              "document_inputs": list(DOC_INPUTS), "modes": []}
    before = None
    try:
        before = snapshot(REPO)
        save_json(run_dir / "protected_before.json", before)
        doxygen = find_doxygen(args.doxygen, REPO, output_root)
        version = subprocess.run([str(doxygen), "--version"], capture_output=True, check=True,
                                 timeout=15, creationflags=NO_WINDOW)
        report.update(doxygen=str(doxygen), doxygen_version=version.stdout.decode("utf-8", errors="replace").strip())
        for mode in (("release", "debug") if args.mode == "both" else (args.mode,)):
            print(f"{mode}: Doxygen生成・索引補正・検証を実行中", flush=True)
            report["modes"].append(run_mode(REPO, run_dir, doxygen, mode))
        report["ok"] = True
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError, ET.ParseError) as exc:
        report["error"] = str(exc)
    finally:
        if before is not None:
            report["source_audit"] = audit_snapshot(REPO, before)
            if not report["source_audit"]["ok"]: report["ok"] = False
        report["finished_at"] = datetime.now(JST).isoformat()
        save_json(run_dir / "report.json", report)
    if report["ok"]:
        latest = {"report": str(run_dir / "report.json"), "finished_at": report["finished_at"],
                  "python": sys.executable,
                  "doxygen": report["doxygen"],
                  "indexes": {item["mode"]: item["html_index"] for item in report["modes"]}}
        temporary = output_root / ("latest." + uuid.uuid4().hex + ".tmp")
        try:
            save_json(temporary, latest)
            os.replace(temporary, output_root / "latest.json")
        except OSError as exc:
            report["ok"] = False
            report["error"] = "最新成功結果の参照を更新できませんでした: " + str(exc)
            save_json(run_dir / "report.json", report)
            print(report["error"], file=sys.stderr)
            return 1
        print("完了: " + str(run_dir / "report.json"))
        for mode, index in latest["indexes"].items(): print(mode + ": " + index)
        return 0
    print("失敗: " + str(run_dir / "report.json"), file=sys.stderr)
    if report.get("error"): print(report["error"], file=sys.stderr)
    return 1


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"): sys.stdout.reconfigure(encoding="utf-8")
    if hasattr(sys.stderr, "reconfigure"): sys.stderr.reconfigure(encoding="utf-8")
    raise SystemExit(main())
