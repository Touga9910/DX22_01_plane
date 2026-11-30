"""Compare an authored support setup and its next bank shot in a private game.

The standard ball's bank has no distance-based Heavy generation of its own.
With a Heavy ball in the deck, the prepared reflection must grant Heavy +1
at that wall contact in both the live game and the shared shot prediction.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import sys

import capture_build_identity as h
import capture_fixed_timestep as bridge
from autoplay_validation.process_session import Session

sys.path.insert(0, str(h.PROJECT / "tools/game_mcp"))
from shot_planner import _plan_bank_shot


CASES = {
    "reflection_to_heavy": dict(deck=("reflection_setup", "standard", "heavy"),
        shots=(("reflection_setup", 1.0, False), ("standard", 4.0, True)),
        resource="heavy", amount=1),
    "lightweight_to_pierce": dict(deck=("lightweight", "pierce"),
        shots=(("lightweight", 1.0, False),), resource="pierce", amount=1),
    "shield_to_reflection": dict(deck=("anchor", "stop_shield", "cushion_charge"),
        shots=(("anchor", 1.0, False), ("stop_shield", 1.0, False)),
        resource="reflection", amount=1),
    "boost_to_reflection": dict(deck=("heavy", "collision_boost", "cushion_charge"),
        shots=(("heavy", 4.0, False), ("collision_boost", 1.0, False)),
        resource="reflection", amount=1, heavy_upgrade=2),
    "boost_baseline": dict(deck=("collision_boost", "cushion_charge"),
        shots=(("collision_boost", 1.0, False),), resource="pending_multiplier", amount=1.10),
}


def shot(folder, process, ball, number, power, bank=False):
    destination = folder / f"shot_{number:02d}"
    destination.mkdir()
    path = folder / "runtime/game_mcp/game_state.json"
    state = bridge.read(path)
    offer = next(value for value in state["offered_balls"]
                 if value["definition_id"] == "player_" + ball)
    bridge.command(folder, process, "select_ball", offer_index=offer["index"])
    state = bridge.wait_for(lambda: value if
        (value := bridge.read(path)).get("player", {}).get("ball", {}).get("definition_id")
        == "player_" + ball else None, process, 30)
    h.write(destination / "before.json", state)
    target = next(enemy for enemy in state["enemies"]
                  if not enemy["defeated"] and not enemy["pocketed"])
    origin = (state["player"]["position"]["x"], state["player"]["position"]["z"])
    aim = (target["position"]["x"], target["position"]["z"])
    if bank:
        route = _plan_bank_shot(origin, aim, state["table"]["walls"][4], 4,
                               state["player"]["radius"])
        assert route, "The controlled fixture needs a left-rail bank"
        aim = route["contact_point"]
    for kind in ("expected", "actual"):
        (folder / f"runtime/shot_prediction_{kind}.json").unlink(missing_ok=True)
    bridge.command(folder, process, "fire_shot", direction_x=aim[0] - origin[0],
                   direction_z=aim[1] - origin[1], power=power)
    final = bridge.wait_for(lambda: value if
        (folder / "runtime/shot_prediction_actual.json").exists() and
        "fire_shot" in (value := bridge.read(path)).get("available_actions", [])
        else None, process, 120)
    h.write(destination / "final.json", final)
    for kind in ("expected", "actual"):
        shutil.copy2(folder / f"runtime/shot_prediction_{kind}.json", destination / f"{kind}.json")
    expected, actual = h.read(destination / "expected.json"), h.read(destination / "actual.json")
    native_path = next((folder / "logs/debug_battle").glob("run*.json"))
    run = h.read(native_path)
    native_stage = run["stages"][0]
    native = native_stage["shots"][-1]
    assert native["shot_no"] == number
    events = [event for event in native["shot_events"]
              if event["event_type"] == "support_cross_axis_generated"]
    previous_end = native_stage["elapsed_from_run_start_ms"]
    if len(native_stage["shots"]) > 1:
        previous = native_stage["shots"][-2]
        previous_end = previous["elapsed_from_run_start_ms"] + previous["duration_ms"]
    start_events = [event for event in run["events"]
                    if event["event_type"] == "support_cross_axis_generated"
                    and event["stage_index"] == native_stage["stage_index"]
                    and event["details"].get("source") == "player_" + ball
                    and previous_end <= event["elapsed_from_run_start_ms"]
                    <= native["elapsed_from_run_start_ms"]]
    report = dict(ball=ball, number=number, expected_heavy=expected["heavy_stacks"],
                  actual_heavy=actual["heavy_stacks"], support_events=events,
                  native_shot_context=native.get("shot_context", {}),
                  start_support_events=start_events,
                  expected_pierce=expected.get("pierce_stacks"), actual_pierce=actual.get("pierce_stacks"),
                  expected_reflection=expected["cushions"]["stack_count"],
                  actual_reflection=actual["cushions"]["stack_count"],
                  expected_pending_multiplier=expected.get("heavy_next_enemy_collision_multiplier"),
                  actual_pending_multiplier=actual.get("heavy_next_enemy_collision_multiplier"),
                  physics_complete=expected["complete"], world_unchanged=expected["world_unchanged"],
                  before_synergies=state["ball_synergies"], after_synergies=final["ball_synergies"])
    h.write(destination / "comparison.json", report)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--label", required=True)
    parser.add_argument("--expect", choices=("mismatch", "match"), required=True)
    parser.add_argument("--case", choices=tuple(CASES), default="reflection_to_heavy")
    args = parser.parse_args()
    assert re.fullmatch(r"[A-Za-z0-9_-]+", args.label)
    exe = args.exe.resolve(strict=True)
    folder = h.REPO / "logs/axis_support_resources" / args.label
    case = CASES[args.case]
    stage = dict(id="night_reflection_support", enemies=[
        dict(enemyId="enemy_normal", position=[22.0, 1.0, 0.0])])
    h.prepare(folder, stage, case["deck"][0])
    fixture = h.read(folder / "saves/debug_battle_setup.json")
    fixture["deck"] = [h.preset(stage, ball)["deck"][0]
                       for ball in case["deck"]]
    for index, ball in enumerate(fixture["deck"]):
        ball["instance_id"] = index + 1
        if ball["definition_id"] == "player_heavy" and case.get("heavy_upgrade"):
            ball["upgrade_level"] = case["heavy_upgrade"]
            ball["status"] = ball["upgrade_table"][case["heavy_upgrade"] - 1]
    for enemy in fixture["enemies"]:
        enemy["hp"] = enemy["max_hp"] = 100
        enemy["status"].update(maxHp=100, attack=0)
    h.write(folder / "saves/debug_battle_setup.json", fixture)
    h.write(folder / "support_fixture.json", dict(fixture=fixture,
        resources_injected=False, enemy_hp_override=100, enemy_attack_override=0,
        limitation="A controlled resource-consistency fixture, not a balance comparison"))
    session = Session(folder, "hidden")
    report = dict(exe=str(exe), exe_sha256=h.digest(exe), case=args.case, expect=args.expect,
                  harness_sha256=h.digest(Path(__file__)), shots=[])
    shutil.copy2(Path(__file__), folder / "harness_source.py")
    try:
        with (folder / "process.log").open("wb") as log:
            process = session.launch([str(exe), "--debug-battle"], log,
                env=dict(os.environ, DX22_TEST_PREDICTION="1", DX22_TEST_RENDER_HZ="60"))
            path = folder / "runtime/game_mcp/game_state.json"
            bridge.wait_for(lambda: "fire_shot" in bridge.read(path).get("available_actions", []), process, 60)
            for number, (ball, power, bank) in enumerate(case["shots"], 1):
                report["shots"].append(shot(folder, process, ball, number, power, bank))
            second = report["shots"][-1]
            assert second["physics_complete"] and second["world_unchanged"]
            resource = case["resource"]
            actual = second["actual_" + resource]
            expected = second["expected_" + resource]
            assert actual is not None and abs(actual - case["amount"]) < 1e-6
            if args.case == "boost_to_reflection":
                # Start effects precede BeginShot and remain in run.events.
                # Attribute that separate interval, preserving the distinction
                # from events emitted during the physical shot itself.
                assert second["native_shot_context"]["heavy_stacks_consumed_on_start"] == 3
                assert second["before_synergies"]["heavy_stacks"] >= 3
                assert second["before_synergies"]["reflection"]["shared_stack_count"] == 0
                assert abs(second["actual_pending_multiplier"] - 1.25) < 1e-6
                assert any(event["details"].get("target_axis") == resource
                           and event["details"].get("amount") == 1 for event in second["start_support_events"])
                report["start_time_support_event_recorded"] = bool(second["start_support_events"])
                report["shot_support_event_recorded"] = bool(second["support_events"])
            elif resource != "pending_multiplier":
                assert any(event["details"].get("target_axis") == resource
                           and event["details"].get("amount") == 1 for event in second["support_events"])
            else:
                assert not second["support_events"]
                assert second["before_synergies"]["heavy_stacks"] == 0
                assert second["actual_reflection"] == 0
            report["matched"] = expected is not None and abs(expected - actual) < 1e-6
            assert report["matched"] == (args.expect == "match"), second
    except BaseException as error:
        report["error"] = f"{type(error).__name__}: {error}"
        raise
    finally:
        report["cleanup"] = session.cleanup()
        h.write(folder / "summary.json", report)
    assert report["cleanup"]["exit_code"] == 0, report["cleanup"]
    print(json.dumps(dict(folder=str(folder), case=args.case, matched=report["matched"],
                         resource=resource, expected=expected, actual=actual,
                         cleanup_exit=report["cleanup"]["exit_code"])), flush=True)


if __name__ == "__main__":
    main()
