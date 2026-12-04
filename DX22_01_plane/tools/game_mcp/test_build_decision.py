from __future__ import annotations

import unittest
from pathlib import Path

from build_decision import (
    BALL_ROLES,
    build_decision_snapshot,
    build_progress_snapshot,
    evaluate_ball_choices,
    evaluate_build_hypotheses,
    evaluate_clear_reward,
    evaluate_relic_choices,
    evaluate_risk_tradeoff,
    evaluate_shop_ball_removal,
    evaluate_shop_actions,
    evaluate_upgrade_choices,
    resource_finisher_acquisition_context,
)
from build_profiles import load_build_profiles
from relic_rules import RELIC_DEFINITIONS, Relic, future_combat_opportunities


def ball(
    index: int,
    definition_id: str,
    *,
    attack: int = 1,
    defense: int = 0,
    mass: float = 1.0,
    restitution: float = 0.0,
    pierce: bool = False,
    anchor: bool = False,
    instance_id: int = 0,
    can_upgrade: bool = True,
    upgrade_level: int = 0,
) -> dict:
    return {
        "index": index,
        "definition_id": definition_id,
        "instance_id": instance_id,
        "can_upgrade": can_upgrade,
        "upgrade_level": upgrade_level,
        "status": {
            "attack": attack,
            "defense": defense,
            "mass": mass,
            "restitution": restitution,
            "pierce": pierce,
            "anchor": anchor,
        },
    }


