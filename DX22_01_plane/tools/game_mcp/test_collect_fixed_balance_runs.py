from __future__ import annotations

import asyncio
import copy
import json
import tempfile
import unittest
import httpx
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import ANY, AsyncMock, patch

from build_profiles import load_build_profiles
from collect_fixed_balance_runs import (
    BALL_ABILITY_EVENTS,
    BUILD_MECHANIC_EVENTS,
    BUILD_TARGET_BALLS,
    SUPPORT_BALLS,
    aggregate_build_records,
    call,
    catalog_candidate,
    choose_shot_type,
    collect_comparison_suite,
    extract_run_record,
    ensure_comparison_run_started,
    midboss_relic_candidate,
    offered_ball_score,
    is_terminal_summary,
    paired_seed_metrics,
    play_current_run,
    response_player_level,
    run_event_decision,
    run_mcp_operation_with_retries,
    set_and_confirm_player_level,
    tool_result,
    upgrade_candidate,
    validate_comparison_record,
    validate_resume_inputs,
    write_comparison_outputs,
    McpRetryExhausted,
    _write_comparison_status,
    _known_terminal_event_money_is_unusable,
)


class BuildCollectorDecisionTests(unittest.TestCase):
    def test_all_runtime_balls_have_usage_and_ability_measurement_contracts(self) -> None:
        catalog_path = Path(__file__).resolve().parents[2] / "assets/data/player_status.json"
        catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
        runtime_ids = {ball["id"] for ball in catalog["balls"]}
        tracked_ids = {
            definition_id
            for definition_ids in BUILD_TARGET_BALLS.values()
            for definition_id in definition_ids
        }
        self.assertEqual(runtime_ids, tracked_ids | set(SUPPORT_BALLS))
        self.assertTrue(tracked_ids.isdisjoint(SUPPORT_BALLS))
        self.assertEqual(runtime_ids, set(BALL_ABILITY_EVENTS))

    def test_guard_shield_resolutions_are_measured_as_universal_support(self) -> None:
        from collect_fixed_balance_runs import _ball_ability_activation_counts

        gained = {"event_type": "player_shield_gained", "details": {"amount": 3}}
        counts = _ball_ability_activation_counts([
            {"ball_id": "player_guard", "shot_events": [gained, gained]},
            {"ball_id": "player_guard", "shot_events": []},
            {"ball_id": "player_standard", "shot_events": [gained]},
        ])
        self.assertEqual(counts["player_guard"], 2)
        self.assertEqual(counts["player_standard"], 0)
        self.assertNotIn("player_guard", {ball for balls in BUILD_TARGET_BALLS.values() for ball in balls})

    def test_mechanic_event_names_match_runtime_contract(self) -> None:
        all_events = {
            event_name
            for event_names in BUILD_MECHANIC_EVENTS.values()
            for event_name in event_names
        }
        self.assertNotIn("heavy_collision_recorded", all_events)
        self.assertNotIn("pierce_trace_used", all_events)
        self.assertNotIn("ricochet_finisher_triggered", all_events)
        self.assertNotIn("anchor_enemy_transfer", all_events)
        self.assertIn("pinball_activated", all_events)
        self.assertIn("reflection_setup_armed", all_events)
        self.assertIn("origin_anchor_return_armed", all_events)
        runtime_source = "\n".join(
            path.read_bytes().decode("utf-8", errors="ignore")
            for path in Path(__file__).resolve().parents[2].glob("*.cpp")
        )
        ability_events = {
            event_name
            for event_names in BALL_ABILITY_EVENTS.values()
            for event_name in event_names
        }
        for event_name in all_events | ability_events:
            self.assertIn(f'"{event_name}"', runtime_source)

    def test_zero_minion_launch_attempt_is_not_an_activation(self) -> None:
        from collect_fixed_balance_runs import _ball_ability_activation_counts

        counts = _ball_ability_activation_counts([{
            "ball_id": "player_minion_finisher",
            "shot_events": [{
                "event_type": "pierce_minions_launched",
                "details": {"consumed": 0, "minion_count": 0},
            }],
        }])
        self.assertEqual(counts["player_minion_finisher"], 0)

    def test_tool_result_accepts_single_and_double_result_envelopes(self) -> None:
        state = {"scene": "title", "available_actions": ["start_new_run"]}
        single = SimpleNamespace(
            isError=False,
            structuredContent={"result": state},
        )
        double = SimpleNamespace(
            isError=False,
            structuredContent={"result": {"result": state}},
        )
        double_with_metadata = SimpleNamespace(
            isError=False,
            structuredContent={
                "result": {"result": state},
                "structuredContentVersion": 1,
            },
        )
        self.assertEqual(tool_result(single), state)
        self.assertEqual(tool_result(double), state)
        self.assertEqual(tool_result(double_with_metadata), state)

    def test_start_resume_accepts_run_that_appears_between_state_reads(self) -> None:
        old_result = {
            "scene": "result",
            "balance_validation": {"run_seed": 1002},
            "mcp_control": {"build_profile": {
                "id": "standard", "settings_hash": "hash",
            }},
        }
        requested_run = {
            "scene": "battle",
            "balance_validation": {"run_seed": 1003},
            "mcp_control": {"build_profile": {
                "id": "standard", "settings_hash": "hash",
            }},
        }
        with patch(
            "collect_fixed_balance_runs.get_state",
            new_callable=AsyncMock,
        ) as read:
            with patch(
                "collect_fixed_balance_runs.call",
                new_callable=AsyncMock,
            ) as send:
                read.side_effect = [old_result, requested_run, requested_run]
                result = asyncio.run(ensure_comparison_run_started(
                    object(), 1003, "standard", "hash", "fixed",
                ))
        self.assertTrue(result["resumed"])
        send.assert_not_awaited()

    def test_collection_continues_after_a_normal_loss(self) -> None:
        self.assertTrue(is_terminal_summary({"completed": False, "reason": "run_ended_before_boss_defeat"}))
        self.assertTrue(is_terminal_summary({"completed": True, "reason": "final_boss_defeated"}))
        self.assertFalse(is_terminal_summary({"completed": False, "reason": "maximum_steps_reached"}))

    def test_start_waits_for_result_scene_to_leave_after_seed_reset(self):
        old = {"scene": "result", "balance_validation": {"run_seed": 1001},
               "mcp_control": {"build_profile": {"id": "standard", "settings_hash": "hash"}}}
        fading = copy.deepcopy(old)
        fading["balance_validation"]["run_seed"] = 1002
        active = copy.deepcopy(fading)
        active["scene"] = "stage_select"
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=[old, old, fading, active])), \
             patch("collect_fixed_balance_runs._select_build_before_run", AsyncMock()), \
             patch("collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": True})) as send, \
             patch("collect_fixed_balance_runs.asyncio.sleep", AsyncMock()):
            result = asyncio.run(ensure_comparison_run_started(
                object(), 1002, "standard", "hash", "fixed"))
        self.assertEqual(result["state"]["scene"], "stage_select")
        self.assertEqual(send.await_count, 1)

    def setUp(self) -> None:
        path = Path(__file__).resolve().parent / "build_profiles.json"
        self.profiles, _ = load_build_profiles(path)

    def test_each_build_selects_its_priority_catalog_ball(self) -> None:
        catalog = [
            {"index": index, "definition_id": definition_id}
            for index, definition_id in enumerate((
                "player_standard",
                "player_heavy",
                "player_pierce",
                "player_bounce",
                "player_anchor",
            ))
        ]
        state = {"catalog_balls": catalog}
        expected = {
            "standard": "player_standard",
            "heavy": "player_heavy",
            "pierce": "player_pierce",
            "bounce": "player_bounce",
            "anchor": "player_anchor",
        }
        for profile_id, definition_id in expected.items():
            with self.subTest(profile_id=profile_id):
                selected = catalog_candidate(
                    state,
                    self.profiles[profile_id],
                )
                self.assertIsNotNone(selected)
                self.assertEqual(selected["definition_id"], definition_id)

    def test_upgrade_priority_precedes_upgrade_level(self) -> None:
        state = {
            "deck_balls": [
                {
                    "instance_id": "standard-low",
                    "definition_id": "player_standard",
                    "upgrade_level": 0,
                    "can_upgrade": True,
                    "status": {"attack": 1},
                },
                {
                    "instance_id": "heavy-high",
                    "definition_id": "player_heavy",
                    "upgrade_level": 1,
                    "can_upgrade": True,
                    "status": {"attack": 2},
                },
            ]
        }
        selected = upgrade_candidate(state, self.profiles["heavy"])
        self.assertEqual(selected["instance_id"], "heavy-high")

    def test_pierce_score_rewards_multi_enemy_pierce(self) -> None:
        offer = {
            "definition_id": "player_pierce",
            "status": {
                "attack": 1,
                "defense": 0,
                "mass": 1,
                "restitution": 0,
                "pierce": True,
            },
        }
        policy = self.profiles["pierce"]
        self.assertGreater(
            offered_ball_score(offer, policy, 2),
            offered_ball_score(offer, policy, 1),
        )

    def test_bounce_uses_bank_only_when_skill_allows_it(self) -> None:
        state = {"mcp_control": {"allow_bank_shots": True}}
        self.assertEqual(
            choose_shot_type(state, self.profiles["bounce"], "damage", 0),
            "bank",
        )
        state["mcp_control"]["allow_bank_shots"] = False
        self.assertEqual(
            choose_shot_type(state, self.profiles["bounce"], "damage", 0),
            "direct",
        )

    def midboss_state(self) -> dict:
        return {
            "scene": "battle",
            "game_state": "clear_reward",
            "available_actions": ["choose_relic"],
            "player": {"current_hp": 13, "max_hp": 50, "money": 0},
            "relics": [
                {"index": 0, "name": "Power Core", "price": 0},
                {"index": 1, "name": "Guard Core", "price": 0,
                 "owned": True, "midboss_offered": True},
                {"index": 4, "name": "緊急修理キット", "price": 20,
                 "midboss_offered": True},
                {"index": 5, "name": "精密照準器", "price": 18,
                 "midboss_offered": True},
                {"index": 7, "name": "貫通過給機", "price": 22,
                 "midboss_offered": True},
            ],
        }

    def test_midboss_reward_is_free_and_prefers_survival_at_low_hp(self) -> None:
        state = self.midboss_state()
        original = copy.deepcopy(state)
        choice = midboss_relic_candidate(state, self.profiles, "standard")
        self.assertEqual(choice["index"], 4)
        self.assertEqual(choice["breakdown"]["price_pressure"], 0)
        self.assertEqual(state, original)

    def test_midboss_reward_excludes_unoffered_and_owned_relics(self) -> None:
        state = self.midboss_state()
        state["relics"] = state["relics"][:2]
        self.assertIsNone(
            midboss_relic_candidate(state, self.profiles, "standard"),
        )

    def test_collector_selects_midboss_relic_before_normal_reward(self) -> None:
        state = self.midboss_state()
        # Even if both are exposed, the midboss reward must be resolved first.
        state["available_actions"].append("choose_reward")
        normal_reward = {
            "scene": "battle", "available_actions": ["choose_reward"],
            "build_decision": {"clear_reward": {"recommended": {
                "reward": "extra_money", "score": 1,
            }}},
        }
        with patch("collect_fixed_balance_runs.get_state", new_callable=AsyncMock) as read:
            with patch("collect_fixed_balance_runs.call", new_callable=AsyncMock) as send:
                read.side_effect = [
                    state,
                    normal_reward,
                    {"scene": "battle", "available_actions": [], "deck_balls": []},
                    {"scene": "result", "run_progress": {"final_boss_defeated": True}},
                ]
                send.return_value = {"ok": True}
                result = asyncio.run(play_current_run(
                    object(), "intermediate", "standard",
                    self.profiles["standard"], self.profiles, "test", 3, 1,
                ))
        self.assertTrue(result["completed"])
        self.assertEqual(result["actions"], 2)
        self.assertEqual(result["transient_errors"], 0)
        self.assertEqual([item.args[1] for item in send.await_args_list],
                         ["choose_relic", "choose_reward"])
        self.assertEqual(send.await_args_list[0].args[2]["relic_index"], 4)

    def test_collector_can_leave_a_run_event(self):
        event = {"scene": "event", "available_actions": ["choose_run_event", "continue_to_battle"]}
        result_scene = {"scene": "result", "run_progress": {"final_boss_defeated": True}}
        with (
            patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=[event, result_scene])),
            patch("collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": True})) as send,
        ):
            result = asyncio.run(play_current_run(
                object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 2, 1,
            ))
        self.assertTrue(result["completed"])
        self.assertEqual(result["actions"], 1)
        self.assertEqual(send.await_args.args[1], "continue_to_battle")

    def event_state(self, hp=50, money=30, choices=None):
        return {
            "scene": "event", "available_actions": ["choose_run_event", "continue_to_battle"],
            "player": {"current_hp": hp, "max_hp": 50, "money": money},
            "deck_balls": [
                {"index": i, "instance_id": i + 1, "definition_id": "player_standard",
                 "upgrade_level": 0, "can_upgrade": True, "status": {"attack": 1}}
                for i in range(5)
            ],
            "run_event": {"event_id": "test_event", "choices": [*(choices or []),
                {"choice_index": len(choices or []), "effect_id": "leave", "enabled": True}]},
        }

    def test_event_policy_preserves_hp_reserve_before_upgrading(self):
        choices = [{"choice_index": 0, "effect_id": "upgrade", "enabled": True,
                    "hp_cost": 5, "money_cost": 0, "targets": [{"target_index": 0}]}]
        unsafe = run_event_decision(self.event_state(hp=25, choices=choices), self.profiles, "standard")
        safe = run_event_decision(self.event_state(hp=50, choices=choices), self.profiles, "standard")
        self.assertEqual(unsafe["effect_id"], "leave")
        self.assertEqual((safe["choice_index"], safe["target_index"]), (0, 0))

    def terminal_money_event_state(self):
        state = self.event_state(hp=32, money=5, choices=[{
            "choice_index": 0, "effect_id": "money", "enabled": True,
            "hp_cost": 6, "money_cost": 0, "amount": 12,
        }])
        state["run_map"] = {"active_node_id": 59, "nodes": [
            {"node_id": 59, "destination": "event", "next_node_ids": [62]},
            {"node_id": 62, "destination": "boss_preparation", "next_node_ids": [63]},
            {"node_id": 63, "destination": "final_boss", "next_node_ids": []},
        ]}
        return state

    def test_terminal_event_does_not_sell_hp_for_unspendable_money(self):
        state = self.terminal_money_event_state()
        self.assertTrue(_known_terminal_event_money_is_unusable(state))
        self.assertEqual(run_event_decision(state, self.profiles, "standard")["effect_id"], "leave")
        # Free money also carries no run value, without inventing a new effect.
        state["run_event"]["choices"][0]["hp_cost"] = 0
        self.assertEqual(run_event_decision(state, self.profiles, "standard")["effect_id"], "leave")
        # Healing is still useful in this terminal path.
        state["run_event"]["choices"][0].update(effect_id="heal", amount=3)
        self.assertEqual(run_event_decision(state, self.profiles, "standard")["effect_id"], "heal")

    def test_terminal_money_proof_covers_all_known_branches(self):
        for direct in (False, True):
            state = self.terminal_money_event_state()
            if direct:
                state["run_map"]["nodes"][0]["next_node_ids"] = [63]
            else:
                state["run_map"]["nodes"][0]["next_node_ids"].append(64)
                state["run_map"]["nodes"].append(
                    {"node_id": 64, "destination": "boss_preparation", "next_node_ids": [63]})
            self.assertTrue(_known_terminal_event_money_is_unusable(state))

    def test_event_money_keeps_existing_value_before_any_other_destination(self):
        for kind in ("shop", "battle", "midboss", "boss", "rest", "event", "unknown"):
            with self.subTest(kind=kind):
                state = self.terminal_money_event_state()
                state["run_map"]["nodes"][1]["destination"] = kind
                decision = run_event_decision(state, self.profiles, "standard")
                self.assertFalse(_known_terminal_event_money_is_unusable(state))
                self.assertEqual((decision["effect_id"], decision["score"]), ("money", 3))

    def test_event_money_does_not_guess_through_unknown_or_broken_graphs(self):
        graphs = [None, {}, {"nodes": []}]
        base = self.terminal_money_event_state()["run_map"]
        for change in ("missing_edge", "cycle", "missing_children", "duplicate", "missing_active",
                       "no_final", "dead_preparation", "unreachable_cycle"):
            graph = copy.deepcopy(base)
            if change == "missing_edge": graph["nodes"][1]["next_node_ids"] = [99]
            elif change == "cycle": graph["nodes"][1]["next_node_ids"] = [59]
            elif change == "missing_children": graph["nodes"][1].pop("next_node_ids")
            elif change == "duplicate": graph["nodes"].append(copy.deepcopy(graph["nodes"][1]))
            elif change == "missing_active": graph.pop("active_node_id")
            elif change == "no_final": graph["nodes"][0]["next_node_ids"] = []
            elif change == "dead_preparation": graph["nodes"][1]["next_node_ids"] = []
            else: graph["nodes"].append({"node_id":99,"destination":"event","next_node_ids":[99]})
            graphs.append(graph)
        for graph in graphs:
            with self.subTest(graph=graph):
                state = self.terminal_money_event_state()
                state["run_map"] = graph
                self.assertFalse(_known_terminal_event_money_is_unusable(state))
                self.assertEqual(run_event_decision(state, self.profiles, "standard")["score"], 3)

    def test_event_policy_uses_free_recovery_at_low_hp(self):
        state = self.event_state(hp=3, money=0, choices=[{
            "choice_index": 0, "effect_id": "heal", "enabled": True,
            "hp_cost": 0, "money_cost": 0, "amount": 3,
        }])
        self.assertEqual(run_event_decision(state, self.profiles, "heavy")["effect_id"], "heal")

    def test_event_policy_buys_missing_generator_and_preserves_upgrade_in_trade(self):
        state = self.event_state(choices=[{
            "choice_index": 0, "effect_id": "acquire", "enabled": True,
            "money_cost": 12, "catalog_index": 7,
        }])
        state["catalog_balls"] = [{"index": 7, "definition_id": "player_heavy", "status": {"attack": 1}}]
        self.assertEqual(run_event_decision(state, self.profiles, "heavy")["effect_id"], "acquire")
        state = self.event_state(choices=[{
            "choice_index": 0, "effect_id": "trade", "enabled": True,
            "money_cost": 5, "catalog_index": 0, "targets": [{"target_index": 0}],
        }])
        state["deck_balls"][0].update(upgrade_level=2, can_upgrade=False, status={"attack": 4})
        state["catalog_balls"] = [{"index": 0, "definition_id": "player_standard", "status": {"attack": 1}}]
        self.assertEqual(run_event_decision(state, self.profiles, "standard")["effect_id"], "leave")

    def test_event_policy_removes_redundant_ball_and_keeps_last_generator(self):
        state = self.event_state(choices=[{
            "choice_index": 0, "effect_id": "remove", "enabled": True,
            "money_cost": 10, "targets": [{"target_index": i} for i in range(6)],
        }])
        state["deck_balls"].append({
            "index": 5, "instance_id": 6, "definition_id": "player_heavy",
            "upgrade_level": 0, "can_upgrade": True, "status": {"attack": 1},
        })
        decision = run_event_decision(state, self.profiles, "heavy")
        self.assertEqual(decision["effect_id"], "remove")
        self.assertNotEqual(decision["target_index"], 5)

    def test_collector_confirms_result_without_reapplying_event(self):
        for repeatable in (False, True):
            with self.subTest(repeatable=repeatable):
                effect = "upgrade" if repeatable else "heal"
                choice = {"choice_index": 0, "effect_id": effect, "enabled": True}
                if repeatable:
                    choice.update(hp_cost=5, targets=[{"target_index": 0}])
                else:
                    choice.update(money_cost=8, amount=10)
                state = self.event_state(hp=50 if repeatable else 10, choices=[choice])
                pending = {**state, "available_actions": ["continue_run_event"],
                           "run_event": {"result": {"pending": True, "repeatable": repeatable}, "choices": []}}
                result_scene = {"scene": "result", "run_progress": {"final_boss_defeated": True}}
                with (
                    patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=[state, pending, result_scene])),
                    patch("collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": True})) as send,
                ):
                    result = asyncio.run(play_current_run(
                        object(), "intermediate", "standard", self.profiles["standard"],
                        self.profiles, "test", 3, 1,
                    ))
                self.assertTrue(result["completed"])
                self.assertEqual([item.args[1] for item in send.await_args_list],
                                 ["choose_run_event", "continue_run_event"])
                self.assertEqual(send.await_args_list[0].args[2],
                                 {"choice_index": 0, "target_index": 0 if repeatable else -1})
                self.assertEqual(send.await_args_list[1].args[2], {"repeat": repeatable})
                self.assertEqual(result["event_decision_history"][0]["effect_id"], effect)

    def test_collector_uses_boss_plan_without_legacy_enemy_targeting(self):
        state = {
            "scene": "battle", "boss_state": {"hp": 60},
            "available_actions": ["select_ball", "fire_shot", "fire_boss_shot"],
            "boss_shot_choices": {"state_key": "current", "recommended": {"candidate_id": "0:4"}},
        }
        with patch("collect_fixed_balance_runs.get_state", new_callable=AsyncMock) as read:
            with patch("collect_fixed_balance_runs.call", new_callable=AsyncMock) as send:
                read.side_effect = [state, {"scene": "result"}]
                send.return_value = {"ok": True}
                result = asyncio.run(play_current_run(
                    object(), "intermediate", "standard", self.profiles["standard"],
                    self.profiles, "test", 2, 1))
        self.assertEqual(result["shots"], 1)
        self.assertEqual([item.args[1] for item in send.await_args_list], ["fire_boss_shot"])
        self.assertEqual(send.await_args_list[0].args[2], {"candidate_id": "0:4", "state_key": "current"})

    def test_result_without_boss_defeat_is_not_a_completed_run(self):
        with patch("collect_fixed_balance_runs.get_state", new_callable=AsyncMock) as read:
            read.return_value = {"scene": "result", "run_progress": {"final_boss_defeated": False}}
            result = asyncio.run(play_current_run(
                object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 1, 1))
        self.assertFalse(result["completed"])
        self.assertEqual(result["reason"], "run_ended_before_boss_defeat")

    def test_collector_refreshes_target_after_selecting_ball(self):
        before = {
            "scene": "battle", "game_state": "aiming_direction",
            "available_actions": ["select_ball", "fire_shot"],
            "enemies": [{"target_id": "enemy:old", "attack": 1}],
            "offered_balls": [{"index": 1, "definition_id": "player_pierce"}],
            "build_decision": {"offered_ball_choices": {"recommended": {"index": 1}}},
            "shot_tactics": {"recommended_target_id": "enemy:old"},
            "recommended_action": {"action": "select_ball", "ball_index": 1},
        }
        after = {
            "scene": "battle", "game_state": "aiming_direction",
            "available_actions": ["select_ball", "fire_shot"],
            "offered_balls": [{"index": 1, "definition_id": "player_pierce", "selected": True}],
            "shot_tactics": {"recommended_target_id": "enemy:new"},
            "recommended_action": {"action": "fire_shot", "target_id": "enemy:new",
                                   "shot_goal": "damage", "shot_type": "direct"},
        }
        with patch("collect_fixed_balance_runs.get_state", new_callable=AsyncMock) as read:
            with patch("collect_fixed_balance_runs.call", new_callable=AsyncMock) as send:
                read.side_effect = [before, after, after, {"scene": "result", "run_progress": {"final_boss_defeated": True}}]
                send.return_value = {"ok": True}
                result = asyncio.run(play_current_run(
                    object(), "intermediate", "standard", self.profiles["standard"],
                    self.profiles, "test", 3, 1,
                ))
        self.assertTrue(result["completed"])
        self.assertEqual(send.await_args_list[0].args[1], "select_ball")
        fired = send.await_args_list[1].args[2]
        self.assertEqual(fired["target_id"], "enemy:new")
        self.assertEqual(fired["power_mode"], "auto")
        self.assertEqual(fired["shot_type"], "direct")


