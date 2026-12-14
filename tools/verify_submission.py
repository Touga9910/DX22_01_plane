"""Verify an extracted distribution in isolated folders, without the user's saves."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'DX22_01_plane/tools'))
import capture_fixed_timestep as bridge
from autoplay_validation.process_session import Session


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def lifecycle(folder: Path) -> list[dict]:
    path = folder / 'logs/application_lifecycle.jsonl'
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_text(encoding='utf-8').splitlines() if line]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--delivery', type=Path, required=True)
    parser.add_argument('--label', default='runtime_check')
    args = parser.parse_args()
    delivery = args.delivery.resolve(strict=True)
    records = delivery / '03_作成記録'
    summary = bridge.read(records / 'package_summary.json')
    work = records / args.label
    work.mkdir(exist_ok=False)
    output = records / 'runtime_verification.json'
    report = {'zip_sha256': digest(Path(summary['zip'])), 'checks': {}}
    extraction = work / 'ZIP展開確認'
    extraction.mkdir(exist_ok=False)
    with zipfile.ZipFile(summary['zip']) as archive:
        archive.extractall(extraction)
    pristine = extraction / 'CAROMINO'
    controller = work / 'unrelated_launch_directory'
    controller.mkdir()
    original = Session(controller, 'visible')
    try:
        with (records / 'pristine_process.log').open('wb') as stream:
            process = original.launch([str(pristine / 'CAROMINO.exe')], stream)
            # Diagnostics are best effort: an individual append can be skipped
            # while another reader opens the log. Display application occurs
            # after entering game initialization and is an independent signal.
            bridge.wait_for(lambda: any((row['event'] == 'application_init_result' and
                row['result'] == 1) or row['event'] == 'display_mode_applied'
                for row in lifecycle(pristine)), process, 30)
            bridge.wait_for(lambda: original.main_window(), process, 10)
            report['checks']['pristine_initialization'] = True
            report['checks']['unrelated_cwd_launch'] = not (controller / 'logs').exists()
            report['checks']['pristine_bridge_disabled'] = not (pristine / 'runtime/game_mcp').exists()
            time.sleep(1)
    finally:
        report['pristine_cleanup'] = original.cleanup()
        report['pristine_lifecycle'] = lifecycle(pristine)
        bridge.write(output, report)
    assert report['pristine_cleanup']['exit_code'] == 0, report
    assert any(row['event'] == 'shutdown_completed' for row in report['pristine_lifecycle'])
    combat = work / '戦闘検証'
    shutil.copytree(Path(summary['package']), combat)
    config_path = combat / 'assets/data/game_mcp_bridge.json'
    config = bridge.read(config_path)
    config.update(enabled=True, allow_write_actions=True,
                  state_publish_interval_frames=1, command_poll_interval_frames=1)
    bridge.write(config_path, config)
    report['combat_fixture_changes'] = ['assets/data/game_mcp_bridge.json: enable isolated test commands']
    session = Session(combat, 'visible')
    try:
        with (combat / 'process.log').open('wb') as stream:
            process = session.launch([str(combat / 'CAROMINO.exe')], stream)
            state_path = combat / 'runtime/game_mcp/game_state.json'
            def wait_state(predicate, timeout=45):
                return bridge.wait_for(lambda: state if predicate(state := bridge.read(state_path)) else None,
                                       process, timeout)
            title = wait_state(lambda state: 'start_new_run' in state.get('available_actions', []))
            report['checks']['default_measurement_disabled'] = title.get('frame_timing', {}).get('enabled') is False
            assert report['checks']['default_measurement_disabled'], title.get('frame_timing')
            bridge.write(records / 'smoke_title_state.json', title)
            report['checks']['combat_binary_matches_distribution'] = digest(combat / 'CAROMINO.exe') == digest(pristine / 'CAROMINO.exe')
            assert not title.get('autoplay_enabled')
            bridge.command(combat, process, 'start_new_run', run_seed=20261213,
                           combat_mode=title.get('next_run_combat_mode', 'legacy'))
            route = wait_state(lambda state: 'choose_destination' in state.get('available_actions', []) or
                               'fire_shot' in state.get('available_actions', []))
            report['checks']['new_run'] = True
            bridge.write(records / 'smoke_route_state.json', route)
            if 'choose_destination' in route['available_actions']:
                bridge.command(combat, process, 'choose_destination', route_index=0)
            aiming = wait_state(lambda state: 'fire_shot' in state.get('available_actions', []))
            bridge.write(records / 'smoke_aiming_state.json', aiming)
            assert aiming['enemies']
            bridge.command(combat, process, 'select_ball', offer_index=0)
            aiming = wait_state(lambda state: 'fire_shot' in state.get('available_actions', []))
            origin = aiming['player']['position']
            target = aiming['enemies'][0]['position']
            shot_time = time.monotonic()
            bridge.command(combat, process, 'fire_shot',
                           direction_x=target['x'] - origin['x'], direction_z=target['z'] - origin['z'], power=8)
            moving = wait_state(lambda state: state.get('game_state') == 'balls_moving')
            bridge.write(records / 'smoke_moving_state.json', moving)
            final = wait_state(lambda state: state.get('game_state') in
                               ('aiming_direction', 'clear_reward', 'game_over') and
                               state.get('sequence', 0) > moving['sequence'], 90)
            bridge.write(records / 'smoke_after_shot_state.json', final)
            report['checks']['ball_selection'] = True
            report['checks']['shot_and_physics_completion'] = True
            report['shot_seconds'] = round(time.monotonic() - shot_time, 3)
            report['final_scene'] = final.get('scene')
            report['final_game_state'] = final.get('game_state')
            report['physics_clock'] = final.get('physics_clock')
            save = bridge.read(combat / 'saves/run_save.json')
            report['checks']['run_save_created'] = bool(save)
            assert save, 'Normal run checkpoint was not saved.'
    finally:
        report['combat_cleanup'] = session.cleanup()
        report['combat_lifecycle'] = lifecycle(combat)
        bridge.write(output, report)
    assert report['combat_cleanup']['exit_code'] == 0, report
    assert any(row['event'] == 'shutdown_completed' for row in report['combat_lifecycle'])
    assert all(report['checks'].values()), report
    report['passed'] = True
    bridge.write(output, report)
    print(json.dumps({'passed': True, 'checks': report['checks'], 'shot_seconds': report['shot_seconds']}, ensure_ascii=False))


if __name__ == '__main__':
    main()
