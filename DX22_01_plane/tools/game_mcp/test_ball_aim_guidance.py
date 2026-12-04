from __future__ import annotations

import json
import unittest
from pathlib import Path

from ball_aim_guidance import BALL_AIM_GUIDANCE, attach_ball_aim_guidance
from axis_ability_rules import heavy_finisher_preview


class BallAimGuidanceTests(unittest.TestCase):
    def test_resource_presence_is_not_confused_with_consumer_activation(self):
        state = {"offered_balls": [
            {"definition_id": "player_minion_finisher"},
            {"definition_id": "player_pierce_finisher"},
            {"definition_id": "player_ricochet_finisher"},
            {"definition_id": "player_anchor_finisher", "status": {
                "anchorFinisherAoeThreshold": 4, "anchorFinisherAoeRadius": 8}}],
            "ball_synergies": {"pierce_stacks": 15, "pierce_traces": [],
                "player_anchor_stacks": 2, "enemy_anchor_stacks": []},
            "table": {"reflection_stacks": 5}}
        attach_ball_aim_guidance(state)
        resources = [b["aim_guidance"]["current_resource"] for b in state["offered_balls"]]
        self.assertTrue(resources[0]["available"])
        self.assertFalse(resources[0]["resource_requirement_met"])
        self.assertFalse(resources[1]["requires_resource"])
        self.assertFalse(resources[2]["resource_requirement_met"])
        self.assertFalse(resources[3]["resource_requirement_met"])
        state["ball_synergies"]["pierce_traces"] = [{"start":[0,0,0], "direction":[0,0,1]} for _ in range(3)]
        state["table"]["reflection_stacks"] = 6
        state["ball_synergies"]["enemy_anchor_stacks"] = [{"target_id":"enemy:0", "stacks":4}]
        attach_ball_aim_guidance(state)
        resources = [b["aim_guidance"]["current_resource"] for b in state["offered_balls"]]
        self.assertEqual(resources[0]["launch_count"], 5)
        self.assertTrue(resources[2]["resource_requirement_met"])
        self.assertEqual(resources[3]["area_ready_target_ids"], ["enemy:0"])

    def test_every_runtime_ball_has_actionable_guidance(self) -> None:
        catalog_path = Path(__file__).resolve().parents[2] / "assets/data/player_status.json"
        catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
        ids = {ball["id"] for ball in catalog["balls"]}
        self.assertEqual(ids, set(BALL_AIM_GUIDANCE))
        for guidance in BALL_AIM_GUIDANCE.values():
            for field in (
                "role", "activation", "effect", "target_pattern",
                "shot_path", "follow_up", "avoid",
            ):
                self.assertTrue(guidance[field])

    def test_live_resource_counts_are_attached_to_each_ball_collection(self) -> None:
        ids = (
			"player_chain_impact", "player_minion_finisher",
            "player_ricochet_finisher", "player_anchor_finisher",
        )
        state = {
            collection: [{"definition_id": definition_id} for definition_id in ids]
            for collection in ("offered_balls", "deck_balls", "catalog_balls")
        }
        state["ball_synergies"] = {
            "heavy_collision_count": 2,
            "pierce_traces": [{"id": 1}],
            "player_anchor_stacks": 1,
            "enemy_anchor_stacks": [{"stacks": 2}],
        }
        state["table"] = {"cushions": [{"stack_count": 2}, {"stack_count": 1}]}

        attach_ball_aim_guidance(state)

        expected = (2, 1, 3, 3)
        for collection in ("offered_balls", "deck_balls", "catalog_balls"):
            self.assertEqual(
                expected,
                tuple(ball["aim_guidance"]["current_resource"]["count"]
                      for ball in state[collection]),
            )
            self.assertTrue(all(
                ball["aim_guidance"]["current_resource"]["available"]
                for ball in state[collection]
            ))

    def test_live_resources_use_runtime_keys_and_anchor_target_ids(self) -> None:
        state = {
            "offered_balls": [
                {"definition_id": "player_collision_boost"},
                {"definition_id": "player_minion_finisher"},
                {"definition_id": "player_reflection_setup"},
                {"definition_id": "player_origin_anchor"},
            ],
            "ball_synergies": {
                "heavy_stacks": 4,
                "pierce_stacks": 10,
                "pierce_traces": [{"id": 1}, {"id": 2}, {"id": 3}],
                "player_anchor_stacks": 2,
                "enemy_anchor_stacks": [{
                    "target_id": "enemy:3",
                    "enemy_id": "enemy_tank",
                    "stacks": 5,
                }],
                "next_shot_effects": {
                    "heavy_enemy_collision_multiplier": 1.5,
                },
            },
            "table": {
                "reflection_stacks": 6,
                "reflection_setup_pending": 3,
            },
        }

        attach_ball_aim_guidance(state)

        heavy, pierce, reflection, anchor = (
            ball["aim_guidance"]["current_resource"]
            for ball in state["offered_balls"]
        )
        self.assertEqual(heavy["count"], 4)
        self.assertEqual(heavy["next_enemy_collision_multiplier"], 1.5)
        self.assertEqual((pierce["count"], pierce["trace_count"]), (10, 3))
        self.assertEqual((reflection["count"], reflection["setup_pending"]), (6, 3))
        self.assertEqual(anchor["enemy_targets"], [{
            "target_id": "enemy:3",
            "enemy_id": "enemy_tank",
            "stacks": 5,
        }])

    def test_guidance_keeps_resource_conditions_and_upgrade_amounts_current(self) -> None:
        # These boundaries change which shot a player can sensibly prepare.
        chain = BALL_AIM_GUIDANCE["player_chain_impact"]
        self.assertNotIn("最大2体", chain["effect"])
        self.assertEqual(heavy_finisher_preview(4, 5, 1)[2], 2)
        full_limit = heavy_finisher_preview(5, 5, 1)[2]
        self.assertEqual(full_limit, 3)
        self.assertIn(f"5消費なら最大{full_limit}体", chain["effect"])
        minion = BALL_AIM_GUIDANCE["player_minion_finisher"]
        self.assertNotIn("全消費", minion["role"])
        self.assertIn("射線記録がなければ消費しない", minion["activation"])
        self.assertIn("余剰は残す", minion["effect"])
        pierce = BALL_AIM_GUIDANCE["player_pierce_finisher"]
        self.assertIn("今回の接触で貫通した敵自身も数に含む", pierce["activation"])
        self.assertNotIn("後続接触で発動", pierce["activation"])
        collision = BALL_AIM_GUIDANCE["player_collision_boost"]
        self.assertIn("3未満なら消費せず1.10倍", collision["activation"])
        shield = BALL_AIM_GUIDANCE["player_stop_shield"]
        self.assertIn("変換後", shield["effect"])
        self.assertIn("接触で停止しない", shield["shot_path"])
        self.assertNotIn("新規付与しない", shield["shot_path"])

        catalog_path = Path(__file__).resolve().parents[2] / "assets/data/player_status.json"
        catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
        origin = next(ball for ball in catalog["balls"] if ball["id"] == "player_origin_anchor")
        grants = [origin["status"]["anchorEnemyStackGenerate"], *(
            upgrade["anchorEnemyStackGenerate"] for upgrade in origin["upgrades"])]
        pending = [upgrade["nextAnchorGrantBonus"] for upgrade in origin["upgrades"]]
        origin_guidance = BALL_AIM_GUIDANCE["player_origin_anchor"]
        self.assertIn("/".join(map(str, grants)), origin_guidance["activation"])
        self.assertIn("/".join(map(str, pending)), origin_guidance["effect"])


if __name__ == "__main__":
    unittest.main()
