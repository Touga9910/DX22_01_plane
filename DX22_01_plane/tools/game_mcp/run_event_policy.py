"""Read-only event decisions shared by MCP and continuous play clients.

The game owns eligibility, fixed draws, prices and effects. This module compares
the published cards and resources; its scores are build heuristics, not a
prediction of future battles. It never mutates the supplied game state.
"""

from __future__ import annotations

from collections import Counter
from itertools import combinations
from typing import Any

from build_decision import (
    build_progress_snapshot,
    evaluate_ball_choices,
    evaluate_shop_ball_removal,
    evaluate_upgrade_choices,
)


MODEL = "run_event_policy_v1"


def _dict(value: Any) -> dict[str, Any]:
    return value if isinstance(value, dict) else {}


def _items(value: Any) -> list[dict[str, Any]]:
    return [item for item in value if isinstance(item, dict)] if isinstance(value, list) else []


def _integer(value: Any, default: int = 0) -> int:
    return int(value) if isinstance(value, (int, float)) and not isinstance(value, bool) else default


def _native_preview(choice: dict[str, Any]) -> dict[str, Any]:
    comparison = _dict(choice.get("comparison"))
    return comparison if comparison.get("preview_available") is True else {}


def _known_terminal_event_money_is_unusable(state: dict[str, Any]) -> bool:
    """Prove that all remaining routes are free preparation then the final boss."""
    graph = _dict(state.get("run_map"))
    raw_nodes = graph.get("nodes")
    if not isinstance(raw_nodes, list) or not raw_nodes:
        return False
    nodes: dict[int, dict[str, Any]] = {}
    for node in raw_nodes:
        if not isinstance(node, dict) or type(node.get("node_id")) is not int:
            return False
        key, children = node["node_id"], node.get("next_node_ids")
        if key in nodes or not isinstance(children, list) or any(type(child) is not int for child in children):
            return False
        nodes[key] = node
    active = graph.get("active_node_id")
    if type(active) is not int or active not in nodes or nodes[active].get("destination") != "event":
        return False
    incoming = dict.fromkeys(nodes, 0)
    for node in nodes.values():
        for child in node["next_node_ids"]:
            if child not in nodes:
                return False
            incoming[child] += 1
    ordered = [key for key, count in incoming.items() if count == 0]
    for key in ordered:
        for child in nodes[key]["next_node_ids"]:
            incoming[child] -= 1
            if incoming[child] == 0:
                ordered.append(child)
    if len(ordered) != len(nodes):
        return False
    frontier, seen = list(nodes[active]["next_node_ids"]), set()
    final_boss = False
    while frontier:
        key = frontier.pop()
        if key in seen:
            continue
        seen.add(key)
        node = nodes[key]
        destination, children = node.get("destination"), node["next_node_ids"]
        if destination == "final_boss":
            if children:
                return False
            final_boss = True
        elif destination == "boss_preparation" and children:
            frontier.extend(children)
        else:
            return False
    return final_boss


