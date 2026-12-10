"""Replay recovery candidates in private processes without touching normal saves.

Only copied data is edited. Actual-shot comparison uses the debug prediction
checkpoint before enemy-turn effects, then reports enemy-turn HP separately.
"""
from __future__ import annotations

import argparse
import copy
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

import capture_fixed_timestep as h

sys.path.insert(0, str(Path(__file__).parent / "game_mcp"))
from bridge_store import GameBridgeStore


def prepare(output: Path, name: str, assets: Path, exe: Path, unspecified_radius=False):
    folder = output / name
    folder.mkdir(parents=True, exist_ok=False)
    (folder / "assets").mkdir()
    for item in assets.iterdir():
        target = folder / "assets" / item.name
        if item.name == "data":
            shutil.copytree(item, target)
        elif item.is_dir():
            shutil.copytree(item, target)
        else:
            shutil.copy2(item, target)
    shutil.copytree(h.PROJECT / "shader", folder / "shader")
    for item in h.PROJECT.glob("*.cso"):
        shutil.copy2(item, folder / item.name)
    for item in exe.parent.glob("*.dll"):
        shutil.copy2(item, folder / item.name)
    shutil.copy2(exe, folder / exe.name)
    data = folder / "assets/data"
    if unspecified_radius:
        player_data = h.read(data / "player_status.json")
        for definition in player_data["balls"]:
            if definition["id"] in ("player_healing", "player_vampire", "player_standard"):
                definition["status"]["radius"] = 0
        h.write(data / "player_status.json", player_data)
    for name in ("balance_validation", "balance_autoplay", "dynamic_balance"):
        config = h.read(data / f"{name}.json")
        config["enabled"] = False
        h.write(data / f"{name}.json", config)
    h.write(data / "player_deck.json", {"deck": ["player_healing", "player_vampire", "player_standard"]})
    h.write(data / "game_mcp_bridge.json", {
        "enabled": True, "allow_write_actions": True,
        "bridge_directory": "runtime/game_mcp", "state_publish_interval_frames": 1,
        "command_poll_interval_frames": 1})
    h.write(folder / "saves/settings.json", {"bgm_volume": 0, "se_volume": 0,
        "fullscreen": False, "resolution_index": 0, "camera_shake_enabled": False})
    return folder


def gameplay(state):
    return {key: copy.deepcopy(state.get(key)) for key in (
        "player", "enemies", "deck_balls", "offered_balls", "run_progress", "run_map",
        "ball_synergies", "latest_shot_combat_result", "latest_shot_physics_chain")}


def wait_aiming(folder, process):
    return h.wait_for(lambda: s if "evaluate_shots" in (s := h.read(
        folder / "runtime/game_mcp/game_state.json")).get("available_actions", []) else None, process, 60)


def command(store, action, **args):
    result = store.submit_command(action, args)
    assert result.get("ok"), result
    return result


def compare_checkpoint(folder, before, candidate):
    expected = h.read(folder / "runtime/shot_prediction_expected.json")
    actual = h.read(folder / "runtime/shot_prediction_actual.json")
    assert expected["complete"] and expected["world_unchanged"], expected
    eb = {ball["id"]: ball for ball in expected["balls"]}
    ab = {ball["id"]: ball for ball in actual["balls"]}
    assert eb.keys() == ab.keys()
    max_error = 0.
    for key, predicted in eb.items():
        observed = ab[key]
        for field in ("hp", "active", "defeated", "pocketed"):
            assert predicted[field] == observed[field], (key, field, predicted[field], observed[field])
        for field in ("position", "velocity"):
            for lhs, rhs in zip(predicted[field], observed[field]):
                max_error = max(max_error, abs(lhs-rhs))
                assert abs(lhs-rhs) <= 1e-5, (key, field, lhs, rhs)
    metrics = candidate["metrics"]
    player = next(ball for ball in actual["balls"] if ball["player"])
    assert metrics["player_hp_after"] == player["hp"]
    assert metrics["effective_healing"] == expected["effective_healing"]
    assert metrics["potential_healing"] == expected["potential_healing"]
    assert metrics["lost_healing"] == expected["lost_healing"]
    before_enemy_hp = sum(enemy["hp"] for enemy in before["enemies"] if not enemy["defeated"])
    after_enemy_hp = sum(ball["hp"] for ball in actual["balls"] if ball["enemy_id"])
    assert metrics["damage"] == before_enemy_hp-after_enemy_hp
    return {"metrics_match": True, "prediction_actual_match": True, "maximum_coordinate_error": max_error,
            "shot_checkpoint_hp": player["hp"], "effective_healing": metrics["effective_healing"],
            "lost_healing": metrics["lost_healing"], "damage": metrics["damage"]}


