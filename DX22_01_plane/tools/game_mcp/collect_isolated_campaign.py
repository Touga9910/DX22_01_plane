"""Collect paired builds with independent local games and the existing MCP runner.

Only data/source snapshots and private saves are written. Rendering assets are
read-only junctions. Gameplay data, bridge cadence and collector policy stay exact.
Creating output/stop_requested stops only the owned campaign and excludes unfinished runs.
"""
import argparse
import ctypes
from ctypes import wintypes
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

from collect_until_deadline import analyze, read_lines, save
from compare_balance_campaigns import BUILDS, compare_campaigns, load_campaign
from boss_finish_audit import audit_run
from boss_strong_audit import audit_strong_run
from boss_supply_audit import audit_supply_run

PROJECT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PROJECT / 'tools'))
from autoplay_validation.process_session import Session


def read(path):
    try:
        return json.loads(path.read_text(encoding='utf-8-sig'))
    except (OSError, ValueError):
        return {}


def windows(pid):
    found = []
    callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    @callback_type
    def visit(hwnd, _):
        owner = wintypes.DWORD()
        thread = ctypes.windll.user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        name = ctypes.create_unicode_buffer(128)
        ctypes.windll.user32.GetClassNameW(hwnd, name, 128)
        if owner.value == pid and name.value == 'DX22_01_plane_WindowClass':
            found.append((hwnd, thread))
        return True
    ctypes.windll.user32.EnumWindows(visit, 0)
    return found


def validate_entry(before, after):
    def route(raw):
        return [(s['stage_id'],s['stage_index'],s['stage_result']['result'],
            s['stage_result']['player_damage_taken'],s['stage_result']['total_shots'])
            for s in raw['stages'] if s['stage_type']!='boss']
    if route(before)!=route(after):
        raise ValueError('Pre-boss stage outcomes differ from paired baseline')
    left=next((s for s in before['stages'] if s['stage_type']=='boss'),None)
    right=next((s for s in after['stages'] if s['stage_type']=='boss'),None)
    if bool(left)!=bool(right):raise ValueError('Boss reach differs before placement change')
    if left and (left['stage_start']['player_hp']!=right['stage_start']['player_hp'] or
        left['stage_context']['deck']!=right['stage_context']['deck'] or
        left['stage_context']['owned_relics']!=right['stage_context']['owned_relics']):
        raise ValueError('Boss entry HP, deck or relics differ from paired baseline')


def campaign_seeds(explicit, baseline=None, target=10):
    if type(target) is not int or target<=0:raise ValueError('Run target must be a positive integer')
    if explicit and baseline is not None:
        raise ValueError('Explicit seeds cannot replace the paired baseline seeds')
    seeds = list(explicit or range(1001, 1001+target))
    if len(seeds) != target or len(set(seeds)) != target:
        raise ValueError(f'Exactly {target} distinct seeds are required')
    if any(type(seed) is not int or not 0 <= seed <= 0xffffffff for seed in seeds):
        raise ValueError('Seeds must be unsigned 32-bit integers')
    return seeds


def campaign_builds(explicit, has_baseline=False):
    builds = tuple(explicit or BUILDS)
    if len(set(builds)) != len(builds) or any(build not in BUILDS for build in builds):
        raise ValueError('Comparison builds must be distinct known profiles')
    if has_baseline and set(builds) != set(BUILDS):
        raise ValueError('Existing paired-campaign comparison requires all five builds')
    return builds


def campaign_pairs(seeds, builds):
    return {(seed, build) for seed in seeds for build in builds}


def campaign_variant(value, config, baseline_variant=None):
    variants = {item.get('id') for item in config.get('variants', [])
                if isinstance(item, dict)}
    if not isinstance(value, str) or not value or value not in variants:
        raise ValueError('validation_variant must name a configured variant')
    if baseline_variant is not None and value != baseline_variant:
        raise ValueError('Paired campaigns must use the same validation variant')
    return value


