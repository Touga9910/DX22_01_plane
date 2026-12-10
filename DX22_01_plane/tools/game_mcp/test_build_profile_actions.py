from __future__ import annotations

import asyncio
import copy
from pathlib import Path
import unittest

from mcp.server.fastmcp.exceptions import ToolError
from mcp.shared.memory import create_connected_server_and_client_session

from server import create_server
from shot_planner import load_player_profiles


class SharedStateStore:
    """Deliberately returns the same object to catch action-list mutation."""
    def __init__(self, scene="title", actions=None):
        self.state = {
            "scene": scene,
            "available_actions": ["start_game", "open_stage_editor"] if actions is None else actions,
            "player": {"current_hp": 30, "max_hp": 60, "money": 100},
            "deck_balls": [], "offered_balls": [], "catalog_balls": [],
            "native_extension": {"keep": [1, 2, 3]},
        }
        self.commands = []

    def read_state(self):
        return self.state

    def submit_command(self, action, arguments=None):
        self.commands.append((action, arguments))
        raise AssertionError("Profile publication/settings must not submit game commands")


class BuildProfileActionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.players = load_player_profiles(Path(__file__).with_name("player_profiles.json"))

    def make_server(self, store):
        return create_server(store, "127.0.0.1", 8765, self.players, "intermediate")

    def call(self, server, name, arguments=None):
        async def request():
            _, structured = await server.call_tool(name, arguments or {})
            return structured["result"]
        return asyncio.run(request())

    def test_only_title_and_result_publish_setting_in_all_read_modes(self):
        for scene in ("title", "result"):
            for arguments in ({}, {"include_evaluation": True}, {"include_evaluation": False}):
                with self.subTest(scene=scene, arguments=arguments):
                    store = SharedStateStore(scene)
                    before = copy.deepcopy(store.state)
                    state = self.call(self.make_server(store), "get_game_state", arguments)
                    self.assertEqual(state["available_actions"], before["available_actions"] + ["set_build_profile"])
                    self.assertEqual(state["native_extension"], before["native_extension"])
                    self.assertEqual(store.state, before)
                    self.assertEqual(store.commands, [])

    def test_other_scenes_hide_setting_in_both_read_modes(self):
        for scene in ("battle", "stage_select", "shop", "rest_site", "event", "unknown"):
            for mode in (False, True):
                with self.subTest(scene=scene, mode=mode):
                    # An obsolete advertisement must not override runtime validation.
                    store = SharedStateStore(scene, ["native_action", "set_build_profile"])
                    before = copy.deepcopy(store.state)
                    state = self.call(self.make_server(store), "get_game_state", {"include_evaluation": mode})
                    self.assertEqual(state["available_actions"], ["native_action"])
                    self.assertEqual(store.state, before)
                    self.assertEqual(store.commands, [])

    def test_setting_is_deduplicated_without_reordering_other_native_actions(self):
        native = ["start_game", "set_build_profile", "open_stage_editor", "set_build_profile", "start_game"]
        for scene in ("title", "result"):
            for mode in (False, True):
                with self.subTest(scene=scene, mode=mode):
                    store = SharedStateStore(scene, list(native))
                    state = self.call(self.make_server(store), "get_game_state", {"include_evaluation": mode})
                    self.assertEqual(state["available_actions"],
                                     ["start_game", "open_stage_editor", "start_game", "set_build_profile"])
                    self.assertEqual(state["available_actions"].count("set_build_profile"), 1)
                    self.assertEqual(store.state["available_actions"], native)

    def test_missing_native_action_list_can_publish_title_setting(self):
        store = SharedStateStore()
        del store.state["available_actions"]
        before = copy.deepcopy(store.state)
        state = self.call(self.make_server(store), "get_game_state", {"include_evaluation": False})
        self.assertEqual(state["available_actions"], ["set_build_profile"])
        self.assertEqual(store.state, before)

    def test_published_setting_succeeds_through_mcp_client_in_both_read_modes(self):
        async def request(scene, mode):
            store = SharedStateStore(scene)
            before = copy.deepcopy(store.state)
            async with create_connected_server_and_client_session(self.make_server(store)) as session:
                read = await session.call_tool("get_game_state", {"include_evaluation": mode})
                self.assertFalse(read.isError)
                state = read.structuredContent["result"]
                self.assertIn("set_build_profile", state["available_actions"])
                changed = await session.call_tool("set_build_profile", {"build_profile": "pierce"})
                self.assertFalse(changed.isError)
                response = changed.structuredContent["result"]
                self.assertTrue(response["ok"])
                self.assertEqual(response["mcp_control"]["build_profile"]["id"], "pierce")
                latest = await session.call_tool("get_game_state", {"include_evaluation": mode})
                self.assertEqual(latest.structuredContent["result"]["mcp_control"]["build_profile"]["id"], "pierce")
                self.assertEqual(response["mcp_control"]["player_level"], "intermediate")
            self.assertEqual(store.state, before)
            self.assertEqual(store.commands, [])

        for scene in ("title", "result"):
            for mode in (False, True):
                with self.subTest(scene=scene, mode=mode):
                    asyncio.run(request(scene, mode))

    def test_mid_run_setting_is_rejected_and_previous_profile_is_preserved(self):
        for scene in ("battle", "stage_select", "shop", "rest_site", "event"):
            with self.subTest(scene=scene):
                store = SharedStateStore()
                server = self.make_server(store)
                self.call(server, "set_build_profile", {"build_profile": "heavy"})
                store.state["scene"] = scene
                before = copy.deepcopy(store.state)
                with self.assertRaisesRegex(ToolError, "タイトルまたはリザルト"):
                    self.call(server, "set_build_profile", {"build_profile": "anchor"})
                for mode in (False, True):
                    state = self.call(server, "get_game_state", {"include_evaluation": mode})
                    self.assertNotIn("set_build_profile", state["available_actions"])
                    self.assertEqual(state["mcp_control"]["build_profile"]["id"], "heavy")
                    self.assertEqual(state["mcp_control"]["player_level"], "intermediate")
                self.assertEqual(store.state, before)
                self.assertEqual(store.commands, [])


if __name__ == "__main__":
    unittest.main()