class _Policy:
    def __init__(self, state: dict[str, Any], profiles: dict[str, dict[str, Any]], build_id: str):
        self.state, self.profiles, self.build_id = state, profiles, build_id
        self.event = _dict(state.get("run_event"))
        self.event_id = str(self.event.get("event_id", ""))
        self.player = _dict(state.get("player"))
        self.hp = max(0, _integer(self.player.get("current_hp")))
        self.max_hp = max(1, _integer(self.player.get("max_hp"), max(1, self.hp)))
        self.money = max(0, _integer(self.player.get("money")))
        self.reserve = min(self.max_hp, max(8, (self.max_hp * 45 + 99) // 100))
        self.deck = _items(state.get("deck_balls"))
        self.by_id = {_integer(ball.get("instance_id")): ball for ball in self.deck
                      if _integer(ball.get("instance_id")) > 0}
        self.by_index = {_integer(ball.get("index"), i): ball for i, ball in enumerate(self.deck)}
        self.catalog = {_integer(ball.get("index"), -1): ball for ball in _items(state.get("catalog_balls"))}
        self.counts = Counter(str(ball.get("definition_id", "")) for ball in self.deck)
        self.progress = build_progress_snapshot(state, profiles, build_id)
        self.terminal_money = _known_terminal_event_money_is_unusable(state)
        self.upgrades = evaluate_upgrade_choices(state, profiles, build_id)["choices"]
        # Use the existing role/investment protection without inventing a shop
        # payment or withholding a fixed event target for an unrelated purchase.
        removal_state = {**state, "scene": "shop", "available_actions": ["remove_ball"],
                         "relics": [], "player": {**self.player, "money": 1000000}}
        self.removals = {_integer(item.get("instance_id")): item for item in
                         evaluate_shop_ball_removal(removal_state, profiles, build_id)["candidates"]}
        self.has_grindstone = any(relic.get("owned") and (
            relic.get("index") == 12 or relic.get("name") in {"Portable Grindstone", "携帯研磨台"})
            for relic in _items(state.get("relics")))

    def targets(self, choice: dict[str, Any]) -> list[tuple[dict[str, Any], dict[str, Any]]]:
        result, seen = [], set()
        for target in _items(choice.get("targets")):
            instance = _integer(target.get("instance_id"))
            ball = self.by_id.get(instance) if instance > 0 else self.by_index.get(_integer(target.get("target_index"), -1))
            if ball is None:
                continue  # A stale fixed ID must not fall back to a new position.
            key = _integer(ball.get("instance_id")) or ("index", _integer(target.get("target_index"), -1))
            if key in seen:
                continue
            seen.add(key)
            result.append((target, ball))
        return result

    def output(self, choice: dict[str, Any]) -> dict[str, Any]:
        preview = _dict(choice.get("output_ball")) or _dict(choice.get("ball_preview"))
        if not preview:
            preview = self.catalog.get(_integer(choice.get("catalog_index"), -1), {})
        return dict(preview)

    def resources(self, choice: dict[str, Any], effect: str, removed: int = 0,
                  added: int = 0) -> dict[str, Any]:
        hp_cost = max(0, _integer(choice.get("hp_cost")))
        money_cost = max(0, _integer(choice.get("money_cost")))
        amount = max(0, _integer(choice.get("amount")))
        maximum = max(1, self.max_hp // 2) if effect == "blood_pact" else self.max_hp + (amount if effect == "max_hp" else 0)
        hp = min(maximum, self.hp - hp_cost + (amount if effect in {"heal", "max_hp", "forest_battle"} else 0))
        money = self.money - money_cost + (amount if effect in {"money", "sell"} else 0)
        result = {"hp_before": self.hp, "hp_after": hp,
                  "max_hp_before": self.max_hp, "max_hp_after": maximum,
                  "money_before": self.money, "money_after": money,
                  "deck_count_before": len(self.deck), "deck_count_after": len(self.deck) - removed + added}
        if effect == "gamble":
            result.update(money_after=None, outcome_uncertain=True)
            gamble = _dict(choice.get("gamble"))
            if all(type(gamble.get(key)) is int for key in ("money_on_success", "money_on_failure")):
                outcomes = [self.money - money_cost + gamble[key]
                            for key in ("money_on_success", "money_on_failure")]
                result.update(money_after_min=min(outcomes), money_after_max=max(outcomes))
        native = _dict(_native_preview(choice).get("resources"))
        for key in result:
            if type(native.get(key)) is int:
                result[key] = native[key]
        if "money_after" in native and native["money_after"] is None:
            result["money_after"] = None
        for key in ("money_after_min", "money_after_max"):
            if type(native.get(key)) is int:
                result[key] = native[key]
        if type(native.get("outcome_uncertain")) is bool:
            result["outcome_uncertain"] = native["outcome_uncertain"]
        return result

    def acquisition(self, choice: dict[str, Any]) -> tuple[dict[str, Any], dict[str, Any]]:
        output = self.output(choice)
        native = _native_preview(choice)
        acquisition = _dict(native.get("preview_acquisition"))
        resources = self.resources(choice, "acquire", added=1)
        if acquisition:
            return output, {**resources, "preview_acquisition": acquisition}
        # Compatibility with states that predate the native dry-run preview.
        if self.has_grindstone and resources["hp_after"] > 2 and _integer(output.get("upgrade_level")) < 2 and output.get("can_upgrade", bool(output.get("next_upgrade"))):
            next_status = _dict(output.get("next_upgrade"))
            level = _integer(output.get("upgrade_level")) + 1
            output = {**output, "upgrade_level": level, "can_upgrade": level < 2}
            if next_status:
                output["status"] = dict(next_status)
            if output.get("definition_id") == "player_healing":
                output.update(direct_contact_heal=2 + level, enemy_contact_heal=2 if level == 2 else 1)
            elif output.get("definition_id") == "player_vampire":
                output.update(direct_contact_heal=2 if level == 2 else 1)
            resources["hp_after"] -= 2
            resources["preview_acquisition"] = {"auto_upgrade_triggered": True, "hp_cost": 2,
                "upgrade_level_before": level - 1, "upgrade_level_after": level,
                "status_preview_complete": bool(next_status)}
        return output, resources

    def card_value(self, ball: dict[str, Any]) -> float:
        status = _dict(ball.get("status"))
        definition = str(ball.get("definition_id", ""))
        level = max(0, _integer(ball.get("upgrade_level")))
        direct = _integer(ball.get("direct_contact_heal"), (2 + level if definition == "player_healing" else 2 if level == 2 else 1) if definition in {"player_healing", "player_vampire"} else 0)
        collision = _integer(ball.get("enemy_contact_heal"), (2 if level == 2 else 1) if definition == "player_healing" else 0)
        return (max(0, _integer(status.get("attack"))) * 4
                + max(0, _integer(status.get("impactAttack"))) * 2
                + max(0, _integer(status.get("shotShield"))) * 1.5
                + max(0, _integer(status.get("enemyCollisionShield"))) * 1.5
                + min(direct, max(0, self.max_hp - 1)) * 8
                + min(collision, max(0, self.max_hp - 1)) * 3)

    def mean_value(self, deck: list[dict[str, Any]]) -> float:
        return sum(self.card_value(ball) for ball in deck) / max(1, len(deck))

    def trial(self, removed: list[dict[str, Any]], added: list[dict[str, Any]]) -> tuple[list[dict[str, Any]], str]:
        removed_ids = {id(ball) for ball in removed}
        deck = [ball for ball in self.deck if id(ball) not in removed_ids] + added
        if len(deck) < 5:
            return deck, "minimum_deck_size"
        # Ultimate base balls fulfill the same owned-role requirement. This
        # alias is only for build completion, never for real cards or effects.
        aliases = {"player_ultimate_standard": "player_standard", "player_ultimate_guard": "player_guard"}
        before_deck = [{**ball, "definition_id": aliases.get(str(ball.get("definition_id")), ball.get("definition_id"))} for ball in self.deck]
        trial_deck = [{**ball, "definition_id": aliases.get(str(ball.get("definition_id")), ball.get("definition_id"))} for ball in deck]
        before = build_progress_snapshot({**self.state, "deck_balls": before_deck}, self.profiles, self.build_id)
        after = build_progress_snapshot({**self.state, "deck_balls": trial_deck}, self.profiles, self.build_id)
        if any(float(after.get(key, 0)) < float(before.get(key, 0)) for key in ("completion_rate", "functional_completion_rate")):
            return deck, "would_lose_build_role"
        if self.hp * 100 <= self.max_hp * 60 and self.counts["player_guard"] == 1:
            if not any(ball.get("definition_id") in {"player_guard", "player_ultimate_guard"} for ball in deck):
                return deck, "would_lose_last_guard_at_low_hp"
        return deck, ""

    def conversion(self, choice: dict[str, Any], base: dict[str, Any], targets: list[tuple[dict[str, Any], dict[str, Any]]]) -> dict[str, Any]:
        effect = base["effect_id"]
        required = _integer(choice.get("required_targets"), 5 if effect == "blood_pact" else 2)
        output = self.output(choice)
        if not output or required != (5 if effect == "blood_pact" else 2):
            return {**base, "eligible": False, "reason": "missing_conversion_metadata"}
        if effect == "forge":
            material = {"player_ultimate_standard": "player_standard", "player_ultimate_guard": "player_guard"}.get(output.get("definition_id"))
            targets = [(target, ball) for target, ball in targets if material and ball.get("definition_id") == material]
        if len(targets) < required:
            return {**base, "eligible": False, "reason": "insufficient_unique_materials"}
        # Search is deliberately bounded and starts with low-investment cards.
        # Current complete selections are also compared before any replacement.
        ranked = sorted(targets, key=lambda item: (
            _integer(item[1].get("upgrade_level")), self.card_value(item[1]), _integer(item[0].get("target_index"))))
        pool = ranked[:required + 3]
        selections = list(combinations(pool, required))
        selected_ids = set(self.event.get("selected_instance_ids", []))
        current = tuple(item for item in targets if item[1].get("instance_id") in selected_ids)
        if len(current) == required:
            selections.insert(0, current)
        plans = []
        for selected in selections:
            materials = [ball for _, ball in selected]
            added = [{**output, "instance_id": -i - 1} for i in range(required if effect == "blood_pact" else 1)]
            trial, rejection = self.trial(materials, added)
            resources = self.resources(choice, effect, removed=required, added=len(added))
            hp_after, max_after = resources["hp_after"], resources["max_hp_after"]
            if effect == "blood_pact" and hp_after < min(max_after, self.reserve):
                rejection = rejection or "hp_after_contract_below_reserve"
            gain = (self.mean_value(trial) - self.mean_value(self.deck)) * 4
            investment = sum(max(0, _integer(ball.get("upgrade_level"))) for ball in materials) * 4
            score = gain + (len(self.deck) - len(trial)) * 2 - investment
            score -= max(0, self.max_hp - max_after) * 2.5 + max(0, self.hp - hp_after)
            score -= max(0, _integer(choice.get("money_cost"))) * .5
            plans.append({**base, "eligible": not rejection, "reason": rejection or "compare_conversion_gain_and_resource_loss",
                "score": round(score, 3), "material_instance_ids": [ball.get("instance_id") for ball in materials],
                "material_target_indices": [_integer(target.get("target_index"), -1) for target, _ in selected],
                "materials": materials, "output_ball": output, "output_count": len(added),
                "required_targets": required, "resources": resources,
                "breakdown": {"per_draw_card_gain": round(gain, 3), "lost_upgrade_investment": investment,
                    "lost_max_hp": self.max_hp - max_after, "lost_current_hp": self.hp - hp_after},
                "material_search_count": len(selections)})
        eligible = [plan for plan in plans if plan["eligible"]]
        return max(eligible or plans, key=lambda plan: float(plan["score"]))

    def choice(self, choice: dict[str, Any], index: int) -> list[dict[str, Any]]:
        effect = str(choice.get("effect_id", ""))
        base = {"choice_index": _integer(choice.get("choice_index"), index), "target_index": -1,
                "effect_id": effect, "score": 0., "eligible": True, "label": choice.get("label", ""),
                "detail": choice.get("detail", ""), "requires_confirmation": bool(choice.get("requires_confirmation", False))}
        if not choice.get("enabled", False):
            return [{**base, "eligible": False, "reason": "choice_disabled"}]
        if effect == "leave":
            return [{**base, "reason": "no_safe_beneficial_choice"}]
        hp_cost, money_cost = max(0, _integer(choice.get("hp_cost"))), max(0, _integer(choice.get("money_cost")))
        if money_cost > self.money or (hp_cost and self.hp - hp_cost < self.reserve):
            return [{**base, "eligible": False, "reason": "insufficient_money" if money_cost > self.money else "hp_reserve"}]
        payment = hp_cost * 1.5 + money_cost * .5
        targets = self.targets(choice)
        resources = self.resources(choice, effect)
        base["resources"] = resources
        if effect in {"blood_pact", "forge"}:
            return [self.conversion(choice, base, targets)]
        if effect in {"claim_treasure", "grant_relic", "max_hp"}:
            if effect == "grant_relic" and self.has_grindstone:
                return [{**base, "eligible": False, "reason": "already_owned"}]
            return [{**base, "score": 25., "reason": "free_permanent_benefit"}]
        if effect == "forest_battle":
            heal = min(max(0, _integer(choice.get("amount"))), max(0, self.max_hp - self.hp))
            return [{**base, "score": float(heal) if self.hp * 100 <= self.max_hp * 60 else 0.,
                     "reason": "heal_before_battle" if heal else "no_recovery_before_extra_battle"}]
        if effect == "heal":
            heal = min(max(0, _integer(choice.get("amount"))), max(0, self.max_hp - self.hp))
            return [{**base, "score": heal * (4 if self.hp * 100 <= self.max_hp * 60 else 2) - payment, "reason": "recover_hp"}]
        if effect == "money":
            return [{**base, "score": (0 if self.terminal_money else _integer(choice.get("amount"))) - payment, "reason": "safe_resource_trade"}]
        if effect == "gamble":
            gamble = _dict(choice.get("gamble"))
            if not gamble or self.terminal_money:
                return [{**base, "eligible": False, "reason": "unknown_or_unusable_gamble_return"}]
            if self.hp < self.max_hp and self.money - money_cost < 8:
                return [{**base, "eligible": False, "reason": "money_reserved_for_recovery"}]
            probability = _integer(gamble.get("success_percent"), -1) / 100
            if not 0 <= probability <= 1:
                return [{**base, "eligible": False, "reason": "invalid_gamble_probability"}]
            value = probability * _integer(gamble.get("money_on_success")) + (1 - probability) * _integer(gamble.get("money_on_failure")) - money_cost
            return [{**base, "score": value, "reason": "published_expected_money_value",
                     "expected_money_gain": value, "uncertain": True}]
        if effect == "upgrade":
            choices = []
            for target, ball in targets:
                match = next((item for item in self.upgrades if item.get("instance_id") == ball.get("instance_id")), None)
                if match and ball.get("can_upgrade", False) and _integer(ball.get("upgrade_level")) < 2:
                    choices.append({**base, "target_index": target["target_index"], "target_instance_id": ball.get("instance_id"),
                                    "score": 30. - payment, "reason": "build_priority_upgrade", "upgrade_score": match["score"]})
            return sorted(choices, key=lambda item: item["upgrade_score"], reverse=True) or [{**base, "eligible": False, "reason": "no_upgrade_target"}]
        if effect in {"remove", "sell", "duplicate"}:
            choices = []
            for target, ball in targets:
                candidate = {**base, "target_index": target["target_index"], "target_instance_id": ball.get("instance_id"), "target_ball": ball}
                removal = self.removals.get(_integer(ball.get("instance_id")), {})
                if effect == "duplicate":
                    trial, rejection = self.trial([], [dict(ball)])
                    if ball.get("definition_id") == "player_healing": rejection = "healing_ball_cannot_be_duplicated"
                    score = 20 + (self.mean_value(trial) - self.mean_value(self.deck)) * len(trial) * 3 - payment
                    candidate.update(score=round(score, 3), eligible=not rejection,
                        reason=rejection or "copy_card_improves_deck", resources=self.resources(choice, effect, added=1))
                elif self.event_id == "crumbling_bridge" and effect == "remove":
                    candidate.update(score=1., reason="complete_required_bridge_removal", protected=bool(removal.get("protected")),
                        resources=self.resources(choice, effect, removed=1))
                else:
                    score = float(removal.get("removal_score", -100))
                    protected = bool(removal.get("protected", True)) or len(self.deck) <= 5
                    candidate.update(score=(score if effect == "remove" else score * .2 + (0 if self.terminal_money else _integer(choice.get("amount"))) * .5) - payment,
                        eligible=not protected and score >= 40., protected=protected,
                        reason="protected_role_or_investment" if protected or score < 40 else "compress_build_without_losing_roles",
                        resources=self.resources(choice, effect, removed=1))
                choices.append(candidate)
            return choices or [{**base, "eligible": False, "reason": "no_current_fixed_target"}]
        if effect == "reroll":
            remove_choice = next((item for item in _items(self.event.get("choices")) if item.get("effect_id") == "remove"), {})
            fixed = self.targets(remove_choice)
            fixed_loss = self.card_value(fixed[0][1]) if fixed else 0.
            cheaper = [self.card_value(ball) for ball in self.deck if not fixed or ball is not fixed[0][1]]
            protected = bool(fixed and self.removals.get(_integer(fixed[0][1].get("instance_id")), {}).get("protected"))
            # Paying HP is only justified to protect a required role or a large
            # card investment; an arbitrary fresh roll is not free value.
            score = min(12., max(0., fixed_loss - min(cheaper, default=fixed_loss))) + (8. if protected else 0.) - payment
            return [{**base, "score": score if protected else 0., "reason": "protect_required_card_with_safe_reroll" if protected else "prefer_required_removal_to_hp_gamble"}]
        if effect in {"acquire", "trade"}:
            output = self.output(choice)
            if not output:
                return [{**base, "eligible": False, "reason": "missing_offered_card"}]
            offered_state = {**self.state, "event_offers": [output]}
            offered = _dict(evaluate_ball_choices(offered_state, self.profiles, self.build_id, source="event_offers").get("recommended"))
            definition = str(output.get("definition_id", ""))
            if effect == "acquire":
                output, resources = self.acquisition(choice)
                missing = definition in self.progress.get("missing_key_parts", [])
                useful = len(self.deck) < 8 and (missing or self.counts[definition] == 0)
                score = 35. + (25 if missing else 0) - payment if useful else 0.
                if definition == "player_healing" and self.counts[definition] == 0:
                    score = 12. + min(self.max_hp - self.hp, 12) * 1.3 + _integer(output.get("direct_contact_heal"), 2) * 6 - payment
                if resources["hp_after"] < min(resources["max_hp_after"], self.reserve) and resources["hp_after"] < self.hp:
                    return [{**base, "eligible": False, "reason": "acquisition_hp_cost_below_reserve", "resources": resources}]
                return [{**base, "score": round(score, 3), "reason": "acquire_missing_build_part" if useful else "evaluate_event_support_card",
                         "output_ball": output, "resources": resources}]
            old_choices = evaluate_ball_choices(self.state, self.profiles, self.build_id, source="deck_balls")["choices"]
            old_scores = {item.get("instance_id"): float(item["score"]) for item in old_choices}
            plans = []
            for target, ball in targets:
                _, rejection = self.trial([ball], [output])
                score = float(offered.get("score", 0)) - old_scores.get(ball.get("instance_id"), 0) - 22 * _integer(ball.get("upgrade_level")) - payment
                plans.append({**base, "target_index": target["target_index"], "target_instance_id": ball.get("instance_id"),
                    "eligible": not rejection, "score": score, "reason": rejection or "trade_improves_build_without_losing_completion",
                    "output_ball": output, "resources": self.resources(choice, effect, removed=1, added=1)})
            return plans or [{**base, "eligible": False, "reason": "no_trade_target"}]
        return [{**base, "eligible": False, "reason": "unsupported_effect"}]

    def advance(self, candidate: dict[str, Any] | None) -> dict[str, Any] | None:
        selection = _dict(self.event.get("selection"))
        selected = list(selection.get("selected_instance_ids", self.event.get("selected_instance_ids", [])))
        active = _integer(selection.get("choice_index"), _integer(self.event.get("selection_choice"), -1))
        if active >= 0 and (candidate is None or candidate["choice_index"] != active):
            return {"choice_index": active, "target_index": -2, "effect_id": "cancel_selection", "score": 0., "reason": "cancel_before_changing_event_choice"}
        if candidate is None or not candidate.get("required_targets"):
            return candidate
        desired = list(candidate["material_instance_ids"])
        indices = dict(zip(desired, candidate["material_target_indices"]))
        choices = _items(self.event.get("choices"))
        choice = next((item for index, item in enumerate(choices) if _integer(item.get("choice_index"), index) == candidate["choice_index"]), {})
        current_indices = {_integer(target.get("instance_id")): _integer(target.get("target_index"), -1) for target in _items(choice.get("targets"))}
        if len(set(selected)) != len(selected) or any(item not in current_indices for item in selected):
            return {**candidate, "target_index": -2, "reason": "cancel_stale_or_duplicate_material_selection"}
        for instance in selected:
            if instance not in desired:
                return {**candidate, "target_index": current_indices[instance], "reason": "deselect_unwanted_material"}
        for instance in desired:
            if instance not in selected:
                return {**candidate, "target_index": indices[instance], "reason": "select_unique_material", "next_material_instance_id": instance}
        return {**candidate, "target_index": -1, "reason": "confirm_complete_beneficial_conversion"}


def evaluate_run_event(state: dict[str, Any], profiles: dict[str, dict[str, Any]], build_id: str) -> dict[str, Any]:
    """Return every comparison and one safe next action without changing state."""
    event = _dict(state.get("run_event"))
    result: dict[str, Any] = {"available": state.get("scene") == "event", "model": MODEL,
        "event_id": str(event.get("event_id", "")), "phase": "choice", "choices": [],
        "recommended": None, "next_action": None, "skip_reason": "",
        "evaluation_scope": "owned_deck_and_published_card_stats_not_future_combat"}
    if state.get("scene") != "event":
        return {**result, "skip_reason": "not_in_event"}
    if _dict(event.get("result")).get("pending"):
        return {**result, "phase": "result", "next_action": {"action": "continue_run_event", "arguments": {
            "repeat": bool(_dict(event.get("result")).get("repeatable", False))}}}
    policy = _Policy(state, profiles, build_id)
    candidates = [candidate for index, choice in enumerate(_items(event.get("choices"))) for candidate in policy.choice(choice, index)]
    eligible = [candidate for candidate in candidates if candidate["eligible"] and candidate["effect_id"] != "leave" and float(candidate["score"]) > 0]
    leave = next((candidate for candidate in candidates if candidate["effect_id"] == "leave" and candidate["eligible"]), None)
    selected = max(eligible, key=lambda item: float(item["score"])) if eligible else leave
    recommendation = policy.advance(selected)
    if recommendation and policy.terminal_money:
        recommendation = {**recommendation, "money_value_scope": "known_terminal_no_future_spending"}
    result.update(hp_reserve=policy.reserve, selected_instance_ids=list(event.get("selected_instance_ids", [])),
        choices=sorted(candidates, key=lambda item: (item["eligible"], float(item["score"])), reverse=True),
        recommended=recommendation, phase="selection" if _integer(event.get("selection_choice"), -1) >= 0 else "choice",
        skip_reason="" if recommendation else "no_available_safe_action")
    if recommendation:
        result["next_action"] = {"action": "choose_run_event", "arguments": {
            "choice_index": recommendation["choice_index"], "target_index": recommendation["target_index"]}}
    return result


def run_event_decision(state: dict[str, Any], profiles: dict[str, dict[str, Any]], build_id: str) -> dict[str, Any] | None:
    """Compatibility entry point used by continuous-run collection."""
    return evaluate_run_event(state, profiles, build_id)["recommended"]
