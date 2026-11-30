"""Observe natural resource generation and use across two private Debug shots.

The fixture keeps authored ball physics/abilities and layout geometry, while
enemy HP=100 and attack=0 preserve targets. Its outcome is not a balance score.
"""
from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import re
import shutil
import sys

import capture_build_identity as h
from autoplay_validation.process_session import Session
import capture_fixed_timestep as bridge

sys.path.insert(0, str(h.PROJECT / "tools/game_mcp"))
from shot_planner import _path_pocket_risk, _plan_bank_shot

AXES = {
    "heavy": ("heavy", "chain_impact"),
    "pierce": ("pierce", "minion_finisher"),
    "bounce": ("cushion_charge", "bounce"),
    "anchor": ("anchor", "stop_shield"),
}


def live_targets(state: dict) -> list:
    return [enemy for enemy in state["enemies"] if enemy["hp"] > 0 and not enemy["pocketed"]]


def direction(state: dict, axis: str, index: int) -> tuple:
    player = state["player"]["position"]
    origin = (player["x"], player["z"])
    targets = live_targets(state)
    assert targets, "The controlled fixture lost all targets"
    if axis == "bounce":
        plans = []
        for enemy in targets:
            point = (enemy["position"]["x"], enemy["position"]["z"])
            for wall_index, wall in enumerate(state["table"]["walls"]):
                plan = _plan_bank_shot(origin, point, wall, wall_index, state["player"]["radius"])
                if plan and max(
                    _path_pocket_risk(origin, plan["contact_point"], state["player"]["radius"], state["table"]["pockets"]),
                    _path_pocket_risk(plan["contact_point"], point, state["player"]["radius"], state["table"]["pockets"])) < 1.0:
                    plans.append((plan["path_length"], enemy["target_id"], plan))
        assert plans, "No geometrically valid one-wall route"
        _, target_id, plan = min(plans, key=lambda value: value[0])
        point = plan["contact_point"]
        return (point[0] - origin[0], point[1] - origin[1]), dict(
            kind="bank", target_id=target_id, wall_index=plan["wall_index"],
            contact_point=point, path_length=plan["path_length"])
    if axis == "anchor" and index == 2:
        stacks = {value["target_id"]: value["stacks"] for value in
                  state["ball_synergies"]["enemy_anchor_stacks"]}
        targets.sort(key=lambda enemy: (-stacks.get(enemy["target_id"], 0),
                     math.hypot(enemy["position"]["x"] - origin[0],
                                enemy["position"]["z"] - origin[1])))
    elif index == 2:
        targets.sort(key=lambda enemy: math.hypot(enemy["position"]["x"] - origin[0],
                                                  enemy["position"]["z"] - origin[1]))
    target = targets[0]
    point = target["position"]
    return (point["x"] - origin[0], point["z"] - origin[1]), dict(
        kind="direct", target_id=target["target_id"])


def capture_shot(folder, process, axis, index, ball):
    destination = folder / f"shot_{index:02d}"
    destination.mkdir()
    path = folder / "runtime/game_mcp/game_state.json"
    before = bridge.read(path)
    h.write(destination / "before.json", before)
    offer = next(value for value in before["offered_balls"]
                 if value["definition_id"] == "player_" + ball)
    bridge.command(folder, process, "select_ball", offer_index=offer["index"])
    state = bridge.wait_for(lambda: value if
        (value := bridge.read(path)).get("player", {}).get("ball", {}).get("definition_id")
        == "player_" + ball else None, process, 30)
    vector, intent = direction(state, axis, index)
    power = 4.0 if axis == "bounce" or (axis == "heavy" and index == 1) else 2.0
    for kind in ("expected", "actual"):
        (folder / f"runtime/shot_prediction_{kind}.json").unlink(missing_ok=True)
    bridge.command(folder, process, "fire_shot", direction_x=vector[0], direction_z=vector[1], power=power)
    final = bridge.wait_for(lambda: value if
        (folder / "runtime/shot_prediction_actual.json").exists() and
        ("fire_shot" in (value := bridge.read(path)).get("available_actions", [])
         or value.get("debug_mode", {}).get("finished")) else None, process, 120)
    h.write(destination / "final.json", final)
    for kind in ("expected", "actual"):
        shutil.copy2(folder / f"runtime/shot_prediction_{kind}.json", destination / f"{kind}.json")
    minions = (final.get("latest_shot_pierce_attack") or {}).get("minions_generated", 0)
    expected = h.read(destination / "expected.json")
    comparison = h.compare(expected, h.read(destination / "actual.json"), minions)
    native_log = next((folder / "logs/debug_battle").glob("run*.json"))
    native_shot = h.read(native_log)["stages"][0]["shots"][-1]
    assert native_shot["shot_no"] == index and native_shot["ball_id"] == "player_" + ball
    shield_generated = sum(event["details"]["shield_gain"] for event in native_shot["shot_events"]
                           if event["event_type"] == "stop_shield_granted")
    if ball == "stop_shield":
        assert shield_generated == expected["stop_shield_granted"]
    result = dict(index=index, ball_id="player_" + ball, power=power, direction=vector,
                  intent=intent, prediction=comparison,
                  resources_before=before["ball_synergies"], resources_after=final["ball_synergies"],
                  temporary_shield=final["player"]["temporary_shield"],
                  stop_shield_generated=shield_generated,
                  native_shot_events=native_shot["shot_events"],
                  combat=final.get("latest_shot_combat_result"),
                  pierce_attack=final.get("latest_shot_pierce_attack"),
                  bounce_axis=final.get("latest_shot_bounce_axis"))
    h.write(destination / "verification.json", result)
    print(json.dumps(dict(axis=axis, ball=ball, index=index,
                         prediction=comparison)), flush=True)
    return result


