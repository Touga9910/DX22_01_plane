"""Regression inputs captured from the 144x72 table with six pockets."""
import unittest

from bridge_store import GameBridgeError
from shot_planner import _path_pocket_risk, plan_targeted_shot


def point(x, z):
    return dict(x=x, y=1.0, z=z)


class TargetedBankGeometryTests(unittest.TestCase):
    @staticmethod
    def state():
        segments = [
            (-68.5, 36, -3.75, 36), (3.75, 36, 68.5, 36),
            (-68.5, -36, -3.75, -36), (3.75, -36, 68.5, -36),
            (-72, -32.5, -72, 32.5), (72, -32.5, 72, 32.5),
            (-75.5, 39.5, -68.5, 39.5), (-3.75, 39.75, 3.75, 39.75),
            (68.5, 39.5, 75.5, 39.5), (-75.5, -39.5, -68.5, -39.5),
            (-3.75, -39.75, 3.75, -39.75), (68.5, -39.5, 75.5, -39.5),
            (-75.5, -39.5, -75.5, -32.5), (-75.5, 32.5, -75.5, 39.5),
            (75.5, -39.5, 75.5, -32.5), (75.5, 32.5, 75.5, 39.5),
        ]
        return dict(player=dict(position=point(0, 0), radius=2.4),
            enemies=[dict(target_id="enemy:0", enemy_id="enemy_normal", defeated=False,
                          position=point(0, 23), radius=2.4)],
            table=dict(walls=[dict(start=point(x1, z1), end=point(x2, z2))
                              for x1, z1, x2, z2 in segments],
                       pockets=[dict(index=i, position=point(x, z), radius=3.0)
                                for i, (x, z) in enumerate(((-72, 36), (0, 36), (72, 36),
                                                            (-72, -36), (0, -36), (72, -36)))]))

    @staticmethod
    def plan(state, wall=-1):
        return plan_targeted_shot(state, "enemy:0", 4.0, "bank", wall,
                                  dict(allow_bank_shots=True), shot_goal="damage")

    def test_bank_reaches_rail_before_any_pocket(self):
        state = self.state()
        plan = self.plan(state)
        point = plan["shot_plan"]["wall_contact_point"]
        contact = (point["x"], point["z"])
        self.assertLess(_path_pocket_risk((0, 0), contact, 2.4, state["table"]["pockets"]), 1.0)
        self.assertLess(_path_pocket_risk(contact, (0, 23), 2.4, state["table"]["pockets"]), 1.0)
        # The ball centre meets the side rail one radius inside x=+/-72.
        self.assertAlmostEqual(abs(contact[0]), 72.0 - 2.4)

    def test_explicit_pocket_back_wall_does_not_silently_change_wall(self):
        with self.assertRaises(GameBridgeError):
            self.plan(self.state(), wall=7)

    def test_return_leg_cannot_cross_a_pocket(self):
        state = self.state()
        state["player"]["radius"] = 1.0
        state["enemies"][0]["position"] = point(0, 20)
        state["table"] = dict(
            walls=[dict(start=point(20, -30), end=point(20, 30))],
            pockets=[dict(index=0, position=point(9.5, 15), radius=1.0)])
        with self.assertRaises(GameBridgeError):
            self.plan(state)

    def test_enemy_contact_before_pocket_keeps_legal_bank(self):
        state = self.state()
        state["player"]["position"] = point(-20.0, 27.7460674)
        state["player"]["ball"] = dict(definition_id="player_anchor", category="anchor")
        state["enemies"][0]["position"] = point(1.6, 30.8)
        # Captured legal route: the Anchor stops when ball surfaces meet,
        # before a hypothetical centre-to-centre segment reaches the pocket.
        first_hit = (-3.1984668, 30.6786904)
        self.assertEqual(_path_pocket_risk((-69.6, 29.0), (1.6, 30.8),
                                         2.4, state["table"]["pockets"]), 1.0)
        self.assertLess(_path_pocket_risk((-69.6, 29.0), first_hit,
                                        2.4, state["table"]["pockets"]), 1.0)
        plan = self.plan(state, wall=4)
        self.assertEqual(plan["arguments"]["wall_index"], 4)
        contact = plan["shot_plan"]["wall_contact_point"]
        self.assertAlmostEqual(contact["x"], -69.6)
        self.assertAlmostEqual(contact["z"], 29.0)


if __name__ == "__main__":
    unittest.main()