class BuildDecisionTests(unittest.TestCase):
    def setUp(self) -> None:
        path = Path(__file__).resolve().parent / "build_profiles.json"
        self.profiles, _ = load_build_profiles(path)

    def prepared_anchor_acquisition_state(self):
        setup = ball(0, 'player_anchor', instance_id=1, upgrade_level=2, can_upgrade=False)
        finisher = ball(1, 'player_anchor_finisher', instance_id=2, can_upgrade=True)
        finisher['status'].update(anchorFinisherAoeRadius=12, anchorFinisherAoeThreshold=5)
        finisher['next_upgrade'] = {**finisher['status'], 'attack': 2, 'anchorFinisherAoeRadius': 14}
        return {'scene': 'battle', 'clear_reward_active': True,
            'player': {'current_hp': 37, 'max_hp': 50, 'money': 50},
            'deck_balls': [setup, finisher] + [ball(i+2, 'player_guard', instance_id=i+3, can_upgrade=False) for i in range(5)],
            'clear_reward_ball_offers': [{**ball(0, 'player_ricochet_finisher', mass=2, restitution=.8), 'price': 25}],
            'ball_synergies': {'reflection': {'shared_stack_count': 0}}}

    def test_optional_off_axis_finisher_requires_actual_preparation(self):
        state = self.prepared_anchor_acquisition_state()
        result = evaluate_clear_reward(state, self.profiles, 'anchor')
        blocked = result['new_ball_choices'][0]['acquisition_preparation']
        self.assertFalse(blocked['eligible'])
        self.assertEqual(blocked['intrinsic_generation']['setup_uses_to_payoff'], 6)
        self.assertEqual(blocked['conditional_cross_axis_supply'], [])
        self.assertEqual(result['recommended']['reward'], 'upgrade_ball')
        self.assertEqual(result['recommended']['instance_id'], 2)
        # A resource value left by the finished battle cannot fund next battle.
        state['ball_synergies']['reflection']['shared_stack_count'] = 6
        result = evaluate_clear_reward(state, self.profiles, 'anchor')
        context = result['new_ball_choices'][0]['acquisition_preparation']
        self.assertEqual(context['current_resource_count'], 6)
        self.assertFalse(context['current_resource_usable_without_reset'])
        self.assertFalse(context['eligible'])
        # Actual bridge snapshots may omit the boolean but still publish the
        # reward state inside scene=battle. Never carry that stock into a buy.
        state.pop('clear_reward_active')
        state['game_state']='clear_reward'
        context=evaluate_clear_reward(state,self.profiles,'anchor')['new_ball_choices'][0]['acquisition_preparation']
        self.assertFalse(context['current_resource_usable_without_reset'])
        self.assertFalse(context['eligible'])
        self.assertEqual(context['current_resource_count'],6)
        # Acquisition context also rejects stock when a constructed snapshot
        # still contains an aiming state: this purchase is for the next battle.
        state['game_state']='aiming_direction'
        context=evaluate_clear_reward(state,self.profiles,'anchor')['new_ball_choices'][0]['acquisition_preparation']
        self.assertFalse(context['current_resource_usable_without_reset'])
        self.assertFalse(context['eligible'])

    def test_owned_setup_and_conditional_bridges_allow_expansion(self):
        for extras, expected in ((['player_reflection_setup'], 'owned_independent_preparation'),
                                 (['player_stop_shield'], 'conditional_owned_cross_axis_supply'),
                                 (['player_collision_boost', 'player_heavy'], 'conditional_owned_cross_axis_supply')):
            with self.subTest(extras=extras):
                state = self.prepared_anchor_acquisition_state()
                state['deck_balls'] += [ball(i+20, d) for i,d in enumerate(extras)]
                context = resource_finisher_acquisition_context(state, state['clear_reward_ball_offers'][0], self.profiles, 'anchor')
                self.assertTrue(context['eligible'])
                self.assertEqual(context['reason'], expected)
                self.assertFalse(context['future_activation_guaranteed'])
                for bridge in context['conditional_cross_axis_supply']:
                    self.assertFalse(bridge['guaranteed'])

    def test_cross_axis_recipient_presence_does_not_invent_supply(self):
        state = {'deck_balls': [ball(0,'player_pierce_finisher'), ball(1,'player_minion_finisher'),
                               ball(2,'player_stop_shield')], 'scene':'shop'}
        candidate = ball(0,'player_ricochet_finisher')
        context = resource_finisher_acquisition_context(state,candidate,self.profiles,'pierce')
        self.assertFalse(context['eligible'])
        self.assertEqual(context['conditional_cross_axis_supply'], [])
        state['deck_balls'].append(ball(3,'player_anchor'))
        context = resource_finisher_acquisition_context(state,candidate,self.profiles,'pierce')
        self.assertTrue(context['eligible'])

    def test_intrinsic_basic_minion_and_pf_and_generic_exploration_survive(self):
        state = self.prepared_anchor_acquisition_state()
        for definition in ['player_minion_finisher','player_pierce_finisher']:
            context = resource_finisher_acquisition_context(state,ball(0,definition),self.profiles,'anchor')
            self.assertTrue(context['eligible'])
        context = resource_finisher_acquisition_context(state,ball(0,'player_minion_finisher'),self.profiles,'anchor')
        self.assertEqual(context['reason'],'intrinsic_single_setup_payoff')
        self.assertFalse(context['future_activation_guaranteed'])
        generic = {'deck_balls':[ball(i,'player_standard') for i in range(7)]}
        context = resource_finisher_acquisition_context(generic,ball(0,'player_ricochet_finisher'),self.profiles,'anchor')
        self.assertTrue(context['eligible'])
        self.assertEqual(context['reason'],'exploratory_foundation')

    def test_anchor_basic_self_mark_is_not_independent_aoe_preparation(self):
        state = {'deck_balls':[ball(0,'player_pierce_finisher'),ball(1,'player_minion_finisher')]}
        candidate = ball(0,'player_anchor_finisher')
        context = resource_finisher_acquisition_context(state,candidate,self.profiles,'pierce')
        self.assertFalse(context['eligible'])
        self.assertTrue(context['intrinsic_generation']['basic_single_mark_recovery_possible'])
        state['deck_balls'].append(ball(2,'player_origin_anchor'))
        self.assertTrue(resource_finisher_acquisition_context(state,candidate,self.profiles,'pierce')['eligible'])
        # The same unprepared finisher remains a requested primary goal.
        self.assertTrue(resource_finisher_acquisition_context(state,candidate,self.profiles,'anchor')['eligible'])

    def test_shop_skips_blocked_top_candidate_and_preserves_price_reserve(self):
        state = self.prepared_anchor_acquisition_state()
        state.update(scene='shop', available_actions=['buy_ball','continue_to_battle'],
                     shop_ball_offers=state['clear_reward_ball_offers'])
        result = evaluate_shop_actions(state,self.profiles,'anchor')
        self.assertIsNone(result['ball_purchase_decision']['recommended'])
        self.assertFalse(any(x['action']=='buy_ball' for x in result['ranked_actions']))
        state['deck_balls'] = [ball(0,'player_anchor')]+[ball(i+1,'player_standard') for i in range(6)]
        state['player']['money']=30
        state['run_map']={'nodes':[{'node_id':0,'active':True,'destination':'shop','next_node_ids':[1]},
                                  {'node_id':1,'destination':'shop','next_node_ids':[]}]}
        result=evaluate_clear_reward(state,self.profiles,'anchor')
        self.assertEqual(result['future_role_budget']['reserved_money'],20)
        self.assertNotIn('new_ball',[x['reward'] for x in result['options']])

    def test_optional_off_axis_finisher_duplicate_is_not_another_setup_purchase(self):
        state=self.prepared_anchor_acquisition_state()
        state['deck_balls'] += [ball(20,'player_refractive_pierce'),ball(21,'player_minion_finisher')]
        candidate=ball(0,'player_minion_finisher')
        context=resource_finisher_acquisition_context(state,candidate,self.profiles,'anchor')
        self.assertFalse(context['eligible'])
        self.assertEqual(context['reason'],'optional_off_axis_duplicate_finisher')
        self.assertEqual(context['owned_same_definition_count'],1)
        self.assertIn('player_refractive_pierce',context['independent_setup_owned'])
        state['deck_balls']=[b for b in state['deck_balls'] if b['definition_id']!='player_minion_finisher']
        self.assertTrue(resource_finisher_acquisition_context(state,candidate,self.profiles,'anchor')['eligible'])
        # PF remains a preparation/attack choice, not a duplicate-resource-F ban.
        state['deck_balls'].append(ball(22,'player_pierce_finisher'))
        self.assertTrue(resource_finisher_acquisition_context(state,ball(0,'player_pierce_finisher'),self.profiles,'anchor')['eligible'])

    def test_same_axis_duplicate_primary_goal_and_foundation_are_preserved(self):
        state={'deck_balls':[ball(0,'player_pierce_finisher'),ball(1,'player_minion_finisher')]}
        candidate=ball(0,'player_minion_finisher')
        self.assertTrue(resource_finisher_acquisition_context(state,candidate,self.profiles,'pierce')['eligible'])
        state={'deck_balls':[ball(0,'player_anchor')]}
        self.assertTrue(resource_finisher_acquisition_context(state,ball(0,'player_anchor_finisher'),self.profiles,'anchor')['eligible'])
        state={'deck_balls':[ball(0,'player_standard'),ball(1,'player_minion_finisher')]}
        context=resource_finisher_acquisition_context(state,candidate,self.profiles,'anchor')
        self.assertTrue(context['eligible'])
        self.assertEqual(context['reason'],'exploratory_foundation')

    def test_duplicate_acquisition_matches_existing_same_id_compression(self):
        definitions=['player_minion_finisher','player_guard','player_minion_finisher','player_guard',
                     'player_refractive_pierce','player_heavy','player_anchor','player_anchor_finisher']
        state={'scene':'shop','available_actions':['remove_ball','continue_to_battle'],
               'player':{'money':50,'current_hp':37,'max_hp':50},
               'deck_balls':[ball(i,d,instance_id=i+1,can_upgrade=False) for i,d in enumerate(definitions)]}
        removal=evaluate_shop_ball_removal(state,self.profiles,'anchor')
        self.assertEqual(removal['recommended']['definition_id'],'player_minion_finisher')
        self.assertIn('duplicate_definition',removal['recommended']['reasons'])
        self.assertFalse(resource_finisher_acquisition_context(state,ball(0,'player_minion_finisher'),self.profiles,'anchor')['eligible'])

    def current_relic_state(self, *, money=20):
        # Reconstruct the real shop2 inventory/stock, without reading a mutable
        # live save. PF+2/MF are not targets of the plain Pierce Charger.
        deck = [ball(0, "player_heavy", instance_id=3),
                ball(1, "player_minion_finisher", instance_id=14),
                ball(2, "player_pierce_finisher", instance_id=15, upgrade_level=2)]
        deck += [ball(3+i, "player_guard", instance_id=20+i) for i in range(6)]
        return {"scene": "shop", "available_actions": ["buy_relic", "remove_ball"],
                "player": {"current_hp": 46, "max_hp": 50, "money": money},
                "deck_balls": deck, "shop_ball_offers": [],
                "run_map": {"active_node_id": 0, "nodes": [
                    {"node_id": 0, "active": True, "destination": "shop", "next_node_ids": [1]},
                    {"node_id": 1, "destination": "battle", "next_node_ids": [2]},
                    {"node_id": 2, "destination": "midboss", "next_node_ids": [3]},
                    {"node_id": 3, "destination": "final_boss", "next_node_ids": []}]},
                "relics": [{"index": int(relic), "name": definition[1], "price": 20,
                            "owned": relic in {Relic.BankShot, Relic.PierceBallCharger},
                            "shop_offered": relic in {Relic.HeavyBallCore, Relic.AnchorBallChain, Relic.BountyList}}
                           for relic, definition in RELIC_DEFINITIONS.items()]}

    def test_all_current_relics_have_shared_identity_and_explicit_effect_context(self):
        state = self.current_relic_state()
        for relic in state['relics']:
            relic.update(owned=False, shop_offered=True)
        result = evaluate_relic_choices(state, self.profiles, 'pierce')
        self.assertEqual(len(result['choices']), len(Relic))
        for choice in result['choices']:
            context = choice['effect_context']
            self.assertTrue(context['known_effect'])
            self.assertEqual(context['effect_id'], Relic(choice['index']).name)
            self.assertEqual(choice['canonical_name'], RELIC_DEFINITIONS[Relic(choice['index'])][0])
            self.assertIn('condition', context)
        for relic in state['relics']:
            relic['name'] = Relic(relic['index']).name
        english = evaluate_relic_choices(state, self.profiles, 'pierce')
        self.assertEqual([(c['index'], c['score']) for c in result['choices']],
                         [(c['index'], c['score']) for c in english['choices']])

    def test_plain_ball_relics_do_not_apply_to_same_axis_variants(self):
        for relic, variants in (
            (Relic.StandardBallScope, ['player_guard']),
            (Relic.HeavyBallCore, ['player_chain_impact', 'player_collision_boost']),
            (Relic.PierceBallCharger, ['player_pierce_finisher', 'player_minion_finisher', 'player_refractive_pierce']),
            (Relic.BounceBallSpring, ['player_cushion_charge', 'player_ricochet_finisher']),
            (Relic.AnchorBallChain, ['player_origin_anchor', 'player_stop_shield', 'player_anchor_finisher'])):
            with self.subTest(relic=relic):
                state = {'scene':'battle', 'available_actions':['choose_relic'],
                         'player':{'money':0,'current_hp':50,'max_hp':50},
                         'deck_balls':[ball(i, definition) for i,definition in enumerate(variants)],
                         'relics':[{'index':int(relic),'name':RELIC_DEFINITIONS[relic][1],
                                    'price':20,'midboss_offered':True}]}
                choice = evaluate_relic_choices(state,self.profiles,'pierce')['recommended']
                self.assertFalse(choice['effect_context']['applicable'])
                self.assertEqual(choice['breakdown']['standalone_value'],0)
                self.assertEqual(choice['breakdown']['synergy_and_key_part'],0)
                state['deck_balls'].append(ball(10,RELIC_DEFINITIONS[relic][2]))
                applied = evaluate_relic_choices(state,self.profiles,'pierce')['recommended']
                self.assertTrue(applied['effect_context']['applicable'])
                self.assertEqual(applied['effect_context']['eligible_copies'],1)
                self.assertGreater(applied['score'],choice['score'])

    def test_future_bounty_bounds_exclude_resolved_node_and_do_not_guarantee_income(self):
        state={'run_map':{'active_node_id':0,'nodes':[
            {'node_id':0,'destination':'midboss','next_node_ids':[1,2]},
            {'node_id':1,'destination':'rest','next_node_ids':[3]},
            {'node_id':2,'destination':'battle','next_node_ids':[3]},
            {'node_id':3,'destination':'final_boss','next_node_ids':[]}]}}
        bounds=future_combat_opportunities(state)
        self.assertTrue(bounds['graph_known'])
        self.assertEqual((bounds['minimum'],bounds['maximum']),(1,2))
        self.assertEqual((bounds['minimum_for_build_spending'],bounds['maximum_for_build_spending']),(0,1))
        self.assertFalse(bounds['repayment_guaranteed'])
        state['run_map']['nodes'][2]['next_node_ids']=[99]
        self.assertFalse(future_combat_opportunities(state)['graph_known'])
        state['run_map']['nodes'][2]['next_node_ids']=[0]
        self.assertFalse(future_combat_opportunities(state)['graph_known'])
        self.assertFalse(future_combat_opportunities({})['graph_known'])

    def test_terminal_final_boss_award_is_raw_income_but_not_build_money(self):
        state=self.current_relic_state()
        state['run_map']['nodes']=[
            {'node_id':0,'active':True,'destination':'shop','next_node_ids':[1]},
            {'node_id':1,'destination':'final_boss','next_node_ids':[]}]
        result=evaluate_relic_choices(state,self.profiles,'pierce')
        bounty=next(c for c in result['choices'] if c['index']==int(Relic.BountyList))
        income=bounty['effect_context']['future_income']
        self.assertEqual(income['minimum'],1)
        self.assertEqual(income['conditional_income_minimum'],5)
        self.assertEqual(income['conditional_build_money_minimum'],0)
        self.assertFalse(income['terminal_money_converts_to_meta_currency'])
        self.assertFalse(bounty['currently_useful'])
        for destination in ('battle','midboss','boss'):
            with self.subTest(destination=destination):
                state['run_map']['nodes'][0]['next_node_ids']=[2]
                state['run_map']['nodes']=[n for n in state['run_map']['nodes'] if n['node_id']!=2]
                state['run_map']['nodes'].append(
                    {'node_id':2,'destination':destination,'next_node_ids':[1]})
                bounds=future_combat_opportunities(state)
                self.assertEqual((bounds['minimum'],bounds['maximum']),(2,2))
                self.assertEqual((bounds['minimum_for_build_spending'],bounds['maximum_for_build_spending']),(1,1))

    def test_real_shop_inventory_prefers_conditional_bounty_over_ineligible_anchor(self):
        state=self.current_relic_state()
        result=evaluate_relic_choices(state,self.profiles,'pierce')
        self.assertEqual(result['recommended']['index'],int(Relic.BountyList))
        by_id={choice['index']:choice for choice in result['choices']}
        self.assertFalse(by_id[int(Relic.AnchorBallChain)]['currently_useful'])
        income=result['recommended']['effect_context']['future_income']
        self.assertEqual((income['conditional_income_minimum'],income['conditional_income_maximum']),(15,15))
        self.assertEqual(income['break_even_battles'],4)
        self.assertFalse(income['repayment_guaranteed'])
        state['run_map']['nodes']=state['run_map']['nodes'][:2]
        state['run_map']['nodes'][1]['next_node_ids']=[]
        late=evaluate_relic_choices(state,self.profiles,'pierce')
        late_bounty=next(c for c in late['choices'] if c['index']==int(Relic.BountyList))
        self.assertLess(late_bounty['score'],result['recommended']['score'])
        state.pop('run_map')
        unknown=evaluate_relic_choices(state,self.profiles,'pierce')
        unknown_bounty=next(c for c in unknown['choices'] if c['index']==int(Relic.BountyList))
        self.assertFalse(unknown_bounty['effect_context']['future_income']['graph_known'])
        self.assertFalse(unknown_bounty['currently_useful'])

    def test_free_relic_selection_prefers_applicable_effect_without_spending(self):
        state=self.current_relic_state(money=0)
        state.update(scene='battle',available_actions=['choose_relic'])
        for relic in state['relics']:
            relic['midboss_offered']=relic['index'] in {int(Relic.AnchorBallChain),int(Relic.BountyList)}
        choice=evaluate_relic_choices(state,self.profiles,'pierce')['recommended']
        self.assertEqual(choice['index'],int(Relic.BountyList))
        self.assertEqual(choice['price'],0)
        self.assertEqual(choice['breakdown']['price_pressure'],0)

    def test_rack_and_merchant_require_actual_offer_or_purchase_opportunity(self):
        state=self.current_relic_state(money=20)
        for relic in state['relics']:
            relic.update(owned=False,shop_offered=relic['index'] in {10,11})
        def choices():
            return {c['index']:c for c in evaluate_relic_choices(state,self.profiles,'pierce')['choices']}
        self.assertTrue(choices()[10]['effect_context']['applicable'])
        state['deck_balls']=state['deck_balls'][:5]
        self.assertFalse(choices()[10]['effect_context']['applicable'])
        state['shop_ball_offers']=[{'definition_id':'player_pierce','price':20}]
        state['catalog_balls']=[{'definition_id':'player_pierce'},{'definition_id':'player_bounce'}]
        state['available_actions'].append('buy_ball')
        self.assertFalse(choices()[11]['effect_context']['applicable'])
        state['player']['money']=40
        self.assertFalse(choices()[11]['effect_context']['applicable'])
        state['player']['money']=59
        self.assertFalse(choices()[11]['effect_context']['applicable'])
        state['player']['money']=60
        self.assertTrue(choices()[11]['effect_context']['applicable'])
        context=choices()[11]['effect_context']
        self.assertEqual(context['required_ball_purchases'],2)
        self.assertEqual(context['required_ball_purchase_money'],40)
        self.assertEqual(context['required_total_money'],60)
        state['catalog_balls'][1]['unlocked']=False
        self.assertFalse(choices()[11]['effect_context']['applicable'])
        state['catalog_balls'][1]['unlocked']=True
        self.assertTrue(choices()[11]['effect_context']['applicable'])
        state['catalog_balls']=state['catalog_balls'][:1]
        self.assertFalse(choices()[11]['effect_context']['applicable'])

    def test_useful_contextual_relic_reserves_money_without_core_promotion(self):
        state=self.current_relic_state()
        result=evaluate_shop_actions(state,self.profiles,'pierce')
        self.assertEqual(result['recommended']['action'],'buy_relic')
        self.assertEqual(result['recommended']['relic_index'],int(Relic.BountyList))
        self.assertEqual(result['recommended']['action_value'],55)
        removal=result['removal_decision']
        self.assertEqual(removal['money_reserve'],20)
        self.assertEqual(removal['contextual_relic_reservations'],['Bounty List'])
        self.assertEqual(removal['skip_reason'],'money_reserved_for_relic')
        for relic in state['relics']:
            relic['shop_offered']=relic['index']==int(Relic.AnchorBallChain)
        no_effect=evaluate_shop_actions(state,self.profiles,'pierce')
        self.assertEqual(no_effect['recommended']['action'],'remove_ball')
        self.assertEqual(no_effect['removal_decision']['money_reserve'],0)
        self.assertFalse(any(a['action']=='buy_relic' for a in no_effect['ranked_actions']))

    def test_new_relic_reservation_does_not_spend_or_double_reserve_missing_ball_budget(self):
        state=self.current_relic_state(money=35)
        state['deck_balls']=[b for b in state['deck_balls'] if b['definition_id']!='player_minion_finisher']
        state['run_map']['nodes'][1].update(destination='shop')
        result=evaluate_shop_actions(state,self.profiles,'pierce')
        self.assertEqual(result['future_role_budget']['reserved_money'],20)
        self.assertEqual(result['removal_decision']['money_reserve'],20)
        self.assertEqual(result['removal_decision']['contextual_relic_reservations'],[])
        self.assertEqual(result['recommended']['action'],'remove_ball')
        self.assertFalse(any(a['action']=='buy_relic' for a in result['ranked_actions']))

    def test_retired_guard_core_is_not_a_current_profile_goal(self):
        for profile in self.profiles.values():
            self.assertNotIn('Guard Core',str(profile.get('relic_policy')))
        state=self.current_relic_state()
        result=evaluate_relic_choices(state,self.profiles,'anchor')
        self.assertFalse(any('Guard Core' in choice['missing_key_parts'] for choice in result['choices']))

    def test_missing_profile_finisher_keeps_priority_with_alternative_consumer(self):
        # A basic spender completes the minimum flow, but cannot stand in for
        # the offensive finisher requested by the build profile.
        cases = (
            ('heavy', 'player_heavy', 'player_collision_boost',
             'player_chain_impact', 'Impact Accelerator'),
            ('bounce', 'player_cushion_charge', 'player_bounce',
             'player_ricochet_finisher', 'Bank Shot'),
            ('anchor', 'player_origin_anchor', 'player_stop_shield',
             'player_anchor_finisher', 'Emergency Repair Kit'),
        )
        for profile, setup, consumer, finisher, relic in cases:
            for hp in (50, 20, 10):
                with self.subTest(profile=profile, hp=hp):
                    state = self.current_relic_state()
                    state['player']['current_hp'] = hp
                    state['available_actions'] = ['buy_ball', 'buy_relic', 'remove_ball']
                    state['deck_balls'] = [ball(0, setup, instance_id=1),
                                           ball(1, consumer, instance_id=2)]
                    state['deck_balls'] += [ball(2+i, 'player_guard', instance_id=3+i)
                                            for i in range(6)]
                    state['shop_ball_offers'] = [dict(ball(0, finisher), price=20, affordable=True)]
                    state['relics'] = [{'index': 3, 'name': relic, 'price': 20,
                                        'owned': False, 'shop_offered': True}]
                    progress = build_progress_snapshot(state, self.profiles, profile)
                    self.assertTrue(progress['functional_completion'])
                    self.assertIn(finisher, progress['missing_resource_finishers'])
                    result = evaluate_shop_actions(state, self.profiles, profile)
                    self.assertEqual(result['recommended']['action'], 'buy_ball')
                    self.assertEqual(result['recommended']['definition_id'], finisher)
                    candidate = result['ball_purchase_decision']['recommended']
                    self.assertEqual(candidate['breakdown']['missing_role_bonus'], 92)

                    # Once owned, this extra goal priority must disappear.
                    state['deck_balls'].append(ball(8, finisher, instance_id=9))
                    owned = evaluate_ball_choices(state, self.profiles, profile,
                                                  source='shop_ball_offers')['recommended']
                    self.assertFalse(owned['fills_missing_resource_finisher'])
                    self.assertEqual(owned['breakdown']['missing_role_bonus'], 0)

    def test_finisher_without_generator_keeps_existing_first_generator_priority(self):
        state = {'deck_balls': [], 'catalog_balls': [ball(0, 'player_chain_impact')]}
        choice = evaluate_ball_choices(state, self.profiles, 'heavy',
                                       source='catalog_balls')['recommended']
        # ChainImpact can generate its own basic resource. Its existing first
        # generator bonus is preserved rather than adding another goal bonus.
        self.assertEqual(choice['breakdown']['missing_role_bonus'], 115)

    def test_functional_pierce_build_accepts_alternative_trace_generator(self):
        state = {"deck_balls": [ball(0, "player_pierce_finisher"), ball(1, "player_minion_finisher")]}
        progress = build_progress_snapshot(state, self.profiles, "pierce")
        self.assertTrue(progress["functional_completion"])
        self.assertFalse(progress["build_complete"])
        self.assertIn("player_pierce", progress["missing_core_parts"])
        self.assertTrue(progress["goal_completion"])
        state["deck_balls"] = [ball(0, "player_origin_anchor")]
        progress = build_progress_snapshot(state, self.profiles, "pierce")
        self.assertIn("Generator", progress["functional_missing_roles"])
        self.assertIn("Consumer", progress["functional_missing_roles"])

    def test_common_category_generation_is_basic_flow_not_full_preparation(self):
        for profile,definition in [('heavy','player_chain_impact'),('bounce','player_ricochet_finisher'),
                                   ('anchor','player_anchor_finisher'),('pierce','player_minion_finisher')]:
            with self.subTest(profile=profile):
                state={'deck_balls':[ball(0,definition)]}
                progress=build_progress_snapshot(state,self.profiles,profile)
                self.assertTrue(progress['functional_completion'])
                self.assertTrue(progress['setup_generator_needed'])
                self.assertEqual(progress['missing_resource_finishers'], [])
                self.assertFalse(progress['goal_completion'])
                self.assertFalse(progress['resource_readiness']['finisher_resource_ready'])
                self.assertFalse(progress['resource_readiness']['overcharge_resource_ready'])
                composition=evaluate_ball_choices(state,self.profiles,profile)['role_composition']
                self.assertGreater(composition['counts']['Generator'],0)
        state={'deck_balls':[ball(0,'player_anchor_finisher')],
               'ball_synergies':{'enemy_anchor_stacks':[{'target_id':'enemy:0','stacks':1}]}}
        progress=build_progress_snapshot(state,self.profiles,'anchor')
        self.assertTrue(progress['resource_readiness']['finisher_resource_ready'])
        self.assertFalse(progress['resource_readiness']['overcharge_resource_ready'])
        state['ball_synergies']['enemy_anchor_stacks'][0]['stacks']=5
        self.assertTrue(build_progress_snapshot(state,self.profiles,'anchor')['resource_readiness']['overcharge_resource_ready'])

    def test_basic_consumer_does_not_replace_profile_attack_finisher(self):
        for profile, setup, consumer, finisher in (
            ('heavy','player_heavy','player_collision_boost','player_chain_impact'),
            ('bounce','player_cushion_charge','player_bounce','player_ricochet_finisher'),
            ('anchor','player_origin_anchor','player_stop_shield','player_anchor_finisher')):
            with self.subTest(profile=profile):
                deck=[ball(i,'player_standard',instance_id=i+1,can_upgrade=False) for i in range(12)]
                deck += [ball(12,setup,instance_id=13,can_upgrade=False),ball(13,consumer,instance_id=14,can_upgrade=False)]
                state={'player':{'current_hp':50,'max_hp':50,'money':30},'deck_balls':deck,
                    'run_map':{'nodes':[{'node_id':0,'active':True,'destination':'battle','next_node_ids':[1]},
                        {'node_id':1,'destination':'shop','next_node_ids':[]}]},
                    'clear_reward_ball_offers':[{**ball(0,finisher),'price':25,'offer_index':0}]}
                progress=build_progress_snapshot(state,self.profiles,profile)
                self.assertTrue(progress['functional_completion'])
                self.assertFalse(progress['setup_generator_needed'])
                self.assertEqual(progress['missing_resource_finishers'],[finisher])
                self.assertFalse(progress['goal_completion'])
                reward=evaluate_clear_reward(state,self.profiles,profile)
                self.assertEqual(reward['recommended']['definition_id'],finisher)
                self.assertEqual(reward['recommended']['breakdown']['deck_pressure'],0)
                choice=reward['new_ball_choices'][0]
                self.assertTrue(choice['fills_missing_resource_finisher'])
                self.assertEqual(choice['breakdown']['duplicate_generator_penalty'],0)
                self.assertEqual(reward['future_role_budget']['reserved_money'],20)
                state['clear_reward_ball_offers']=[{**ball(0,'player_standard'),'price':25,'offer_index':0}]
                optional=evaluate_clear_reward(state,self.profiles,profile)
                self.assertEqual(optional['recommended']['reward'],'extra_money')
                self.assertNotIn('new_ball',[x['reward'] for x in optional['options']])
                state.update(scene='shop',available_actions=['buy_ball','remove_ball','continue_to_battle'])
                state['shop_ball_offers']=[{**ball(0,finisher),'offer_index':0,'price':20}]
                shop=evaluate_shop_actions(state,self.profiles,profile)
                self.assertEqual(shop['recommended']['action'],'buy_ball')
                self.assertEqual(shop['recommended']['definition_id'],finisher)
                # The new goal is not a license to ignore real affordability.
                state['player']['money']=19
                self.assertNotIn('buy_ball',[x['action'] for x in evaluate_shop_actions(state,self.profiles,profile)['ranked_actions']])
                state['player']['money']=30
                state['shop_ball_offers']=[{**ball(0,'player_standard'),'offer_index':0,'price':20}]
                self.assertIsNone(evaluate_shop_actions(state,self.profiles,profile)['recommended'])

    def test_goal_finisher_is_not_rebought_and_its_last_copy_is_preserved(self):
        for profile, setup, consumer, finisher in (
            ('heavy','player_heavy','player_collision_boost','player_chain_impact'),
            ('bounce','player_cushion_charge','player_bounce','player_ricochet_finisher'),
            ('anchor','player_origin_anchor','player_stop_shield','player_anchor_finisher'),
            ('pierce','player_pierce_finisher','player_minion_finisher','player_minion_finisher')):
            with self.subTest(profile=profile):
                definitions=[setup,consumer]+([finisher] if finisher!=consumer else [])+['player_standard']*7
                state={'scene':'shop','available_actions':['buy_ball','remove_ball','continue_to_battle'],
                    'player':{'current_hp':50,'max_hp':50,'money':50},
                    'deck_balls':[ball(i,d,instance_id=i+1,can_upgrade=False) for i,d in enumerate(definitions)],
                    'shop_ball_offers':[{**ball(0,finisher),'offer_index':0,'price':20}],'relics':[]}
                progress=build_progress_snapshot(state,self.profiles,profile)
                self.assertTrue(progress['goal_completion'])
                self.assertEqual(progress['missing_resource_finishers'],[])
                shop=evaluate_shop_actions(state,self.profiles,profile)
                self.assertNotIn('buy_ball',[x['action'] for x in shop['ranked_actions']])
                last=next(x for x in shop['removal_decision']['candidates'] if x['definition_id']==finisher)
                self.assertTrue(last['protected'])
                self.assertIn('last_profile_resource_finisher',last['reasons'])

    def test_independent_anchor_preparation_can_be_bought_above_optional_deck_target(self):
        state={'scene':'shop','available_actions':['buy_ball','remove_ball','continue_to_battle'],
            'player':{'current_hp':50,'max_hp':50,'money':20},
            'deck_balls':[ball(i,'player_standard',instance_id=i+1) for i in range(7)]
                + [ball(7,'player_anchor_finisher',instance_id=8)],
            'shop_ball_offers':[{**ball(0,'player_anchor'),'price':20}], 'relics':[],
            'run_map':{'nodes':[{'node_id':0,'active':True,'destination':'shop','next_node_ids':[1]},
                               {'node_id':1,'destination':'shop','next_node_ids':[]}]}}
        progress=build_progress_snapshot(state,self.profiles,'anchor')
        self.assertTrue(progress['functional_completion'])
        self.assertTrue(progress['setup_generator_needed'])
        decision=evaluate_shop_actions(state,self.profiles,'anchor')
        self.assertEqual(decision['recommended']['definition_id'],'player_anchor')
        self.assertTrue(decision['ball_purchase_decision']['recommended']['fills_missing_setup_role'])

    def test_upgrade_compares_next_level_gain_without_duplicate_card_penalty(self):
        heavy = ball(0, "player_heavy", instance_id=3, attack=2, mass=4)
        heavy["next_upgrade"] = {**heavy["status"], "mass": 5, "knockbackTransfer": 1.15, "eventStackGenerationBonus": 1}
        finisher = ball(1, "player_pierce_finisher", instance_id=14, attack=1, pierce=True, upgrade_level=1)
        finisher["status"].update(pierceFinisherMultiTargetBonus=1, eventStackGenerationBonus=1, pierceSpeedRetention=.8)
        finisher["next_upgrade"] = {**finisher["status"], "attack": 2, "pierceFinisherMultiTargetBonus": 2,
                                    "eventStackGenerationBonus": 2, "pierceSpeedRetention": .88}
        state = {"player": {"current_hp": 38, "max_hp": 50, "money": 80},
                 "deck_balls": [heavy, finisher], "clear_reward_ball_offers": []}
        choices = evaluate_upgrade_choices(state, self.profiles, "pierce")
        self.assertEqual(choices["recommended"]["instance_id"], 14)
        self.assertEqual(choices["recommended"]["breakdown"]["duplicate_generator_penalty"], 0)
        self.assertEqual(choices["recommended"]["upgrade_effect"]["deltas"]["pierceFinisherMultiTargetBonus"], 1)
        self.assertEqual(evaluate_clear_reward(state, self.profiles, "pierce")["recommended"]["instance_id"], 14)

    def test_upgrade_filter_keeps_unupgradeable_build_members_in_context(self):
        generator = ball(0, "player_anchor", instance_id=1, can_upgrade=False, upgrade_level=2)
        consumer = ball(1, "player_anchor_finisher", instance_id=2)
        consumer["next_upgrade"] = {**consumer["status"], "attack": 2}
        state = {"player": {"current_hp": 50, "max_hp": 50, "money": 15},
                 "deck_balls": [generator, consumer], "clear_reward_ball_offers": []}
        choice = evaluate_clear_reward(state, self.profiles, "anchor")["upgrade_choices"][0]
        self.assertTrue(choice["functional_completion"])

    def test_shop_compression_preserves_money_for_unknown_future_consumer(self):
        state = {"scene": "shop", "available_actions": ["remove_ball", "buy_ball", "continue_to_battle"],
            "player": {"current_hp": 50, "max_hp": 50, "money": 35},
            "deck_balls": [ball(i, "player_standard", instance_id=i+1) for i in range(6)]
                + [ball(6, "player_pierce_finisher", instance_id=7)],
            "shop_ball_offers": [], "relics": [],
            "run_map": {"nodes": [{"node_id": 0, "active": True, "destination": "shop", "next_node_ids": [1]},
                {"node_id": 1, "destination": "shop", "next_node_ids": []}]}}
        first = evaluate_shop_actions(state, self.profiles, "pierce")
        self.assertEqual(first["recommended"]["action"], "remove_ball")
        self.assertEqual(first["future_role_budget"]["reserved_money"], 20)
        instance = first["recommended"]["instance_id"]
        state["deck_balls"] = [b for b in state["deck_balls"] if b["instance_id"] != instance]
        state["player"]["money"] -= 15
        self.assertIsNone(evaluate_shop_actions(state, self.profiles, "pierce")["recommended"])
        state["shop_ball_offers"] = [{**ball(2, "player_minion_finisher"), "offer_index": 2, "price": 20}]
        next_plan = evaluate_shop_actions(state, self.profiles, "pierce")
        self.assertEqual(next_plan["recommended"]["action"], "buy_ball")
        self.assertEqual(next_plan["recommended"]["definition_id"], "player_minion_finisher")
        state['shop_ball_offers'] = []
        state['available_actions'].append('buy_relic')
        state['relics'] = [{'index': 0, 'name': 'Bank Shot', 'price':20, 'shop_offered':True, 'owned':False}]
        self.assertIsNone(evaluate_shop_actions(state, self.profiles, 'pierce')['recommended'])

    def test_paid_upgrade_keeps_next_shop_role_budget_but_danger_can_spend(self):
        generator = ball(0, 'player_pierce_finisher', instance_id=1, attack=1, pierce=True, upgrade_level=1)
        generator['next_upgrade'] = {**generator['status'], 'attack':2, 'pierceFinisherMultiTargetBonus':2}
        state = {'player':{'current_hp':40, 'max_hp':50, 'money':30}, 'deck_balls':[generator],
            'clear_reward_ball_offers':[], 'run_map':{'nodes':[
                {'node_id':0, 'active':True, 'destination':'battle', 'next_node_ids':[1]},
                {'node_id':1, 'destination':'shop', 'next_node_ids':[]}]}}
        result = evaluate_clear_reward(state, self.profiles, 'pierce')
        self.assertEqual(result['recommended']['reward'], 'extra_money')
        self.assertEqual(result['future_role_budget']['reserved_money'],20)
        state['player']['current_hp'] = 10
        result = evaluate_clear_reward(state, self.profiles, 'pierce')
        self.assertEqual(result['future_role_budget']['reserved_money'],0)
        self.assertTrue(result['upgrade_choices'])

    def test_optional_reward_purchase_preserves_reserve_but_missing_roles_can_use_it(self):
        state={'scene':'battle','player':{'current_hp':50,'max_hp':50,'money':30,'progress':12},
            'deck_balls':[ball(0,'player_pierce_finisher',instance_id=1,can_upgrade=False,upgrade_level=2)]
                + [ball(i,'player_standard',instance_id=i+1,attack=2) for i in range(1,3)]
                + [ball(i,'player_guard',instance_id=i+1) for i in range(3,6)],
            'clear_reward_ball_offers':[{**ball(0,'player_standard',attack=2),'offer_index':0,'price':25}],
            'run_map':{'nodes':[{'node_id':0,'active':True,'destination':'battle','next_node_ids':[1]},
                               {'node_id':1,'destination':'shop','next_node_ids':[]}]}}
        optional=evaluate_clear_reward(state,self.profiles,'pierce')
        self.assertEqual(optional['future_role_budget']['reserved_money'],20)
        self.assertEqual(optional['recommended']['reward'],'extra_money')
        self.assertEqual(optional['new_ball_choices'],[])
        state['clear_reward_ball_offers']=[{**ball(0,'player_minion_finisher'),'offer_index':0,'price':25}]
        required=evaluate_clear_reward(state,self.profiles,'pierce')
        self.assertEqual(required['recommended']['definition_id'],'player_minion_finisher')
        state['deck_balls'][0]=ball(0,'player_anchor_finisher',instance_id=1)
        state['clear_reward_ball_offers']=[{**ball(0,'player_anchor'),'offer_index':0,'price':25}]
        setup=evaluate_clear_reward(state,self.profiles,'anchor')
        self.assertEqual(setup['recommended']['definition_id'],'player_anchor')

    def test_completed_flow_does_not_require_redundant_plain_pierce(self):
        state = {"scene": "shop", "available_actions": ["buy_ball", "continue_to_battle"],
            "player": {"current_hp": 50, "max_hp": 50, "money": 20},
            "deck_balls": [ball(i, "player_standard", instance_id=i+1) for i in range(6)]
                + [ball(6, "player_pierce_finisher"), ball(7, "player_minion_finisher")],
            "shop_ball_offers": [{**ball(0, "player_pierce"), "price": 20}], "relics": []}
        self.assertIsNone(evaluate_shop_actions(state, self.profiles, "pierce")["recommended"])

    def test_adaptive_shop_keeps_the_active_build_instead_of_defaulting_to_standard(self):
        deck = [ball(i,definition,instance_id=i+1) for i,definition in enumerate([
            'player_anchor','player_stop_shield','player_anchor_finisher','player_origin_anchor',
            'player_standard','player_standard'])]
        state = {'scene':'shop','available_actions':['remove_ball','continue_to_battle'],
                 'player':{'current_hp':50,'max_hp':50,'money':50},'deck_balls':deck,'relics':[]}
        self.assertEqual(evaluate_build_hypotheses(state,self.profiles)[0]['id'],'anchor')
        decision = evaluate_shop_actions(state,self.profiles,'')
        self.assertEqual(decision['build_profile'],'anchor')
        self.assertEqual(decision['recommended']['definition_id'],'player_standard')
        protected = {entry['definition_id'] for entry in decision['removal_decision']['candidates'] if entry['protected']}
        self.assertTrue({'player_anchor','player_stop_shield','player_anchor_finisher','player_origin_anchor'} <= protected)

    def test_early_run_prefers_flexible_standalone_ball(self) -> None:
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 0},
            "deck_balls": [],
            "offered_balls": [
                ball(0, "player_bounce"),
                ball(1, "player_standard"),
            ],
        }
        result = evaluate_ball_choices(
            state,
            self.profiles,
            "standard",
        )
        self.assertEqual(
            result["recommended"]["definition_id"],
            "player_standard",
        )
        self.assertGreater(
            result["recommended"]["breakdown"]["flexibility"],
            0.0,
        )

    def test_all_runtime_balls_have_explicit_roles(self) -> None:
        catalog_path = Path(__file__).resolve().parents[2] / "assets/data/player_status.json"
        import json
        runtime_ids = {
            entry["id"]
            for entry in json.loads(catalog_path.read_text(encoding="utf-8"))["balls"]
        }
        self.assertEqual(runtime_ids, set(BALL_ROLES))

    def test_generator_then_finisher_then_support_priority_is_dynamic(self) -> None:
        offers = [
            ball(0, "player_pierce"),
            ball(1, "player_minion_finisher"),
            ball(2, "player_refractive_pierce"),
        ]
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 50},
            "deck_balls": [ball(0, "player_standard", instance_id=10)],
            "offered_balls": offers,
        }
        first = evaluate_ball_choices(state, self.profiles, "pierce")
        self.assertEqual(first["recommended"]["definition_id"], "player_pierce")
        self.assertGreater(
            first["recommended"]["breakdown"]["missing_role_bonus"], 0,
        )

        state["deck_balls"].append(ball(1, "player_pierce", instance_id=11))
        second = evaluate_ball_choices(state, self.profiles, "pierce")
        self.assertEqual(second["recommended"]["definition_id"], "player_minion_finisher")
        generator = next(
            choice for choice in second["choices"]
            if choice["definition_id"] == "player_pierce"
        )
        self.assertLess(
            generator["breakdown"]["duplicate_generator_penalty"], 0,
        )

    def test_cross_axis_generator_is_not_undervalued(self) -> None:
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 50},
            "deck_balls": [ball(0, "player_standard", instance_id=1)],
            "offered_balls": [
                ball(0, "player_origin_anchor"),
                ball(1, "player_standard"),
            ],
        }
        result = evaluate_ball_choices(state, self.profiles, "pierce")
        cross_axis = next(
            choice for choice in result["choices"]
            if choice["definition_id"] == "player_origin_anchor"
        )
        self.assertGreater(
            cross_axis["breakdown"]["missing_role_bonus"], 0,
        )

    def test_multi_pierce_generator_does_not_fill_minion_consumer_role(self) -> None:
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 50},
            "deck_balls": [ball(0, "player_pierce"), ball(1, "player_pierce_finisher")],
            "offered_balls": [ball(0, "player_minion_finisher"), ball(1, "player_pierce_finisher")],
        }
        result = evaluate_ball_choices(state, self.profiles, "pierce")
        self.assertEqual(result["role_composition"]["counts"]["Finisher"], 0)
        self.assertEqual(result["recommended"]["definition_id"], "player_minion_finisher")
        self.assertEqual(result["recommended"]["breakdown"]["missing_role_bonus"], 92)
        self.assertNotIn("consumes", BALL_ROLES["player_pierce_finisher"])

    def test_shop_removal_prefers_unupgraded_standard_and_preserves_synergy(self) -> None:
        deck = [
            ball(0, "player_standard", instance_id=1, upgrade_level=2),
            ball(1, "player_standard", instance_id=2),
            ball(2, "player_standard", instance_id=3),
            ball(3, "player_standard", instance_id=4),
            ball(4, "player_pierce", instance_id=5),
            ball(5, "player_minion_finisher", instance_id=6),
        ]
        state = {
            "scene": "shop",
            "available_actions": ["remove_ball", "continue_to_battle"],
            "player": {"current_hp": 50, "max_hp": 50, "money": 50},
            "deck_balls": deck,
            "relics": [],
        }
        result = evaluate_shop_ball_removal(state, self.profiles, "pierce")
        self.assertEqual(result["recommended"]["definition_id"], "player_standard")
        self.assertNotEqual(result["recommended"]["instance_id"], 1)
        protected = {
            candidate["definition_id"]: candidate["protected"]
            for candidate in result["candidates"]
            if candidate["definition_id"] in {"player_pierce", "player_minion_finisher"}
        }
        self.assertEqual(protected, {"player_pierce": True, "player_minion_finisher": True})

    def test_shop_removal_obeys_money_and_minimum_deck(self) -> None:
        state = {
            "scene": "shop",
            "available_actions": ["continue_to_battle"],
            "player": {"current_hp": 50, "max_hp": 50, "money": 14},
            "deck_balls": [
                ball(index, "player_standard", instance_id=index + 1)
                for index in range(6)
            ],
            "relics": [],
        }
        result = evaluate_shop_ball_removal(state, self.profiles, "standard")
        self.assertIsNone(result["recommended"])
        self.assertEqual(result["skip_reason"], "insufficient_money_or_action_unavailable")
        state["player"]["money"] = 50
        state["deck_balls"] = state["deck_balls"][:5]
        result = evaluate_shop_ball_removal(state, self.profiles, "standard")
        self.assertEqual(result["skip_reason"], "minimum_deck_size")

    def test_shop_removal_runs_for_all_five_build_profiles(self) -> None:
        protected_pairs = {
            "standard": (),
            "heavy": ("player_heavy", "player_chain_impact"),
            "pierce": ("player_pierce", "player_minion_finisher"),
            "bounce": ("player_cushion_charge", "player_bounce"),
            "anchor": ("player_anchor", "player_anchor_finisher"),
        }
        for profile_id, pair in protected_pairs.items():
            with self.subTest(profile_id=profile_id):
                deck = [
                    ball(index, "player_standard", instance_id=index + 1)
                    for index in range(6)
                ]
                deck.extend(
                    ball(6 + offset, definition_id, instance_id=20 + offset)
                    for offset, definition_id in enumerate(pair)
                )
                state = {
                    "scene": "shop",
                    "available_actions": ["remove_ball", "continue_to_battle"],
                    "player": {"current_hp": 50, "max_hp": 50, "money": 50},
                    "deck_balls": deck,
                    "relics": [],
                }
                result = evaluate_shop_ball_removal(
                    state, self.profiles, profile_id,
                )
                self.assertEqual(
                    result["recommended"]["definition_id"],
                    "player_standard",
                )
                protected_ids = {
                    candidate["definition_id"]
                    for candidate in result["candidates"]
                    if candidate["protected"]
                }
                self.assertTrue(set(pair).issubset(protected_ids))

    def test_requested_build_does_not_switch_to_existing_heavy_stack(self) -> None:
        heavy_a = ball(
            0,
            "player_heavy",
            mass=4.0,
            instance_id=1,
        )
        heavy_b = ball(
            1,
            "player_heavy",
            mass=4.0,
            instance_id=2,
        )
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 0},
            "deck_balls": [heavy_a, heavy_b],
            "offered_balls": [
                ball(0, "player_standard"),
                ball(1, "player_heavy", mass=4.0),
            ],
        }
        hypotheses = evaluate_build_hypotheses(
            state,
            self.profiles,
            "standard",
        )
        self.assertEqual(hypotheses[0]["id"], "standard")
        result = evaluate_ball_choices(
            state,
            self.profiles,
            "standard",
        )
        self.assertEqual(
            result["recommended"]["definition_id"],
            "player_standard",
        )
        self.assertEqual(
            result["recommended"]["chosen_build_id"],
            "standard",
        )

    def test_japanese_bank_shot_completes_bounce_build(self) -> None:
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 50},
            "deck_balls": [
                ball(0, "player_bounce", instance_id=1),
                ball(1, "player_bounce", instance_id=2),
            ],
            "relics": [
                {
                    "index": 0,
                    "name": "攻撃コア",
                    "price": 20,
                    "owned": False,
                },
                {
                    "index": 1,
                    "name": "バンクショット",
                    "price": 20,
                    "owned": False,
                },
            ],
        }
        result = evaluate_relic_choices(
            state,
            self.profiles,
            "bounce",
        )
        self.assertEqual(result["recommended"]["index"], 1)
        self.assertEqual(
            result["recommended"]["canonical_name"],
            "Bank Shot",
        )

    def test_midboss_recommendation_only_uses_current_free_offers(self) -> None:
        state = {
            "scene": "battle", "available_actions": ["choose_relic"],
            "player": {"current_hp": 50, "max_hp": 50, "money": 0},
            "deck_balls": [],
            "relics": [
                {"index": 0, "name": "攻撃コア", "price": 0, "owned": False,
                 "midboss_offered": False},
                {"index": 1, "name": "衝撃加速装置", "price": 30, "owned": False,
                 "midboss_offered": True},
                {"index": 2, "name": "バンクショット", "price": 30, "owned": False,
                 "midboss_offered": True},
                {"index": 3, "name": "緊急修理キット", "price": 30, "owned": False,
                 "midboss_offered": True},
                {"index": 4, "name": "防御コア", "price": 0, "owned": True,
                 "midboss_offered": True},
            ],
        }
        result = evaluate_relic_choices(state, self.profiles, "standard")
        self.assertEqual(result["selection_context"], "midboss_reward")
        self.assertIn(result["recommended"]["index"], {1, 2, 3})
        self.assertEqual({choice["index"] for choice in result["offered_choices"]}, {1, 2, 3})
        self.assertIn(0, {choice["index"] for choice in result["global_evaluation"]})
        self.assertEqual(result["recommended"]["breakdown"]["price_pressure"], 0)

    def test_shop_recommendation_requires_offer_and_affordability(self) -> None:
        state = {
            "scene": "shop", "available_actions": ["buy_relic", "continue_to_battle"],
            "player": {"current_hp": 50, "max_hp": 50, "money": 20},
            "deck_balls": [],
            "relics": [
                {"index": 0, "name": "攻撃コア", "price": 10, "owned": False,
                 "shop_offered": False},
                {"index": 1, "name": "バンクショット", "price": 25, "owned": False,
                 "shop_offered": True},
                {"index": 2, "name": "緊急修理キット", "price": 20, "owned": False,
                 "shop_offered": True},
                {"index": 3, "name": "防御コア", "price": 10, "owned": True,
                 "shop_offered": True},
            ],
        }
        result = evaluate_relic_choices(state, self.profiles, "standard")
        self.assertEqual(result["selection_context"], "shop")
        self.assertEqual(result["recommended"]["index"], 2)
        self.assertEqual([choice["index"] for choice in result["offered_choices"]], [2])
        self.assertIn(0, {choice["index"] for choice in result["global_evaluation"]})
        state["available_actions"] = ["continue_to_battle"]
        self.assertIsNone(evaluate_relic_choices(state, self.profiles, "standard")["recommended"])

    def test_low_hp_adds_survival_value_to_anchor(self) -> None:
        state = {
            "player": {"current_hp": 10, "max_hp": 50, "money": 0},
            "deck_balls": [ball(2, "player_standard", instance_id=1)],
            "offered_balls": [
                ball(0, "player_standard"),
                ball(
                    1,
                    "player_anchor",
                    defense=2,
                    anchor=True,
                ),
            ],
        }
        result = evaluate_ball_choices(
            state,
            self.profiles,
            "standard",
        )
        anchor_choice = next(
            choice
            for choice in result["choices"]
            if choice["definition_id"] == "player_anchor"
        )
        self.assertGreater(anchor_choice["breakdown"]["survival"], 0.0)
        self.assertEqual(
            result["recommended"]["definition_id"],
            "player_anchor",
        )

    def test_risk_is_rejected_below_survival_floor(self) -> None:
        state = {
            "player": {"current_hp": 10, "max_hp": 50, "money": 0},
        }
        result = evaluate_risk_tradeoff(
            state,
            benefit_score=100.0,
            hp_cost=5,
            floors_to_recovery=2,
        )
        self.assertFalse(result["accept"])
        self.assertFalse(result["survival_floor_met"])

    def test_snapshot_contains_explainable_recommendations(self) -> None:
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 20},
            "deck_balls": [
                ball(0, "player_standard", instance_id=1),
            ],
            "offered_balls": [ball(0, "player_standard")],
            "catalog_balls": [ball(0, "player_standard")],
            "relics": [],
        }
        snapshot = build_decision_snapshot(
            state,
            self.profiles,
            "standard",
        )
        self.assertEqual(snapshot["preferred_build_id"], "standard")
        self.assertTrue(snapshot["hypotheses"])
        self.assertIn("clear_reward", snapshot)
        self.assertIn(
            "breakdown",
            snapshot["offered_ball_choices"]["recommended"],
        )

    def test_requested_build_missing_core_beats_unrelated_anchor(self) -> None:
        starting_deck = [
            ball(index, "player_standard", instance_id=index + 1)
            for index in range(6)
        ] + [ball(6, "player_heavy", mass=4.0, instance_id=7)]
        expected = {
            "heavy": "player_chain_impact",
            "pierce": "player_pierce",
            "bounce": "player_bounce",
            "anchor": "player_anchor",
        }
        for profile_id, core_ball in expected.items():
            with self.subTest(profile_id=profile_id):
                state = {
                    "player": {
                        "current_hp": 50,
                        "max_hp": 50,
                        "money": 10,
                    },
                    "deck_balls": starting_deck,
                    "clear_reward_ball_offers": [
                        ball(0, core_ball),
                        ball(1, "player_anchor", defense=2, anchor=True),
                        ball(2, "player_standard"),
                    ],
                    "enemies": [{}, {}, {}],
                }
                snapshot = build_decision_snapshot(
                    state,
                    self.profiles,
                    profile_id,
                )
                self.assertEqual(snapshot["active_build_id"], profile_id)
                self.assertEqual(
                    snapshot["clear_reward"]["recommended"]["reward"],
                    "new_ball",
                )
                self.assertEqual(
                    snapshot["clear_reward"]["recommended"][
                        "definition_id"
                    ],
                    core_ball,
                )
                self.assertEqual(
                    snapshot["clear_reward"]["recommended"]["reason"],
                    "missing_core_part",
                )

    def test_clear_reward_filters_unaffordable_core_before_ranking(self) -> None:
        core = {**ball(0, "player_pierce"), "offer_index": 0, "price": 25, "affordable": False}
        cheaper = {**ball(1, "player_standard"), "offer_index": 1, "price": 20, "affordable": True}
        state = {"player": {"money": 20}, "deck_balls": [], "clear_reward_ball_offers": [core, cheaper]}
        result = evaluate_clear_reward(state, self.profiles, "pierce")
        self.assertEqual([choice["offer_index"] for choice in result["new_ball_choices"]], [1])
        state["player"]["money"] = 19
        result = evaluate_clear_reward(state, self.profiles, "pierce")
        self.assertEqual(result["recommended"]["reward"], "extra_money")

    def test_clear_reward_price_boundary_and_explicit_unavailability(self) -> None:
        core = {**ball(0, "player_pierce"), "offer_index": 0, "price": 25}
        state = {"player": {"money": 25}, "deck_balls": [], "clear_reward_ball_offers": [core]}
        self.assertEqual(evaluate_clear_reward(state, self.profiles, "pierce")["recommended"]["reward"], "new_ball")
        core["affordable"] = False
        self.assertEqual(evaluate_clear_reward(state, self.profiles, "pierce")["recommended"]["reward"], "extra_money")

    def test_clear_reward_upgrade_requires_level_based_money(self) -> None:
        level_zero = ball(
            0,
            "player_standard",
            instance_id=1,
        )
        level_one = ball(
            1,
            "player_heavy",
            instance_id=2,
        )
        level_one["upgrade_level"] = 1
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 15},
            "deck_balls": [level_zero, level_one],
            "catalog_balls": [],
        }

        result = evaluate_clear_reward(state, self.profiles, "standard")
        upgrades = [
            option
            for option in result["options"]
            if option["reward"] == "upgrade_ball"
        ]

        self.assertEqual(len(upgrades), 1)
        self.assertEqual(upgrades[0]["instance_id"], 1)
        self.assertEqual(upgrades[0]["upgrade_cost"], 15)

        state["player"]["money"] = 14
        result = evaluate_clear_reward(state, self.profiles, "standard")
        self.assertFalse(
            any(
                option["reward"] == "upgrade_ball"
                for option in result["options"]
            )
        )

    def test_clear_reward_new_ball_uses_only_three_random_offers(self) -> None:
        first = ball(0, "player_standard")
        first.update({"offer_index": 0, "catalog_index": 4})
        duplicate = ball(1, "player_standard")
        duplicate.update({"offer_index": 1, "catalog_index": 4})
        third = ball(2, "player_bounce")
        third.update({"offer_index": 2, "catalog_index": 7})
        state = {
            "player": {"current_hp": 50, "max_hp": 50, "money": 0},
            "deck_balls": [],
            "clear_reward_ball_offers": [first, duplicate, third],
            # This stronger catalog entry is intentionally not offered.
            "catalog_balls": [
                ball(9, "player_anchor", attack=999, anchor=True),
            ],
        }

        result = evaluate_clear_reward(state, self.profiles, "standard")
        new_ball = next(
            option
            for option in result["options"]
            if option["reward"] == "new_ball"
        )

        self.assertIn(new_ball["offer_index"], {0, 1, 2})
        self.assertIn(new_ball["catalog_index"], {4, 7})
        self.assertNotEqual(new_ball["catalog_index"], 9)


if __name__ == "__main__":
    unittest.main()