class ComparisonCollectionTests(unittest.TestCase):
    def test_repeated_rejected_reward_stops_instead_of_looping_forever(self) -> None:
        profiles, _ = load_build_profiles(Path(__file__).with_name("build_profiles.json"))
        state = {"scene": "battle", "player": {"progress": 3, "money": 20},
                 "available_actions": ["choose_reward"],
                 "build_decision": {"clear_reward": {"recommended": {
                     "reward": "new_ball", "offer_index": 0}}}}
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(return_value=state)), patch("collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": False})) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "pierce", profiles["pierce"], profiles, "test", 100, 1))
        self.assertEqual(result["reason"], "repeated_reward_rejection")
        self.assertEqual(send.await_count, 3)

    def test_reads_current_player_level_response_shape(self) -> None:
        self.assertEqual(
            response_player_level({
                "mcp_control": {"player_level": "intermediate"}
            }),
            "intermediate",
        )
        self.assertEqual(
            response_player_level({
                "result": {
                    "mcp_control": {"player_level": "intermediate"}
                }
            }),
            "intermediate",
        )

    def test_sets_then_confirms_player_level_from_fresh_state(self) -> None:
        set_response = {
            "ok": True,
            "mcp_control": {"player_level": "intermediate"},
        }
        state_response = {
            "mcp_control": {"player_level": "intermediate"}
        }
        with patch(
            "collect_fixed_balance_runs.call",
            new_callable=AsyncMock,
            return_value=set_response,
        ) as set_level:
            with patch(
            "collect_fixed_balance_runs.get_state",
            new_callable=AsyncMock,
            side_effect=[
                {"mcp_control": {"player_level": "beginner"}},
                state_response,
            ],
            ) as get_fresh_state:
                result, state = asyncio.run(
                    set_and_confirm_player_level(object(), "intermediate")
                )
        self.assertIs(result, set_response)
        self.assertIs(state, state_response)
        set_level.assert_awaited_once_with(
            ANY,
            "set_player_level",
            {"player_level": "intermediate"},
        )
        self.assertEqual(get_fresh_state.await_count, 2)

    def test_level_setup_does_not_resend_when_state_already_matches(self) -> None:
        state = {"mcp_control": {"player_level": "intermediate"}}
        with patch(
            "collect_fixed_balance_runs.call", new_callable=AsyncMock
        ) as set_level:
            with patch(
                "collect_fixed_balance_runs.get_state",
                new_callable=AsyncMock,
                return_value=state,
            ):
                result, confirmed = asyncio.run(
                    set_and_confirm_player_level(object(), "intermediate")
                )
        self.assertTrue(result["already_configured"])
        self.assertIs(confirmed, state)
        set_level.assert_not_awaited()

    def test_player_level_confirmation_still_rejects_mismatch(self) -> None:
        with patch(
            "collect_fixed_balance_runs.call",
            new_callable=AsyncMock,
            return_value={
                "ok": True,
                "mcp_control": {"player_level": "intermediate"},
            },
        ):
            with patch(
                "collect_fixed_balance_runs.get_state",
                new_callable=AsyncMock,
                side_effect=[
                    {"mcp_control": {"player_level": "beginner"}},
                    {"mcp_control": {"player_level": "beginner"}},
                ],
            ):
                with self.assertRaisesRegex(
                    RuntimeError, "confirmed=beginner"
                ):
                    asyncio.run(
                        set_and_confirm_player_level(
                            object(), "intermediate"
                        )
                    )

    def test_taskgroup_connect_error_reconnects_and_continues(self) -> None:
        retries = []
        transport_error = ExceptionGroup(
            "unhandled errors in a TaskGroup",
            [httpx.ConnectError("All connection attempts failed")],
        )
        with patch(
            "collect_fixed_balance_runs._run_mcp_session_operation",
            new_callable=AsyncMock,
            side_effect=[transport_error, {"scene": "battle"}],
        ) as execute:
            with patch(
                "collect_fixed_balance_runs.asyncio.sleep",
                new_callable=AsyncMock,
            ):
                result = asyncio.run(
                    run_mcp_operation_with_retries(
                        "http://127.0.0.1:8765/mcp",
                        "play_current_run",
                        AsyncMock(),
                        max_attempts=3,
                        base_delay=0,
                        on_retry=retries.append,
                    )
                )
        self.assertEqual(result["scene"], "battle")
        self.assertEqual(execute.await_count, 2)
        self.assertEqual(retries[0]["exception_type"], "ConnectError")
        self.assertEqual(retries[0]["retry_count"], 1)

    def test_connection_retry_is_bounded(self) -> None:
        with patch(
            "collect_fixed_balance_runs._run_mcp_session_operation",
            new_callable=AsyncMock,
            side_effect=ConnectionError("offline"),
        ) as execute:
            with patch(
                "collect_fixed_balance_runs.asyncio.sleep",
                new_callable=AsyncMock,
            ):
                with self.assertRaises(McpRetryExhausted) as raised:
                    asyncio.run(
                        run_mcp_operation_with_retries(
                            "http://127.0.0.1:8765/mcp",
                            "get_game_state",
                            AsyncMock(),
                            max_attempts=3,
                            base_delay=0,
                        )
                    )
        self.assertEqual(execute.await_count, 3)
        self.assertEqual(raised.exception.attempts, 3)

    @staticmethod
    def heavy_run() -> tuple[dict, dict]:
        run = {
            "schema_version": 4,
            "run_id": "run_heavy_1001",
            "build": {"compiled_date": "Sep 23 2026", "compiled_time": "12:00:00"},
            "configuration": {"files": [
                {"path": "assets/data/stage_01.json", "exists": True,
                 "fnv1a64": "abc", "size_bytes": 10},
            ]},
            "controller": {
                "type": "mcp", "profile": "intermediate",
                "build_profile": "heavy", "build_profile_settings_hash": "hash-heavy",
            },
            "run_context": {
                "controller_profile": "intermediate", "build_profile": "heavy",
                "build_profile_settings_hash": "hash-heavy", "initial_progress": 1,
                "dynamic_balance_enabled_at_start": False,
                "randomness": {"run_seed": 1001},
                "validation": {
                    "variant_id": "fixed", "dynamic_balance_forced_off": True
                },
            },
            "initial_player": {"deck": [{"id": "player_heavy"}]},
            "events": [
                {"event_type": "clear_reward_offered", "stage_index": 3,
                 "details": {"new_ball_candidates": [
                     {"ball_id": "player_chain_impact"}, {"ball_id": "player_standard"}
                 ], "upgrade_candidates": []}},
                {"event_type": "clear_reward_choice", "stage_index": 3,
                 "details": {"reward": "new_ball", "selected_index": 0}},
                {"event_type": "heavy_distance_stacks_generated", "details": {"amount": 1}},
                {"event_type": "chain_impact_triggered", "details": {"hits": 2}},
                {"event_type": "rest_heal", "details": {"heal_amount": 5}},
                {"event_type": "relic_purchased", "details": {"relic_name": "Impact Accelerator"}},
                {"event_type": "player_pocket_returned", "details": {}},
            ],
            "stages": [{
                "stage_index": 1, "stage_type": "normal",
                "stage_context": {
                    "assist_mode": {"enabled": False},
                    "dynamic_balance": {"enabled": False},
                    "deck": [{"id": "player_heavy"}, {"id": "player_chain_impact"}],
                },
                "stage_start": {"player_hp": 50},
                "stage_result": {"player_hp": 45},
                "shots": [{
                    "ball_id": "player_heavy", "total_enemy_damage": 6,
                    "total_damage_collision_count": 3, "enemy_enemy_hit_count": 2,
                    "player_enemy_damage": 4,
                    "shot_events": [{
                        "event_type": "heavy_distance_stacks_generated",
                        "details": {"amount": 1},
                    }],
                }],
            }],
            "run_result": {
                "result": "completed", "reached_stage_index": 17, "player_hp": 45,
            },
        }
        summary = {
            "completed": True, "reason": "final_boss_defeated", "run_seed": 1001,
            "build_profile": "heavy", "progress": 17, "hp": 45,
            "run_progress": {"final_boss_reached": True, "final_boss_defeated": True},
        }
        return run, summary

    def test_rest_metrics_accept_runtime_scene_names(self) -> None:
        run, summary = self.heavy_run()
        run["events"].extend([
            {"event_type": "route_area_completed", "details": {"area_type": "rest_site"}},
            {"event_type": "ball_upgraded", "details": {"source_scene": "REST_SITE"}},
            {"event_type": "ball_upgraded", "details": {"source_scene": "BATTLE"}},
        ])
        record = extract_run_record(run, summary, Path("run.json"))
        self.assertEqual(record["rest_visits"], 1)
        self.assertEqual(record["rest_upgrade_count"], 1)

    def test_shared_shield_absorption_is_not_attributed_to_anchor_ball(self) -> None:
        run, summary = self.heavy_run()
        run["controller"]["build_profile"] = "anchor"
        run["events"].append({"event_type": "stop_shield_absorbed", "details": {"absorbed": 1}})
        record = extract_run_record(run, summary, Path("run.json"))
        self.assertEqual(record["generic_shield_absorption_event_count"], 1)
        self.assertNotIn("stop_shield_absorbed", record["build_mechanic_activation_counts"])
        status = record["build_mechanic_measurement_status"]["stop_shield_absorbed"]
        self.assertEqual(status["status"], "unsupported")
        self.assertIsNone(status["count"])

    def test_extracts_requested_comparison_metrics(self) -> None:
        run, summary = self.heavy_run()
        record = extract_run_record(run, summary, Path("run.json"))
        self.assertTrue(record["normal_end"])
        self.assertEqual(record["run_seed"], 1001)
        self.assertEqual(record["ball_usage_by_definition"], {"player_heavy": 1})
        self.assertEqual(record["acquired_balls"], {"player_chain_impact": 1})
        self.assertEqual(record["battle_hp"][0]["hp_consumed"], 5)
        self.assertEqual(record["damage_total"], 6)
        self.assertEqual(record["collision_count"], 3)
        self.assertEqual(record["chain_count"], 2)
        self.assertEqual(record["build_completion_progress"], 3)
        self.assertEqual(record["build_reward_offer_count"], 1)
        self.assertEqual(record["build_reward_offer_not_taken_count"], 0)
        self.assertEqual(record["build_mechanic_activation_counts"]["chain_impact_triggered"], 1)
        self.assertEqual(
            record["build_mechanic_activation_counts"]
            ["heavy_distance_stacks_generated"],
            1,
        )
        self.assertEqual(record["ball_ability_activation_counts"]["player_heavy"], 1)
        self.assertEqual(
            record["build_mechanic_measurement_status"]
            ["heavy_collision_recorded"]["status"],
            "unsupported",
        )
        self.assertEqual(
            record["build_mechanic_measurement_status"]
            ["enemy_enemy_collision_count"]["count"],
            2,
        )
        self.assertEqual(
            validate_comparison_record(
                record, 1001, "heavy", "hash-heavy", record["configuration_signature"]
            ),
            [],
        )

    def test_event_acquisition_counts_acquire_and_trade_without_counting_other_effects(self) -> None:
        run, summary = self.heavy_run()
        run["events"] = [
            # Native schema from heavy seed1001's Guard -> chain impact trade.
            {"event_type": "run_event_choice", "stage_index": 6, "details": {
                "event": "trade_workshop", "node_id": 43, "choice_index": 1,
                "effect": "trade", "target_instance_id": 12,
                "acquired_ball_id": "player_chain_impact",
            }},
            {"event_type": "run_event_choice", "stage_index": 7, "details": {
                "effect": "acquire", "acquired_ball_id": "player_pierce",
            }},
            # Even malformed non-acquisition effects must not count as new balls.
            *[{"event_type": "run_event_choice", "details": {
                "effect": effect, "acquired_ball_id": "player_heavy",
            }} for effect in ("upgrade", "remove", "leave")],
            {"event_type": "run_event_choice", "details": {
                "effect": "trade", "acquired_ball_id": "",
            }},
            {"event_type": "ball_upgraded", "details": {"ball_id": "player_heavy"}},
        ]
        record = extract_run_record(run, summary, "run.json")
        self.assertEqual(record["acquired_balls"], {
            "player_chain_impact": 1, "player_pierce": 1,
        })
        self.assertEqual(record["target_build_ball_acquisition_count"], 1)
        self.assertEqual(record["build_completion_progress"], 6)

    def test_reward_shop_and_event_acquisitions_are_each_counted_once(self) -> None:
        run, summary = self.heavy_run()
        run["events"].extend([
            {"event_type": "shop_ball_purchased", "stage_index": 4,
             "details": {"ball_id": "player_chain_impact"}},
            {"event_type": "run_event_choice", "stage_index": 5,
             "details": {"effect": "acquire", "acquired_ball_id": "player_chain_impact"}},
            {"event_type": "mcp_build_decision", "details": {
                "action": "choose_run_event", "acquired_ball_id": "player_chain_impact",
            }},
        ])
        record = extract_run_record(run, summary, "run.json")
        self.assertEqual(record["acquired_balls"], {"player_chain_impact": 3})
        self.assertEqual(record["target_build_ball_acquisition_count"], 3)

    def test_validation_rejects_dynamic_balance_or_configuration_changes(self) -> None:
        run, summary = self.heavy_run()
        record = extract_run_record(run, summary, "run.json")
        record["dynamic_balance_enabled_at_start"] = True
        failures = validate_comparison_record(
            record, 1001, "heavy", "hash-heavy", "different"
        )
        self.assertIn("dynamic_balance_enabled_at_start", failures)
        self.assertIn("configuration_signature_changed", failures)

    def test_extract_treats_null_shot_counters_as_zero(self) -> None:
        run, summary = self.heavy_run()
        shot = run["stages"][0]["shots"][0]
        shot["total_enemy_damage"] = None
        shot["total_damage_collision_count"] = None
        shot["enemy_enemy_hit_count"] = None
        record = extract_run_record(run, summary, "run.json")
        self.assertEqual(record["damage_total"], 0)
        self.assertEqual(record["collision_count"], 0)
        self.assertEqual(record["chain_count"], 0)

    def test_resume_reuses_only_condition_and_integrity_matching_records(self) -> None:
        run, summary = self.heavy_run()
        record = extract_run_record(run, summary, "run.json")
        request = {
            "seeds": [1001],
            "build_profiles": ["heavy"],
            "player_level_requested": "intermediate",
            "validation_variant": "fixed",
            "valid_runs_per_build": 1,
            "dynamic_balance": False,
        }
        signature = validate_resume_inputs(
            request,
            [record],
            (1001,),
            ("heavy",),
            {"heavy": "hash-heavy"},
        )
        self.assertEqual(signature, record["configuration_signature"])

        request["dynamic_balance"] = True
        with self.assertRaisesRegex(RuntimeError, "does not match"):
            validate_resume_inputs(
                request,
                [record],
                (1001,),
                ("heavy",),
                {"heavy": "hash-heavy"},
            )

    def test_writes_build_and_paired_seed_outputs(self) -> None:
        run, summary = self.heavy_run()
        record = extract_run_record(run, summary, "run.json")
        summaries = aggregate_build_records([record])
        self.assertEqual(summaries["heavy"]["sample_count"], 1)
        self.assertEqual(summaries["heavy"]["win_rate"], 1.0)
        rows, paired = paired_seed_metrics([record])
        self.assertEqual(rows[0]["heavy_final_hp"], 45)
        self.assertEqual(paired["complete_seed_count"], 0)
        with tempfile.TemporaryDirectory() as folder:
            destination = Path(folder)
            write_comparison_outputs(destination, [record], [])
            self.assertTrue((destination / "all_runs.jsonl").exists())
            self.assertTrue((destination / "errors_and_exclusions.jsonl").exists())
            self.assertTrue((destination / "seed_build_comparison.csv").exists())
            report = json.loads((destination / "build_summaries.json").read_text(encoding="utf-8"))
            self.assertEqual(report["builds_summary"]["heavy"]["sample_count"], 1)

    def test_mcp_tool_error_rechecks_state_before_returning(self) -> None:
        error = SimpleNamespace(
            isError=True,
            content=[SimpleNamespace(text="timeout")],
            structuredContent=None,
        )
        state = SimpleNamespace(
            isError=False,
            content=[],
            structuredContent={"result": {"scene": "stage_select"}},
        )
        session = SimpleNamespace(call_tool=AsyncMock(side_effect=[error, state]))
        result = asyncio.run(call(session, "start_new_run", {"run_seed": 1001}))
        self.assertEqual(
            [entry.args[0] for entry in session.call_tool.await_args_list],
            ["start_new_run", "get_game_state"],
        )
        self.assertEqual(result["state_after_error"]["scene"], "stage_select")

    def _comparison_args(
        self,
        output: Path,
        balance_logs: Path,
        seeds: list[int],
        builds: list[str] | None = None,
    ) -> SimpleNamespace:
        profiles_path = Path(__file__).resolve().parent / "build_profiles.json"
        profiles, _ = load_build_profiles(profiles_path)
        return SimpleNamespace(
            profile="intermediate",
            resume_current=False,
            validation_variant="fixed",
            comparison_seed=seeds,
            comparison_build=builds or ["standard"],
            valid_runs_per_build=len(seeds),
            output_directory=output,
            balance_log_directory=balance_logs,
            loaded_build_profiles=profiles,
            build_profiles=profiles_path,
            url="http://127.0.0.1:8765/mcp",
            maximum_steps=10,
            run_log_timeout=0.1,
        )

    def test_exhausted_connection_excludes_only_attempt_and_retries_same_seed(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            output = root / "comparison"
            logs = root / "logs"
            logs.mkdir()
            args = self._comparison_args(output, logs, [1001, 1002])
            play_calls = 0

            async def fake_resilient(url, name, operation, **kwargs):
                nonlocal play_calls
                if name == "configure_player_level":
                    state = {"mcp_control": {"player_level": "intermediate"}}
                    return {"ok": True}, state
                if name == "play_current_run":
                    play_calls += 1
                    if play_calls == 1:
                        raise McpRetryExhausted(
                            name, 5, ConnectionError("offline")
                        )
                    seed = 1001 if play_calls == 2 else 1002
                    return {
                        "completed": True,
                        "reason": "final_boss_defeated",
                        "run_seed": seed,
                    }
                if name == "recover_after_retry_exhaustion":
                    return {"scene": "title"}
                return {"ok": True}

            def fake_record(run, summary, path):
                return {
                    "run_seed": summary["run_seed"],
                    "build_profile": "standard",
                    "configuration_signature": "same-config",
                }

            with patch(
                "collect_fixed_balance_runs.run_mcp_operation_with_retries",
                new=fake_resilient,
            ), patch(
                "collect_fixed_balance_runs._wait_for_run_log",
                new_callable=AsyncMock,
                return_value=(Path("run.json"), {}),
            ), patch(
                "collect_fixed_balance_runs.extract_run_record",
                side_effect=fake_record,
            ), patch(
                "collect_fixed_balance_runs.validate_comparison_record",
                return_value=[],
            ), patch(
                "collect_fixed_balance_runs.write_comparison_outputs"
            ):
                asyncio.run(collect_comparison_suite(args))

            accepted = [
                json.loads(line)
                for line in (output / "all_runs.jsonl").read_text(
                    encoding="utf-8"
                ).splitlines()
            ]
            events = [
                json.loads(line)
                for line in (output / "errors_and_exclusions.jsonl").read_text(
                    encoding="utf-8"
                ).splitlines()
            ]
            self.assertEqual([item["run_seed"] for item in accepted], [1001, 1002])
            self.assertEqual(play_calls, 3)
            self.assertEqual(len(events), 1)
            self.assertTrue(events[0]["excluded"])
            self.assertEqual(events[0]["seed"], 1001)
            self.assertEqual(events[0]["action"], "discard_then_retry_same_seed")
            status = json.loads(
                (output / "comparison_status.json").read_text(encoding="utf-8")
            )
            self.assertEqual(status["state"], "completed")
            self.assertEqual(status["completed_valid_runs"], 2)
            self.assertEqual(status["excluded_runs"], 1)

    def test_small_standard_bounce_seed_matrix_completes(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            output = root / "comparison"
            logs = root / "logs"
            logs.mkdir()
            args = self._comparison_args(
                output, logs, [1001, 1002], ["standard", "bounce"]
            )
            pairs = [
                ("standard", 1001),
                ("standard", 1002),
                ("bounce", 1001),
                ("bounce", 1002),
            ]
            play_index = 0
            record_index = 0

            async def fake_resilient(url, name, operation, **kwargs):
                nonlocal play_index
                if name == "configure_player_level":
                    state = {"mcp_control": {"player_level": "intermediate"}}
                    return {"ok": True}, state
                if name == "play_current_run":
                    build, seed = pairs[play_index]
                    play_index += 1
                    return {
                        "completed": True,
                        "reason": "final_boss_defeated",
                        "run_seed": seed,
                        "build_profile": build,
                    }
                return {"ok": True}

            def fake_record(run, summary, path):
                nonlocal record_index
                build, seed = pairs[record_index]
                record_index += 1
                return {
                    "run_seed": seed,
                    "build_profile": build,
                    "configuration_signature": "same-config",
                }

            with patch(
                "collect_fixed_balance_runs.run_mcp_operation_with_retries",
                new=fake_resilient,
            ), patch(
                "collect_fixed_balance_runs._wait_for_run_log",
                new_callable=AsyncMock,
                return_value=(Path("run.json"), {}),
            ), patch(
                "collect_fixed_balance_runs.extract_run_record",
                side_effect=fake_record,
            ), patch(
                "collect_fixed_balance_runs.validate_comparison_record",
                return_value=[],
            ), patch(
                "collect_fixed_balance_runs.write_comparison_outputs"
            ):
                asyncio.run(collect_comparison_suite(args))

            accepted = [
                json.loads(line)
                for line in (output / "all_runs.jsonl").read_text(
                    encoding="utf-8"
                ).splitlines()
            ]
            self.assertEqual(
                [(item["build_profile"], item["run_seed"]) for item in accepted],
                pairs,
            )

    def test_resume_skips_already_accepted_seed_build_pair(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            output = root / "comparison"
            logs = root / "logs"
            output.mkdir()
            logs.mkdir()
            args = self._comparison_args(output, logs, [1001, 1002])
            saved_record = {
                "run_seed": 1001,
                "build_profile": "standard",
                "configuration_signature": "same-config",
            }
            (output / "all_runs.jsonl").write_text(
                json.dumps(saved_record) + "\n", encoding="utf-8"
            )
            (output / "comparison_request.json").write_text(
                json.dumps({
                    "seeds": [1001, 1002],
                    "build_profiles": ["standard"],
                    "player_level_requested": "intermediate",
                    "validation_variant": "fixed",
                    "valid_runs_per_build": 2,
                    "dynamic_balance": False,
                }),
                encoding="utf-8",
            )
            starts = 0

            async def fake_resilient(url, name, operation, **kwargs):
                nonlocal starts
                if name == "configure_player_level":
                    state = {"mcp_control": {"player_level": "intermediate"}}
                    return {"ok": True}, state
                if name == "start_or_resume_run":
                    starts += 1
                    return {"ok": True}
                if name == "play_current_run":
                    return {
                        "completed": True,
                        "reason": "final_boss_defeated",
                        "run_seed": 1002,
                    }
                return {"ok": True}

            with patch(
                "collect_fixed_balance_runs.validate_resume_inputs",
                return_value="same-config",
            ), patch(
                "collect_fixed_balance_runs.run_mcp_operation_with_retries",
                new=fake_resilient,
            ), patch(
                "collect_fixed_balance_runs._wait_for_run_log",
                new_callable=AsyncMock,
                return_value=(Path("run.json"), {}),
            ), patch(
                "collect_fixed_balance_runs.extract_run_record",
                return_value={
                    "run_seed": 1002,
                    "build_profile": "standard",
                    "configuration_signature": "same-config",
                },
            ), patch(
                "collect_fixed_balance_runs.validate_comparison_record",
                return_value=[],
            ), patch(
                "collect_fixed_balance_runs.write_comparison_outputs"
            ):
                asyncio.run(collect_comparison_suite(args))

            accepted = [
                json.loads(line)
                for line in (output / "all_runs.jsonl").read_text(
                    encoding="utf-8"
                ).splitlines()
            ]
            self.assertEqual(starts, 1)
            self.assertEqual([item["run_seed"] for item in accepted], [1001, 1002])

    def test_failed_status_preserves_pair_retry_and_game_position(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder)
            _write_comparison_status(
                output,
                "failed",
                [],
                [],
                ("bounce",),
                current_build="bounce",
                current_seed=1016,
                error="connection failed",
                retry_count=5,
                retries=7,
                last_error={
                    "exception_type": "ConnectError",
                    "exception_message": "All connection attempts failed",
                    "timestamp": "2026-09-23T00:00:00Z",
                },
                diagnostic_state={
                    "scene": "battle",
                    "game_state": "aiming_direction",
                    "player": {"progress": 9},
                    "balance_validation": {
                        "cleared_stage_count": 7,
                        "run_seed": 1016,
                    },
                    "mcp_control": {"build_profile": {"id": "bounce"}},
                },
            )
            status = json.loads(
                (output / "comparison_status.json").read_text(encoding="utf-8")
            )
            self.assertEqual(status["failed_build"], "bounce")
            self.assertEqual(status["failed_seed"], 1016)
            self.assertEqual(status["scene"], "battle")
            self.assertEqual(status["battle_state"], "aiming_direction")
            self.assertEqual(status["area_progress"], 9)
            self.assertEqual(status["cleared_stage_count"], 7)
            self.assertEqual(status["retry_count"], 5)
            self.assertEqual(status["exception_type"], "ConnectError")


if __name__ == "__main__":
    unittest.main()
