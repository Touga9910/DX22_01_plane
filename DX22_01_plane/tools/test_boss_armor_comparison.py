"""Actor-removal contracts for the shared boss/ordinary offline comparison."""
from __future__ import annotations

from copy import deepcopy
import json
from pathlib import Path
import tempfile
import unittest

from capture_boss_armor import compare


def ball(identity: int, **changes):
    value = dict(id=identity, hp=20, active=True, defeated=False, pocketed=False,
                 player=False, boss=False, boss_minion=False, enemy_id="enemy_strong",
                 break_ball=False, break_ball_used=False, armor=2,
                 break_shots_remaining=0, break_started_this_shot=False,
                 pocket_resolved_this_shot=False, position=[0.0, 1.0, 0.0],
                 velocity=[0.0, 0.0, 0.0])
    value.update(changes)
    return value


class BossArmorComparisonTests(unittest.TestCase):
    def evaluate(self, missing, *, retained_changes=None, extra_actual=None):
        player = ball(1, player=True, enemy_id="")
        expected = dict(complete=True, world_unchanged=True, path_truncated=False,
                        player_enemy_contacts=1, enemy_enemy_contacts=0,
                        milliseconds=0.1, ticks=1, balls=[player, *missing])
        actual = deepcopy(expected)
        actual["balls"] = [deepcopy(player)]
        if retained_changes:
            actual["balls"][0].update(retained_changes)
        if extra_actual:
            actual["balls"].append(extra_actual)
        with tempfile.TemporaryDirectory(prefix="dx22_compare_") as directory:
            folder = Path(directory)
            for name, value in (("expected", expected), ("actual", actual)):
                (folder / f"{name}.json").write_text(json.dumps(value), encoding="utf-8")
            return compare(folder)

    def test_lethal_inactive_ordinary_enemy_needs_no_boss_pocket_flag(self):
        result = self.evaluate([ball(2, hp=0, defeated=True, active=False)])
        self.assertTrue(result["matched"])
        self.assertEqual(result["pocket_defeated_boss_removed"], 0)
        self.assertEqual(result["pocket_defeated_nonboss_enemy_removed"], 1)

    def test_lethal_pocket_boss_keeps_its_own_counter(self):
        result = self.evaluate([ball(2, hp=0, defeated=True, active=False,
                                     boss=True, pocket_resolved_this_shot=True)])
        self.assertEqual(result["pocket_defeated_boss_removed"], 1)
        self.assertEqual(result["pocket_defeated_nonboss_enemy_removed"], 0)

    def test_mixed_removals_do_not_count_ordinary_enemy_as_boss(self):
        result = self.evaluate([ball(2, hp=0, defeated=True, active=False),
                                ball(3, hp=0, defeated=True, active=False,
                                     boss=True, pocket_resolved_this_shot=True)])
        self.assertEqual(result["pocket_defeated_boss_removed"], 1)
        self.assertEqual(result["pocket_defeated_nonboss_enemy_removed"], 1)

    def test_live_or_active_enemy_disappearance_is_still_rejected(self):
        for changes in (dict(), dict(hp=0, defeated=True),
                        dict(hp=0, active=False), dict(hp=1, defeated=True, active=False)):
            with self.subTest(changes=changes), self.assertRaises(AssertionError):
                self.evaluate([ball(2, **changes)])

    def test_player_neutral_and_minion_cannot_use_ordinary_exception(self):
        for changes in (dict(player=True), dict(break_ball=True), dict(enemy_id=""),
                        dict(boss_minion=True),
                        dict(player=True, boss=True, pocket_resolved_this_shot=True),
                        dict(break_ball=True, boss=True, pocket_resolved_this_shot=True)):
            with self.subTest(changes=changes), self.assertRaises(AssertionError):
                self.evaluate([ball(2, hp=0, defeated=True, active=False, **changes)])

    def test_boss_without_pocket_resolution_is_still_rejected(self):
        with self.assertRaises(AssertionError):
            self.evaluate([ball(2, hp=0, defeated=True, active=False, boss=True)])

    def test_unpredicted_actor_is_still_rejected(self):
        with self.assertRaises(AssertionError):
            self.evaluate([], extra_actual=ball(2))

    def test_surviving_actor_state_and_position_are_still_compared(self):
        for changes in (dict(hp=19), dict(position=[0.01, 1.0, 0.0])):
            with self.subTest(changes=changes), self.assertRaises(AssertionError):
                self.evaluate([], retained_changes=changes)


if __name__ == "__main__":
    unittest.main()