def campaign_deadline(value):
    if value is None:
        return None
    deadline = datetime.fromisoformat(value)
    if deadline.tzinfo is None or deadline <= datetime.now().astimezone():
        raise ValueError('deadline must be a future timezone-aware timestamp')
    return deadline


def campaign_stop_reason(deadline, stop_file, now=None):
    if stop_file.is_file():
        return 'requested'
    current = datetime.now().astimezone() if now is None else now
    return 'deadline' if deadline is not None and current >= deadline else None


def collector_command(python, tool_root, endpoint, build, target, variant, batch, logs, seeds):
    command = [str(python), str(tool_root / 'collect_fixed_balance_runs.py'),
        '--url', endpoint, '--comparison-suite', '--comparison-build', build,
        '--valid-runs-per-build', str(target), '--profile', 'intermediate',
        '--validation-variant', variant, '--output-directory', str(batch),
        '--balance-log-directory', str(logs)]
    for seed in seeds:
        command.extend(('--comparison-seed', str(seed)))
    return command


def validate_collected_variant(record, raw, expected):
    if record.get('validation_variant') != expected or raw.get('run_context', {}).get(
            'validation', {}).get('variant_id') != expected:
        raise ValueError('Unexpected validation variant')


def validate_campaign_record(record, raw, *, version, variant, policy_audit,
                             baseline_path=None):
    if raw.get('balance_version') != version:
        raise ValueError('Unexpected balance version')
    validate_collected_variant(record, raw, variant)
    if not policy_audit:
        if baseline_path is None:
            raise ValueError('Missing paired baseline for accepted record')
        validate_entry(read(baseline_path), raw)
    if version in ('B0011', 'B0012', 'B0013'):
        audit_run(raw, strict=True)
    if version in ('B0012', 'B0013'):
        audit_strong_run(raw)
    if version == 'B0013':
        audit_supply_run(raw)


def cleanup_children(children, streams):
    """Reap only this campaign's children, including after forced shutdown."""
    errors = []
    for process in children:
        try:
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
        except Exception as error:
            errors.append(error)
    for stream in streams:
        try:
            stream.close()
        except Exception as error:
            errors.append(error)
    if errors:
        raise RuntimeError('Campaign child cleanup failed') from errors[0]


