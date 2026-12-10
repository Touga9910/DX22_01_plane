from __future__ import annotations

from collections import Counter
import copy
from pathlib import Path
import unittest

from build_decision import (
    _owned_requirement_count,
    build_progress_snapshot,
    evaluate_shop_ball_removal,
    role_composition_snapshot,
)
from build_profiles import load_build_profiles
from run_event_policy import _Policy, evaluate_run_event
from test_run_event_policy import ball, choice, configure, state, target


class OwnedRoleEquivalenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profiles, _ = load_build_profiles(Path(__file__).with_name("build_profiles.json"))

    def forge_deck(self):
        sample = state("ultimate_forge")
        sample["deck_balls"] = [ball(1), ball(2), ball(3, "player_heavy"),
            ball(4, "player_guard"), ball(5, "player_pierce"),
            ball(6, "player_bounce"), ball(7, "player_anchor")]
        sample.update(deck_random_engine="unchanged rng", event_history=["ultimate_forge"])
        return sample

    def guard_deck(self, definition="player_guard", hp=10):
        sample = state("trade_workshop", count=6, hp=hp)
        sample["deck_balls"] = [ball(1, definition, attack=1), *[ball(i) for i in range(2, 7)]]
        return sample

    def removal(self, sample):
        shop = {**sample, "scene": "shop", "available_actions": ["remove_ball"],
                "player": {**sample["player"], "money": 1000}}
        return evaluate_shop_ball_removal(shop, self.profiles, "heavy")

    def test_last_two_standards_to_ultimate_keep_trial_and_public_completion_consistent(self):
        sample = self.forge_deck()
        original = copy.deepcopy((sample, self.profiles))
        output = ball(9, "player_ultimate_standard", attack=4)
        trial, rejection = _Policy(sample, self.profiles, "standard").trial(sample["deck_balls"][:2], [output])
        self.assertEqual(rejection, "")
        after = {**sample, "deck_balls": trial}
        before_progress = build_progress_snapshot(sample, self.profiles, "standard")
        progress = build_progress_snapshot(after, self.profiles, "standard")
        for key in ("build_complete", "functional_completion", "completion_rate", "functional_completion_rate"):
            self.assertEqual(progress[key], before_progress[key])
        self.assertNotIn("player_standard", progress["missing_key_parts"])
        self.assertEqual(Counter(b["definition_id"] for b in trial)["player_standard"], 0)
        self.assertEqual(len(trial), 6)
        self.assertEqual(role_composition_snapshot(after, "standard")["Support"], ["player_ultimate_standard"])
        self.assertEqual(progress["owned_requirement_aliases"], [{
            "actual_definition_id": "player_ultimate_standard", "required_definition_id": "player_standard",
            "count": 1, "instance_ids": [9], "scope": "owned_requirement_only_actual_card_ids_unchanged"}])
        self.assertEqual((sample, self.profiles), original)

    def test_guard_alias_fulfills_support_without_claiming_actual_base_cards(self):
        profiles = copy.deepcopy(self.profiles)
        profiles["standard"]["support_parts"] = ["player_guard"]
        sample = state("kind_spirit", count=6)
        sample["deck_balls"][0] = ball(1, "player_ultimate_standard", attack=4)
        sample["deck_balls"][1] = ball(2, "player_ultimate_guard", attack=1)
        sample["deck_balls"] = sample["deck_balls"][:2]
        progress = build_progress_snapshot(sample, profiles, "standard")
        self.assertTrue(progress["build_complete"])
        self.assertEqual(progress["missing_support_parts"], [])
        self.assertEqual({a["actual_definition_id"] for a in progress["owned_requirement_aliases"]},
                         {"player_ultimate_standard", "player_ultimate_guard"})
        self.assertEqual(role_composition_snapshot(sample, "standard")["counts"]["Support"], 1)

    def test_overlapping_requirement_alternatives_count_actual_cards_once_and_alias_is_one_way(self):
        counts = {"player_standard": 1, "player_ultimate_standard": 1, "player_ultimate_guard": 1}
        self.assertEqual(_owned_requirement_count(counts, "player_standard", "player_ultimate_standard"), 2)
        self.assertEqual(_owned_requirement_count(counts, "player_guard", "player_ultimate_guard"), 1)
        self.assertEqual(_owned_requirement_count({"player_standard": 5}, "player_ultimate_standard"), 0)

    def test_ultimate_standard_is_protected_as_owned_attack_core_at_shop(self):
        sample = self.forge_deck()
        sample["deck_balls"] = sample["deck_balls"][2:] + [ball(9, "player_ultimate_standard", attack=4)]
        sample.update(scene="shop", available_actions=["remove_ball"])
        sample["player"]["money"] = 1000
        result = evaluate_shop_ball_removal(sample, self.profiles, "standard")
        ultimate = next(c for c in result["candidates"] if c["instance_id"] == 9)
        self.assertTrue(ultimate["protected"])
        self.assertIn("minimum_stable_attack_core", ultimate["reasons"])
        self.assertNotIn("outside_active_build_flow", ultimate["reasons"])
        self.assertEqual(ultimate["definition_id"], "player_ultimate_standard")

    def test_last_normal_or_ultimate_guard_is_protected_at_inclusive_sixty_percent_boundary(self):
        for definition in ("player_guard", "player_ultimate_guard"):
            for hp in (10, 36, 37):
                with self.subTest(definition=definition, hp=hp):
                    candidate = next(c for c in self.removal(self.guard_deck(definition, hp))["candidates"]
                                     if c["instance_id"] == 1)
                    self.assertEqual(candidate["protected"], hp <= 36)
                    self.assertEqual("last_guard_at_low_hp" in candidate["reasons"], hp <= 36)
                    if hp == 37:
                        self.assertEqual(candidate["removal_score"], 54)

    def test_mixed_guard_family_keeps_one_without_double_counting(self):
        sample = self.guard_deck()
        sample["deck_balls"][1] = ball(2, "player_ultimate_guard", attack=1)
        candidates = self.removal(sample)["candidates"]
        for instance in (1, 2):
            candidate = next(c for c in candidates if c["instance_id"] == instance)
            self.assertFalse(candidate["protected"])
            self.assertNotIn("last_guard_at_low_hp", candidate["reasons"])
        policy = _Policy(sample, self.profiles, "heavy")
        self.assertEqual(policy.trial([sample["deck_balls"][0]], [])[1], "")
        self.assertEqual(policy.trial(sample["deck_balls"][:2], [ball(9, "player_vampire")])[1],
                         "would_lose_last_guard_at_low_hp")

    def test_public_optional_event_removal_and_sale_preserve_last_guard(self):
        for definition in ("player_guard", "player_ultimate_guard"):
            for effect in ("remove", "sell"):
                with self.subTest(definition=definition, effect=effect):
                    sample = self.guard_deck(definition)
                    configure(sample, choice(effect, amount=1000, targets=[target(sample["deck_balls"][0])]))
                    saved = copy.deepcopy(sample)
                    decision = evaluate_run_event(sample, self.profiles, "heavy")
                    candidate = next(c for c in decision["choices"] if c["effect_id"] == effect)
                    self.assertFalse(candidate["eligible"])
                    self.assertTrue(candidate["protected"])
                    self.assertEqual(decision["recommended"]["effect_id"], "leave")
                    self.assertEqual(sample, saved)

    def test_trial_protects_ultimate_guard_but_forge_replacement_preserves_guard_family(self):
        sample = self.guard_deck("player_ultimate_guard")
        policy = _Policy(sample, self.profiles, "heavy")
        self.assertEqual(policy.trial([sample["deck_balls"][0]], [ball(9)])[1],
                         "would_lose_last_guard_at_low_hp")
        sample = self.guard_deck()
        sample["deck_balls"][1] = ball(2, "player_guard", attack=1)
        policy = _Policy(sample, self.profiles, "heavy")
        self.assertEqual(policy.trial(sample["deck_balls"][:2], [ball(9, "player_ultimate_guard")])[1], "")

    def test_required_bridge_removal_remains_possible_even_for_last_guard(self):
        for definition in ("player_guard", "player_ultimate_guard"):
            sample = self.guard_deck(definition)
            sample["run_event"]["event_id"] = "crumbling_bridge"
            configure(sample, choice("remove", targets=[target(sample["deck_balls"][0])]), leave=False)
            recommendation = evaluate_run_event(sample, self.profiles, "heavy")["recommended"]
            self.assertEqual(recommendation["effect_id"], "remove")
            self.assertTrue(recommendation["eligible"])
            self.assertTrue(recommendation["protected"])

    def test_ownership_alias_does_not_make_ultimate_ball_eligible_forge_material(self):
        sample = self.forge_deck()
        sample["deck_balls"][1] = ball(2, "player_ultimate_standard", attack=4)
        configure(sample, choice("forge", required_targets=2,
            targets=[target(c) for c in sample["deck_balls"][:2]],
            ball_preview=ball(0, "player_ultimate_standard", attack=4)))
        decision = evaluate_run_event(sample, self.profiles, "standard")
        forge = next(c for c in decision["choices"] if c["effect_id"] == "forge")
        self.assertFalse(forge["eligible"])
        self.assertEqual(forge["reason"], "insufficient_unique_materials")


if __name__ == "__main__":
    unittest.main()
