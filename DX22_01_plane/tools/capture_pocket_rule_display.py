"""Check the live rule behind the non-armor pocket-enemy explanation.

Uses a private Debug fixture with one pocket midboss and a surviving control
enemy. HP=100 makes the old 45-percent-and-return description distinguishable
from the current immediate defeat rule without changing collision parameters.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil

import capture_build_identity as h
import capture_fixed_timestep as bridge
from autoplay_validation.process_session import Session


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--label", required=True)
    args = parser.parse_args()
    assert re.fullmatch(r"[A-Za-z0-9_-]+", args.label)
    exe = args.exe.resolve(strict=True)
    folder = h.REPO / "logs/axis_support_resources" / args.label
    stage = dict(id="night_pocket_rule", enemies=[
        dict(enemyId="enemy_midboss_pocket", position=[0.0, 1.0, 27.0]),
        dict(enemyId="enemy_normal", position=[-30.0, 1.0, -12.0])])
    h.prepare(folder, stage, "heavy")
    fixture = h.read(folder / "saves/debug_battle_setup.json")
    for enemy in fixture["enemies"]:
        enemy["hp"] = enemy["max_hp"] = 100
        enemy["status"].update(maxHp=100, attack=0)
    h.write(folder / "saves/debug_battle_setup.json", fixture)
    session = Session(folder, "hidden")
    report = dict(exe=str(exe), exe_sha256=h.digest(exe),
                  harness_sha256=h.digest(Path(__file__)))
    shutil.copy2(Path(__file__), folder / "harness_source.py")
    try:
        with (folder / "process.log").open("wb") as log:
            process = session.launch([str(exe), "--debug-battle"], log,
                env=dict(os.environ, DX22_TEST_PREDICTION="1", DX22_TEST_RENDER_HZ="60"))
            path = folder / "runtime/game_mcp/game_state.json"
            initial = bridge.wait_for(lambda: state if "fire_shot" in
                (state := bridge.read(path)).get("available_actions", []) else None, process, 60)
            h.write(folder / "initial.json", initial)
            target = next(enemy for enemy in initial["enemies"]
                          if enemy["enemy_id"] == "enemy_midboss_pocket")
            assert target["pocket_finisher_eligible"] and abs(target["pocket_damage_ratio"] - 0.45) < 1e-6
            offer = initial["offered_balls"][0]
            bridge.command(folder, process, "select_ball", offer_index=offer["index"])
            origin, aim = initial["player"]["position"], target["position"]
            bridge.command(folder, process, "fire_shot", direction_x=aim["x"] - origin["x"],
                           direction_z=aim["z"] - origin["z"], power=2.0)
            final = bridge.wait_for(lambda: state if
                (folder / "runtime/shot_prediction_actual.json").exists() and "fire_shot" in
                (state := bridge.read(path)).get("available_actions", []) else None, process, 120)
            h.write(folder / "final.json", final)
            native = h.read(next((folder / "logs/debug_battle").glob("run*.json")))
            events = native["stages"][0]["shots"][-1]["shot_events"]
            defeats = [event for event in events if event["event_type"] == "enemy_pocket_defeat"
                       and event["details"]["enemy_id"] == "enemy_midboss_pocket"]
            assert len(defeats) == 1 and defeats[0]["details"]["newly_defeated"]
            assert defeats[0]["details"]["hp_before"] > 45
            assert not any(enemy["enemy_id"] == "enemy_midboss_pocket"
                           and not enemy["defeated"] for enemy in final["enemies"])
            expected = h.read(folder / "runtime/shot_prediction_expected.json")
            actual = h.read(folder / "runtime/shot_prediction_actual.json")
            report.update(pocket_rules=initial.get("pocket_rules"), initial_target=target,
                          pocket_defeat_event=defeats[0], immediate_defeat_observed=True,
                          prediction=h.compare(expected, actual))
    except BaseException as error:
        report["error"] = f"{type(error).__name__}: {error}"
        raise
    finally:
        report["cleanup"] = session.cleanup()
        h.write(folder / "summary.json", report)
    assert report["cleanup"]["exit_code"] == 0
    print(json.dumps(dict(folder=str(folder), immediate_defeat=report["immediate_defeat_observed"],
                         hp_at_pocket=defeats[0]["details"]["hp_before"],
                         prediction=report["prediction"]["matched"], cleanup_exit=0)), flush=True)


if __name__ == "__main__":
    main()
