from __future__ import annotations

import copy
from pathlib import Path
import unittest

from build_decision import evaluate_upgrade_choices, upgrade_effect_snapshot
from build_profiles import load_build_profiles


def recovery_ball(definition="player_healing", level=0, *, native_recovery=True):
    healing = definition == "player_healing"
    current = {"attack": 2 + level, "impactAttack": 1}
    following = {"attack": 3 + level, "impactAttack": 1 + level}
    value = {
        "index": 0, "definition_id": definition, "instance_id": 9,
        "upgrade_level": level, "can_upgrade": True,
        "status": current, "next_upgrade": following,
        "direct_contact_heal": current["attack"] if healing else 1,
        "enemy_contact_heal": 1 if healing else 0,
    }
    if native_recovery:
        value["next_upgrade_recovery"] = {
            "direct_contact_heal": following["attack"] if healing else 1 + level,
            "enemy_contact_heal": following["impactAttack"] if healing else 0,
        }
    return value


class RecoveryUpgradeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profiles, _ = load_build_profiles(Path(__file__).with_name("build_profiles.json"))

    def evaluate(self, value, hp=30, **extra):
        state = {"player": {"current_hp": hp, "max_hp": 60, "money": 100},
                 "deck_balls": [value], **extra}
        return evaluate_upgrade_choices(state, self.profiles, "standard")["recommended"]

    def test_healing_zero_to_one_has_recovery_without_damage(self):
        effect = upgrade_effect_snapshot(recovery_ball())
        self.assertEqual(effect["attack_gain"], 0)
        self.assertEqual(effect["damage_stat_gains"], {"attack": 0., "impactAttack": 0.})
        self.assertEqual(effect["deltas"]["attack"], 1.)
        self.assertEqual(effect["non_recovery_effect_value"], 0)
        self.assertEqual(effect["recovery_effect_value"], 4)
        recovery = effect["recovery_upgrade"]
        self.assertEqual(recovery["gains"], {"direct_contact_heal": 1., "enemy_contact_heal": 0.})
        self.assertTrue(recovery["one_shot_per_battle"])
        self.assertEqual(recovery["max_shots_per_battle"], 1)

    def test_healing_one_to_two_values_both_contact_recoveries(self):
        effect = upgrade_effect_snapshot(recovery_ball(level=1))
        self.assertEqual(effect["recovery_upgrade"]["gains"],
                         {"direct_contact_heal": 1., "enemy_contact_heal": 1.})
        self.assertEqual(effect["non_recovery_effect_value"], 0)
        self.assertEqual(effect["effect_value"], 8)

    def test_vampire_zero_to_one_keeps_damage_but_has_no_recovery_gain(self):
        effect = upgrade_effect_snapshot(recovery_ball("player_vampire"))
        self.assertEqual(effect["non_recovery_effect_value"], 12)
        self.assertEqual(effect["recovery_effect_value"], 0)
        self.assertEqual(effect["recovery_upgrade"]["gains"],
                         {"direct_contact_heal": 0., "enemy_contact_heal": 0.})
        self.assertFalse(effect["recovery_upgrade"]["one_shot_per_battle"])

    def test_vampire_one_to_two_values_damage_and_direct_heal(self):
        effect = upgrade_effect_snapshot(recovery_ball("player_vampire", 1))
        self.assertEqual(effect["attack_gain"], 1)
        self.assertEqual(effect["damage_stat_gains"], {"attack": 1., "impactAttack": 1.})
        self.assertEqual(effect["non_recovery_effect_value"], 17)
        self.assertEqual(effect["recovery_effect_value"], 2)
        self.assertEqual(effect["effect_value"], 19)
        self.assertEqual(effect["recovery_upgrade"]["gains"]["enemy_contact_heal"], 0)

    def test_low_hp_addition_is_bounded_and_full_hp_keeps_permanent_value(self):
        full = self.evaluate(recovery_ball(level=1), 60)
        low = self.evaluate(recovery_ball(level=1), 1)
        self.assertEqual(full["breakdown"]["permanent_recovery_gain"], 8)
        self.assertEqual(full["breakdown"]["recovery_urgency_gain"], 0)
        self.assertGreater(low["score"], full["score"])
        self.assertLessEqual(low["breakdown"]["recovery_urgency_gain"], 4)

    def test_used_healing_retains_permanent_benefit_without_current_urgency(self):
        value = {**recovery_ball(level=1), "used_this_battle": True}
        used = self.evaluate(value, 1, scene="battle", game_state="aiming_direction")
        self.assertEqual(used["breakdown"]["permanent_recovery_gain"], 8)
        self.assertEqual(used["breakdown"]["recovery_urgency_gain"], 0)
        self.assertTrue(used["upgrade_effect"]["recovery_upgrade"]["valuation_context"]["current_battle_used"])

    def test_reward_upgrade_anticipates_next_encounter_reset(self):
        value = {**recovery_ball(level=1), "used_this_battle": True}
        reward = self.evaluate(value, 1, scene="battle", clear_reward_active=True)
        self.assertGreater(reward["breakdown"]["recovery_urgency_gain"], 0)
        self.assertFalse(reward["upgrade_effect"]["recovery_upgrade"]["valuation_context"]["current_battle_used"])

    def test_old_schema_keeps_numeric_scores_and_declares_unknown(self):
        for definition in ("player_healing", "player_vampire"):
            for level in (0, 1):
                with self.subTest(definition=definition, level=level):
                    value = recovery_ball(definition, level, native_recovery=False)
                    effect = upgrade_effect_snapshot(value)
                    self.assertEqual(effect["source"], "next_upgrade_delta")
                    self.assertEqual(effect["attack_gain"], 1)
                    self.assertEqual(effect["effect_value"], (12., 17.)[level])
                    self.assertFalse(effect["recovery_upgrade"]["available"])
                    self.assertTrue(effect["recovery_upgrade"]["legacy_score_fallback"])
                    self.assertNotIn("gains", effect["recovery_upgrade"])
                    self.assertEqual(self.evaluate(value, 1)["score"], (13.284, 18.884)[level])
                    # Even older clients omit all next-level status data. Keep
                    # their prior fallback value and explicitly mark recovery unknown.
                    del value["next_upgrade"]
                    effect = upgrade_effect_snapshot(value)
                    self.assertEqual(effect["source"], "legacy_missing_next_upgrade")
                    self.assertEqual(effect["effect_value"], (24., 20.)[level])
                    self.assertFalse(effect["recovery_upgrade"]["available"])
                    self.assertEqual(effect["recovery_upgrade"]["reason"], "missing_next_upgrade_status")

    def test_missing_current_heal_is_unknown_even_when_level_is_known(self):
        value = recovery_ball(level=1)
        del value["direct_contact_heal"]
        effect = upgrade_effect_snapshot(value)
        self.assertFalse(effect["recovery_upgrade"]["available"])
        self.assertNotIn("gains", effect["recovery_upgrade"])

    def test_native_healing_amount_is_used_instead_of_level_table(self):
        value = recovery_ball("player_vampire", 0)
        value["next_upgrade_recovery"]["direct_contact_heal"] = 7
        effect = upgrade_effect_snapshot(value)
        self.assertEqual(effect["recovery_upgrade"]["gains"]["direct_contact_heal"], 6)

    def test_invalid_native_amount_uses_explicit_legacy_fallback(self):
        for amount in (None, True, float("nan"), -1, "2"):
            with self.subTest(amount=amount):
                value = recovery_ball()
                value["next_upgrade_recovery"]["direct_contact_heal"] = amount
                effect = upgrade_effect_snapshot(value)
                self.assertFalse(effect["recovery_upgrade"]["available"])
                self.assertEqual(effect["effect_value"], 12)

    def test_generic_ball_snapshots_and_scores_are_unchanged(self):
        # Preserve the complete pre-change stat snapshot and previously measured
        # scores, including heavy's mass rule and profile affinity/reference.
        for definition, score in (("player_standard", 77.263), ("player_heavy", 62.683),
                                  ("player_pierce_finisher", 54.419)):
            for hp in (1, 60):
                with self.subTest(definition=definition, hp=hp):
                    value = recovery_ball(definition, 1, native_recovery=False)
                    value["next_upgrade"].update(mass=4, knockbackTransfer=1.1,
                                                  pierceFinisherMultiTargetBonus=2)
                    deltas = {"attack": 1., "impactAttack": 1., "knockbackTransfer": 1.1,
                              "pierceFinisherMultiTargetBonus": 2.}
                    heavy = definition == "player_heavy"
                    if heavy:
                        deltas["mass"] = 3.
                    self.assertEqual(upgrade_effect_snapshot(value), {
                        "source": "next_upgrade_delta", "attack_gain": 1.,
                        "improved_fields": list(deltas), "deltas": deltas,
                        "effect_value": 58. if heavy else 52.,
                    })
                    state = {"player": {"current_hp": hp, "max_hp": 60}, "deck_balls": [value]}
                    self.assertEqual(evaluate_upgrade_choices(state, self.profiles, "standard")["recommended"]["score"], score)

    def test_evaluation_does_not_modify_state_or_profiles(self):
        state = {"scene": "battle", "player": {"current_hp": 1, "max_hp": 60},
                 "deck_balls": [recovery_ball(level=1)]}
        saved = copy.deepcopy((state, self.profiles))
        evaluate_upgrade_choices(state, self.profiles, "standard")
        self.assertEqual((state, self.profiles), saved)

    def test_unupgradeable_healing_remains_excluded(self):
        value = {**recovery_ball(level=1), "can_upgrade": False}
        self.assertIsNone(self.evaluate(value))


if __name__ == "__main__":
    unittest.main()
