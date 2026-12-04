from __future__ import annotations

import copy
import unittest
from pathlib import Path

from build_decision import evaluate_shop_actions
from build_profiles import load_build_profiles
from route_decision import evaluate_rest_site_action, evaluate_route_options


def ball(index: int, definition_id: str, *, attack: int = 2,
         can_upgrade: bool = True, level: int = 0) -> dict:
    return {
        "index": index,
        "instance_id": index + 1,
        "definition_id": definition_id,
        "upgrade_level": level,
        "can_upgrade": can_upgrade,
        "status": {"attack": attack, "mass": 2.0, "restitution": 0.8},
    }


def route_state(hp: int = 50, money: int = 50) -> dict:
    nodes = [
        {"node_id": 0, "destination": "battle", "next_node_ids": [3], "reachable": True},
        {"node_id": 1, "destination": "rest", "next_node_ids": [4], "reachable": True},
        {"node_id": 2, "destination": "shop", "next_node_ids": [5], "reachable": True},
        {"node_id": 3, "destination": "battle", "next_node_ids": [6], "reachable": True},
        {"node_id": 4, "destination": "battle", "next_node_ids": [6], "reachable": True},
        {"node_id": 5, "destination": "battle", "next_node_ids": [6], "reachable": True},
        {"node_id": 6, "destination": "shop", "next_node_ids": [], "reachable": True},
        # Exists in the map, but no offered path reaches it.
        {"node_id": 99, "destination": "shop", "next_node_ids": [], "reachable": False},
    ]
    return {
        "scene": "stage_select",
        "player": {"current_hp": hp, "max_hp": 50, "money": money},
        "deck_balls": [ball(index, "player_standard") for index in range(6)],
        "route_options": [
            {"route_index": 0, "node_id": 0, "destination": "battle", "next_node_ids": [3]},
            {"route_index": 1, "node_id": 1, "destination": "rest", "next_node_ids": [4]},
            {"route_index": 2, "node_id": 2, "destination": "shop", "next_node_ids": [5]},
        ],
        "run_map": {"nodes": nodes, "path": []},
        "relics": [],
        "shop_ball_offers": [],
    }