def run_case(output, name, assets, exe, ball_id, setup_shots, capped, unspecified_radius=False):
    folder = prepare(output, name, assets, exe, unspecified_radius)
    env = dict(os.environ, DX22_TEST_PREDICTION="1")
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    with (folder / "process.log").open("w", encoding="utf-8") as log:
        process = subprocess.Popen([str(folder / exe.name)], cwd=folder, env=env,
            stdout=log, stderr=log, startupinfo=startup, creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            state_path = folder / "runtime/game_mcp/game_state.json"
            h.wait_for(lambda: h.read(state_path).get("scene") == "title", process)
            store = GameBridgeStore(folder / "runtime/game_mcp", command_timeout_seconds=60)
            command(store, "start_new_run", run_seed=20261210)
            state = h.wait_for(lambda: s if (s := h.read(state_path)).get("scene") == "stage_select"
                and s.get("route_options") else None, process)
            command(store, "set_next_stage_layout", layout_id=name, stage_type="normal", difficulty=1, par=10,
                    enemies=[{"enemy_id": "enemy_tank", "x": 18, "z": 0}])
            route = next(r for r in state["route_options"] if r["destination"] == "battle")
            command(store, "choose_destination", route_index=route["route_index"])
            state = wait_aiming(folder, process)
            for _ in range(setup_shots):
                standard = next(b for b in state["offered_balls"] if b["definition_id"] == "player_standard")
                command(store, "select_ball", offer_index=standard["index"])
                command(store, "fire_shot", direction_x=-1, direction_z=0, power=1)
                h.wait_for(lambda: h.read(state_path).get("game_state") == "balls_moving", process)
                state = wait_aiming(folder, process)
            h.write(folder / "before.json", state)
            if unspecified_radius:
                assert state["player"]["radius"] > 0
                assert all(ball["status"]["radius"] == 0 for ball in state["offered_balls"])
            before = gameplay(state)
            first = command(store, "evaluate_shots")["evaluation"]
            if unspecified_radius:
                assert first["evaluated"] > 0 and first["incomplete_rejected"] == 0
            second = command(store, "evaluate_shots")["evaluation"]
            after = store.read_state()
            assert before == gameplay(after), "Evaluation changed gameplay state"
            assert first["state_key"] == second["state_key"] and first["choices"] == second["choices"]
            h.write(folder / "evaluation.json", first)
            candidates = [c for c in first["choices"] if c["definition_id"] == ball_id and
                c["metrics"]["effective_healing"] > 0 and c["metrics"]["player_hp_loss"] == 0 and
                c["metrics"]["enemy_kills"] == 0 and
                bool(c["metrics"]["lost_healing"]) == capped]
            assert candidates, (ball_id, capped, state["player"]["current_hp"],
                [c["metrics"] for c in first["choices"] if c["definition_id"] == ball_id])
            candidate = candidates[0]
            h.write(folder / "evaluation.json", first)
            h.write(folder / "selected.json", candidate)
            command(store, "fire_planned_shot", candidate_id=candidate["candidate_id"], state_key=first["state_key"])
            h.wait_for(lambda: h.read(state_path).get("game_state") == "balls_moving", process)
            final = h.wait_for(lambda: s if "evaluate_shots" in (s := h.read(state_path)).get("available_actions", [])
                or s.get("game_state") == "clear_reward" else None, process, 60)
            h.write(folder / "after.json", final)
            result = compare_checkpoint(folder, state, candidate)
            result.update(case=name, evaluation_state_unchanged=True, repeat_evaluation_identical=True,
                unspecified_radius_compatibility=unspecified_radius,
                player_hp_before=state["player"]["current_hp"], final_hp_after_enemy_turn=final["player"]["current_hp"],
                enemy_turn_hp_loss=result["shot_checkpoint_hp"]-final["player"]["current_hp"],
                estimated_enemy_turn_damage=candidate["metrics"]["expected_enemy_turn_damage"])
            assert result["enemy_turn_hp_loss"] == result["estimated_enemy_turn_damage"]
            if ball_id == "player_healing":
                assert all(b["used_this_battle"] for b in final["deck_balls"] if b["definition_id"] == ball_id)
                assert not any(b["definition_id"] == ball_id for b in final["offered_balls"])
                result["healing_ball_used_and_unavailable"] = True
            h.write(folder / "verified.json", result)
            print(json.dumps(result, ensure_ascii=False), flush=True)
            return result
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=20)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=10)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    results = []
    for name, ball, setup, capped, unspecified_radius in (
        ("healing_capped", "player_healing", 1, True, False),
        ("healing_effective", "player_healing", 6, False, False),
        ("vampire_damage_and_healing", "player_vampire", 2, False, False),
        ("legacy_unspecified_radius", "player_healing", 1, True, True)):
        results.append(run_case(args.output, name, args.assets.resolve(), args.exe.resolve(), ball, setup, capped, unspecified_radius))
    h.write(args.output / "summary.json", {"passed": True, "results": results})


if __name__ == "__main__":
    main()
