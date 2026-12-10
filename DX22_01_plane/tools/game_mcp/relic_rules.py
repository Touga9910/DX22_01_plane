"""GameTypes.h RelicType indices, as exposed by GameMcpInventoryState.cpp."""
from enum import IntEnum


class Relic(IntEnum):
    AllBallAttackUp = 0
    CollisionAttackUp = 1
    BankShot = 2
    EmergencyRepairKit = 3
    StandardBallScope = 4
    HeavyBallCore = 5
    PierceBallCharger = 6
    BounceBallSpring = 7
    AnchorBallChain = 8
    BountyList = 9
    ExpandedBallOffer = 10
    BallMerchant = 11
    PortableGrindstone = 12


# 取得判断とショット評価で、現行カタログの識別子を共有する。通常球向けの
# 5 つの効果は、対応する軸のフィニッシャーには意図的に適用しない。
RELIC_DEFINITIONS = {
    Relic.AllBallAttackUp: ("Power Core", "攻撃コア", None, "all_player_balls_attack_plus_1"),
    Relic.CollisionAttackUp: ("Impact Accelerator", "衝撃加速装置", None, "valid_ball_contacts_build_shot_attack"),
    Relic.BankShot: ("Bank Shot", "バンクショット", None, "first_direct_hit_after_wall_damage_times_2"),
    Relic.EmergencyRepairKit: ("Emergency Repair Kit", "緊急修理キット", None, "three_ball_contacts_then_end_shot_heal_1"),
    Relic.StandardBallScope: ("Precision Scope", "精密照準器", "player_standard", "power_at_most_4_and_no_wall_hit_damage_plus_1"),
    Relic.HeavyBallCore: ("Heavy Impactor", "ヘビーインパクター", "player_heavy", "plain_heavy_direct_hit_damage_plus_1"),
    Relic.PierceBallCharger: ("Pierce Charger", "貫通過給機", "player_pierce", "plain_pierce_one_extra_use_and_no_pierce_slowdown"),
    Relic.BounceBallSpring: ("High Tension Spring", "高張力スプリング", "player_bounce", "plain_bounce_walls_build_next_hit_bonus_max_3"),
    Relic.AnchorBallChain: ("Anchor Chain", "アンカーチェーン", "player_anchor", "plain_anchor_stopped_contact_damage_plus_1"),
    Relic.BountyList: ("Bounty List", "賞金首リスト", None, "first_enemy_defeat_each_battle_money_plus_5"),
    Relic.ExpandedBallOffer: ("Expanded Ball Rack", "拡張ボールラック", None, "shot_offers_increase_from_5_to_7"),
    Relic.BallMerchant: ("Ball Merchant", "販売人", None, "purchased_shop_ball_slot_refilled_with_distinct_definition"),
    Relic.PortableGrindstone: ("Portable Grindstone", "携帯研磨台", None, "newly_acquired_ball_upgraded_once_for_2_hp_if_hp_above_2"),
}

RELIC_NAME_ALIASES = {
    alias: definition[0]
    for relic, definition in RELIC_DEFINITIONS.items()
    for alias in (relic.name, definition[0], definition[1])
}
RELIC_BY_NAME = {definition[0]: relic for relic, definition in RELIC_DEFINITIONS.items()}


def future_combat_opportunities(state):
    """Path bounds in the published graph, conditional on reaching and winning.

    The active node is already being resolved when buying/receiving a relic.
    Events may create extra fights; only explicit future combat nodes count.
    Missing edges/cycles do not establish a bounded complete future graph.
    """
    graph = state.get("run_map", {})
    nodes = {node.get("node_id"): node for node in graph.get("nodes", [])
             if isinstance(node, dict) and node.get("node_id") is not None}
    active = graph.get("active_node_id")
    if active not in nodes:
        active = next((key for key, node in nodes.items() if node.get("active")), None)
    result = {"graph_known": False, "minimum": 0, "maximum": None,
              "minimum_for_build_spending": 0, "maximum_for_build_spending": None,
              "scope": "future_mapped_enemy_defeat_awards_including_armor_boss",
              "build_spending_scope": "exclude_terminal_final_boss_result_exit_only",
              "repayment_guaranteed": False}
    if active not in nodes:
        return result
    visiting, memo = set(), {}

    def bounds(key):
        if key not in nodes or key in visiting:
            raise ValueError("incomplete_or_cyclic_route")
        if key in memo:
            return memo[key]
        visiting.add(key)
        node = nodes[key]
        children = [bounds(child) for child in node.get("next_node_ids", [])]
        combat = int(node.get("destination") in {"battle", "midboss", "boss", "final_boss"})
        # 装甲ボスも EnemyBall::CompleteDefeatTransition を呼び、賞金を与える。
        # 最後のボスでは、その後は有料報酬やショップを経ずに Result へ進むため、
        # 最後の賞金をこのランのビルド構築資金として使うことはできない。
        spendable = combat and not (node.get("destination") == "final_boss" and not children)
        value = (combat + min((child[0] for child in children), default=0),
                 combat + max((child[1] for child in children), default=0),
                 int(spendable) + min((child[2] for child in children), default=0),
                 int(spendable) + max((child[3] for child in children), default=0))
        visiting.remove(key)
        memo[key] = value
        return value

    try:
        children = [bounds(child) for child in nodes[active].get("next_node_ids", [])]
    except (ValueError, TypeError):
        return result
    result.update(graph_known=True,
                  minimum=min((child[0] for child in children), default=0),
                  maximum=max((child[1] for child in children), default=0),
                  minimum_for_build_spending=min((child[2] for child in children), default=0),
                  maximum_for_build_spending=max((child[3] for child in children), default=0))
    return result


