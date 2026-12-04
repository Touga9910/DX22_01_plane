import json
import math
from pathlib import Path
import unittest
from launch_physics import project_launch,wall_time
from build_shot_evaluator import score_candidate,ball_stats,bound_offense_rewards,_coupled_rescore,_special_score,_minion_expectation,_reflection_contact_state
from axis_ability_rules import minion_launches, effective_minion_consume, reflection_contact_resources, heavy_generation_preview
from test_build_shot_evaluator import ball,enemy,state
from shot_planner import _plan_bank_shot

class LaunchPredictionRevision(unittest.TestCase):
    def test_pair_geometry_is_local_to_world_with_reused_ids_and_changed_radii(self):
        b=ball('heavy',radius=.5,mass=1,friction=0)
        target={**enemy(0,1.25,0,hp=100),'radius':.5,'friction':0}
        small=state(b,[target])
        def project(s):
            return project_launch(s,b['status'],(0,0),(.5,0),max_iterations=3)
        before=project(small)
        self.assertEqual(before['contacts'][0]['time'],.5)
        larger=state(b,[{**target,'radius':.9},
            {**enemy(1,20,10,hp=0),'defeated':True,'radius':1.4}])
        changed=project(larger)
        self.assertEqual(changed['contacts'][0]['time'],0.)
        self.assertEqual(changed['contacts'][0]['second'],'enemy:0')
        self.assertEqual(project(small),before)

    def test_minion_replenishes_after_shot_start_consumption(self):
        for bonus in (0,1,2):
            with self.subTest(bonus=bonus):
                b=ball('minion_finisher',attack=1,pierce=True,pierceMaxUses=2,eventStackGenerationBonus=bonus)
                s=state(b,[enemy(0,0,15,hp=100)])
                s['ball_synergies']={'pierce_stacks':15,'pierce_traces':[
                    {'start':[0,0,0],'direction':[0,0,1]} for _ in range(3)]}
                c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
                facts=c['special_ability_estimates']
                self.assertEqual(facts['pierce_stacks_consumed'],15)
                self.assertEqual(facts['pierce_stacks_after_start_estimate'],0)
                self.assertEqual(facts['pierce_stacks_generated_estimate'],1+bonus)
                self.assertEqual(facts['pierce_stacks_final_estimate'],1+bonus)
        s['ball_synergies']['pierce_traces']=[]
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertEqual(c['special_ability_estimates']['pierce_stacks_consumed'],0)
        self.assertEqual(c['special_ability_estimates']['pierce_stacks_final_estimate'],15)

    def test_reflection_setup_is_promoted_once_before_pinball_contact(self):
        b=ball('ricochet_finisher',ricochetStackConsume=6)
        s=state(b,[enemy(0,0,15)])
        s['ball_synergies']={'reflection':{'shared_stack_count':4,'pending_setup_bonus':1,'active_setup_bonus':99}}
        transition=_reflection_contact_state(s,b,b['status'],True)
        self.assertEqual(transition['generated'],2)
        self.assertEqual(transition['before_contact'],6)
        self.assertTrue(transition['pinball_activated'])
        self.assertTrue(transition['cue_stops'])
        self.assertEqual(transition['consumed'],6)
        self.assertEqual(transition['remaining'],0)
        self.assertFalse(_reflection_contact_state(s,b,b['status'],False)['pinball_activated'])
        _,facts,_=_special_score(s,b,b['status'],s['enemies'],s['enemies'][0],{'mode':'bank'},
            {'enemy:0':8},{'enemy:0':1},{'enemy:0'},0,0,0,0,True,0,
            {'travel':0,'wall_bounces':0,'post_wall_contacts':0})
        self.assertEqual(facts['pinball_activation_estimate'],1)
        self.assertEqual(facts['reflection_stacks_generated_estimate'],2)
        self.assertEqual(facts['reflection_stacks_final_estimate'],0)
        first_wall=reflection_contact_resources(0,reflected=True,bounce_category=True,
            consumption_limit=1,pending_setup=1)
        self.assertEqual(first_wall['wall_consumed'],0)
        self.assertEqual(first_wall['remaining'],2)

    def test_bank_generated_pinball_stops_cue_before_residual_followup(self):
        b=ball('ricochet_finisher',ricochetStackConsume=6)
        wall={'start':{'x':30,'z':-100},'end':{'x':30,'z':100}}
        bank=_plan_bank_shot((0,0),(0,25),wall,0,radius=2.4)
        self.assertIsNotNone(bank)
        s=state(b,[enemy(0,0,25,hp=100),enemy(1,-14,31.34,hp=100)])
        s['table']['walls']=[wall]
        path={'mode':'bank','wall':bank['contact_point'],'aim':(0,25),'kind':'center','wall_index':0}
        for stacks,pending in ((5,0),(4,1)):
            with self.subTest(stacks=stacks,pending=pending):
                s['ball_synergies']={'reflection':{'shared_stack_count':stacks,'pending_setup_bonus':pending}}
                c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),path,7,{},coupled=True)
                self.assertIsNotNone(c)
                self.assertEqual(c['special_ability_estimates']['pinball_activation_estimate'],1)
                self.assertEqual(c['followup_hits'],0)
                dx,dz=-bank['contact_point'][0],25-bank['contact_point'][1]
                size=math.hypot(dx,dz)
                expected=(bank['contact_point'][0]+dx/size*(size-4.8),bank['contact_point'][1]+dz/size*(size-4.8))
                self.assertAlmostEqual(c['estimated_stop_position']['x'],expected[0],places=4)
                self.assertAlmostEqual(c['estimated_stop_position']['z'],expected[1],places=4)
        s['ball_synergies']={'reflection':{'shared_stack_count':4,'pending_setup_bonus':0}}
        control=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),path,7,{},coupled=True)
        self.assertEqual(control['followup_hits'],1)

    def test_wall_endpoint_tangency_overlap_slop_and_degenerate_toi(self):
        wall=((-10.,0.),(10.,0.))
        for position,velocity,shape,expected in (
            ((0.,5.),(0.,-1.),wall,4.),
            ((10.,5.),(0.,-1.),wall,4.),
            ((11.,5.),(0.,-1.),wall,5.),
            ((11.001,5.),(0.,-1.),wall,math.inf),
            ((-12.,0.),(1.,0.),wall,1.),
            ((0.,5.),(0.,-1.),((0.,0.),(0.,0.)),4.),
            ((0.,1.00005),(0.,-1.),wall,0.),
            ((0.,.99995),(0.,1.),wall,math.inf),
            ((0.,.9998),(0.,1.),wall,0.),
        ):
            with self.subTest(position=position,velocity=velocity,wall=shape):
                actual=wall_time(position,velocity,1.,shape,10.)
                self.assertIs(type(actual),float)
                self.assertEqual(actual,expected)

    def test_pierce_generation_counts_actual_pierces_and_current_contact_bonus(self):
        b=ball('pierce_finisher',attack=1,pierce=True,pierceMaxUses=2,pierceSpeedRetention=1.,
               pierceFinisherBaseBonus=2,pierceFinisherMultiTargetBonus=2,eventStackGenerationBonus=2)
        s=state(b,[enemy(0,0,15,hp=100),enemy(1,0,25,hp=100),enemy(2,0,35,hp=100)])
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertEqual(c['special_ability_estimates']['pierce_stacks_generated_estimate'],6)
        player_hits=[e for e in c['coupled_chain']['contacts'] if e.get('player_contact')]
        self.assertEqual(sum(e['pierced'] for e in player_hits),2)
        self.assertEqual(c['expected_damage_by_target']['enemy:0'],3)
        self.assertEqual(c['expected_damage_by_target']['enemy:1'],5)
    def test_heavy_full_effective_charge_reaches_three_living_area_targets(self):
        b=ball('chain_impact',attack=2,chainImpactRadius=10,heavyCollisionConsumeAmount=5,heavyFinisherDamagePerCollision=1)
        enemies=[enemy(0,0,15,hp=20),enemy(1,7,15,hp=7),enemy(2,-7,15,hp=7),enemy(3,0,23,hp=7),
                 {**enemy(4,6,21,hp=0),'defeated':True}]
        s=state(b,enemies)
        for stacks,hits,consumed in ((0,2,0),(4,2,4),(5,3,5)):
            with self.subTest(stacks=stacks):
                s['ball_synergies']={'heavy_stacks':stacks}
                c=score_candidate(s,b,enemies[0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
                facts=c['special_ability_estimates']
                self.assertEqual(facts['heavy_area_hit_count_estimate'],hits)
                self.assertEqual(facts['heavy_stacks_consumed_estimate'],consumed)
                self.assertTrue(c['area_motion_approximation'])
                self.assertNotIn('enemy:4',c['expected_damage_by_target'])
        self.assertTrue({'enemy:1','enemy:2','enemy:3'}.issubset(c['expected_defeated_target_ids']))

    def test_protected_zero_area_damage_does_not_spend_heavy_or_claim_kills(self):
        b=ball('chain_impact',attack=2,chainImpactRadius=10,heavyCollisionConsumeAmount=5,heavyFinisherDamagePerCollision=1)
        s=state(b,[enemy(0,0,15,hp=20),enemy(1,7,15,hp=1)])
        s['enemies'][1]['tactics']={'board_ability':{'is_protected':True,'protection_damage_reduction':20}}
        s['ball_synergies']={'heavy_stacks':5}
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertEqual(c['special_ability_estimates']['heavy_stacks_consumed_estimate'],0)
        self.assertEqual(c['special_ability_estimates']['heavy_area_hit_count_estimate'],0)
        self.assertNotIn('enemy:1',c['expected_defeated_target_ids'])

    def test_full_minion_branches_are_small_symmetric_and_still_uncertain(self):
        traces=[{'start':[0,0,0],'direction':[0,0,1]} for _ in range(3)]
        self.assertEqual(len(minion_launches(traces,14)),3)
        launches=minion_launches(traces,15)
        self.assertEqual(len(launches),5)
        left,right=launches[-2:]
        self.assertAlmostEqual(left['direction'][0],-right['direction'][0])
        self.assertEqual((left['attack'],right['attack'],left['radius_scale']),(1,1,.6))
        self.assertGreater(abs(left['start'][0]),2.4+2.4*.6)
        self.assertEqual(effective_minion_consume(15,2),13)
        self.assertEqual(len(minion_launches(traces[:2],13)),2)
        b=ball('minion_finisher',attack=3,pierce=True,pierceMaxUses=2)
        s=state(b,[enemy(0,0,15,hp=1)])
        s['ball_synergies']={'pierce_stacks':15,'pierce_traces':traces}
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertEqual(c['special_ability_estimates']['minions_launched_estimate'],5)
        self.assertEqual(c['expected_defeated_target_ids'],[])
        self.assertEqual(c['conservative_incoming_damage'],1)

    def test_minion_ray_value_is_capped_by_hp_and_blocked_by_gray_bodies(self):
        traces=[{'start':[0,0,0],'direction':[0,0,1]} for _ in range(3)]
        s=state(ball('minion_finisher'),[enemy(0,0,15,hp=1)])
        s['ball_synergies']={'pierce_traces':traces}
        value,hits=_minion_expectation(s,15,True,s['enemies'])
        self.assertLessEqual(value,.5)
        self.assertEqual(hits,1)
        s['enemies'].insert(0,{**enemy(1,0,7,hp=0),'defeated':True})
        value,hits=_minion_expectation(s,15,True,[s['enemies'][1]])
        self.assertEqual((value,hits),(0,0))

    def test_only_full_minion_branches_reach_the_side_targets(self):
        traces=[{'start':[100,0,0],'direction':[0,0,1]} for _ in range(2)]
        traces.append({'start':[0,0,0],'direction':[0,0,1]})
        s=state(ball('minion_finisher'),[enemy(0,-8,20,hp=10),enemy(1,8,20,hp=10)])
        s['ball_synergies']={'pierce_traces':traces}
        self.assertEqual(_minion_expectation(s,14,True,s['enemies']),(0,0))
        self.assertEqual(_minion_expectation(s,15,True,s['enemies']),(1,2))

    def test_anchor_area_threshold_is_per_ball_and_zero_damage_is_not_a_hit(self):
        for marks,threshold,area in ((4,5,False),(4,4,True)):
            b=ball('anchor_finisher',attack=1,anchorFinisherAoeThreshold=threshold,anchorFinisherAoeRadius=8)
            s=state(b,[enemy(0,0,15,hp=100),enemy(1,7,15,hp=4)])
            s['ball_synergies']={'enemy_anchor_stacks':[{'target_id':'enemy:0','stacks':marks}]}
            c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},3,{},coupled=True)
            self.assertEqual(c['area_motion_approximation'],area)
            self.assertEqual('enemy:1' in c['expected_defeated_target_ids'],area)
        b=ball('chain_impact',attack=2,chainImpactRadius=8,heavyFinisherDamagePerCollision=0,heavyCollisionConsumeAmount=5)
        s=state(b,[enemy(0,0,15,hp=100)])
        s['ball_synergies']={'heavy_stacks':5}
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},3,{},coupled=True)
        self.assertFalse(c['special_ability_estimates']['heavy_finisher_effective_estimate'])
        self.assertEqual(c['special_ability_estimates']['heavy_stacks_consumed_estimate'],0)

    def test_straight_stationary_pierce_followups_remain_confirmed(self):
        b=ball('pierce',attack=3,pierceMaxUses=2)
        s=state(b,[enemy(0,0,15,hp=1),enemy(1,0,25,hp=1),enemy(2,0,35,hp=1)])
        c=_coupled_rescore(s,b,ball_stats(s,b),{'target_id':'enemy:0','power':5.,
            '_evaluation_path':{'mode':'direct','aim':(0,15),'kind':'center'}},
            {'human_error':{'aim_radius_ratio':.02,'power_ratio':.05}})
        self.assertEqual(set(c['expected_defeated_target_ids']),{'enemy:0','enemy:1','enemy:2'})
        self.assertEqual(c['conservative_incoming_damage'],0)

    def test_first_contact_chain_impact_area_removals_are_not_motion_speculation(self):
        b=ball('chain_impact',attack=2,chainImpactRadius=8,heavyCollisionConsumeAmount=5,heavyFinisherDamagePerCollision=1)
        s=state(b,[enemy(0,0,15,hp=5),enemy(1,7,15,hp=3),enemy(2,-7,15,hp=3)])
        s['ball_synergies']={'heavy_stacks':3}
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertEqual(set(c['expected_defeated_target_ids']),{'enemy:1','enemy:2'})

    def test_moving_pierce_followup_does_not_become_a_confirmed_removal(self):
        b=ball('pierce',attack=3,pierceMaxUses=2)
        s=state(b,[enemy(0,0,15,hp=1),enemy(1,0,25,hp=1,velocity={'x':.1,'z':0})])
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertNotIn('enemy:1',c['expected_defeated_target_ids'])

    def test_moving_area_board_retains_uncertain_removals(self):
        b=ball('chain_impact',attack=2,chainImpactRadius=8,heavyCollisionConsumeAmount=5,heavyFinisherDamagePerCollision=1)
        s=state(b,[enemy(0,0,15,hp=5),enemy(1,7,15,hp=3,velocity={'x':.1,'z':0})])
        s['ball_synergies']={'heavy_stacks':3}
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},5,{},coupled=True)
        self.assertNotIn('enemy:1',c['expected_defeated_target_ids'])

    def test_wall_reflection_has_no_artificial_nudge(self):
        s=state(ball('heavy',radius=.5,friction=0),[])
        s['table']['walls']=[{'start':{'x':2,'z':-10},'end':{'x':2,'z':10}}]
        r=project_launch(s,s['offered_balls'][0]['status'],(0,0),(2,0),max_iterations=1)
        self.assertAlmostEqual(r['positions']['player'][0],1.5,delta=1e-6)
        self.assertLess(r['velocities']['player'][0],0)

    def test_repeated_touching_does_not_grant_repeated_damage(self):
        s=state(ball('heavy',radius=.5,mass=1,restitution=.1,friction=.4),
            [{**enemy(0,1,0,hp=100),'radius':.5,'restitution':.1}])
        events=[]
        r=project_launch(s,s['offered_balls'][0]['status'],(0,0),(1,0),on_contact=lambda e:events.append(e))
        self.assertTrue(r['complete'])
        self.assertEqual(len(events),1)

    def test_special_ball_cannot_invent_a_hit_beyond_a_pocket(self):
        b=ball('minion_finisher',pierce=True,pierceMaxUses=2)
        s=state(b,[enemy(0,0,15,hp=1)])
        s['table']['pockets']=[{'position':{'x':0,'z':6},'radius':1}]
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},7,{},coupled=True)
        self.assertEqual(c['expected_damage_by_target'],{})
        self.assertEqual(c['expected_defeated_target_ids'],[])
        self.assertTrue(c['prediction_input']['from_launch'])

    def test_generated_minions_do_not_guarantee_attacker_removal(self):
        b=ball('minion_finisher',attack=3,pierce=True,pierceMaxUses=2)
        s=state(b,[enemy(0,0,15,hp=1)])
        s['ball_synergies']={'pierce_stacks':3,'pierce_traces':[{'start':{'x':0,'z':0},'direction':{'x':0,'z':1}}]}
        c=score_candidate(s,b,s['enemies'][0],ball_stats(s,b),{'mode':'direct','aim':(0,15),'kind':'center'},7,{},coupled=True)
        self.assertTrue(c['spawned_actor_approximation'])
        self.assertEqual(c['expected_defeated_target_ids'],[])
        self.assertGreater(c['expected_incoming_damage'],0)
        self.assertEqual(c['conservative_incoming_damage'],1)

    def test_distinct_kills_keep_value_without_unbounded_contact_reward(self):
        a={'damage':10.,'kills':12.,'chain_collisions':1000.}
        b={'damage':10.,'kills':4.,'chain_collisions':1000.}
        bound_offense_rewards(a,3);bound_offense_rewards(b,1)
        self.assertGreater(sum(a.values()),sum(b.values()))
        self.assertLessEqual(sum(a.values()),20.)

    def test_heavy_resources_count_living_distance_per_enemy(self):
        b=ball('heavy',heavyDistanceStacks=True,eventStackGenerationBonus=1)
        s=state(b,[enemy(0,0,15)])
        s['deck_balls']=[ball('chain_impact')]
        _,facts,_=_special_score(s,b,b['status'],s['enemies'],s['enemies'][0],{'mode':'direct'},
            {'enemy:0':8},{'enemy:0':0},{'enemy:0'},0,100,0,0,False,0,
            {'travel':100,'wall_bounces':0,'living_enemy_distances':{'enemy:0':39,'enemy:1':81}})
        self.assertEqual(facts['heavy_stacks_generated_estimate'],3) # floor(39/40)+floor(81/40)+1

    def test_lightweight_upgrade_counts_unique_generation_in_a_fresh_shot(self):
        for bonus in (0,1,2):
            with self.subTest(bonus=bonus):
                contacts=['enemy:0','enemy:1','enemy:0']
                preview=heavy_generation_preview(contacts,{},micro_per_enemy=1+bonus)
                self.assertEqual(preview['micro_generated'],2*(1+bonus))
                b=ball('lightweight',lightweight=True,eventStackGenerationBonus=bonus)
                s=state(b,[enemy(0,0,15),enemy(1,0,30)])
                s['ball_synergies']={'heavy_stacks':3,'heavy_stacks_gained_this_turn':10,
                                     'heavy_stack_gain_limit_per_turn':10}
                _,facts,_=_special_score(s,b,b['status'],s['enemies'],s['enemies'][0],{'mode':'direct'},
                    {'enemy:0':8,'enemy:1':8},{'enemy:0':1,'enemy:1':1},set(contacts),0,0,0,0,False,0,
                    {'travel':0,'wall_bounces':0,'living_enemy_distances':{}})
                self.assertEqual(facts['heavy_micro_stack_estimate'],2*(1+bonus))
                self.assertEqual(facts['heavy_stacks_generated_estimate'],2*(1+bonus))
                self.assertEqual(facts['heavy_generation_budget_scope'],'new_shot_begin_reset_micro_then_distance')

    def test_lightweight_micro_precedes_distance_and_shares_the_ten_stack_cap(self):
        b=ball('lightweight',lightweight=True,eventStackGenerationBonus=1)
        s=state(b,[enemy(i,0,15+i*10) for i in range(3)])
        s['ball_synergies']={'heavy_stacks_gained_this_turn':10,'heavy_stack_gain_limit_per_turn':10}
        contacts={e['target_id'] for e in s['enemies']}
        distances={'enemy:0':80,'enemy:1':120,'enemy:2':40}
        _,facts,_=_special_score(s,b,b['status'],s['enemies'],s['enemies'][0],{'mode':'direct'},
            {key:8 for key in contacts},{key:1 for key in contacts},contacts,0,240,0,0,False,0,
            {'travel':240,'wall_bounces':0,'living_enemy_distances':distances})
        self.assertEqual(facts['heavy_micro_stack_estimate'],6)
        self.assertEqual(facts['heavy_distance_stacks_generated_estimate'],4)
        self.assertEqual(facts['heavy_stacks_generated_estimate'],10)
        self.assertEqual(facts['heavy_generation_budget']['distance_requested'],6)
        self.assertEqual(facts['heavy_generation_budget']['discarded_by_turn_limit'],2)
        plus_two=heavy_generation_preview(['a','b','c','d','a'],{'a':40},micro_per_enemy=3)
        self.assertEqual(plus_two['micro_requested'],12)
        self.assertEqual(plus_two['micro_generated'],10)
        self.assertEqual(plus_two['distance_generated'],0)
        self.assertEqual(plus_two['generated_total'],10)

    def test_distance_generation_bonus_requires_an_actual_distance_stack(self):
        no_distance=heavy_generation_preview([],{'a':39.9},distance_bonus=2)
        self.assertEqual(no_distance['generated_total'],0)
        self.assertEqual(heavy_generation_preview([],{'a':40},distance_bonus=2)['generated_total'],3)

    def test_saved_zero_risk_falls_are_detected_by_interior_sampling(self):
        cases=json.loads(Path(__file__).with_name('launch_prediction_regression_inputs.json').read_text(encoding='utf-8'))
        for case in cases:
            i=case['input']
            with self.subTest(key=case['key']):
                c=_coupled_rescore(i['state'],i['ball'],i['stats'],{'target_id':i['target_id'],
                    'power':math.hypot(*i['cue_velocity']),'_evaluation_path':i['path']},i['profile'])
                self.assertGreater(c['self_pocket_risk'],0)
                self.assertEqual(len(c['robustness']['samples']),25)

if __name__=='__main__':unittest.main()
