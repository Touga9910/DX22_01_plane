from __future__ import annotations

import asyncio
import copy
from pathlib import Path
import unittest
from unittest.mock import patch

from mcp.server.fastmcp.exceptions import ToolError
from mcp.shared.memory import create_connected_server_and_client_session

import server as server_module
from server import create_server
from shot_planner import load_player_profiles


def event_state():
    ball = {"definition_id": "player_standard", "instance_id": 7,
            "upgrade_level": 0, "status": {"attack": 2, "mass": 1}}
    return {
        "scene": "event", "sequence": 1,
        "player": {"current_hp": 35, "max_hp": 60, "money": 40},
        "deck_balls": [dict(ball, instance_id=i) for i in range(1, 9)],
        "offered_balls": [], "catalog_balls": [], "enemies": [], "relics": [],
        "available_actions": ["evaluate_run_event", "choose_run_event"],
        "run_event": {
            "event_id": "water_station", "title": "道端の給水所", "phase": "choices",
            "selection_choice": -1, "selected_instance_ids": [],
            "result": {"pending": False},
            "choices": [
                {"choice_index": 0, "effect_id": "heal", "enabled": True,
                 "amount": 10, "hp_cost": 0, "money_cost": 8, "targets": [],
                 "required_targets": 0, "ball_preview": None,
                 "comparison": {"resources": {"hp_before": 35, "hp_after": 45,
                    "max_hp_before": 60, "max_hp_after": 60,
                    "money_before": 40, "money_after": 32,
                    "deck_count_before": 8, "deck_count_after": 8}}},
                {"choice_index": 1, "effect_id": "leave", "enabled": True,
                 "amount": 0, "hp_cost": 0, "money_cost": 0, "targets": [],
                 "required_targets": 0, "ball_preview": None},
            ],
            "native_extension": {"keep": [1, 2, 3]},
        },
    }


class EventStore:
    def __init__(self):
        self.state = event_state()
        self.commands = []

    def read_state(self):
        return copy.deepcopy(self.state)

    def submit_command(self, action, arguments):
        self.commands.append((action, arguments))
        status = ("selection_cancelled" if arguments.get("target_index") == -2 else
                  "effect_applied" if arguments.get("target_index") == -1 else
                  "target_selected")
        return {"ok": True, "event_action_status": status,
                "selection_choice": arguments.get("choice_index", -1),
                "selected_instance_ids": [7] if status == "target_selected" else [],
                "result_pending": status == "effect_applied"}


class EventMcpContractTests(unittest.TestCase):
    def setUp(self):
        self.store = EventStore()
        profiles = load_player_profiles(Path(__file__).parent / "player_profiles.json")
        self.server = create_server(self.store, "127.0.0.1", 8765, profiles, "intermediate")

    def call(self, name, arguments=None):
        async def request():
            _, structured = await self.server.call_tool(name, arguments or {})
            return structured["result"]
        return asyncio.run(request())

    def test_event_tools_and_selection_controls_are_exposed_over_mcp(self):
        async def request():
            async with create_connected_server_and_client_session(self.server) as session:
                return {tool.name: tool for tool in (await session.list_tools()).tools}
        tools = asyncio.run(request())
        self.assertTrue(tools["evaluate_run_event"].annotations.readOnlyHint)
        self.assertFalse(tools["choose_run_event"].annotations.readOnlyHint)
        self.assertEqual(tools["choose_run_event"].inputSchema["properties"]["target_index"]["default"], -1)
        self.assertIn("-2", tools["choose_run_event"].description)
        self.assertIn("starts_battle", tools["continue_run_event"].description)

    def test_event_evaluation_reads_current_state_without_game_commands(self):
        before = copy.deepcopy(self.store.state)
        first = self.call("evaluate_run_event")
        self.assertTrue(first["available"])
        self.assertEqual(first["event_id"], "water_station")
        self.assertTrue(first["choices"])
        self.store.state["player"]["current_hp"] = 60
        second = self.call("evaluate_run_event")
        self.assertNotEqual(first, second)
        self.assertEqual(self.store.commands, [])
        self.store.state["player"]["current_hp"] = 35
        self.assertEqual(self.store.state, before)

    def test_state_only_keeps_native_comparison_and_skips_event_policy(self):
        before = copy.deepcopy(self.store.state)
        with patch.object(server_module, "evaluate_event_choices", side_effect=AssertionError("no evaluation")):
            state = self.call("get_game_state", {"include_evaluation": False})
        self.assertEqual(state["run_event"], before["run_event"])
        self.assertNotIn("run_event_decision", state)
        self.assertEqual(self.store.commands, [])
        self.assertEqual(self.store.state, before)

    def test_default_state_uses_the_same_read_only_event_decision(self):
        before = copy.deepcopy(self.store.state)
        state = self.call("get_game_state")
        evaluation = self.call("evaluate_run_event")
        self.assertEqual(state["run_event_decision"], evaluation)
        self.assertEqual(state["recommended_action"], evaluation["next_action"])
        self.assertEqual(state["run_event"], before["run_event"])
        self.assertEqual(self.store.commands, [])
        self.assertEqual(self.store.state, before)

    def test_selection_confirm_and_cancel_preserve_native_command_outcome(self):
        for target, status in ((2, "target_selected"), (-2, "selection_cancelled"), (-1, "effect_applied")):
            with self.subTest(target=target):
                result = self.call("choose_run_event", {"choice_index": 3, "target_index": target})
                self.assertEqual(result["event_action_status"], status)
                self.assertEqual(self.store.commands[-1], (
                    "choose_run_event", {"choice_index": 3, "target_index": target}))

    def test_invalid_selection_indices_never_reach_the_game(self):
        for choice, target in ((-1, 0), (0, -3)):
            with self.subTest(choice=choice, target=target), self.assertRaises(ToolError):
                self.call("choose_run_event", {"choice_index": choice, "target_index": target})
        self.assertEqual(self.store.commands, [])

    def test_non_event_evaluation_is_unavailable_without_mutation(self):
        self.store.state["scene"] = "stage_select"
        before = copy.deepcopy(self.store.state)
        result = self.call("evaluate_run_event")
        self.assertFalse(result["available"])
        self.assertIsNone(result["next_action"])
        self.assertEqual(self.store.commands, [])
        self.assertEqual(self.store.state, before)


if __name__ == "__main__":
    unittest.main()
