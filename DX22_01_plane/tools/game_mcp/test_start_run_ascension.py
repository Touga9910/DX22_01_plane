from __future__ import annotations

import asyncio
import copy
from pathlib import Path
import re
import unittest

from mcp.shared.memory import create_connected_server_and_client_session
from server import create_server
from shot_planner import load_player_profiles


class StartStore:
    def __init__(self):
        self.commands = []
        self.state = {'scene':'title', 'available_actions':['start_new_run'],
            'player':{'current_hp':50,'max_hp':50,'money':50},
            'meta_progression':{'selected_ascension':6,'highest_unlocked_ascension':6}}

    def read_state(self):
        return copy.deepcopy(self.state)

    def submit_command(self, action, arguments=None):
        self.commands.append((action, copy.deepcopy(arguments)))
        return {'ok':True, 'requested_ascension':arguments.get('ascension'),
            'applied_ascension':arguments.get('ascension',0), 'persistent_rewards_eligible':False}


class StartRunAscensionTests(unittest.TestCase):
    def setUp(self):
        self.store = StartStore()
        self.server = create_server(self.store, '127.0.0.1', 8765,
            load_player_profiles(Path(__file__).with_name('player_profiles.json')), 'intermediate')

    def requests(self, arguments):
        async def run():
            async with create_connected_server_and_client_session(self.server) as session:
                return [await session.call_tool('start_new_run', value) for value in arguments]
        return asyncio.run(run())

    def test_nullable_optional_integer_schema_matches_native_maximum(self):
        async def run():
            async with create_connected_server_and_client_session(self.server) as session:
                return next(tool for tool in (await session.list_tools()).tools if tool.name == 'start_new_run')
        tool = asyncio.run(run())
        prop = tool.inputSchema['properties']['ascension']
        integer = next(option for option in prop['anyOf'] if option.get('type') == 'integer')
        self.assertEqual((integer['minimum'],integer['maximum']),(0,10))
        self.assertIn({'type':'null'},prop['anyOf'])
        self.assertIsNone(prop['default'])
        self.assertNotIn('ascension',tool.inputSchema.get('required',[]))
        native = (Path(__file__).resolve().parents[2]/'ProgressionProfile.h').read_text(encoding='utf-8-sig')
        self.assertEqual(int(re.search(r'MaximumAscension\s*=\s*(\d+)',native)[1]),integer['maximum'])

    def test_omitted_and_null_preserve_old_command_payload(self):
        replies = self.requests([{}, {'ascension':None}])
        self.assertTrue(all(not reply.isError for reply in replies))
        first, second = [arguments for _,arguments in self.store.commands]
        self.assertEqual(first,second)
        self.assertNotIn('ascension',first)
        self.assertNotIn('validation_variant',first)
        self.assertEqual(first['combat_mode'],'legacy')

    def test_explicit_zero_six_and_maximum_are_forwarded_exactly(self):
        before=copy.deepcopy(self.store.state)
        replies=self.requests([{'ascension':value,'run_seed':1001,'combat_mode':'phase',
            'phase_progression_mode':'encounter','mcp_shot_policy':'standard'} for value in (0,6,10)])
        self.assertTrue(all(not reply.isError for reply in replies))
        self.assertEqual([args['ascension'] for _,args in self.store.commands],[0,6,10])
        for reply,value in zip(replies,(0,6,10)):
            self.assertEqual(reply.structuredContent['result']['requested_ascension'],value)
            self.assertEqual(reply.structuredContent['result']['applied_ascension'],value)
            self.assertIs(reply.structuredContent['result']['persistent_rewards_eligible'],False)
        self.assertEqual(self.store.state,before)

    def test_booleans_nonintegers_and_out_of_range_never_reach_native(self):
        values=(True,False,6.0,6.5,'6',-1,11,[],{})
        replies=self.requests([{'ascension':value} for value in values])
        self.assertTrue(all(reply.isError for reply in replies))
        self.assertEqual(self.store.commands,[])


if __name__=='__main__': unittest.main()
