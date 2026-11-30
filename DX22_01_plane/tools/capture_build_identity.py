"""Compare five primary balls on identical authored initial boards.

Only private data, settings and debug presets are written. Large resources are
read-only junctions. Every shot retains its input, native prediction and outcome;
this is a controlled observation, not a build-strength or fun score.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess

from autoplay_validation.process_session import Session
import capture_fixed_timestep as bridge

PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parent
BUILDS = ("standard", "heavy", "pierce", "bounce", "anchor")
CASES = {
    "normal_001": dict(target=(-30.0, 12.0), power=4.0),
    "validation_break_rack6": dict(target=(0.0, 12.0), power=4.0),
    "board_impact_brittle_wall": dict(target=(22.5, 3.5), power=4.0),
}


def read(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write(path: Path, value) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def merge(base: dict, update: dict) -> dict:
    result = copy.deepcopy(base)
    for name, value in update.items():
        result[name] = merge(result.get(name, {}), value) if isinstance(value, dict) else value
    return result


def junction(destination: Path, source: Path) -> None:
    # Both paths are fixed, resolved descendants of the repository, never shell
    # substitutions. Junction creation does not mutate or copy source resources.
    destination = destination.resolve()
    source = source.resolve(strict=True)
    destination.relative_to(REPO)
    source.relative_to(REPO)
    quote = lambda value: "'" + str(value).replace("'", "''") + "'"
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    "$ErrorActionPreference = 'Stop'; New-Item -ItemType Junction -Path "
                    + quote(destination) + " -Target " + quote(source) + " | Out-Null"],
                   check=True, creationflags=subprocess.CREATE_NO_WINDOW)


def preset(stage: dict, build: str) -> dict:
    data = read(PROJECT / "assets/data/player_status.json")
    definition = next(ball for ball in data["balls"] if ball["id"] == "player_" + build)
    status = merge(data["status"], definition["status"])
    # Save model 7 requires these explicit fields even when authored defaults
    # omit their zero-valued entries.
    status.setdefault("shotShield", 0)
    status.setdefault("enemyCollisionShield", 0)
    upgrades = []
    upgraded = status
    for upgrade in definition["upgrades"]:
        upgraded = merge(upgraded, upgrade)
        upgrades.append(upgraded)
    deck = [dict(definition_id=definition["id"], category=definition["category"],
                 instance_id=index + 1, upgrade_level=0, upgrade_model_version=7,
                 status=status, upgrade_table=upgrades) for index in range(5)]
    catalog = {value["id"]: value for value in
               read(PROJECT / "assets/data/enemy_data.json")["enemies"]}
    enemies = []
    for spawn in stage["enemies"]:
        definition_id = spawn.get("enemyId", "enemy_normal")
        definition = catalog[definition_id]
        maximum = definition["status"]["maxHp"]
        enemies.append(dict(id=definition_id, x=spawn["position"][0],
                            z=spawn["position"][2], hp=maximum, max_hp=maximum,
                            status=copy.deepcopy(definition["status"])))
    return dict(version=2, hp=50, max_hp=50, money=0, seed=20261127,
                player_x=0.0, player_z=0.0, deck=deck, enemies=enemies,
                relics=[False] * 11, selected_ascension=0,
                highest_unlocked_ascension=0, achievements=[True] * 7,
                armor=2, break_shots=0, break_balls=[],
                enemy_validation=dict(enabled=False, hp_multiplier=1.0,
                                      enemy_count=6, layout_pattern="dense"))


def prepare(folder: Path, stage: dict, build: str) -> None:
    folder.mkdir(parents=True, exist_ok=False)
    shutil.copytree(PROJECT / "assets/data", folder / "assets/data")
    for source in (PROJECT / "assets").iterdir():
        if source.name == "data":
            continue
        if source.is_dir():
            junction(folder / "assets" / source.name, source)
        else:
            shutil.copy2(source, folder / "assets" / source.name)
    shutil.copytree(PROJECT / "shader", folder / "shader")
    for source in PROJECT.glob("*.cso"):
        shutil.copy2(source, folder / source.name)
    for name in ("balance_autoplay", "balance_validation", "dynamic_balance", "auto_balance_loop"):
        path = folder / f"assets/data/{name}.json"
        if path.exists():
            value = read(path)
            value["enabled"] = False
            write(path, value)
    write(folder / "assets/data/game_mcp_bridge.json", dict(
        enabled=True, allow_write_actions=True, bridge_directory="runtime/game_mcp",
        state_publish_interval_frames=1, command_poll_interval_frames=1))
    write(folder / "saves/settings.json", dict(
        bgm_volume=0.0, se_volume=0.0, fullscreen=False, resolution_index=0,
        camera_shake_enabled=False, frame_time_measurement_enabled=True,
        scene_transition=dict(fade_out_seconds=0, black_hold_seconds=0, fade_in_seconds=0)))
    fixture = preset(stage, build)
    write(folder / "saves/debug_battle_setup.json", fixture)
    write(folder / "fixture.json", dict(stage_id=stage["id"], source_stage=stage,
        initial_phase_only=True, primary_ball_only=True, fixture=fixture,
        source_data_hashes={path.name: digest(path) for path in
                            sorted((PROJECT / "assets/data").glob("*.json"))}))


def compare(expected: dict, actual: dict, minion_count: int = 0) -> dict:
    assert expected["complete"] and expected["world_unchanged"] and not expected["path_truncated"], expected
    for name in ("player_enemy_contacts", "enemy_enemy_contacts"):
        assert expected[name] == actual[name], (name, expected[name], actual[name])
    for name in ("heavy_stacks", "heavy_stacks_gained_this_turn", "heavy_stack_distance_per_stack"):
        assert expected[name] == actual[name], (name, expected[name], actual[name])
    # Prediction ends at physics stop; the live verification is overwritten
    # after GameShotEnd calls EndPlayerShot and clears its shot-only boost flag.
    # Keep that timing difference explicit, and strictly compare persistent
    # stacks, generation/consumption and the prescribed post-shot reset values.
    ended_cushions = copy.deepcopy(expected["cushions"])
    for name in ("active_setup_bonus", "empowered_hits_remaining", "pinball_target_id",
                 "pinball_collision_count", "pinball_collisions_per_stage"):
        ended_cushions[name] = 0
    assert ended_cushions == actual["cushions"], ("post-shot cushions", ended_cushions, actual["cushions"])
    assert actual["cushion_boost_consumed"] is False
    cleanup_differences = {name: [expected["cushions"][name], actual["cushions"][name]]
                           for name in ended_cushions
                           if expected["cushions"][name] != actual["cushions"][name]}
    if expected["cushion_boost_consumed"] != actual["cushion_boost_consumed"]:
        cleanup_differences["cushion_boost_consumed"] = [expected["cushion_boost_consumed"], False]
    wanted = {value["id"]: value for value in expected["balls"]}
    seen = {value["id"]: value for value in actual["balls"]}
    assert not (seen.keys() - wanted.keys()), "Unexpected runtime actors"
    removed = wanted.keys() - seen.keys()
    minion_ids = {(1 << 64) - 1 - index for index in range(minion_count)}
    assert minion_ids <= removed, ("Missing synthesized minions", minion_ids, removed)
    for key in minion_ids:
        ball = wanted[key]
        assert not any(ball[name] for name in (
            "player", "enemy_id", "boss", "boss_minion", "break_ball",
            "active", "pocketed", "defeated")), ball
        assert ball["hp"] == 1 and ball["velocity"] == [0.0, 0.0, 0.0], ball
    removed_enemies = removed - minion_ids
    assert all(not wanted[key]["active"] and wanted[key]["defeated"]
               and wanted[key]["hp"] == 0 for key in removed_enemies), removed_enemies
    maximum_error = 0.0
    returned = []
    for key in wanted.keys() & seen.keys():
        first, second = wanted[key], seen[key]
        player_returned = first["player"] and first["pocketed"] and not first["defeated"] and not second["pocketed"]
        if player_returned:
            returned.append(key)
        for name in ("position", "velocity"):
            if player_returned:
                continue  # Random post-shot respawn is outside the physics prediction.
            for left, right in zip(first[name], second[name], strict=True):
                error = abs(left - right)
                maximum_error = max(maximum_error, error)
                assert error <= 1e-5, (key, name, first[name], second[name])
        for name in ("hp", "active", "defeated", "pocketed", "boss", "boss_minion",
                     "break_ball", "break_ball_used", "armor", "break_shots_remaining",
                     "break_started_this_shot", "pocket_resolved_this_shot"):
            if player_returned and name in ("active", "pocketed"):
                continue
            assert first[name] == second[name], (key, name, first[name], second[name])
    return dict(matched=True, maximum_error=maximum_error,
                player_enemy_contacts=expected["player_enemy_contacts"],
                enemy_enemy_contacts=expected["enemy_enemy_contacts"],
                shot_end_cleanup_differences=cleanup_differences,
                removed_defeated_tombstones=list(removed_enemies),
                stopped_minion_tombstones=len(minion_ids),
                random_player_respawn_not_compared=returned)


def capture(args, folder: Path, stage: dict, build: str) -> dict:
    prepare(folder, stage, build)
    session = Session(folder, "hidden")
    report = dict(stage_id=stage["id"], build=build, fixture=str(folder))
    try:
        with (folder / "process.log").open("wb") as log:
            process = session.launch([str(args.exe), "--debug-battle"], log,
                env=dict(os.environ, DX22_TEST_PREDICTION="1", DX22_TEST_RENDER_HZ="60"))
            path = folder / "runtime/game_mcp/game_state.json"
            ready = lambda: (state if "fire_shot" in
                             (state := bridge.read(path)).get("available_actions", []) else None)
            initial = bridge.wait_for(ready, process, 60)
            write(folder / "initial.json", initial)
            assert len(initial["enemies"]) == len(stage["enemies"])
            offer = next(value for value in initial["offered_balls"]
                         if value["definition_id"] == "player_" + build)
            bridge.command(folder, process, "select_ball", offer_index=offer["index"])
            target = CASES[stage["id"]]["target"]
            power = CASES[stage["id"]]["power"]
            origin = initial["player"]["position"]
            direction = (target[0] - origin["x"], target[1] - origin["z"])
            assert math.hypot(*direction) > 0
            report.update(direction=direction, power=power)
            bridge.command(folder, process, "fire_shot", direction_x=direction[0],
                           direction_z=direction[1], power=power)
            final = bridge.wait_for(lambda: state if
                (folder / "runtime/shot_prediction_actual.json").exists() and
                ("fire_shot" in (state := bridge.read(path)).get("available_actions", [])
                 or state.get("debug_mode", {}).get("finished")) else None, process, 120)
            write(folder / "final.json", final)
            for kind in ("expected", "actual"):
                shutil.copy2(folder / f"runtime/shot_prediction_{kind}.json", folder / f"{kind}.json")
            report["resources_before"] = initial["ball_synergies"]
            report["resources_after"] = final["ball_synergies"]
            for key in ("latest_shot_physics_chain", "latest_shot_pierce_attack",
                        "latest_shot_bounce_axis", "latest_shot_combat_result", "physics_clock"):
                report[key] = final.get(key)
            try:
                report["prediction"] = compare(read(folder / "expected.json"), read(folder / "actual.json"))
            except AssertionError as error:
                report["prediction"] = dict(matched=False, error=str(error))
                if not args.continue_on_mismatch:
                    raise
            assert final["physics_clock"]["substep_limit_count"] == 0
    except BaseException as error:
        report["error"] = f"{type(error).__name__}: {error}"
        raise
    finally:
        report["cleanup"] = session.cleanup()
        write(folder / "verification.json", report)
    assert report["cleanup"]["exit_code"] == 0, report["cleanup"]
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--label", required=True)
    parser.add_argument("--case", action="append", choices=tuple(CASES))
    parser.add_argument("--build", action="append", choices=BUILDS)
    parser.add_argument("--continue-on-mismatch", action="store_true",
                        help="Retain failed prediction comparisons and continue other observations")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.label):
        parser.error("Use a fresh ASCII label")
    args.exe = args.exe.resolve(strict=True)
    output = REPO / "logs/build_identity" / args.label
    output.mkdir(parents=True, exist_ok=False)
    stages = {stage["id"]: stage for stage in read(PROJECT / "assets/data/stage_01.json")["stages"]}
    metadata = dict(exe=str(args.exe), exe_sha256=digest(args.exe), seed=20261127,
                    user_saves_read=False, results=[])
    try:
        for case in args.case or CASES:
            assert stages[case].get("preserveLayout"), "Only preserved authored layouts are supported"
            for build in args.build or BUILDS:
                result = capture(args, output / f"{case}_{build}", stages[case], build)
                metadata["results"].append(result)
                write(output / "summary.json", metadata)
                print(json.dumps({key: result[key] for key in
                      ("stage_id", "build", "direction", "power", "prediction")}), flush=True)
    except BaseException as error:
        metadata["error"] = f"{type(error).__name__}: {error}"
        raise
    finally:
        write(output / "summary.json", metadata)


if __name__ == "__main__":
    main()
