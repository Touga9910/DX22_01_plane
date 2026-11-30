from __future__ import annotations

import asyncio
import copy
from contextlib import ExitStack
from pathlib import Path
import unittest
from unittest.mock import patch

from mcp.shared.memory import create_connected_server_and_client_session

import server as server_module
from server import create_server
from shot_planner import load_player_profiles


EVALUATION_FIELDS = {
    "build_decision", "shot_tactics", "build_shot_choices", "boss_shot_choices",
    "recommended_action", "stage_choice", "route_evaluation",
}
EVALUATORS = (
    "build_decision_snapshot", "build_tactical_shot_context",
    "build_joint_shot_context", "evaluate_boss_choices",
    "build_stage_choice_context", "evaluate_route_options", "recommended_action",
    "shot_debug",
)


def native_state() -> dict:
    ball = {
        "index": 0, "instance_id": 7, "definition_id": "player_heavy",
        "selected": True, "upgrade_level": 1,
        "status": {"attack": 2, "defense": 0, "mass": 6, "radius": 2.4,
                   "friction": .02, "restitution": .8},
    }
    return {
        "schema_version": 1, "running": True, "sequence": 45,
        "published_at_unix_ms": 1795780000123,
        "scene": "battle", "game_state": "aiming_direction", "battle_state": "playing",
        "available_actions": ["select_ball", "fire_shot"],
        "player": {"current_hp": 23, "max_hp": 50, "money": 17,
                   "position": {"x": 0., "z": 0.}},
        "enemies": [{"enemy_id": "enemy_normal", "hp": 3, "max_hp": 3,
                     "position": {"x": 0., "z": 15.}, "radius": 2.4,
                     "attack": 1, "defense": 0, "mass": 1., "friction": .02,
                     "restitution": .75}],
        "offered_balls": [copy.deepcopy(ball)], "deck_balls": [copy.deepcopy(ball)],
        "catalog_balls": [], "relics": [], "boss_state": None,
        "table": {"walls": [], "pockets": [], "reflection_stacks": 2},
        "ball_synergies": {"heavy_stacks": 4, "pierce_stacks": 3,
                           "next_shot_effects": {"heavy_enemy_collision_multiplier": 1.5}},
        "native_extension": {"preserve_unknown_fields": [1, 2, 3]},
    }


class SnapshotStore:
    def __init__(self, state=None):
        self.state = native_state() if state is None else state
        self.commands = []
        self.reads = 0

    def read_state(self):
        self.reads += 1
        return copy.deepcopy(self.state)

    def submit_command(self, action, arguments):
        self.commands.append((action, arguments))
        if action != "evaluate_boss_shots":
            raise AssertionError("A state read submitted an unexpected game command")
        choice = {"candidate_id": "0:43", "offer_index": 0, "target_id": "boss",
                  "contact_kind": "direct", "power": 4., "score": 10.,
                  "prediction_complete": True}
        return {"ok": True, "evaluation": {"model": "boss_shared_ccd_v1",
                "state_key": "current", "recommended": choice,
                "choices": [choice], "offer_choices": [choice]}}


class GameStateReadModeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.players = load_player_profiles(Path(__file__).parent / "player_profiles.json")

    def make_server(self, store):
        return create_server(store, "127.0.0.1", 8765, self.players, "intermediate")

    def read(self, server, arguments):
        async def request():
            _, structured = await server.call_tool("get_game_state", arguments)
            return structured["result"]
        return asyncio.run(request())

    def test_state_only_keeps_native_facts_and_skips_all_evaluators(self):
        for mode in ("battle", "boss", "moving", "reward"):
            with self.subTest(mode=mode):
                store = SnapshotStore()
                if mode == "boss":
                    store.state["boss_state"] = {"target_id": "enemy:0", "hp": 60}
                    store.state["available_actions"] += ["evaluate_boss_shots", "fire_boss_shot"]
                elif mode == "moving":
                    store.state["game_state"] = "balls_moving"
                    store.state["available_actions"] = ["set_next_stage_layout"]
                elif mode == "reward":
                    store.state["clear_reward_active"] = True
                    store.state["available_actions"] = ["choose_reward"]
                before = copy.deepcopy(store.state)
                with ExitStack() as stack:
                    forbidden = [stack.enter_context(patch.object(
                        server_module, name, side_effect=AssertionError(name + " must not run")
                    )) for name in EVALUATORS]
                    for cache in (server_module.JointContextCache, server_module.TacticalContextCache):
                        stack.enter_context(patch.object(
                            cache, "evaluate", side_effect=AssertionError("Cache must not be touched")
                        ))
                    state = self.read(self.make_server(store), {"include_evaluation": False})
                    for evaluator in forbidden:
                        evaluator.assert_not_called()
                self.assertFalse(state["evaluation_included"])
                self.assertFalse(EVALUATION_FIELDS.intersection(state))
                for key, value in before.items():
                    if key not in {"enemies", "offered_balls", "deck_balls"}:
                        self.assertEqual(state[key], value, key)
                self.assertEqual(state["enemies"], [dict(before["enemies"][0], target_id="enemy:0")])
                for collection in ("offered_balls", "deck_balls"):
                    for key, value in before[collection][0].items():
                        self.assertEqual(state[collection][0][key], value)
                    self.assertEqual(state[collection][0]["aim_guidance"]["current_resource"]["count"], 4)
                self.assertEqual(state["mcp_control"]["player_level"], "intermediate")
                self.assertEqual(store.commands, [])
                self.assertEqual(store.state, before)

    def test_state_only_keeps_live_physics_and_backfills_only_missing_fields(self):
        store = SnapshotStore()
        enemy = store.state["enemies"][0]
        enemy["mass"] = 17.
        del enemy["restitution"]
        state = self.read(self.make_server(store), {"include_evaluation": False})
        observed = state["enemies"][0]
        self.assertEqual(observed["mass"], 17.)
        self.assertEqual(observed["friction"], .02)
        self.assertIsInstance(observed["restitution"], (int, float))
        self.assertEqual(observed["physics_source"], "local_data_fallback")
        self.assertNotIn("restitution", enemy)
        self.assertEqual(store.commands, [])

    def test_state_only_always_reads_current_facts_without_aliasing(self):
        store = SnapshotStore()
        server = self.make_server(store)
        first = self.read(server, {"include_evaluation": False})
        first["player"]["current_hp"] = -100
        store.state["sequence"] += 1
        store.state["published_at_unix_ms"] += 200
        store.state["player"]["current_hp"] = 19
        store.state["ball_synergies"]["heavy_stacks"] = 2
        store.state["offered_balls"][0]["selected"] = False
        second = self.read(server, {"include_evaluation": False})
        self.assertEqual(store.reads, 2)
        self.assertEqual(second["sequence"], 46)
        self.assertEqual(second["published_at_unix_ms"], 1795780000323)
        self.assertEqual(second["player"]["current_hp"], 19)
        self.assertEqual(second["ball_synergies"]["heavy_stacks"], 2)
        self.assertFalse(second["offered_balls"][0]["selected"])
        self.assertEqual(second["offered_balls"][0]["aim_guidance"]["current_resource"]["count"], 2)
        self.assertEqual(store.commands, [])

    def test_default_matches_explicit_true_and_state_only_preserves_evaluation_reuse(self):
        store = SnapshotStore()
        server = self.make_server(store)
        with patch.object(server_module, "build_tactical_shot_context",
                          wraps=server_module.build_tactical_shot_context) as tactical, patch.object(
                              server_module, "build_joint_shot_context",
                              wraps=server_module.build_joint_shot_context) as joint:
            expected = self.read(server, {})
            self.read(server, {"include_evaluation": False})
            explicit = self.read(server, {"include_evaluation": True})
            self.assertEqual(tactical.call_count, 1)
            self.assertEqual(joint.call_count, 1)
        self.assertEqual(explicit, expected)
        self.assertNotIn("evaluation_included", expected)
        self.assertTrue(EVALUATION_FIELDS.difference({"boss_shot_choices"}).issubset(expected))
        self.assertIsNotNone(expected["recommended_action"])
        self.assertEqual(store.commands, [])

    def test_default_boss_still_evaluates_and_matches_explicit_true(self):
        store = SnapshotStore()
        store.state["boss_state"] = {"target_id": "enemy:0", "hp": 60}
        store.state["available_actions"] += ["evaluate_boss_shots", "fire_boss_shot"]
        server = self.make_server(store)
        default = self.read(server, {})
        explicit = self.read(server, {"include_evaluation": True})
        self.assertEqual(default, explicit)
        self.assertEqual(default["recommended_action"]["action"], "fire_boss_shot")
        self.assertEqual([action for action, _ in store.commands], ["evaluate_boss_shots"] * 2)

    def test_optional_read_mode_is_visible_to_mcp_client(self):
        store = SnapshotStore()

        async def request():
            async with create_connected_server_and_client_session(self.make_server(store)) as session:
                tools = await session.list_tools()
                response = await session.call_tool("get_game_state", {"include_evaluation": False})
                return tools.tools, response

        tools, response = asyncio.run(request())
        tool = next(tool for tool in tools if tool.name == "get_game_state")
        argument = tool.inputSchema["properties"]["include_evaluation"]
        self.assertEqual(argument["type"], "boolean")
        self.assertIs(argument["default"], True)
        self.assertNotIn("include_evaluation", tool.inputSchema.get("required", []))
        self.assertTrue(tool.annotations.readOnlyHint)
        self.assertFalse(response.isError)
        state = response.structuredContent
        while "scene" not in state and isinstance(state.get("result"), dict):
            state = state["result"]
        self.assertFalse(state["evaluation_included"])
        self.assertEqual(state["player"]["current_hp"], 23)
        self.assertFalse(EVALUATION_FIELDS.intersection(state))
        self.assertEqual(store.commands, [])


if __name__ == "__main__":
    unittest.main()