def run(args):
    target=getattr(args,'valid_runs_per_build',10)
    managed_source_root = (getattr(args, 'managed_source_root', None) or PROJECT).resolve()
    data_source_root = managed_source_root/'assets/data'
    builds = campaign_builds(getattr(args, 'comparison_build', None), bool(args.baseline))
    seeds_requested = campaign_seeds(getattr(args, 'seed', None), args.baseline,target)
    baseline_manifest = read(args.baseline / 'analysis.json') if args.baseline else {}
    variant = campaign_variant(getattr(args, 'validation_variant', 'fixed'),
                               read(data_source_root / 'balance_validation.json'),
                               baseline_manifest.get('validation_variant'))
    deadline = campaign_deadline(getattr(args, 'deadline', None))
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    policy_audit = getattr(args, 'policy_audit', False)
    baseline = load_campaign(args.baseline.resolve()) if args.baseline else None
    if not policy_audit:
        if baseline is None:
            raise ValueError('--baseline is required for balance comparisons')
        assert (baseline['version'],args.version) in (('B0009','B0010'),('B0010','B0011'),('B0011','B0012'),('B0012','B0013'))
    elif baseline is not None and baseline['version'] != args.version:
        raise ValueError('Policy comparison requires the same balance version')
    registry = read(data_source_root/'balance_version.json')
    exe = args.exe.resolve()
    assert registry['current_version'] == args.version
    if baseline is not None:
        assert all(sum(r['build']==b for r in baseline['runs']) == target for b in BUILDS)
    baseline_paths={}
    for batch in read(args.baseline.resolve()/'analysis.json')['batches'] if baseline else []:
        for record in read_lines(Path(batch)/'all_runs.jsonl'):
            baseline_paths[(record['run_seed'],record['build_profile'])]=Path(record['source_log'])
    verified=set()
    verified_signatures=set()
    metadata = dict(started_at=datetime.now().astimezone().isoformat(),
        deadline=deadline.isoformat() if deadline else f'target_{target}_valid_runs_per_build',
        runner_pid=os.getpid(), required_balance_version=args.version,
        target_runs_per_build=target, builds_requested=builds,
        seeds_requested=seeds_requested if baseline is None else None,
        orchestrator_source_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        player_level='intermediate', validation_variant=variant, dynamic_balance=False,
        stop_deadline=deadline.isoformat() if deadline else None,
        stop_request_file=str(output/'stop_requested'),
        comparison_baseline=str(args.baseline.resolve()) if args.baseline else None,
        policy_audit=policy_audit,
        exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),
        profile_progress_sha256=hashlib.sha256((PROJECT/'saves/profile_progress.json').read_bytes()).hexdigest(),
        managed_source_root=str(managed_source_root),
        authored_data_hashes={p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                              for p in sorted(data_source_root.iterdir()) if p.is_file()},
        managed_source_hashes={name: hashlib.sha256((managed_source_root/name).read_bytes()).hexdigest()
                               for name in registry['managed_files']},
        isolation='One local game, MCP endpoint and save directory per build; identical authored files',
        batches=[], workers={})
    tool_root = PROJECT/'tools/game_mcp'
    if policy_audit:
        tool_root = output/'policy_snapshot/tools/game_mcp'
        tool_root.mkdir(parents=True)
        policy_source = getattr(args, 'policy_source', None) or PROJECT/'tools/game_mcp'
        for pattern in ('*.py', '*.json'):
            for source in policy_source.glob(pattern):
                shutil.copy2(source, tool_root/source.name)
        # server.py resolves its enemy definitions through PROJECT_ROOT.
        # Keep that fallback under this exact frozen policy project as well.
        shutil.copytree(data_source_root, output/'policy_snapshot/assets/data')
        metadata['policy_source_hashes'] = {
            source.name: hashlib.sha256(source.read_bytes()).hexdigest()
            for source in sorted(tool_root.iterdir())
        }
    children, streams, game_sessions = [], [], []
    def launch(command, directory, log, session=None):
        stream=(output/(log+'.log')).open('w',encoding='utf-8')
        streams.append(stream)
        process = (session.launch(command, stream, stdin=subprocess.DEVNULL) if session else
            subprocess.Popen(command,cwd=directory,stdout=stream,stderr=stream,
                stdin=subprocess.DEVNULL,creationflags=subprocess.CREATE_NO_WINDOW))
        children.append(process)
        return process
    def status(state, **extra):
        counts={b:len(read_lines(Path(w['batch'])/'all_runs.jsonl')) for b,w in metadata['workers'].items()}
        save(output/'overnight_status.json',dict(metadata,state=state,
            completed_runs_by_build={b:counts.get(b,0) for b in builds},
            updated_at=datetime.now().astimezone().isoformat(),**extra))
    ctypes.windll.kernel32.SetThreadExecutionState(0x80000001)
    stopped_early = False
    stop_reason = None
    def startup_may_continue():
        nonlocal stopped_early, stop_reason
        if stopped_early:
            return False
        if policy_audit:
            actual = {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                      for p in sorted(tool_root.iterdir()) if p.is_file()}
            if actual != metadata['policy_source_hashes']:
                raise ValueError('Frozen policy snapshot changed during collection')
        stop_reason = campaign_stop_reason(deadline, output/'stop_requested')
        if stop_reason is not None:
            stopped_early = True
            return False
        return True
    try:
        for index,build in enumerate(builds):
            if not startup_may_continue():
                break
            folder=output/'isolated'/build
            (folder/'assets').mkdir(parents=True)
            shutil.copytree(data_source_root,folder/'assets/data')
            for resource in (PROJECT/'assets').iterdir():
                if resource.name=='data':continue
                dest=folder/'assets'/resource.name
                if resource.is_dir():
                    escaped=str(dest).replace("'","''");source=str(resource).replace("'","''")
                    subprocess.run(['powershell','-NoProfile','-Command',
                        f"New-Item -ItemType Junction -Path '{escaped}' -Target '{source}' | Out-Null"],
                        check=True,creationflags=subprocess.CREATE_NO_WINDOW)
                else:shutil.copy2(resource,dest)
            shutil.copytree(PROJECT/'shader',folder/'shader')
            for source in PROJECT.glob('*.cso'):shutil.copy2(source,folder/source.name)
            for name in registry['managed_files']:
                source=managed_source_root/name;dest=folder/name;dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copy2(source,dest)
                assert source.read_bytes()==dest.read_bytes()
            # Keep all logger inputs byte-identical; only private visual preferences.
            (folder/'saves').mkdir()
            shutil.copy2(PROJECT/'saves/profile_progress.json',folder/'saves/profile_progress.json')
            visual_settings = dict(bgm_volume=0,se_volume=0,fullscreen=False,
                resolution_index=0,camera_shake_enabled=False)
            if policy_audit:
                visual_settings['scene_transition'] = dict(
                    fade_out_seconds=0,black_hold_seconds=0,fade_in_seconds=0)
            save(folder/'saves/settings.json',visual_settings)
            if not startup_may_continue():
                break
            game_session = Session(folder, 'hidden')
            game_sessions.append(game_session)
            game=launch([str(exe)],folder,build+'_game',session=game_session)
            until=time.monotonic()+60
            while True:
                if not startup_may_continue():
                    break
                if game.poll() is not None:raise RuntimeError(f'{build} game exited at startup: {game.returncode}')
                game_session.observe()
                initial=read(folder/'runtime/game_mcp/game_state.json')
                if initial.get('scene')=='title':
                    expected=[b['id'] for b in read(data_source_root/'player_status.json')['balls']]
                    actual=[b['definition_id'] for b in initial['catalog_balls']]
                    if actual!=expected:raise ValueError('Unlock catalog differs from fully unlocked baseline')
                    break
                if time.monotonic()>until:raise TimeoutError(build+' game startup')
                time.sleep(.2)
            if not startup_may_continue():
                break
            port=args.first_port+index
            endpoint=f'http://127.0.0.1:{port}/mcp'
            server_command=[sys.executable,str(tool_root/'server.py'),
                '--port',str(port),'--bridge-directory',str(folder/'runtime/game_mcp'),
                '--build-profile',build,'--command-timeout-seconds','60',
                '--maximum-state-age-seconds','120']
            server=launch(server_command,PROJECT,build+'_server')
            batch=output/'batches'/build
            seeds=sorted(r['seed'] for r in baseline['runs'] if r['build']==build) if baseline else seeds_requested
            command=collector_command(sys.executable, tool_root, endpoint, build,
                target, variant, batch, folder/'logs/balance', seeds)
            time.sleep(2)
            if not startup_may_continue():
                break
            collector=launch(command,PROJECT,build+'_collector')
            metadata['batches'].append(str(batch))
            metadata['workers'][build]=dict(game_pid=game.pid,server_pid=server.pid,
                collector_pid=collector.pid,folder=str(folder),batch=str(batch),endpoint=endpoint,
                server_argv=server_command,collector_argv=command)
            status('starting')
        while True:
            if not startup_may_continue():
                status('stopping_for_' + stop_reason)
                owned = {process.pid: process for process in children}
                for worker in metadata['workers'].values():
                    collector = owned[worker['collector_pid']]
                    if collector.poll() is None:
                        collector.terminate()
                        collector.wait(timeout=10)
                break
            finished=True
            for build,w in metadata['workers'].items():
                processes={p.pid:p for p in children}
                for name in ('game_pid','server_pid'):
                    if processes[w[name]].poll() is not None:raise RuntimeError(f'{build}: {name} exited')
                code=processes[w['collector_pid']].poll()
                if code is None:finished=False
                elif code!=0:raise RuntimeError(f'{build} collector exited {code}')
                w['collector_status']=read(Path(w['batch'])/'comparison_status.json')
                for record in read_lines(Path(w['batch'])/'all_runs.jsonl'):
                    key=(record['run_seed'],record['build_profile'])
                    if key in verified:continue
                    raw=read(Path(record['source_log']))
                    validate_campaign_record(record, raw, version=args.version,
                        variant=variant, policy_audit=policy_audit,
                        baseline_path=baseline_paths.get(key))
                    verified_signatures.add(record['configuration_signature'])
                    if len(verified_signatures)!=1:raise ValueError('Configuration changed across workers')
                    verified.add(key)
            metadata['paired_entry_verified_count']=len(verified)
            status('collecting')
            if finished:break
            time.sleep(10)
        status('analyzing')
        signatures=set()
        pairs=set()
        for batch in metadata['batches']:
            for record in read_lines(Path(batch)/'all_runs.jsonl'):
                raw=read(Path(record['source_log']))
                key=(record['run_seed'],record['build_profile'])
                validate_campaign_record(record, raw, version=args.version,
                    variant=variant, policy_audit=policy_audit,
                    baseline_path=baseline_paths.get(key))
                signatures.add(record['configuration_signature'])
                pair=(record['run_seed'],record['build_profile'])
                assert pair not in pairs
                pairs.add(pair)
                verified.add(pair)
        expected_pairs = baseline['pairs'] if baseline else campaign_pairs(seeds_requested, builds)
        assert len(signatures) <= 1 and pairs <= expected_pairs
        if not stopped_early:
            assert len(signatures)==1 and pairs==expected_pairs
        metadata['finished_campaign'] = pairs == expected_pairs
        metadata['stop_reason'] = stop_reason
        metadata['paired_entry_verified_count'] = len(verified)
        metadata['incomplete_pairs_excluded'] = [
            dict(seed=seed, build=build) for seed, build in sorted(expected_pairs - pairs)]
        result=analyze(output,metadata['batches'],metadata)
        if baseline and policy_audit and not stopped_early:
            from compare_policy_campaigns import compare as compare_policies
            report = compare_policies(args.baseline.resolve(), output, target)
        else:
            report=compare_campaigns(args.baseline.resolve(),output,target) if baseline and not stopped_early else None
        state = ('stopped_by_request' if stop_reason == 'requested' else
                 'deadline_reached') if stopped_early else 'completed'
        status(state,
               valid_runs=result['valid_runs'],comparison_report=report)
    except BaseException as error:
        status('failed',error=repr(error))
        raise
    finally:
        # Session rechecks ownership and durably records a tagged quit request.
        try:
            for session in game_sessions:
                save(session.folder/'session_cleanup.json', session.cleanup())
        finally:
            try:
                cleanup_children(children, streams)
            finally:
                ctypes.windll.kernel32.SetThreadExecutionState(0x80000000)


