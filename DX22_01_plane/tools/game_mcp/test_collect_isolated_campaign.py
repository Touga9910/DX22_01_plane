import copy
import io
import json
import shutil
import subprocess
import tempfile
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch
import collect_isolated_campaign as campaign
from collect_isolated_campaign import (validate_entry, campaign_seeds, cleanup_children,
    parse_arguments, campaign_variant, campaign_deadline, collector_command, validate_collected_variant,
    campaign_builds, campaign_pairs)


class CampaignConditionTests(unittest.TestCase):
    def test_private_stop_request_uses_the_same_bounded_stop_path(self):
        with tempfile.TemporaryDirectory() as folder:
            request = Path(folder) / 'stop_requested'
            now = datetime.now(timezone.utc)
            deadline = now + timedelta(minutes=1)
            self.assertIsNone(campaign.campaign_stop_reason(deadline, request, now))
            self.assertEqual(campaign.campaign_stop_reason(deadline, request, deadline), 'deadline')
            request.write_text('stop owned private campaign', encoding='utf-8')
            self.assertEqual(campaign.campaign_stop_reason(deadline, request, now), 'requested')

    def test_worker_subset_keeps_default_five_and_rejects_invalid_pairing(self):
        self.assertEqual(campaign_builds(None), ('standard', 'heavy', 'pierce', 'bounce', 'anchor'))
        self.assertEqual(campaign_builds(['heavy', 'anchor']), ('heavy', 'anchor'))
        for builds in (['unknown'], ['heavy', 'heavy']):
            with self.subTest(builds=builds), self.assertRaises(ValueError):
                campaign_builds(builds)
        with self.assertRaisesRegex(ValueError, 'all five'):
            campaign_builds(['heavy'], has_baseline=True)
        self.assertEqual(campaign_pairs([1001], ['standard', 'heavy', 'pierce']),
                         {(1001, 'standard'), (1001, 'heavy'), (1001, 'pierce')})
        self.assertEqual(len(campaign_pairs(range(1001, 1011), campaign_builds(None))), 50)

    def test_default_fixed_and_explicit_ordinary_condition(self):
        base = ['--output', 'new', '--exe', 'game.exe', '--version', 'B0016']
        self.assertEqual(parse_arguments(base).validation_variant, 'fixed')
        args = parse_arguments(base + ['--validation-variant', 'normal_play_1112'])
        config = {'variants': [{'id': 'fixed'}, {'id': 'normal_play_1112'}]}
        variant = campaign_variant(args.validation_variant, config)
        argv = collector_command('python.exe', Path('tools'), 'http://127.0.0.1:8870/mcp',
                                 'heavy', 2, variant, Path('batch'), Path('logs'), [1001, 1002])
        self.assertEqual(argv[argv.index('--validation-variant') + 1], 'normal_play_1112')
        self.assertEqual(argv[-4:], ['--comparison-seed', '1001', '--comparison-seed', '1002'])

    def test_unknown_condition_is_rejected_before_launch(self):
        for value in ('', 'misspelled', None):
            with self.subTest(value=value), self.assertRaises(ValueError):
                campaign_variant(value, {'variants': [{'id': 'fixed'}]})

    def test_baseline_with_different_condition_cannot_be_compared(self):
        config = {'variants': [{'id': 'fixed'}, {'id': 'normal_play_1112'}]}
        with self.assertRaisesRegex(ValueError, 'same validation'):
            campaign_variant('normal_play_1112', config, baseline_variant='fixed')
        self.assertEqual(campaign_variant('fixed', config, baseline_variant='fixed'), 'fixed')

    def test_accepted_and_native_conditions_must_both_match(self):
        record = {'validation_variant': 'normal_play_1112'}
        raw = {'run_context': {'validation': {'variant_id': 'normal_play_1112'}}}
        validate_collected_variant(record, raw, 'normal_play_1112')
        with self.assertRaises(ValueError):
            validate_collected_variant(record, raw, 'fixed')
        with self.assertRaises(ValueError):
            validate_collected_variant(record, {'run_context': {}}, 'normal_play_1112')

    def test_deadline_requires_a_future_timezone_aware_time(self):
        future = datetime.now(timezone.utc) + timedelta(hours=1)
        self.assertEqual(campaign_deadline(future.isoformat()), future)
        self.assertIsNone(campaign_deadline(None))
        for value in ((future - timedelta(days=1)).isoformat(), future.replace(tzinfo=None).isoformat()):
            with self.subTest(value=value), self.assertRaises(ValueError):
                campaign_deadline(value)

    def test_startup_crossing_deadline_cleans_first_game_without_starting_collectors(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            project = root / 'project'
            data = project / 'assets/data'
            data.mkdir(parents=True)
            (project / 'shader').mkdir()
            (project / 'tools/game_mcp').mkdir(parents=True)
            (project / 'saves').mkdir()
            (project / 'saves/profile_progress.json').write_text('{}', encoding='utf-8')
            for name, value in {
                'balance_version.json': {'current_version': 'B0017', 'managed_files': []},
                'balance_validation.json': {'variants': [{'id': 'fixed'}]},
                'player_status.json': {'balls': []},
                'nonmanaged_probe.json': {'source': 'frozen'},
            }.items():
                (data / name).write_text(json.dumps(value), encoding='utf-8')
            frozen = root / 'frozen'
            shutil.copytree(data, frozen / 'assets/data')
            (data / 'balance_version.json').write_text(json.dumps(
                {'current_version': 'B9999', 'managed_files': []}), encoding='utf-8')
            (data / 'balance_validation.json').write_text(json.dumps(
                {'variants': [{'id': 'live-only'}]}), encoding='utf-8')
            (data / 'nonmanaged_probe.json').write_text('{"source":"live"}', encoding='utf-8')
            exe = root / 'game.exe'
            exe.write_bytes(b'not executed')
            before = datetime.now(timezone.utc)
            deadline = before + timedelta(minutes=1)
            clock = [before]
            class Clock(datetime):
                @classmethod
                def now(cls, *args):
                    return clock[0]
            args = parse_arguments(['--output', str(root/'output'), '--exe', str(exe),
                '--version', 'B0017', '--policy-audit', '--comparison-build', 'standard',
                '--managed-source-root', str(frozen), '--valid-runs-per-build', '1',
                '--seed', '1001', '--deadline', deadline.isoformat()])
            child = Mock(pid=1234)
            child.poll.return_value = None
            child.wait.return_value = 0
            session = Mock()
            session.launch.return_value = child
            session.cleanup.return_value = {'exit_code': 0, 'errors': []}
            def make_session(folder, condition):
                session.folder = folder
                return session
            def observe():
                clock[0] = deadline + timedelta(seconds=1)
                state_path = session.folder / 'runtime/game_mcp/game_state.json'
                state_path.parent.mkdir(parents=True)
                state_path.write_text(json.dumps({'scene': 'title', 'catalog_balls': []}), encoding='utf-8')
            session.observe.side_effect = observe
            native = SimpleNamespace(kernel32=SimpleNamespace(SetThreadExecutionState=Mock()))
            with patch.object(campaign, 'PROJECT', project), patch.object(campaign, 'datetime', Clock), \
                 patch.object(campaign, 'Session', side_effect=make_session) as create_session, \
                 patch.object(campaign.subprocess, 'Popen') as popen, \
                 patch.object(campaign.ctypes, 'windll', native, create=True):
                campaign.run(args)
            create_session.assert_called_once()
            session.cleanup.assert_called_once()
            popen.assert_not_called()
            status = json.loads((args.output / 'overnight_status.json').read_text(encoding='utf-8-sig'))
            self.assertEqual(status['state'], 'deadline_reached')
            self.assertFalse(status['finished_campaign'])
            self.assertEqual(status['completed_runs_by_build'], {'standard': 0})
            self.assertEqual(status['incomplete_pairs_excluded'], [{'seed': 1001, 'build': 'standard'}])
            self.assertEqual(json.loads((args.output/'isolated/standard/assets/data/nonmanaged_probe.json').read_text()),
                             {'source': 'frozen'})
            self.assertEqual(json.loads((args.output/'policy_snapshot/assets/data/balance_version.json').read_text())['current_version'], 'B0017')

    def test_final_record_validation_keeps_all_legacy_audits(self):
        record = {'validation_variant': 'fixed'}
        raw = {'balance_version': 'B0013', 'run_context': {'validation': {'variant_id': 'fixed'}}}
        with patch.object(campaign, 'audit_run') as finish, \
             patch.object(campaign, 'audit_strong_run') as strong, \
             patch.object(campaign, 'audit_supply_run') as supply:
            campaign.validate_campaign_record(record, raw, version='B0013', variant='fixed', policy_audit=True)
        finish.assert_called_once_with(raw, strict=True)
        strong.assert_called_once_with(raw)
        supply.assert_called_once_with(raw)

    def test_final_record_with_changed_paired_entry_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            baseline = {'stages': [dict(stage_id='normal', stage_index=1, stage_type='normal',
                stage_result=dict(result='clear', player_damage_taken=1, total_shots=2))]}
            path = Path(folder) / 'baseline.json'
            path.write_text(json.dumps(baseline), encoding='utf-8')
            raw = copy.deepcopy(baseline)
            raw.update(balance_version='B0010', run_context={'validation': {'variant_id': 'fixed'}})
            raw['stages'][0]['stage_result']['total_shots'] = 3
            with self.assertRaisesRegex(ValueError, 'Pre-boss'):
                campaign.validate_campaign_record({'validation_variant': 'fixed'}, raw,
                    version='B0010', variant='fixed', policy_audit=False, baseline_path=path)


class CampaignSeedsTests(unittest.TestCase):
    def test_explicit_small_paired_run_target(self):
        self.assertEqual(campaign_seeds([5,6,9],target=3),[5,6,9])
        with self.assertRaises(ValueError):campaign_seeds([5,6],target=3)
        with self.assertRaises(ValueError):campaign_seeds(None,target=0)
    def test_explicit_seed_order_is_preserved(self):
        seeds = list(range(2026112110, 2026112100, -1))
        self.assertEqual(campaign_seeds(seeds), seeds)
        self.assertEqual(campaign_seeds(None), list(range(1001, 1011)))

    def test_invalid_or_paired_override_is_rejected(self):
        for seeds in ([1] * 10, list(range(9)), list(range(11)), list(range(9)) + [-1], list(range(9)) + [2**32]):
            with self.subTest(seeds=seeds), self.assertRaises(ValueError):
                campaign_seeds(seeds)
        with self.assertRaisesRegex(ValueError, 'paired'):
            campaign_seeds(list(range(10)), object())


class PairedEntryTests(unittest.TestCase):
    def baseline(self):
        return dict(stages=[dict(stage_id='normal',stage_index=1,stage_type='normal',
            stage_result=dict(result='clear',player_damage_taken=3,total_shots=2)),
            dict(stage_id='boss',stage_index=2,stage_type='boss',stage_start=dict(player_hp=47),
            stage_context=dict(deck=[dict(id='player_standard',upgrade_level=2)],owned_relics=['Power Core']))])

    def test_boss_damage_changes_are_allowed_but_entry_shuffle_is_rejected(self):
        before=self.baseline();after=copy.deepcopy(before)
        after['stages'][1]['stage_result']=dict(result='clear',player_damage_taken=7,total_shots=8)
        validate_entry(before,after)
        after['stages'][1]['stage_context']['deck'][0]['upgrade_level']=1
        with self.assertRaisesRegex(ValueError,'Boss entry'):
            validate_entry(before,after)

    def test_route_damage_mismatch_is_rejected(self):
        before=self.baseline();after=copy.deepcopy(before)
        after['stages'][0]['stage_result']['player_damage_taken']=4
        with self.assertRaisesRegex(ValueError,'Pre-boss'):
            validate_entry(before,after)


class ChildCleanupTests(unittest.TestCase):
    def test_terminated_child_is_waited_for_before_returning(self):
        child = Mock()
        child.wait.side_effect = [subprocess.TimeoutExpired('child', 10), 0]
        stream = io.StringIO()
        cleanup_children([child], [stream])
        self.assertEqual(child.wait.call_count, 2)
        child.terminate.assert_called_once_with()
        child.kill.assert_not_called()
        self.assertTrue(stream.closed)

    def test_child_ignoring_termination_is_killed_and_reaped(self):
        child = Mock()
        child.wait.side_effect = [subprocess.TimeoutExpired('child', 10),
                                 subprocess.TimeoutExpired('child', 5), 0]
        cleanup_children([child], [])
        self.assertEqual(child.wait.call_count, 3)
        child.terminate.assert_called_once_with()
        child.kill.assert_called_once_with()

    def test_one_child_failure_still_cleans_remaining_children_and_streams(self):
        failed, healthy = Mock(), Mock()
        failed.wait.side_effect = OSError('unavailable child')
        stream = io.StringIO()
        with self.assertRaisesRegex(RuntimeError, 'cleanup failed'):
            cleanup_children([failed, healthy], [stream])
        healthy.wait.assert_called_once_with(timeout=10)
        self.assertTrue(stream.closed)


if __name__=='__main__':unittest.main()
