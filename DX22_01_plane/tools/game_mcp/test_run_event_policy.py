from __future__ import annotations

import asyncio
import copy
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, patch

from build_profiles import load_build_profiles
from collect_fixed_balance_runs import play_current_run
from run_event_policy import evaluate_run_event, run_event_decision


def ball(instance: int, definition: str = "player_standard", level: int = 0,
         attack: int = 2) -> dict:
    return {"index": instance - 1, "instance_id": instance, "definition_id": definition,
            "upgrade_level": level, "can_upgrade": level < 2,
            "status": {"attack": attack, "impactAttack": 1},
            "next_upgrade": {"attack": attack + 1, "impactAttack": 1}}


def state(event_id: str, count: int = 7, hp: int = 45, maximum: int = 60) -> dict:
    return {"scene": "event", "available_actions": ["choose_run_event", "continue_to_battle"],
            "player": {"current_hp": hp, "max_hp": maximum, "money": 100},
            "deck_balls": [ball(i + 1) for i in range(count)], "relics": [],
            "run_event": {"event_id": event_id, "selection_choice": -1,
                "selected_instance_ids": [], "choices": [], "result": {"pending": False}}}


def target(card: dict, index: int | None = None) -> dict:
    return {"target_index": card["index"] if index is None else index,
            "instance_id": card["instance_id"], "ball": copy.deepcopy(card)}


def choice(effect: str, **fields) -> dict:
    return {"choice_index": 0, "effect_id": effect, "enabled": True,
            "hp_cost": 0, "money_cost": 0, "required_targets": 0, **fields}


def configure(sample: dict, *choices: dict, leave: bool = True) -> dict:
    sample["run_event"]["choices"] = [*choices]
    if leave:
        sample["run_event"]["choices"].append(choice("leave", choice_index=len(choices)))
    return sample


class RunEventPolicyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profiles, _ = load_build_profiles(Path(__file__).with_name("build_profiles.json"))

    def evaluate(self, sample: dict, profile="standard") -> dict:
        return evaluate_run_event(sample, self.profiles, profile)

    def forge(self) -> dict:
        sample = state("ultimate_forge")
        return configure(sample, choice("forge", required_targets=2,
            targets=[target(card) for card in sample["deck_balls"]],
            ball_preview=ball(0, "player_ultimate_standard", attack=4)))

    def blood(self, *, count=7, hp=45, maximum=60) -> dict:
        sample = state("blood_pact", count, hp, maximum)
        return configure(sample, choice("blood_pact", required_targets=5,
            targets=[target(card) for card in sample["deck_balls"]],
            ball_preview={**ball(0, "player_vampire"), "direct_contact_heal": 1}))

    def test_non_event_and_pending_result_do_not_choose_or_reapply(self):
        sample = state("life_spring")
        sample["scene"] = "battle"
        self.assertFalse(self.evaluate(sample)["available"])
        sample["scene"] = "event"
        for repeat in (True, False):
            sample["run_event"]["result"] = {"pending": True, "repeatable": repeat}
            before = copy.deepcopy(sample)
            decision = self.evaluate(sample)
            self.assertIsNone(decision["recommended"])
            self.assertEqual(decision["next_action"], {
                "action": "continue_run_event", "arguments": {"repeat": repeat}})
            self.assertEqual(before, sample)

    def test_read_only_and_deterministic_with_deck_rng_and_history(self):
        sample = self.forge()
        sample.update(deck_random_engine="saved rng", event_history=["twin_altar"])
        before = copy.deepcopy(sample)
        first = self.evaluate(sample)
        second = self.evaluate(sample)
        self.assertEqual(first, second)
        self.assertEqual(sample, before)

    def test_fixed_target_uses_instance_id_after_deck_reordering(self):
        sample = state("kind_spirit")
        selected = sample["deck_balls"][5]
        configure(sample, choice("upgrade", targets=[target(selected, 99)]))
        sample["deck_balls"].reverse()
        decision = self.evaluate(sample)["recommended"]
        self.assertEqual((decision["target_index"], decision["target_instance_id"]), (99, 6))

    def test_missing_fixed_id_does_not_fall_back_to_unrelated_deck_index(self):
        sample = state("kind_spirit")
        configure(sample, choice("upgrade", targets=[{"target_index": 0, "instance_id": 999}]))
        decision = self.evaluate(sample)
        self.assertEqual(decision["recommended"]["effect_id"], "leave")
        self.assertTrue(any(item["reason"] == "no_upgrade_target" for item in decision["choices"]))

    def test_old_targets_without_instance_ids_remain_usable(self):
        sample = state("polishing_table")
        configure(sample, choice("upgrade", hp_cost=5, targets=[{"target_index": 3}]))
        self.assertEqual(self.evaluate(sample)["recommended"]["target_index"], 3)

    def test_forge_selects_each_unique_material_then_confirms(self):
        sample = self.forge()
        first = self.evaluate(sample)["recommended"]
        self.assertEqual(first["target_index"], 0)
        self.assertEqual(len(set(first["material_instance_ids"])), 2)
        sample["run_event"].update(selection_choice=0, selected_instance_ids=[1])
        second = self.evaluate(sample)["recommended"]
        self.assertEqual(second["target_index"], 1)
        sample["run_event"]["selected_instance_ids"] = [1, 2]
        third = self.evaluate(sample)["recommended"]
        self.assertEqual(third["target_index"], -1)
        self.assertEqual(third["reason"], "confirm_complete_beneficial_conversion")
        self.assertEqual(third["resources"]["deck_count_after"], 6)

    def test_forge_does_not_double_count_duplicate_target_ids(self):
        sample = self.forge()
        sample["run_event"]["choices"][0]["targets"] = [target(sample["deck_balls"][0])] * 2
        decision = self.evaluate(sample)
        self.assertEqual(decision["recommended"]["effect_id"], "leave")
        self.assertEqual(decision["choices"][-1]["reason"], "insufficient_unique_materials")

    def test_forge_rejects_guard_mixture_and_ultimate_materials(self):
        sample = self.forge()
        sample["deck_balls"][1]["definition_id"] = "player_guard"
        sample["deck_balls"][2]["definition_id"] = "player_ultimate_standard"
        sample["run_event"]["choices"][0]["targets"] = [target(card) for card in sample["deck_balls"][:3]]
        self.assertEqual(self.evaluate(sample)["recommended"]["effect_id"], "leave")

    def test_forge_keeps_minimum_five_and_preserves_upgraded_material_value(self):
        sample = self.forge()
        sample["deck_balls"] = sample["deck_balls"][:5]
        self.assertEqual(self.evaluate(sample)["recommended"]["effect_id"], "leave")
        sample = self.forge()
        for card in sample["deck_balls"][:2]:
            card.update(upgrade_level=2, can_upgrade=False, status={"attack": 5, "impactAttack": 1})
        sample["run_event"]["choices"][0]["targets"] = [target(card) for card in sample["deck_balls"][:2]]
        sample["run_event"].update(selection_choice=0, selected_instance_ids=[1, 2])
        before = copy.deepcopy(sample)
        decision = self.evaluate(sample)["recommended"]
        self.assertEqual(decision["target_index"], -2)
        self.assertEqual(decision["reason"], "cancel_before_changing_event_choice")
        self.assertEqual(before, sample)
        sample["run_event"].update(selection_choice=-1, selected_instance_ids=[])
        self.assertEqual(self.evaluate(sample)["recommended"]["effect_id"], "leave")

    def test_conversion_cancels_stale_selection_and_removes_unwanted_material(self):
        sample = self.forge()
        sample["run_event"].update(selection_choice=0, selected_instance_ids=[999])
        self.assertEqual(self.evaluate(sample)["recommended"]["target_index"], -2)
        sample["run_event"]["selected_instance_ids"] = [6]
        self.assertEqual(self.evaluate(sample)["recommended"]["target_index"], 5)
        sample["run_event"]["selected_instance_ids"] = [1, 1]
        self.assertEqual(self.evaluate(sample)["recommended"]["target_index"], -2)

    def test_blood_contract_exposes_hp_loss_and_declines_unjustified_conversion(self):
        sample = self.blood()
        decision = self.evaluate(sample, "heavy")
        self.assertEqual(decision["recommended"]["effect_id"], "leave")
        contract = next(item for item in decision["choices"] if item["effect_id"] == "blood_pact")
        self.assertEqual((contract["resources"]["max_hp_after"], contract["resources"]["hp_after"]), (30, 30))
        self.assertEqual(len(contract["material_instance_ids"]), 5)
        sample["run_event"].update(selection_choice=0, selected_instance_ids=[1, 2, 3, 4, 5])
        self.assertEqual(self.evaluate(sample, "heavy")["recommended"]["target_index"], -2)

    def test_blood_contract_can_accept_observable_card_gain_for_small_hp_loss(self):
        sample = self.blood(count=5, hp=12, maximum=12)
        for card in sample["deck_balls"]:
            card["status"] = {"attack": 0, "impactAttack": 0}
        sample["run_event"].update(selection_choice=0, selected_instance_ids=[1, 2, 3, 4, 5])
        decision = self.evaluate(sample, "heavy")["recommended"]
        self.assertEqual((decision["effect_id"], decision["target_index"]), ("blood_pact", -1))
        self.assertEqual((decision["resources"]["max_hp_after"], decision["resources"]["hp_after"]), (6, 6))

    def test_unavailable_native_preview_does_not_hide_contract_max_hp_loss(self):
        sample = self.blood()
        contract = sample["run_event"]["choices"][0]
        contract["comparison"] = {"preview_available": False, "can_confirm": False,
            "resources": {"hp_after": 45, "max_hp_after": 60, "deck_count_after": 7}}
        decision = self.evaluate(sample, "heavy")
        evaluated = next(item for item in decision["choices"] if item["effect_id"] == "blood_pact")
        self.assertEqual(evaluated["resources"]["max_hp_after"], 30)
        self.assertEqual(decision["recommended"]["effect_id"], "leave")

    def test_native_preview_resources_are_used_even_before_selection_is_complete(self):
        sample = self.blood()
        contract = sample["run_event"]["choices"][0]
        contract["comparison"] = {"preview_available": True, "can_confirm": False,
            "resources": {"hp_after": 25, "max_hp_after": 25, "deck_count_after": 7}}
        evaluated = next(item for item in self.evaluate(sample, "heavy")["choices"] if item["effect_id"] == "blood_pact")
        self.assertEqual((evaluated["resources"]["hp_after"], evaluated["resources"]["max_hp_after"]), (25, 25))

    def test_event_exclusive_preview_is_evaluated_without_normal_catalog(self):
        sample = state("life_spring", hp=10)
        configure(sample, choice("max_hp", amount=5), choice("acquire", choice_index=1,
            ball_preview={**ball(0, "player_healing"), "direct_contact_heal": 2, "event_exclusive": True}))
        decision = self.evaluate(sample)
        self.assertEqual(decision["recommended"]["effect_id"], "acquire")
        self.assertEqual(decision["recommended"]["output_ball"]["definition_id"], "player_healing")

    def test_native_grindstone_preview_is_not_upgraded_or_charged_twice(self):
        sample = state("life_spring", hp=30, maximum=50)
        sample["relics"] = [{"index": 12, "owned": True}]
        output = {**ball(0, "player_healing", 1), "direct_contact_heal": 3}
        configure(sample, choice("acquire", ball_preview=ball(0, "player_healing"), output_ball=output,
            comparison={"preview_available": True, "preview_acquisition": {
                "auto_upgrade_triggered": True, "hp_cost": 2, "upgrade_level_before": 0, "upgrade_level_after": 1},
                "resources": {"hp_after": 28}}))
        decision = self.evaluate(sample)["recommended"]
        self.assertEqual(decision["output_ball"]["upgrade_level"], 1)
        self.assertEqual(decision["resources"]["hp_after"], 28)
        self.assertEqual(sample["player"]["current_hp"], 30)

    def test_grindstone_hp_lower_bound_and_low_hp_acquisition_risk_are_distinct(self):
        for hp in (1, 2, 3):
            sample = state("life_spring", hp=hp)
            sample["relics"] = [{"index": 12, "owned": True}]
            configure(sample, choice("acquire", ball_preview=ball(0, "player_healing")))
            decision = self.evaluate(sample)
            if hp <= 2:
                self.assertEqual(decision["recommended"]["effect_id"], "acquire")
                self.assertEqual(decision["recommended"]["resources"]["hp_after"], hp)
            else:
                self.assertEqual(decision["recommended"]["effect_id"], "leave")
                self.assertTrue(any(item["reason"] == "acquisition_hp_cost_below_reserve" for item in decision["choices"]))

    def test_sale_protects_last_generator_and_can_sell_redundant_unupgraded_ball(self):
        sample = state("trade_workshop")
        sample["deck_balls"][-1]["definition_id"] = "player_heavy"
        configure(sample, choice("sell", amount=10, targets=[target(sample["deck_balls"][-1])]))
        self.assertEqual(self.evaluate(sample, "heavy")["recommended"]["effect_id"], "leave")
        sample["run_event"]["choices"][0]["targets"] = [target(sample["deck_balls"][0])]
        self.assertEqual(self.evaluate(sample, "heavy")["recommended"]["effect_id"], "sell")

    def test_duplication_refuses_healing_and_uses_upgrade_level_of_actual_fixed_ball(self):
        sample = state("kind_spirit")
        sample["deck_balls"][0].update(definition_id="player_healing", direct_contact_heal=2)
        configure(sample, choice("duplicate", targets=[target(sample["deck_balls"][0])]))
        self.assertEqual(self.evaluate(sample)["recommended"]["effect_id"], "leave")
        sample["deck_balls"][1].update(upgrade_level=2, status={"attack": 5, "impactAttack": 1})
        sample["run_event"]["choices"][0]["targets"] = [target(sample["deck_balls"][1])]
        decision = self.evaluate(sample)["recommended"]
        self.assertEqual((decision["effect_id"], decision["target_ball"]["upgrade_level"]), ("duplicate", 2))

    def test_bridge_remains_completable_at_low_hp_and_uses_costed_protection(self):
        sample = state("crumbling_bridge", hp=3)
        sample["deck_balls"][-1]["definition_id"] = "player_heavy"
        configure(sample, choice("remove", targets=[target(sample["deck_balls"][-1])]),
                  choice("reroll", choice_index=1, hp_cost=3), leave=False)
        self.assertEqual(self.evaluate(sample, "heavy")["recommended"]["effect_id"], "remove")
        sample["player"]["current_hp"] = 50
        self.assertEqual(self.evaluate(sample, "heavy")["recommended"]["effect_id"], "reroll")
        sample["run_event"]["choices"][0]["targets"] = [target(sample["deck_balls"][0])]
        self.assertEqual(self.evaluate(sample, "heavy")["recommended"]["effect_id"], "remove")

    def test_gamble_uses_only_published_probability_and_preserves_recovery_money(self):
        sample = state("pendulum_safe")
        configure(sample, choice("gamble", money_cost=5))
        self.assertEqual(self.evaluate(sample)["recommended"]["effect_id"], "leave")
        sample["run_event"]["choices"][0]["gamble"] = {"success_percent": 40, "money_on_success": 20, "money_on_failure": 0}
        decision = self.evaluate(sample)["recommended"]
        self.assertEqual((decision["effect_id"], decision["expected_money_gain"]), ("gamble", 3))
        sample["player"]["money"] = 10
        self.assertEqual(self.evaluate(sample)["recommended"]["effect_id"], "leave")

    def test_gamble_keeps_native_unknown_money_and_outcome_range(self):
        sample = state("pendulum_safe")
        configure(sample, choice("gamble", money_cost=5,
            gamble={"success_percent": 40, "money_on_success": 20, "money_on_failure": 0},
            comparison={"preview_available": True, "resources": {"hp_after": 45,
                "money_after": None, "money_after_min": 95, "money_after_max": 115,
                "outcome_uncertain": True}}))
        before = copy.deepcopy(sample)
        decision = self.evaluate(sample)["recommended"]
        self.assertIsNone(decision["resources"]["money_after"])
        self.assertEqual((decision["resources"]["money_after_min"], decision["resources"]["money_after_max"]), (95, 115))
        self.assertTrue(decision["resources"]["outcome_uncertain"])
        self.assertEqual(decision["expected_money_gain"], 3)
        self.assertEqual(sample, before)
        sample["run_event"]["choices"][0]["comparison"] = {"preview_available": False,
            "resources": {"money_after": 999, "money_after_min": 999, "money_after_max": 999,
                          "outcome_uncertain": False}}
        resources = self.evaluate(sample)["recommended"]["resources"]
        self.assertIsNone(resources["money_after"])
        self.assertEqual((resources["money_after_min"], resources["money_after_max"]), (95, 115))
        self.assertTrue(resources["outcome_uncertain"])

    def test_certain_native_money_remains_exact(self):
        sample = state("pendulum_safe")
        configure(sample, choice("money", amount=12, hp_cost=6,
            comparison={"preview_available": True, "resources": {"money_after": 112,
                "money_after_min": 112, "money_after_max": 112, "outcome_uncertain": False}}))
        resources = self.evaluate(sample)["recommended"]["resources"]
        self.assertEqual((resources["money_after"], resources["money_after_min"], resources["money_after_max"]), (112, 112, 112))
        self.assertFalse(resources["outcome_uncertain"])

    def test_collector_selects_two_materials_confirms_then_advances_once(self):
        initial = self.forge()
        first = copy.deepcopy(initial)
        first["run_event"].update(selection_choice=0, selected_instance_ids=[1])
        ready = copy.deepcopy(initial)
        ready["run_event"].update(selection_choice=0, selected_instance_ids=[1, 2])
        pending = copy.deepcopy(ready)
        pending["available_actions"] = ["continue_run_event"]
        pending["run_event"]["result"] = {"pending": True, "repeatable": False}
        terminal = {"scene": "result", "run_progress": {"final_boss_defeated": True}}
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=[initial, first, ready, pending, terminal])), patch(
            "collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": True})) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 5, 1))
        self.assertTrue(result["completed"])
        self.assertEqual([item.args[1] for item in send.await_args_list],
                         ["choose_run_event", "choose_run_event", "choose_run_event", "continue_run_event"])
        self.assertEqual([item.args[2].get("target_index") for item in send.await_args_list[:3]], [0, 1, -1])

    def test_collector_runs_shared_shot_without_legacy_reselection_or_aim(self):
        battle = {"scene": "battle", "game_state": "aiming_direction",
            "available_actions": ["select_ball", "fire_shot", "fire_planned_shot"],
            "recommended_action": {"action": "fire_planned_shot", "candidate_id": "4:healing:2", "state_key": "current-board"}}
        terminal = {"scene": "result", "run_progress": {"final_boss_defeated": True}}
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=[battle, terminal])), patch(
            "collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": True})) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 3, 1))
        self.assertTrue(result["completed"])
        self.assertEqual(result["shots"], 1)
        self.assertEqual(send.await_count, 1)
        self.assertEqual(send.await_args.args[1:], ("fire_planned_shot", {
            "candidate_id": "4:healing:2", "state_key": "current-board"}))

    def test_collector_reports_disabled_debug_event_instead_of_waiting_forever(self):
        blocked = state("crumbling_bridge", count=5)
        blocked["available_actions"] = ["evaluate_run_event"]
        configure(blocked, choice("remove", enabled=False, detail="6 balls required"), leave=False)
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(return_value=blocked)), patch(
            "collect_fixed_balance_runs.call", AsyncMock()) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 100, 1))
        self.assertEqual(result["reason"], "no_safe_event_action")
        self.assertEqual(send.await_count, 0)

    def test_shared_shot_rejection_refreshes_candidate_and_stops_after_three_failures(self):
        first = {"scene": "battle", "available_actions": ["fire_planned_shot"],
            "recommended_action": {"action": "fire_planned_shot", "candidate_id": "old", "state_key": "old-state"}}
        refreshed = {**first, "recommended_action": {"action": "fire_planned_shot", "candidate_id": "new", "state_key": "fresh-state"}}
        terminal = {"scene": "result", "run_progress": {"final_boss_defeated": True}}
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=[first, refreshed, terminal])), patch(
            "collect_fixed_balance_runs.call", AsyncMock(side_effect=[{"ok": False, "reason": "stale_state"}, {"ok": True}])) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 4, 1))
        self.assertEqual(result["shots"], 1)
        self.assertEqual(send.await_args_list[1].args[2], {"candidate_id": "new", "state_key": "fresh-state"})
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(return_value=refreshed)), patch(
            "collect_fixed_balance_runs.call", AsyncMock(return_value={"ok": False, "reason": "unavailable"})) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "standard", self.profiles["standard"],
                self.profiles, "test", 100, 1))
        self.assertEqual(result["reason"], "repeated_shared_shot_rejection")
        self.assertEqual(send.await_count, 3)


if __name__ == "__main__":
    unittest.main()