class RouteValueDecisionTests(unittest.TestCase):
    def test_missing_profile_finisher_values_immediate_and_future_shop(self):
        for profile,setup,consumer,finisher in (
            ('heavy','player_heavy','player_collision_boost','player_chain_impact'),
            ('bounce','player_cushion_charge','player_bounce','player_ricochet_finisher'),
            ('anchor','player_origin_anchor','player_stop_shield','player_anchor_finisher')):
            with self.subTest(profile=profile):
                state=route_state(hp=50,money=50)
                state['deck_balls'] += [ball(6,setup),ball(7,consumer)]
                missing=evaluate_route_options(state,self.profiles,profile)
                self.assertTrue(missing['build_progress']['functional_completion'])
                self.assertFalse(missing['build_progress']['goal_completion'])
                immediate=next(r for r in missing['routes'] if r['destination']=='shop')
                future=next(r for r in missing['routes'] if r['destination']=='battle')
                self.assertGreater(immediate['values']['finisher_acquisition_value'],0)
                self.assertGreater(future['values']['finisher_acquisition_value'],0)
                state['deck_balls'].append(ball(8,finisher))
                owned=evaluate_route_options(state,self.profiles,profile)
                for route in owned['routes']:
                    self.assertEqual(route['values']['finisher_acquisition_value'],0)
                state['deck_balls'].pop()
                state['player']['current_hp']=15
                danger=evaluate_route_options(state,self.profiles,profile)
                self.assertEqual(danger['selected']['destination'],'rest')
                self.assertFalse(next(r for r in danger['routes'] if r['destination']=='shop')['safety_eligible'])

    def test_standard_never_needs_a_dedicated_resource_finisher(self):
        for money in (19,50):
            routes=evaluate_route_options(route_state(money=money),self.profiles,'standard')
            self.assertEqual(routes['build_progress']['missing_resource_finishers'],[])
            for route in routes['routes']:
                self.assertEqual(route['values']['finisher_acquisition_value'],0)

    def test_role_ready_route_does_not_value_another_required_generator(self):
        state = route_state()
        state['deck_balls'] += [ball(6,'player_pierce_finisher'),ball(7,'player_minion_finisher')]
        result = evaluate_route_options(state,self.profiles,'pierce')
        self.assertTrue(result['build_progress']['functional_completion'])
        for route in result['routes']:
            self.assertEqual(route['values']['generator_acquisition_value'],0)
            self.assertEqual(route['values']['finisher_acquisition_value'],0)

    def test_anchor_threshold_reduction_is_a_real_free_upgrade_gain(self):
        state = route_state(hp=50,money=0)
        upgraded = ball(0,'player_anchor_finisher')
        upgraded['status'].update(anchorFinisherAoeThreshold=5,anchorFinisherAoeRadius=8)
        upgraded['next_upgrade'] = {**upgraded['status'],'anchorFinisherAoeThreshold':4}
        state['deck_balls'] = [upgraded]
        decision = evaluate_rest_site_action(state,self.profiles,'anchor')
        self.assertEqual(decision['recommended_action'],'upgrade_ball')
        self.assertIn('anchorFinisherAoeThreshold',decision['upgrade_effect']['improved_fields'])

    def test_late_recovery_reserve_prevents_hp27_upgrade_before_combat(self):
        state = route_state(hp=27)
        for candidate in state["deck_balls"]:
            candidate["next_upgrade"] = {"attack": 3}
        state["scene"] = "rest_site"
        state["available_actions"] = ["heal", "upgrade_ball"]
        state["player"]["progress"] = 12
        state["run_map"]["nodes"] = [
            {"node_id": 0, "active": True, "destination": "rest", "next_node_ids": [1]},
            {"node_id": 1, "destination": "battle", "next_node_ids": [2]},
            {"node_id": 2, "destination": "rest", "next_node_ids": []}]
        decision = evaluate_rest_site_action(state, self.profiles, "standard")
        self.assertEqual(decision["recommended_action"], "heal")
        self.assertEqual(decision["survival_reserve"]["battles_until_recovery"], 1)
        state["run_map"]["nodes"][1]["destination"] = "rest"
        decision = evaluate_rest_site_action(state, self.profiles, "standard")
        self.assertEqual(decision["recommended_action"], "upgrade_ball")
        state["player"]["current_hp"] = 50
        self.assertEqual(evaluate_rest_site_action(state, self.profiles, "standard")["recommended_action"], "upgrade_ball")

    def setUp(self) -> None:
        self.profiles, _ = load_build_profiles(
            Path(__file__).resolve().parent / "build_profiles.json"
        )

    def test_full_hp_rest_is_valuable_when_free_upgrade_exists(self) -> None:
        state = route_state(hp=50, money=0)
        state["deck_balls"] = state["deck_balls"][:5]
        decision = evaluate_rest_site_action(state, self.profiles, "standard")
        self.assertEqual(decision["recommended_action"], "upgrade_ball")
        self.assertGreater(decision["free_upgrade_value"], 0)
        routes = evaluate_route_options(state, self.profiles, "standard")
        self.assertEqual(routes["selected"]["destination"], "rest")
        rest = next(item for item in routes["routes"] if item["destination"] == "rest")
        self.assertGreater(rest["values"]["free_upgrade_value"], 0)

    def test_non_dangerous_recovery_still_has_value(self) -> None:
        decision = evaluate_rest_site_action(
            route_state(hp=40), self.profiles, "standard",
        )
        self.assertGreaterEqual(decision["recovery_amount"], 10)
        self.assertGreater(decision["recovery_value"], 0)

    def test_route_rest_values_only_the_action_that_can_be_claimed(self) -> None:
        for hp in (15, 40, 50):
            with self.subTest(hp=hp):
                state = route_state(hp=hp)
                action = evaluate_rest_site_action(state, self.profiles, "standard")
                routes = evaluate_route_options(state, self.profiles, "standard")
                rest = next(r for r in routes["routes"] if r["destination"] == "rest")
                self.assertEqual(rest["rest_action"], action["recommended_action"])
                values = rest["values"]
                if action["recommended_action"] == "heal":
                    self.assertEqual(values["free_upgrade_value"], 0)
                    self.assertEqual(values["recovery_value"], action["recovery_value"])
                else:
                    self.assertEqual(values["recovery_value"], 0)
                    self.assertEqual(values["free_upgrade_value"], action["free_upgrade_value"])

    def test_route_uses_published_heal_amount_before_entering_rest(self) -> None:
        state = route_state(hp=15)
        state["rest_heal"] = {"configured_heal_amount": 4}
        action = evaluate_rest_site_action(state, self.profiles, "standard")
        self.assertEqual(action["recovery_amount"], 4)
        routes = evaluate_route_options(state, self.profiles, "standard")
        rest = next(r for r in routes["routes"] if r["destination"] == "rest")
        self.assertEqual(rest["values"]["recovery_value"], 108.0)

    def test_future_rest_does_not_count_two_exclusive_bonuses(self) -> None:
        state = route_state(hp=40)
        state["run_map"]["nodes"][3]["destination"] = "rest"
        routes = evaluate_route_options(state, self.profiles, "standard")
        battle = next(r for r in routes["routes"] if r["route_index"] == 0)
        self.assertTrue(battle["reachable_rest_nodes"])
        values = battle["values"]
        self.assertFalse(values["recovery_value"] > 0 and values["free_upgrade_value"] > 0)

    def test_danger_hp_forces_immediate_rest_safety(self) -> None:
        routes = evaluate_route_options(
            route_state(hp=15), self.profiles, "standard",
        )
        self.assertEqual(routes["selected"]["destination"], "rest")
        self.assertTrue(routes["selected"]["safety_eligible"])
        self.assertFalse(next(
            item for item in routes["routes"] if item["destination"] == "battle"
        )["safety_eligible"])

    def test_money_and_redundant_standard_balls_value_shop(self) -> None:
        routes = evaluate_route_options(
            route_state(money=50), self.profiles, "pierce",
        )
        shop = next(item for item in routes["routes"] if item["destination"] == "shop")
        self.assertGreater(shop["values"]["deck_compression_value"], 0)

    def test_insufficient_money_has_no_compression_value(self) -> None:
        routes = evaluate_route_options(
            route_state(money=14), self.profiles, "pierce",
        )
        shop = next(item for item in routes["routes"] if item["destination"] == "shop")
        self.assertEqual(shop["values"]["deck_compression_value"], 0)

    def test_missing_generator_shop_offer_keeps_its_slot_after_sellout(self) -> None:
        state = route_state(money=20)
        state.update({
            "scene": "shop",
            "available_actions": ["buy_ball", "continue_to_battle"],
            "shop_ball_offers": [
                {**ball(2, "player_pierce"), "offer_index": 2, "price": 20},
            ],
        })
        plan = evaluate_shop_actions(state, self.profiles, "pierce")
        self.assertEqual(plan["recommended"]["action"], "buy_ball")
        self.assertEqual(plan["recommended"]["definition_id"], "player_pierce")
        self.assertEqual(plan["recommended"]["offer_index"], 2)

    def test_redundant_standard_offer_is_not_purchased(self) -> None:
        state = route_state(money=20)
        state.update({
            "scene": "shop",
            "available_actions": ["buy_ball", "continue_to_battle"],
            "deck_balls": state["deck_balls"][:5],
            "shop_ball_offers": [
                {**ball(0, "player_standard"), "offer_index": 0, "price": 20},
            ],
        })
        plan = evaluate_shop_actions(state, self.profiles, "standard")
        self.assertFalse(any(
            action["action"] == "buy_ball"
            for action in plan["ranked_actions"]
        ))

    def test_future_shop_can_make_generator_purchase_precede_removal(self) -> None:
        state = route_state(money=20)
        state["scene"] = "shop"
        state["available_actions"] = ["buy_ball", "remove_ball", "continue_to_battle"]
        state["shop_ball_offers"] = [
            {**ball(0, "player_pierce"), "offer_index": 0, "price": 20},
        ]
        state["run_map"]["nodes"][2]["active"] = True
        plan = evaluate_shop_actions(state, self.profiles, "pierce")
        self.assertTrue(plan["future_shop_reachable"])
        self.assertEqual(plan["recommended"]["action"], "buy_ball")

    def test_critical_core_relic_can_override_default_shop_order(self) -> None:
        state = route_state(money=50)
        state["scene"] = "shop"
        state["available_actions"] = [
            "buy_ball", "remove_ball", "buy_relic", "continue_to_battle",
        ]
        state["relics"] = [{
            "index": 0,
            "name": "Power Core",
            "price": 20,
            "owned": False,
            "shop_offered": True,
        }]
        plan = evaluate_shop_actions(state, self.profiles, "standard")
        self.assertEqual(plan["recommended"]["action"], "buy_relic")
        self.assertEqual(plan["recommended"]["reason"], "critical_core_relic")

    def test_unconnected_shop_is_not_counted(self) -> None:
        state = route_state()
        state["route_options"] = [state["route_options"][0]]
        evaluation = evaluate_route_options(state, self.profiles, "standard")
        route = evaluation["routes"][0]
        self.assertNotIn(99, {
            entry["node_id"] for entry in route["reachable_shop_nodes"]
        })

    def test_future_inventory_is_not_treated_as_known(self) -> None:
        state = route_state()
        baseline = evaluate_route_options(state, self.profiles, "pierce")
        with_fake_stock = copy.deepcopy(state)
        with_fake_stock["shop_ball_offers"] = [
            {**ball(0, "player_pierce"), "offer_index": 0},
        ]
        compared = evaluate_route_options(with_fake_stock, self.profiles, "pierce")
        self.assertEqual(
            [route["score"] for route in baseline["routes"]],
            [route["score"] for route in compared["routes"]],
        )


if __name__ == "__main__":
    unittest.main()
