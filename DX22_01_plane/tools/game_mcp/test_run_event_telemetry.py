from __future__ import annotations

import asyncio
import copy
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, patch

from build_profiles import load_build_profiles
from collect_fixed_balance_runs import (
    _event_effect_metrics,
    _fallback_deck_observation,
    extract_run_record,
    play_current_run,
)
from test_run_event_policy import ball, choice, configure, state, target


class RunEventTelemetryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profiles, _ = load_build_profiles(Path(__file__).with_name("build_profiles.json"))

    def play(self, states, responses, maximum_steps=10):
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=states)), patch(
            "collect_fixed_balance_runs.call", AsyncMock(side_effect=responses)) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", maximum_steps, 1))
        return result, send.await_args_list

    def test_early_rejection_retains_latest_observed_deck_and_player_without_replay(self):
        observed = {"scene": "battle", "sequence": 32, "published_at_unix_ms": 12345,
            "player": {"current_hp": 18, "max_hp": 30, "money": 45},
            "deck_balls": [ball(9, "player_vampire"), ball(10, "player_ultimate_guard")],
            "available_actions": ["fire_planned_shot"],
            "recommended_action": {"action": "fire_planned_shot", "candidate_id": "p", "state_key": "s"}}
        result, calls = self.play([observed] * 3, [{"ok": False, "reason": "stale_state"}] * 3)
        self.assertEqual(result["reason"], "repeated_shared_shot_rejection")
        self.assertEqual([card["instance_id"] for card in result["final_deck_state"]], [9, 10])
        self.assertEqual(result["last_observed_player"], {"current_hp": 18, "max_hp": 30, "money": 45, "progress": None})
        self.assertEqual((result["hp"], result["max_hp"], result["money"]), (18, 30, 45))
        observation = result["final_deck_observation"]
        self.assertEqual((observation["source"], observation["sequence"], observation["published_at_unix_ms"]), ("mcp_state", 32, 12345))
        self.assertEqual(observation["scope"], "last_observed_state")
        self.assertFalse(observation["is_terminal_snapshot"])
        self.assertEqual(observation["limitation"], "commands_may_complete_after_observation")
        self.assertEqual(len(calls), 3)

    def test_empty_reads_at_step_limit_preserve_last_nonempty_observation(self):
        observed = {"scene": "battle", "sequence": 12, "published_at_unix_ms": 10000,
            "player": {"current_hp": 7, "max_hp": 25, "money": 40},
            "deck_balls": [ball(90, "player_vampire")], "available_actions": []}
        summary, calls = self.play([observed, {}, {}], [], maximum_steps=2)
        self.assertEqual(summary["reason"], "maximum_steps")
        self.assertEqual(summary["final_deck_state"][0]["instance_id"], 90)
        self.assertEqual((summary["hp"], summary["max_hp"], summary["money"]), (7, 25, 40))
        self.assertEqual(summary["final_deck_observation"]["sequence"], 12)
        self.assertEqual(summary["final_deck_observation"]["published_at_unix_ms"], 10000)
        self.assertEqual(summary["final_deck_observation"]["scope"], "last_observed_state")
        self.assertEqual(summary["final_deck_observation"]["limitation"], "commands_may_complete_after_observation")
        self.assertEqual(len(calls), 0)

    def test_forge_toggle_and_application_responses_remain_distinct_after_defeat(self):
        initial = state("ultimate_forge")
        configure(initial, choice("forge", required_targets=2,
            targets=[target(card) for card in initial["deck_balls"]],
            ball_preview=ball(0, "player_ultimate_standard", attack=4)))
        selected = copy.deepcopy(initial)
        selected["run_event"].update(selection_choice=0, selected_instance_ids=[1])
        ready = copy.deepcopy(selected)
        ready["run_event"]["selected_instance_ids"] = [1, 2]
        pending = copy.deepcopy(ready)
        pending["available_actions"] = ["continue_run_event"]
        pending["run_event"]["result"] = {"pending": True, "repeatable": False}
        terminal = {"scene": "result", "player": {"current_hp": 0, "max_hp": 60, "money": 100},
            "sequence": 99, "deck_balls": [*initial["deck_balls"][2:], ball(8, "player_ultimate_standard")],
            "run_progress": {"final_boss_defeated": False}}
        responses = [
            {"ok": True, "event_action_status": "target_selected", "selected_instance_ids": [1], "result_pending": False},
            {"ok": True, "event_action_status": "target_selected", "selected_instance_ids": [1, 2], "result_pending": False},
            {"ok": True, "event_action_status": "effect_applied", "selected_instance_ids": [], "result_pending": True,
             "event_result": {"pending": True, "hp_before": 45, "hp_after": 45, "max_hp_before": 60, "max_hp_after": 60}},
            {"ok": True},
        ]
        summary, _ = self.play([initial, selected, ready, pending, terminal], responses)
        self.assertFalse(summary["completed"])
        trace = summary["event_decision_history"]
        self.assertEqual([entry["event_action_status"] for entry in trace], ["target_selected", "target_selected", "effect_applied"])
        self.assertEqual([entry["effect_applied"] for entry in trace], [False, False, True])
        self.assertEqual(trace[1]["selected_instance_ids_after"], [1, 2])
        self.assertEqual(trace[2]["event_result"]["max_hp_after"], 60)
        self.assertEqual(trace[2]["max_hp_before"], 60)
        self.assertEqual(summary["final_deck_state"][-1]["definition_id"], "player_ultimate_standard")
        self.assertTrue(summary["final_deck_observation"]["is_terminal_snapshot"])

    def test_cancel_response_is_not_counted_as_effect_application(self):
        initial = state("blood_pact")
        configure(initial, choice("blood_pact", required_targets=5,
            targets=[target(card) for card in initial["deck_balls"]],
            ball_preview={**ball(0, "player_vampire"), "direct_contact_heal": 1}))
        initial["run_event"].update(selection_choice=0, selected_instance_ids=[1, 2, 3, 4, 5])
        terminal = {"scene": "result", "deck_balls": initial["deck_balls"], "run_progress": {"final_boss_defeated": False}}
        response = {"ok": True, "event_action_status": "selection_cancelled", "selected_instance_ids": [], "result_pending": False}
        summary, calls = self.play([initial, terminal], [response])
        self.assertEqual(calls[0].args[2]["target_index"], -2)
        trace = summary["event_decision_history"][0]
        self.assertFalse(trace["effect_applied"])
        self.assertEqual(trace["command_response"], response)

    def test_legacy_fallback_reports_snapshot_origin_and_does_not_apply_later_events(self):
        run = {"initial_player": {"deck": [{"id": "player_standard", "instance_id": 1}]},
            "stages": [{"stage_index": 2, "elapsed_from_run_start_ms": 500,
                "stage_context": {"deck": [{"id": "player_standard", "instance_id": 1, "upgrade_level": 1}]}}],
            "events": [{"event_type": "run_event_choice", "elapsed_from_run_start_ms": 900,
                "details": {"effect": "blood_pact", "transformed_instances": [
                    {"instance_id": 1, "result_instance_id": 9, "definition_id": "player_vampire", "upgrade_level": 0}]}}]}
        deck, observation = _fallback_deck_observation(run)
        self.assertEqual(deck[0]["id"], "player_standard")
        self.assertEqual(deck[0]["instance_id"], 1)
        self.assertEqual(observation["source"], "last_stage_start_snapshot")
        self.assertFalse(observation["is_terminal_snapshot"])
        self.assertEqual(observation["limitation"], "later_events_and_rewards_are_not_replayed")
        self.assertEqual(_event_effect_metrics(run["events"])["observed_generated_balls"], {"player_vampire": 1})
        run.pop("stages")
        self.assertEqual(_fallback_deck_observation(run)[1]["source"], "initial_player_snapshot")

    def test_conversion_outputs_are_counted_by_unique_result_id_and_legacy_gaps_stay_unknown(self):
        events = [{"event_type": "run_event_choice", "details": {"effect": "forge", "transformed_instances": [
            {"instance_id": i, "result_instance_id": 9, "definition_id": "player_ultimate_standard", "upgrade_level": 0}
            for i in (1, 2)]}},
            {"event_type": "run_event_choice", "details": {"effect": "blood_pact", "transformed_instances": [
                {"instance_id": i, "result_instance_id": i + 10, "definition_id": "player_vampire", "upgrade_level": 0}
                for i in range(3, 8)]}},
            {"event_type": "run_event_choice", "details": {"effect": "forge", "transformed_instances": [
                {"instance_id": 20, "definition_id": "player_ultimate_guard"}]}}]
        metrics = _event_effect_metrics(events)
        self.assertEqual(metrics["observed_generated_balls"], {"player_ultimate_standard": 1, "player_vampire": 5})
        self.assertEqual([item["observed_output_count"] for item in metrics["conversions"]], [1, 5, 0])
        self.assertFalse(metrics["conversions"][-1]["output_identity_complete"])

    def test_native_duplication_counts_once_without_inventing_missing_identity(self):
        events = [{"event_type": "run_event_choice", "details": {"effect": "duplicate", "target_instance_id": 7}},
                  {"event_type": "mcp_build_decision", "details": {"effect": "duplicate", "target_instance_id": 7}}]
        metrics = _event_effect_metrics(events)
        self.assertEqual(metrics["duplication_count"], 1)
        self.assertEqual(metrics["duplications"][0]["target_instance_id"], 7)
        self.assertIsNone(metrics["duplications"][0]["definition_id"])
        self.assertIsNone(metrics["duplications"][0]["result_instance_id"])
        self.assertFalse(metrics["duplications"][0]["identity_complete"])

    def test_grindstone_counts_only_native_trigger_events_and_accepts_both_payload_names(self):
        acquisition = {"acquired": True, "auto_upgrade_triggered": True, "hp_cost": 2,
            "instance_id": 9, "ball_id": "player_heavy", "upgrade_level_before": 0, "upgrade_level_after": 1}
        events = [{"event_type": "portable_grindstone", "details": {"source": source, "hp_cost": 2, key: acquisition}}
                  for source, key in (("shop", "acquisition"), ("four_crests", "ball_acquisition"))]
        events.extend([
            {"event_type": "run_event_choice", "details": {"effect": "acquire", "ball_acquisition": acquisition}},
            {"event_type": "ball_acquired", "details": {"ball_acquisition": acquisition}},
            {"event_type": "portable_grindstone", "details": {"hp_cost": 2,
                "ball_acquisition": {**acquisition, "auto_upgrade_triggered": False}}},
            {"event_type": "run_event_choice", "details": {"effect": "upgrade", "target_instance_id": 3}},
        ])
        before = copy.deepcopy(events)
        metrics = _event_effect_metrics(events)
        self.assertEqual(metrics["portable_grindstone"]["trigger_count"], 2)
        self.assertEqual(metrics["portable_grindstone"]["hp_cost_total"], 4)
        self.assertEqual(metrics["portable_grindstone"]["triggers"][1]["upgrade_level_after"], 1)
        self.assertEqual(metrics["event_upgrade_count"], 1)
        self.assertEqual(events, before)

    def test_record_prefers_observed_summary_and_keeps_legacy_acquisition_meaning(self):
        from test_collect_fixed_balance_runs import ComparisonCollectionTests

        run, summary = ComparisonCollectionTests.heavy_run()
        summary["final_deck_state"] = [ball(50, "player_vampire")]
        summary["final_deck_observation"] = {"source": "mcp_state", "sequence": 900, "is_terminal_snapshot": True}
        run["events"].extend([
            {"event_type": "run_event_choice", "details": {"effect": "duplicate", "target_instance_id": 7}},
            {"event_type": "run_event_choice", "details": {"effect": "forge", "transformed_instances": [
                {"instance_id": 7, "result_instance_id": 50, "definition_id": "player_vampire", "upgrade_level": 0}]}}])
        record = extract_run_record(run, summary, "test.json")
        self.assertEqual(record["final_deck"][0]["instance_id"], 50)
        self.assertEqual(record["final_deck_observation"]["sequence"], 900)
        self.assertEqual(record["event_effects"]["duplication_count"], 1)
        self.assertEqual(record["acquired_balls"], {"player_chain_impact": 1})


if __name__ == "__main__":
    unittest.main()