def relic_acquisition_context(state, canonical_name, purchase_cost):
    """Bounded acquisition relevance; never a promised hit, heal, or income."""
    relic = RELIC_BY_NAME.get(canonical_name)
    if relic is None:
        return {"known_effect": False, "standalone_factor": 1.0,
                "applicable": False, "condition": "unmodeled_legacy_or_unknown_relic"}
    _, _, exact_id, condition = RELIC_DEFINITIONS[relic]
    deck = [ball for ball in state.get("deck_balls", []) if isinstance(ball, dict)]
    count = sum(ball.get("definition_id") == exact_id for ball in deck) if exact_id else len(deck)
    result = {"known_effect": True, "effect_id": relic.name, "condition": condition,
              "conditional_acquisition": relic >= Relic.StandardBallScope,
              "exact_definition_id": exact_id, "eligible_copies": count,
              "deck_size": len(deck), "applicable": True, "standalone_factor": 1.0,
              "scope": "acquisition_relevance_not_guaranteed_activation",
              "uncertainty": ["future_shot_geometry_and_selection_required"]}
    if exact_id:
        result.update(applicable=count > 0,
                      standalone_factor=count / max(1, len(deck)),
                      no_effect_reason=None if count else "plain_ball_definition_not_owned")
    elif relic == Relic.BountyList:
        future = future_combat_opportunities(state)
        future.update(money_per_battle=5,
                      conditional_income_minimum=future["minimum"] * 5,
                      conditional_income_maximum=(future["maximum"] * 5
                                                  if future["maximum"] is not None else None),
                      conditional_build_money_minimum=future["minimum_for_build_spending"] * 5,
                      conditional_build_money_maximum=(future["maximum_for_build_spending"] * 5
                                                      if future["maximum_for_build_spending"] is not None else None),
                      terminal_money_converts_to_meta_currency=False,
                      break_even_battles=(max(0, purchase_cost) + 4) // 5)
        # 従来の中立値 10 を再利用し、既知の戦闘機会を最大 4 回まで見込んで制限する。
        # 最短経路の場合でも、その先で生存することが前提になる。
        result.update(future_income=future,
                      applicable=future["graph_known"] and future["minimum_for_build_spending"] > 0,
                      standalone_factor=min(1.0, future["minimum_for_build_spending"] / 4.0),
                      uncertainty=["future_survival_and_at_least_one_enemy_defeat_per_battle",
                                   "route_choice_changes_income_no_repayment_guarantee"])
    elif relic == Relic.ExpandedBallOffer:
        extra = min(2, max(0, len(deck) - 5))
        distinct = len({(ball.get("definition_id"), ball.get("upgrade_level", 0)) for ball in deck})
        useful = extra > 0 and distinct > 1
        result.update(extra_offer_capacity=extra, distinct_definitions=distinct,
                      applicable=useful, standalone_factor=extra / 2.0 if useful else 0.0,
                      uncertainty=["draw_pile_order_and_remaining_cards_limit_actual_extra_offers"])
    elif relic == Relic.BallMerchant:
        money = max(0, int(state.get("player", {}).get("money", 0)))
        offers = [offer for offer in state.get("shop_ball_offers", [])
                  if isinstance(offer, dict) and offer.get("definition_id")]
        prices = [max(0, int(offer.get("price", 20))) for offer in offers]
        displayed = {offer.get("definition_id") for offer in offers}
        replacements = any(ball.get("definition_id") not in displayed
                           for ball in state.get("catalog_balls", [])
                           if isinstance(ball, dict) and ball.get("unlocked", True) is not False)
        remaining = max(0, money - max(0, purchase_cost))
        # 現行 C++ 側のショップの球は、補充分も含め、すべて公開価格の 20 となる。
        # 1 回目の購入で補充が起き、2 回目の購入で追加の選択肢を利用できる。
        # 不明な補充価格や将来の所持金を仮定しない。
        uniform_price = bool(prices) and min(prices) == max(prices)
        required = 2 * min(prices) if uniform_price else None
        can_use = ("buy_ball" in state.get("available_actions", [])
                   and required is not None and remaining >= required and replacements)
        result.update(applicable=can_use, standalone_factor=1.0 if can_use else 0.0,
                      money_after_relic=remaining, distinct_replacement_available=replacements,
                      required_ball_purchases=2, required_ball_purchase_money=required,
                      required_total_money=(max(0, purchase_cost) + required
                                            if required is not None else None),
                      ball_price_scope="current_uniform_shop_price_including_refills",
                      uncertainty=["random_refill_requires_trigger_purchase_and_additional_purchase",
                                   "future_shop_money_and_stock_not_assumed"])
    return result