def capture(args, folder, stage, axis):
    first, second = AXES[axis]
    h.prepare(folder, stage, first)
    fixture = h.read(folder / "saves/debug_battle_setup.json")
    fixture["deck"] = [h.preset(stage, first)["deck"][0], h.preset(stage, second)["deck"][0]]
    fixture["deck"][1]["instance_id"] = 2
    for enemy in fixture["enemies"]:
        enemy["hp"] = enemy["max_hp"] = 100
        enemy["status"].update(maxHp=100, attack=0)
    h.write(folder / "saves/debug_battle_setup.json", fixture)
    h.write(folder / "followup_fixture.json", dict(
        source_stage_id=stage["id"], fixture=fixture, resources_injected=False,
        enemy_hp_override=100, enemy_attack_override=0,
        intended_balls=["player_" + first, "player_" + second],
        limitation="Controlled resource observation; not a gameplay strength comparison"))
    session = Session(folder, "hidden")
    report = dict(axis=axis, shots=[], fixture=str(folder))
    try:
        with (folder / "process.log").open("wb") as log:
            process = session.launch([str(args.exe), "--debug-battle"], log,
                env=dict(os.environ, DX22_TEST_PREDICTION="1", DX22_TEST_RENDER_HZ="60"))
            path = folder / "runtime/game_mcp/game_state.json"
            bridge.wait_for(lambda: "fire_shot" in bridge.read(path).get("available_actions", []), process, 60)
            for index, ball in enumerate((first, second), 1):
                report["shots"].append(capture_shot(folder, process, axis, index, ball))
            first_shot, second_shot = report["shots"]
            if axis == "heavy":
                observed = first_shot["resources_after"]["heavy_stacks"] > 0 and \
                    second_shot["resources_after"]["heavy_stacks"] < second_shot["resources_before"]["heavy_stacks"]
            elif axis == "pierce":
                observed = first_shot["resources_after"]["pierce_stacks"] > 0 and \
                    second_shot["pierce_attack"]["minions_generated"] > 0
            elif axis == "bounce":
                observed = first_shot["resources_after"]["reflection"]["shared_stack_count"] > 0 and \
                    second_shot["resources_after"]["reflection"]["consumed_this_shot"] > 0
            else:
                observed = any(value["stacks"] > 0 for value in
                               first_shot["resources_after"]["enemy_anchor_stacks"]) and \
                    second_shot["stop_shield_generated"] > 0
            report["natural_generation_and_use_observed"] = observed
            assert observed, "The shots did not demonstrate natural resource generation and use"
    except BaseException as error:
        report["error"] = f"{type(error).__name__}: {error}"
        raise
    finally:
        report["cleanup"] = session.cleanup()
        h.write(folder / "verification.json", report)
    assert report["cleanup"]["exit_code"] == 0, report["cleanup"]
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--label", required=True)
    parser.add_argument("--axis", action="append", choices=tuple(AXES))
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.label):
        parser.error("Use a fresh ASCII label")
    args.exe = args.exe.resolve(strict=True)
    output = h.REPO / "logs/build_identity" / args.label
    output.mkdir(parents=True, exist_ok=False)
    stages = {stage["id"]: stage for stage in h.read(h.PROJECT / "assets/data/stage_01.json")["stages"]}
    metadata = dict(exe=str(args.exe), exe_sha256=h.digest(args.exe), results=[])
    try:
        for axis in args.axis or AXES:
            stage = stages["normal_001"] if axis in ("heavy", "bounce") else stages["validation_break_rack6"]
            metadata["results"].append(capture(args, output / axis, stage, axis))
            h.write(output / "summary.json", metadata)
    except BaseException as error:
        metadata["error"] = f"{type(error).__name__}: {error}"
        raise
    finally:
        h.write(output / "summary.json", metadata)


if __name__ == "__main__":
    main()
