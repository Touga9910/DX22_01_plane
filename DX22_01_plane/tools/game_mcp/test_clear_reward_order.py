from __future__ import annotations

import asyncio
import copy
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, patch

from build_decision import evaluate_clear_reward
from build_profiles import load_build_profiles
from collect_fixed_balance_runs import play_current_run
from test_run_event_policy import ball


def reward_state(*, bonus=False, acquired=False, money=100, available=True) -> dict:
    return {"scene": "battle", "game_state": "clear_reward", "clear_reward_active": True,
        "available_actions": ["choose_reward", *(["continue_after_reward"] if bonus else [])],
        "player": {"current_hp": 30, "max_hp": 50, "money": money},
        "deck_balls": [ball(i + 1) for i in range(5)],
        "clear_reward_ball_offers": [{**ball(0, "player_heavy"), "offer_index": 0, "catalog_index": 3,
                                      "price": 25, "affordable": money >= 25}],
        "clear_reward_rule": {"bonus_chosen": bonus, "new_ball_acquired": acquired,
                              "new_ball_available": available, "new_ball_price": 25},
        "relics": [{"index": 12, "owned": True}]}


class ClearRewardOrderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profiles, _ = load_build_profiles(Path(__file__).with_name("build_profiles.json"))

    def evaluate(self, sample, profile="heavy"):
        return evaluate_clear_reward(sample, self.profiles, profile)

    def play(self, states, responses):
        with patch("collect_fixed_balance_runs.get_state", AsyncMock(side_effect=states)), patch(
            "collect_fixed_balance_runs.call", AsyncMock(side_effect=responses)) as send:
            result = asyncio.run(play_current_run(object(), "intermediate", "heavy", self.profiles["heavy"],
                self.profiles, "test", 10, 1))
        return result, send.await_args_list

    def test_bonus_taken_keeps_only_affordable_valuable_ball_and_no_second_bonus(self):
        sample = reward_state(bonus=True)
        before = copy.deepcopy(sample)
        decision = self.evaluate(sample)
        self.assertEqual(decision["recommended"]["reward"], "new_ball")
        self.assertEqual({option["reward"] for option in decision["options"]}, {"new_ball"})
        self.assertEqual(decision["upgrade_choices"], [])
        self.assertEqual(decision["recommended"]["price"], 25)
        self.assertEqual(decision["recommended"]["breakdown"]["remaining_purchase_cost"], -15)
        self.assertEqual(sample, before)

    def test_already_acquired_ball_is_not_recommended_before_or_after_bonus(self):
        sample = reward_state(acquired=True)
        decision = self.evaluate(sample)
        self.assertNotEqual(decision["recommended"]["reward"], "new_ball")
        self.assertFalse(any(option["reward"] == "new_ball" for option in decision["options"]))
        sample["clear_reward_rule"]["bonus_chosen"] = True
        decision = self.evaluate(sample)
        self.assertIsNone(decision["recommended"])
        self.assertEqual(decision["options"], [])
        self.assertEqual(decision["next_action"], "continue_after_reward")

    def test_bonus_taken_can_decline_deck_dilution_and_unaffordable_remaining_ball(self):
        sample = reward_state(bonus=True)
        sample["deck_balls"] = [ball(i + 1, level=2, attack=5) for i in range(20)]
        sample["clear_reward_ball_offers"] = [{**ball(0), "offer_index": 0, "price": 25}]
        decision = self.evaluate(sample, "standard")
        self.assertIsNone(decision["recommended"])
        self.assertEqual(decision["skip_reason"], "no_valuable_remaining_new_ball")
        self.assertEqual(decision["next_action"], "continue_after_reward")
        sample = reward_state(bonus=True, money=10, available=False)
        self.assertIsNone(self.evaluate(sample)["recommended"])

    def test_bonus_first_can_fund_one_ball_then_continue_with_acquisition_receipt(self):
        initial = reward_state(money=20, available=False)
        bonus = reward_state(bonus=True, money=30, available=True)
        # Stale cached recommendations must not allow a second bonus.
        bonus["build_decision"] = {"clear_reward": {"recommended": {"reward": "extra_money", "score": 999}}}
        acquired = copy.deepcopy(bonus)
        acquired["player"].update(current_hp=28, money=5)
        acquired["deck_balls"].append(ball(6, "player_heavy", level=1, attack=3))
        acquired["clear_reward_rule"].update(new_ball_acquired=True, new_ball_available=False)
        acquired["available_actions"] = ["continue_after_reward"]
        terminal = {**copy.deepcopy(acquired), "scene": "result", "run_progress": {"final_boss_defeated": True}}
        receipt = {"acquired": True, "auto_upgrade_triggered": True, "hp_cost": 2,
            "instance_id": 6, "ball_id": "player_heavy", "upgrade_level_before": 0, "upgrade_level_after": 1}
        summary, calls = self.play([initial, bonus, bonus, acquired, acquired, terminal], [
            {"ok": True}, {"ok": True, "ball_acquisition": receipt}, {"ok": True}])
        self.assertEqual([call.args[1] for call in calls], ["choose_reward", "choose_reward", "continue_after_reward"])
        self.assertEqual([call.args[2]["reward"] for call in calls[:2]], ["extra_money", "new_ball"])
        self.assertEqual(calls[1].args[2]["offer_index"], 0)
        self.assertEqual(summary["reward_selection_history"][1]["ball_acquisition"], receipt)
        self.assertEqual(summary["reward_selection_history"][1]["hp_after"], 28)
        self.assertEqual(summary["reward_selection_history"][1]["money_after"], 5)

    def test_ball_first_claims_only_one_bonus_after_purchase(self):
        initial = reward_state()
        acquired = copy.deepcopy(initial)
        acquired["player"].update(current_hp=28, money=75)
        acquired["deck_balls"].append(ball(6, "player_heavy", level=1, attack=3))
        acquired["clear_reward_rule"].update(new_ball_acquired=True, new_ball_available=False)
        acquired["build_decision"] = {"clear_reward": {"recommended": {"reward": "new_ball", "offer_index": 0}}}
        finished = copy.deepcopy(acquired)
        finished["clear_reward_rule"]["bonus_chosen"] = True
        finished["available_actions"] = ["continue_after_reward"]
        terminal = {**copy.deepcopy(finished), "scene": "result", "run_progress": {"final_boss_defeated": True}}
        summary, calls = self.play([initial, acquired, acquired, finished, finished, terminal], [
            {"ok": True, "ball_acquisition": {"auto_upgrade_triggered": True, "hp_cost": 2}},
            {"ok": True}, {"ok": True}])
        rewards = [call.args[2]["reward"] for call in calls if call.args[1] == "choose_reward"]
        self.assertEqual(rewards[0], "new_ball")
        self.assertEqual(len(rewards), 2)
        self.assertIn(rewards[1], {"extra_money", "upgrade_ball"})
        self.assertEqual(rewards.count("new_ball"), 1)
        self.assertEqual(summary["final_deck_state"][-1]["upgrade_level"], 1)

    def test_remaining_unwanted_ball_continues_instead_of_using_bonus_fallback(self):
        sample = reward_state(bonus=True, available=False)
        sample["build_decision"] = {"clear_reward": {"recommended": None}}
        terminal = {**copy.deepcopy(sample), "scene": "result", "run_progress": {"final_boss_defeated": True}}
        _, calls = self.play([sample, terminal], [{"ok": True}])
        self.assertEqual([call.args[1] for call in calls], ["continue_after_reward"])


if __name__ == "__main__":
    unittest.main()
