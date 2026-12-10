import asyncio
import copy
import unittest
from pathlib import Path

from server import create_server
from shot_planner import load_player_profiles
from test_boss_mcp_contract import BossStore, candidate
from mcp.server.fastmcp.exceptions import ToolError


class RecoveryStore(BossStore):
    def __init__(self):
        heal = dict(candidate("0:heal", "direct"), definition_id="player_healing",
                    metrics={"healing": 6, "damage": 0, "player_hp_after": 26},
                    score_breakdown={"recovery": 24, "damage": 0})
        vampire = dict(candidate("1:vampire", "bank", offer_index=1), definition_id="player_vampire",
                       metrics={"healing": 2, "damage": 9, "player_hp_after": 22},
                       score_breakdown={"recovery": 4, "damage": 9})
        super().__init__([heal, vampire])
        self.state.update(boss_state=None, available_actions=["select_ball", "fire_shot", "evaluate_shots", "fire_planned_shot"])

    def submit_command(self, action, arguments):
        self.commands.append((action, arguments))
        if action == "evaluate_shots":
            return {"ok": True, "evaluation": {
                "model": "ordinary_shared_ccd_v1", "state_key": "ordinary-key",
                "recommended": self.candidates[0], "choices": self.candidates,
                "offer_choices": self.candidates}}
        return {"ok": True}


class RecoveryMcpContractTests(unittest.TestCase):
    def setUp(self):
        self.store = RecoveryStore()
        profiles = load_player_profiles(Path(__file__).parent / "player_profiles.json")
        self.server = create_server(self.store, "127.0.0.1", 8765, profiles, "intermediate")

    def test_normal_battle_exposes_shared_recovery_and_damage_candidates_without_selection(self):
        before = copy.deepcopy(self.store.state)

        async def run():
            tools = {tool.name for tool in await self.server.list_tools()}
            _, read = await self.server.call_tool("get_game_state", {})
            _, evaluated = await self.server.call_tool("evaluate_shots", {})
            return tools, read["result"], evaluated["result"]

        tools, state, evaluated = asyncio.run(run())
        self.assertTrue(set(state["available_actions"]).issubset(tools))
        self.assertEqual(state["recommended_action"], {
            "action": "fire_planned_shot", "candidate_id": "0:heal", "state_key": "ordinary-key"})
        self.assertEqual(evaluated["choices"][0]["metrics"]["healing"], 6)
        self.assertEqual(evaluated["choices"][1]["metrics"]["damage"], 9)
        self.assertEqual(self.store.state, before)
        self.assertTrue(all(action == "evaluate_shots" for action, _ in self.store.commands))

    def test_selected_plan_passes_native_identity_without_reconstructing_trajectory(self):
        async def run():
            _, result = await self.server.call_tool("fire_planned_shot", {
                "candidate_id": "1:vampire", "state_key": "ordinary-key"})
            return result["result"]

        self.assertTrue(asyncio.run(run())["ok"])
        self.assertEqual(self.store.commands, [("fire_planned_shot", {
            "candidate_id": "1:vampire", "state_key": "ordinary-key"})])

    def test_moving_battle_cannot_evaluate(self):
        self.store.state["available_actions"] = []

        async def run():
            result = await self.server.call_tool("evaluate_shots", {})
            return result

        with self.assertRaisesRegex(ToolError, "停止中"):
            asyncio.run(run())
        self.assertEqual(self.store.commands, [])


if __name__ == "__main__":
    unittest.main()