def parse_arguments(argv=None):
    parser=argparse.ArgumentParser()
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--baseline',type=Path)
    parser.add_argument('--policy-audit',action='store_true',help='Compare decision policies with frozen Python sources and unchanged balance rules.')
    parser.add_argument('--policy-source',type=Path,help='Previously frozen Python policy directory; only used with --policy-audit.')
    parser.add_argument('--exe',type=Path,required=True)
    parser.add_argument('--version',required=True)
    parser.add_argument('--validation-variant',default='fixed',
                        help='Configured validation condition; normal_play_1112 uses ordinary stage pools and budgets.')
    parser.add_argument('--deadline',help='Timezone-aware ISO timestamp; stop collectors and exclude unfinished runs at this time.')
    parser.add_argument('--managed-source-root',type=Path,
                        help='Optional frozen managed-file snapshot corresponding to the executable; source gameplay data stays untouched.')
    parser.add_argument('--first-port',type=int,default=8870)
    parser.add_argument('--valid-runs-per-build',type=int,default=10)
    parser.add_argument('--comparison-build',action='append',choices=BUILDS,
                        help='Optional subset of independent build workers; omitted means all five.')
    parser.add_argument('--seed',type=int,action='append',help='Repeat exactly 10 times for an explicit seed set; cannot be used with --baseline.')
    return parser.parse_args(argv)


if __name__=='__main__':
    run(parse_arguments())
