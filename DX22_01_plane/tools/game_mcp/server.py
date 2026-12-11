from __future__ import annotations

import argparse
import json
import math
import os
import random
from pathlib import Path
from typing import Annotated, Any, Literal

from mcp.server.fastmcp import FastMCP
from mcp.types import ToolAnnotations
from pydantic import BaseModel, Field, StrictInt

from bridge_store import GameBridgeError, GameBridgeStore
from ball_aim_guidance import attach_ball_aim_guidance
from build_comparison_jobs import BuildComparisonJobManager
from build_shot_evaluator import build_joint_shot_context, selected_ball
from joint_context_cache import JointContextCache, TacticalContextCache
from boss_shot_policy import evaluate_boss_choices, fire_boss_choice
from build_decision import (
    build_decision_snapshot,
    build_progress_snapshot,
    evaluate_risk_tradeoff,
)
from build_profiles import (
    BuildProfileController,
    compose_control_profile,
    load_build_profiles,
)
from route_decision import evaluate_route_options
from run_event_policy import evaluate_run_event as evaluate_event_choices
from shot_planner import (
    PlayerProfileController,
    build_tactical_shot_context,
    build_server_instructions,
    ensure_enemy_target_ids,
    load_player_profiles,
    plan_build_shot,
    resolve_target_id_argument,
    UnreachableShotError,
)
from shot_recovery import fallback_shot_candidates, recommended_action
from policy_identity import capture_policy_identity


PROJECT_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BRIDGE_DIRECTORY = PROJECT_ROOT / "runtime" / "game_mcp"
DEFAULT_PLAYER_PROFILES_PATH = (
    Path(__file__).resolve().parent / "player_profiles.json"
)
DEFAULT_BUILD_PROFILES_PATH = (
    Path(__file__).resolve().parent / "build_profiles.json"
)
DEFAULT_LOW_HP_RELIC_PRIORITY = (
    "Emergency Repair Kit",
    "Guard Core",
)
DEFAULT_ATTACK_RELIC_PRIORITY = (
    "Power Core",
    "Impact Accelerator",
    "Bank Shot",
)
VALID_WANTED_REWARDS = (
    "money",
    "new_ball",
    "ball_upgrade",
    "hp_recovery",
    "relic",
)
NEED_SIGNAL_PRIORITY = (
    "hp_recovery",
    "relic",
    "ball_upgrade",
    "new_ball",
    "money",
)


def shot_debug(event: str, **details: Any) -> None:
    if os.environ.get("GAME_MCP_SHOT_DEBUG", "").lower() not in ("1", "true", "yes"):
        return
    print("[MCP Shot] " + json.dumps({"event": event, **details}, ensure_ascii=False), flush=True)


def _rest_heal_available(state: dict[str, Any]) -> bool:
    rest_heal = state.get("rest_heal", {})
    if not isinstance(rest_heal, dict):
        return True
    return bool(rest_heal.get("available", True))


def _shop_has_actionable_purchase(state: dict[str, Any]) -> bool:
    player = state.get("player", {})
    money = int(player.get("money", 0)) if isinstance(player, dict) else 0
    relics = state.get("relics", [])
    in_shop = state.get("scene") == "shop"
    if isinstance(relics, list):
        for relic in relics:
            if not isinstance(relic, dict):
                continue
            if (
                not bool(relic.get("owned", False))
                and (
                    not in_shop
                    or bool(relic.get("shop_offered", False))
                )
                and int(relic.get("price", 0)) <= money
            ):
                return True
    deck_rule = state.get("deck_rule", {})
    return bool(
        isinstance(deck_rule, dict)
        and deck_rule.get("can_remove", False)
    )


def resolve_mcp_route_choice(
    state: dict[str, Any],
    requested_route_index: int,
    profile: dict[str, Any],
) -> dict[str, Any]:
    route_options = state.get("route_options", [])
    if not isinstance(route_options, list):
        route_options = []
    options = [
        option
        for option in route_options
        if isinstance(option, dict)
        and isinstance(option.get("route_index"), int)
    ]
    requested = next(
        (
            option
            for option in options
            if option["route_index"] == requested_route_index
        ),
        None,
    )
    if requested is None:
        raise GameBridgeError(
            "route_indexは現在のroute_optionsから選んでください。"
        )

    policy = profile.get("route_policy", {})
    if not isinstance(policy, dict):
        policy = {}
    low_hp_threshold = max(
        0,
        int(policy.get("low_hp_rest_threshold", 25)),
    )
    force_low_hp_rest = bool(
        policy.get("force_low_hp_rest", True)
    )
    avoid_unactionable_shop = bool(
        policy.get("avoid_unactionable_shop", True)
    )
    player = state.get("player", {})
    current_hp = (
        int(player.get("current_hp", 0))
        if isinstance(player, dict)
        else 0
    )
    maximum_hp = (
        int(player.get("max_hp", current_hp))
        if isinstance(player, dict)
        else current_hp
    )
    rest_options = [
        option
        for option in options
        if option.get("destination") == "rest"
    ]
    rest_heal_available = _rest_heal_available(state)
    battle_options = [
        option
        for option in options
        if option.get("destination")
        in {"battle", "midboss", "final_boss"}
    ]
    effective = requested
    reason = "requested_route_allowed"

    if (
        force_low_hp_rest
        and current_hp <= low_hp_threshold
        and current_hp < maximum_hp
        and rest_heal_available
        and rest_options
    ):
        effective = rest_options[0]
        reason = "low_hp_rest_priority"
    elif (
        avoid_unactionable_shop
        and requested.get("destination") == "shop"
        and not _shop_has_actionable_purchase(state)
    ):
        if (
            current_hp < maximum_hp
            and rest_heal_available
            and rest_options
        ):
            effective = rest_options[0]
            reason = "unactionable_shop_redirected_to_rest"
        elif battle_options:
            effective = battle_options[0]
            reason = "unactionable_shop_redirected_to_battle"
        else:
            reason = "unactionable_shop_only_available_route"

    return {
        "requested_route_index": requested_route_index,
        "effective_route_index": int(effective["route_index"]),
        "effective_destination": str(
            effective.get("destination", "unknown")
        ),
        "overridden": (
            int(effective["route_index"]) != requested_route_index
        ),
        "reason": reason,
        "current_hp": current_hp,
        "low_hp_rest_threshold": low_hp_threshold,
        "shop_actionable": _shop_has_actionable_purchase(state),
        "rest_heal_available": rest_heal_available,
    }


def _relic_priority_names(
    policy: dict[str, Any],
    key: str,
    default: tuple[str, ...],
) -> tuple[str, ...]:
    configured = policy.get(key)
    if not isinstance(configured, list):
        return default
    names = tuple(
        name
        for name in configured
        if isinstance(name, str) and name
    )
    return names or default


def _average_deck_attack(state: dict[str, Any]) -> float | None:
    attacks: list[float] = []
    deck_balls = state.get("deck_balls", [])
    if isinstance(deck_balls, list):
        for ball in deck_balls:
            if not isinstance(ball, dict):
                continue
            status = ball.get("status", {})
            if not isinstance(status, dict):
                continue
            attack = status.get("attack")
            if (
                isinstance(attack, (int, float))
                and not isinstance(attack, bool)
                and math.isfinite(float(attack))
            ):
                attacks.append(float(attack))
    if not attacks:
        return None

    relic_effects = state.get("relic_effects", {})
    attack_bonus = 0.0
    if isinstance(relic_effects, dict):
        configured_bonus = relic_effects.get(
            "all_ball_attack_bonus",
            0,
        )
        if (
            isinstance(configured_bonus, (int, float))
            and not isinstance(configured_bonus, bool)
            and math.isfinite(float(configured_bonus))
        ):
            attack_bonus = float(configured_bonus)
    return sum(attacks) / len(attacks) + attack_bonus


def resolve_mcp_relic_choice(
    state: dict[str, Any],
    requested_relic_index: int,
    profile: dict[str, Any],
) -> dict[str, Any]:
    relics = state.get("relics", [])
    if not isinstance(relics, list):
        relics = []
    catalog = [
        relic
        for relic in relics
        if isinstance(relic, dict)
        and isinstance(relic.get("index"), int)
        and bool(relic.get("shop_offered", True))
    ]
    requested = next(
        (
            relic
            for relic in catalog
            if relic["index"] == requested_relic_index
        ),
        None,
    )
    if requested is None:
        raise GameBridgeError(
            "relic_indexは現在のrelicsから選んでください。"
        )

    player = state.get("player", {})
    if not isinstance(player, dict):
        player = {}
    money = max(0, int(player.get("money", 0)))
    current_hp = max(0, int(player.get("current_hp", 0)))
    maximum_hp = max(0, int(player.get("max_hp", current_hp)))
    hp_ratio = (
        current_hp / maximum_hp
        if maximum_hp > 0
        else 0.0
    )

    policy = profile.get("relic_policy", {})
    if not isinstance(policy, dict):
        policy = {}
    low_hp_ratio = min(
        1.0,
        max(0.0, float(policy.get("low_hp_ratio", 0.5))),
    )
    minimum_average_attack = max(
        0.0,
        float(policy.get("minimum_average_attack", 2.0)),
    )
    low_hp_priority = _relic_priority_names(
        policy,
        "low_hp_priority",
        DEFAULT_LOW_HP_RELIC_PRIORITY,
    )
    attack_priority = _relic_priority_names(
        policy,
        "attack_priority",
        DEFAULT_ATTACK_RELIC_PRIORITY,
    )
    affordable = [
        relic
        for relic in catalog
        if not bool(relic.get("owned", False))
        and bool(relic.get("shop_offered", True))
        and int(relic.get("price", 0)) <= money
    ]

    def first_available(
        priority_names: tuple[str, ...],
    ) -> dict[str, Any] | None:
        for name in priority_names:
            for relic in affordable:
                if relic.get("name") == name:
                    return relic
        return None

    average_attack = _average_deck_attack(state)
    effective = requested
    reason = "requested_relic_allowed"
    if (
        current_hp < maximum_hp
        and hp_ratio <= low_hp_ratio
        and (survival_relic := first_available(low_hp_priority))
        is not None
    ):
        effective = survival_relic
        reason = "low_hp_survival_priority"
    elif (
        average_attack is not None
        and average_attack < minimum_average_attack
        and (attack_relic := first_available(attack_priority))
        is not None
    ):
        effective = attack_relic
        reason = "low_attack_priority"

    return {
        "requested_relic_index": requested_relic_index,
        "requested_relic_name": str(requested.get("name", "")),
        "effective_relic_index": int(effective["index"]),
        "effective_relic_name": str(effective.get("name", "")),
        "overridden": (
            int(effective["index"]) != requested_relic_index
        ),
        "reason": reason,
        "current_hp": current_hp,
        "maximum_hp": maximum_hp,
        "hp_ratio": hp_ratio,
        "low_hp_ratio": low_hp_ratio,
        "average_deck_attack": average_attack,
        "minimum_average_attack": minimum_average_attack,
    }


def _has_upgradeable_ball(state: dict[str, Any]) -> bool:
    deck_balls = state.get("deck_balls", [])
    return bool(
        isinstance(deck_balls, list)
        and any(
            isinstance(ball, dict)
            and bool(ball.get("can_upgrade", False))
            for ball in deck_balls
        )
    )


def _shop_has_affordable_relic(state: dict[str, Any]) -> bool:
    player = state.get("player", {})
    money = int(player.get("money", 0)) if isinstance(player, dict) else 0
    relics = state.get("relics", [])
    in_shop = state.get("scene") == "shop"
    return bool(
        isinstance(relics, list)
        and any(
            isinstance(relic, dict)
            and not bool(relic.get("owned", False))
            and (
                not in_shop
                or bool(relic.get("shop_offered", False))
            )
            and int(relic.get("price", 0)) <= money
            for relic in relics
        )
    )


def build_stage_choice_context(
    state: dict[str, Any],
    profile: dict[str, Any],
) -> dict[str, Any]:
    route_options = state.get("route_options", [])
    if not isinstance(route_options, list):
        route_options = []
    routes = [
        option
        for option in route_options
        if isinstance(option, dict)
        and isinstance(option.get("route_index"), int)
    ]
    battle_routes = [
        int(route["route_index"])
        for route in routes
        if route.get("destination")
        in {"battle", "midboss", "final_boss"}
    ]
    rest_routes = [
        int(route["route_index"])
        for route in routes
        if route.get("destination") == "rest"
    ]
    shop_routes = [
        int(route["route_index"])
        for route in routes
        if route.get("destination") == "shop"
    ]

    player = state.get("player", {})
    if not isinstance(player, dict):
        player = {}
    current_hp = max(0, int(player.get("current_hp", 0)))
    maximum_hp = max(0, int(player.get("max_hp", current_hp)))
    hp_ratio = (
        current_hp / maximum_hp
        if maximum_hp > 0
        else 0.0
    )
    money = max(0, int(player.get("money", 0)))
    deck_balls = state.get("deck_balls", [])
    deck_size = len(deck_balls) if isinstance(deck_balls, list) else 0
    upgradeable = _has_upgradeable_ball(state)
    affordable_relic = _shop_has_affordable_relic(state)
    catalog_balls = state.get("catalog_balls", [])
    new_ball_available = bool(
        isinstance(catalog_balls, list) and catalog_balls
    )

    settings = profile.get("stage_choice_policy", {})
    if not isinstance(settings, dict):
        settings = {}
    low_hp_ratio = min(
        1.0,
        max(0.0, float(settings.get("low_hp_ratio", 0.5))),
    )
    money_reserve = max(
        0,
        int(settings.get("money_reserve", 20)),
    )
    target_deck_size = max(
        1,
        int(settings.get("target_deck_size", 8)),
    )
    minimum_average_attack = max(
        0.0,
        float(settings.get("minimum_average_attack", 2.0)),
    )
    average_attack = _average_deck_attack(state)
    rest_heal_available = _rest_heal_available(state)
    build_policy = profile.get("build_policy")
    build_identity = profile.get("build_profile", {})
    if isinstance(build_policy, dict) and isinstance(build_identity, dict):
        build_id = str(build_identity.get("id", build_policy.get("id", "")))
    elif isinstance(profile.get("core_parts"), list):
        build_policy = profile
        build_id = str(profile.get("id", ""))
    else:
        build_id = ""
    build_progress = (build_progress_snapshot(state, {build_id: build_policy}, build_id)
                      if build_id and isinstance(build_policy, dict) else None)
    required_build_ball = bool(build_progress and build_id != "standard" and (
        build_progress["functional_missing_roles"]
        or build_progress["setup_generator_needed"]
        or build_progress["missing_resource_finishers"]))

    reward_route_matches = {
        "money": battle_routes,
        "new_ball": (
            battle_routes if new_ball_available else []
        ),
        "ball_upgrade": (
            [*rest_routes, *battle_routes]
            if upgradeable
            else []
        ),
        "hp_recovery": (
            rest_routes
            if current_hp < maximum_hp and rest_heal_available
            else []
        ),
        "relic": shop_routes if affordable_relic else [],
    }
    need_signals = {
        "money": money < money_reserve,
        "new_ball": (
            new_ball_available and (deck_size < target_deck_size or required_build_ball)
        ),
        "ball_upgrade": (
            upgradeable
            and average_attack is not None
            and average_attack < minimum_average_attack
        ),
        "hp_recovery": (
            current_hp < maximum_hp
            and rest_heal_available
            and hp_ratio <= low_hp_ratio
        ),
        "relic": affordable_relic,
    }
    return {
        "wanted_reward_values": list(VALID_WANTED_REWARDS),
        "recommended_wanted_rewards": (
            build_dynamic_wanted_reward_order(
                list(VALID_WANTED_REWARDS),
                need_signals,
                settings.get("need_priority"),
            )
        ),
        "reward_route_matches": reward_route_matches,
        "need_signals": need_signals,
        "build_progress": build_progress,
        "status": {
            "current_hp": current_hp,
            "maximum_hp": maximum_hp,
            "hp_ratio": hp_ratio,
            "money": money,
            "deck_size": deck_size,
            "average_deck_attack": average_attack,
            "has_upgradeable_ball": upgradeable,
            "has_affordable_relic": affordable_relic,
            "rest_heal_available": rest_heal_available,
        },
        "thresholds": {
            "low_hp_ratio": low_hp_ratio,
            "money_reserve": money_reserve,
            "target_deck_size": target_deck_size,
            "minimum_average_attack": minimum_average_attack,
        },
    }


def build_dynamic_wanted_reward_order(
    requested_order: list[str],
    need_signals: dict[str, Any],
    need_priority: list[str] | tuple[str, ...] | None = None,
) -> list[str]:
    priority = (
        list(need_priority)
        if need_priority
        else list(NEED_SIGNAL_PRIORITY)
    )
    needed = [
        reward
        for reward in priority
        if bool(need_signals.get(reward, False))
    ]
    needed.extend(
        reward
        for reward in requested_order
        if bool(need_signals.get(reward, False))
        and reward not in needed
    )
    return [
        *needed,
        *(
            reward
            for reward in requested_order
            if reward not in needed
        ),
    ]


def complete_wanted_reward_order(
    wanted_rewards: list[str] | None,
) -> list[str]:
    requested = list(wanted_rewards or [])
    invalid = [
        reward
        for reward in requested
        if reward not in VALID_WANTED_REWARDS
    ]
    if invalid:
        raise GameBridgeError(
            "wanted_rewardsにはmoney、new_ball、ball_upgrade、"
            "hp_recovery、relicだけを指定してください。"
        )

    completed: list[str] = []
    for reward in requested:
        if reward not in completed:
            completed.append(reward)
    completed.extend(
        reward
        for reward in VALID_WANTED_REWARDS
        if reward not in completed
    )
    return completed


def resolve_mcp_stage_choice(
    state: dict[str, Any],
    wanted_rewards: list[str] | None,
    profile: dict[str, Any],
    requested_route_index: int = -1,
    build_profiles: dict[str, dict[str, Any]] | None = None,
    build_profile_id: str = "",
) -> dict[str, Any]:
    if not build_profiles:
        embedded_policy = profile.get("build_policy")
        embedded_identity = profile.get("build_profile", {})
        if isinstance(embedded_policy, dict) and isinstance(embedded_identity, dict):
            embedded_id = str(embedded_identity.get("id", "standard"))
            build_profiles = {embedded_id: embedded_policy}
            build_profile_id = embedded_id
        elif isinstance(profile.get("core_parts"), list):
            embedded_id = str(profile.get("id", "standard"))
            build_profiles = {embedded_id: profile}
            build_profile_id = embedded_id
    if build_profiles and build_profile_id in build_profiles:
        route_evaluation = evaluate_route_options(
            state,
            build_profiles,
            build_profile_id,
            wanted_rewards,
            requested_route_index,
        )
        selected = route_evaluation.get("selected")
        if not isinstance(selected, dict):
            raise GameBridgeError(
                "現在選択できるroute_optionsがありません。"
            )
        effective_index = int(selected["route_index"])
        return {
            "requested_route_index": requested_route_index,
            "effective_route_index": effective_index,
            "effective_destination": selected.get("destination", "unknown"),
            "node_id": selected.get("node_id"),
            "overridden": (
                requested_route_index >= 0
                and effective_index != requested_route_index
            ),
            "reason": route_evaluation["selection_reason"],
            "ai_requested_route_index": requested_route_index,
            "wanted_rewards": list(wanted_rewards or []),
            "route_evaluation": route_evaluation,
        }
    # 2 つのノードの行き先が同じでも、マップの添字は個別の将来経路を識別する。
    # 明示された経路を、暗黙に回復へ置き換えない。
    if isinstance(state.get("run_map"), dict) and requested_route_index >= 0:
        offered = next((option for option in state.get("route_options", [])
                        if isinstance(option, dict)
                        and option.get("route_index") == requested_route_index), None)
        if offered is None:
            raise GameBridgeError("route_indexは現在のroute_optionsから選んでください。")
        return {
            "requested_route_index": requested_route_index,
            "effective_route_index": requested_route_index,
            "effective_destination": offered.get("destination", "unknown"),
            "node_id": offered.get("node_id"),
            "overridden": False,
            "reason": "explicit_map_route",
            "ai_requested_route_index": requested_route_index,
            "wanted_rewards": list(wanted_rewards or []),
        }
    requested_wanted_rewards = list(wanted_rewards or [])
    completed_wanted_rewards = complete_wanted_reward_order(
        wanted_rewards
    )

    context = build_stage_choice_context(state, profile)
    reward_route_matches = context["reward_route_matches"]
    stage_choice_policy = profile.get("stage_choice_policy", {})
    if not isinstance(stage_choice_policy, dict):
        stage_choice_policy = {}
    effective_wanted_rewards = build_dynamic_wanted_reward_order(
        completed_wanted_rewards,
        context["need_signals"],
        stage_choice_policy.get("need_priority"),
    )
    selected_reward = ""
    priority_route_index = -1
    skipped_rewards: list[str] = []
    for reward in effective_wanted_rewards:
        matching_routes = reward_route_matches.get(reward, [])
        if not matching_routes:
            skipped_rewards.append(reward)
            continue
        selected_reward = reward
        priority_route_index = (
            requested_route_index
            if requested_route_index in matching_routes
            else int(matching_routes[0])
        )
        break

    route_options = state.get("route_options", [])
    if not isinstance(route_options, list):
        route_options = []
    offered_indices = [
        int(option["route_index"])
        for option in route_options
        if isinstance(option, dict)
        and isinstance(option.get("route_index"), int)
    ]
    if priority_route_index < 0:
        if requested_route_index in offered_indices:
            priority_route_index = requested_route_index
        elif offered_indices:
            priority_route_index = offered_indices[0]
        else:
            raise GameBridgeError(
                "現在選択できるroute_optionsがありません。"
            )

    route_policy = resolve_mcp_route_choice(
        state,
        priority_route_index,
        profile,
    )
    route_policy.update(
        {
            "wanted_rewards": completed_wanted_rewards,
            "requested_wanted_rewards": requested_wanted_rewards,
            "wanted_rewards_completed": (
                requested_wanted_rewards != completed_wanted_rewards
            ),
            "effective_wanted_rewards": effective_wanted_rewards,
            "matched_wanted_reward": selected_reward or None,
            "skipped_wanted_rewards": skipped_rewards,
            "priority_route_index": priority_route_index,
            "ai_requested_route_index": requested_route_index,
            "stage_choice_context": context,
        }
    )
    if route_policy["reason"] == "requested_route_allowed":
        route_policy["reason"] = (
            "wanted_reward_route_selected"
            if selected_reward
            else "fallback_route_selected"
        )
    return route_policy


class GameToolResult(BaseModel):
    result: dict[str, Any]


class StageEnemyPlacement(BaseModel):
    enemy_id: str = Field(
        min_length=1,
        max_length=64,
        description=(
            "stage_layout_control.allowed_enemy_idsに含まれる敵ID。"
        ),
    )
    x: float = Field(
        description="テーブル中心を0とした敵のX座標。",
    )
    z: float = Field(
        description="テーブル中心を0とした敵のZ座標。",
    )


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Expose bounded DX22 game controls through an MCP "
            "Streamable HTTP endpoint."
        )
    )
    parser.add_argument(
        "--host",
        default=os.environ.get("GAME_MCP_HOST", "127.0.0.1"),
    )
    parser.add_argument(
        "--port",
        type=int,
        default=int(os.environ.get("GAME_MCP_PORT", "8765")),
    )
    parser.add_argument(
        "--bridge-directory",
        type=Path,
        default=Path(
            os.environ.get(
                "GAME_MCP_BRIDGE_DIRECTORY",
                str(DEFAULT_BRIDGE_DIRECTORY),
            )
        ),
    )
    parser.add_argument(
        "--command-timeout-seconds",
        type=float,
        default=float(
            os.environ.get(
                "GAME_MCP_COMMAND_TIMEOUT_SECONDS",
                "15",
            )
        ),
    )
    parser.add_argument(
        "--maximum-state-age-seconds",
        type=float,
        default=float(
            os.environ.get(
                "GAME_MCP_MAXIMUM_STATE_AGE_SECONDS",
                "10",
            )
        ),
    )
    parser.add_argument(
        "--player-level",
        choices=("beginner", "intermediate", "advanced"),
        default=os.environ.get(
            "GAME_MCP_PLAYER_LEVEL",
            "intermediate",
        ),
        help=(
            "AI player skill: beginner, intermediate, or advanced. "
            "Defaults to GAME_MCP_PLAYER_LEVEL or intermediate."
        ),
    )
    parser.add_argument(
        "--player-profiles",
        type=Path,
        default=Path(
            os.environ.get(
                "GAME_MCP_PLAYER_PROFILES",
                str(DEFAULT_PLAYER_PROFILES_PATH),
            )
        ),
        help="Path to the player-level behavior profiles JSON.",
    )
    parser.add_argument(
        "--build-profile",
        choices=("standard", "heavy", "pierce", "bounce", "anchor"),
        default=os.environ.get(
            "GAME_MCP_BUILD_PROFILE",
            "standard",
        ),
        help="AI build policy, independent from player skill.",
    )
    parser.add_argument(
        "--build-profiles",
        type=Path,
        default=Path(
            os.environ.get(
                "GAME_MCP_BUILD_PROFILES",
                str(DEFAULT_BUILD_PROFILES_PATH),
            )
        ),
        help="Path to the build-policy profiles JSON.",
    )
    return parser.parse_args()


def create_server(
    store: GameBridgeStore,
    host: str,
    port: int,
    player_profiles: dict[str, dict[str, Any]],
    initial_player_level: str,
    build_profiles: dict[str, dict[str, Any]] | None = None,
    initial_build_profile: str | None = None,
) -> FastMCP:
    policy_identity = capture_policy_identity()
    if build_profiles is None:
        build_profiles, default_build_profile = load_build_profiles(
            DEFAULT_BUILD_PROFILES_PATH
        )
    else:
        default_build_profile = "standard"
    if initial_build_profile is None:
        initial_build_profile = default_build_profile
    profile_controller = PlayerProfileController(
        player_profiles,
        initial_player_level,
    )
    build_profile_controller = BuildProfileController(
        build_profiles,
        initial_build_profile,
    )
    deterministic_shot_random: random.Random | None = None
    last_candidate_generation: dict[str, Any] = {}
    joint_evaluation_cache = JointContextCache()
    tactical_evaluation_cache = TacticalContextCache()

    def cached_tactical(state, profile):
        return tactical_evaluation_cache.evaluate(state, profile, build_tactical_shot_context)

    def cached_joint(state, profile):
        return joint_evaluation_cache.evaluate(state, profile, build_joint_shot_context)
    current_shot_policy = "standard"

    # 古い実行中ゲームでは敵の物理特性が省略される。欠けた項目だけを対応する
    # ローカルデータで補い、実行中の項目の値を常に優先する。
    enemy_physics = {}
    try:
        import json
        with (PROJECT_ROOT / "assets/data/enemy_data.json").open(encoding="utf-8-sig") as source:
            enemy_physics = {e["id"]: e.get("status", {}) for e in json.load(source).get("enemies", [])}
    except (OSError, ValueError, KeyError):
        pass

    def read_control_state() -> dict[str, Any]:
        state = ensure_enemy_target_ids(store.read_state())
        for enemy in state.get("enemies", []):
            source = enemy_physics.get(enemy.get("enemy_id"), {})
            for key in ("mass", "friction", "restitution"):
                if key not in enemy and key in source:
                    enemy[key] = source[key]
                    enemy["physics_source"] = "local_data_fallback"
        return state

    def control_profile() -> dict[str, Any]:
        profile = compose_control_profile(
            profile_controller.snapshot(),
            build_profile_controller.snapshot(),
        )
        profile["mcp_shot_policy"] = current_shot_policy
        # サーバー作成時に 1 回だけ取得する。後からファイルが編集されても、
        # このプロセスが読み込み済みの方針コードの識別情報は変更しない。
        profile["policy_identity"] = policy_identity
        return profile

    mcp = FastMCP(
        "dx22-game-control",
        instructions=build_server_instructions(
            control_profile()
        ),
        host=host,
        port=port,
        streamable_http_path="/mcp",
    )

    read_only = ToolAnnotations(
        readOnlyHint=True,
        destructiveHint=False,
        openWorldHint=False,
    )
    local_write = ToolAnnotations(
        readOnlyHint=False,
        destructiveHint=False,
        openWorldHint=False,
    )
    destructive_write = ToolAnnotations(
        readOnlyHint=False,
        destructiveHint=True,
        openWorldHint=False,
    )
    comparison_host = "127.0.0.1" if host in {"0.0.0.0", "::"} else host
    comparison_jobs = BuildComparisonJobManager(
        PROJECT_ROOT,
        f"http://{comparison_host}:{port}/mcp",
    )

    @mcp.tool(
        title="ビルド比較収集を開始",
        description=(
            "collect_fixed_balance_runs.pyの既存自動プレイを別プロセスで開始し、"
            "同一seedのビルド比較ログを収集します。要求は待機せず直ちに返ります。"
            "resume_output_directory指定時は条件一致を検証して不足分から再開します。"
            "進捗はget_build_comparison_statusで確認してください。"
        ),
        annotations=destructive_write,
        structured_output=True,
    )
    def run_build_comparison(
        seeds: list[int],
        build_profiles: list[
            Literal["standard", "heavy", "pierce", "bounce", "anchor"]
        ],
        player_level: Literal["beginner", "intermediate", "advanced"],
        validation_variant: str,
        valid_runs_per_build: int,
        dynamic_balance: bool,
        resume_output_directory: str | None = None,
    ) -> GameToolResult:
        try:
            result = comparison_jobs.start(
                seeds,
                list(build_profiles),
                player_level,
                validation_variant,
                valid_runs_per_build,
                dynamic_balance,
                resume_output_directory,
            )
        except (OSError, ValueError) as error:
            result = {
                "ok": False,
                "message": str(error),
                "error": str(error),
            }
        return GameToolResult(result=result)

    @mcp.tool(
        title="ビルド比較収集の状態を取得",
        description=(
            "バックグラウンド収集のrunning/completed/failed、現在のbuild/seed、"
            "正常終了数、除外数、再接続回数、最後のエラー、停止位置、出力先を返します。"
        ),
        annotations=read_only,
        structured_output=True,
    )
    def get_build_comparison_status() -> GameToolResult:
        return GameToolResult(result=comparison_jobs.status())

    @mcp.tool(
        title="完了したビルド比較結果を取得",
        description=(
            "収集完了後、build別集計、seed別横比較、エラー・除外ラン、"
            "保存パスと主要指標を返します。"
        ),
        annotations=read_only,
        structured_output=True,
    )
    def get_build_comparison_result() -> GameToolResult:
        return GameToolResult(result=comparison_jobs.result())

    @mcp.tool(
        title="ゲーム状態を取得",
        description=(
            "現在のシーン、プレイヤー、敵、ボール候補と、"
            "現在実行可能な操作を取得します。mcp_controlには現在の"
            "プレイヤーレベルと行動方針が含まれます。build_decisionには"
            "複数ビルドの完成度・確信度と、候補別スコア内訳が含まれます。"
            "offered_balls、deck_balls、catalog_ballsのaim_guidanceには"
            "球種ごとの狙う配置・軌道・連鎖先と現在の連鎖資源が含まれます。"
            "shot_tacticsは選択中の球で到達できる敵だけを推奨し、"
            "recommended_actionは撃つか別球を選ぶ次の操作を示します。"
            "イベントではrun_eventに対象球・素材比較・資源の見込みを、"
            "run_event_decisionに候補の評価と次の操作を返します。"
            "include_evaluation=falseでは公開状態、aim_guidance、mcp_controlだけを返し、"
            "build_decision、射撃候補、recommended_action、stage_choice、route_evaluation、run_event_decisionを省きます。"
            "省略時とtrueは従来の評価を含みます。既に実行中の評価を中断する指定ではありません。"
            "操作の前に必ず使用します。"
        ),
        annotations=read_only,
        structured_output=True,
    )
    def get_game_state(include_evaluation: bool = True) -> GameToolResult:
        state = dict(read_control_state())
        # The server owns this next-run setting. Keep native actions/order, but
        # publish it only where set_build_profile's existing validation allows it.
        actions = [action for action in state.get("available_actions", [])
                   if action != "set_build_profile"]
        if state.get("scene") in {"title", "result"}:
            actions.append("set_build_profile")
        state["available_actions"] = actions
        attach_ball_aim_guidance(state)
        profile = control_profile()
        state["mcp_control"] = profile
        if not include_evaluation:
            state["evaluation_included"] = False
            return GameToolResult(result=state)
        state["build_decision"] = build_decision_snapshot(
            state,
            build_profiles,
            build_profile_controller.profile_id,
        )
        if state.get("boss_state"):
            boss_actions = set(state.get("available_actions", []))
            evaluation = (evaluate_boss_choices(store, state)
                          if "evaluate_boss_shots" in boss_actions else None)
            state["boss_shot_choices"] = evaluation
            state["shot_tactics"] = {
                "model": "boss_shared_ccd_v1",
                "use_tool": "fire_boss_shot" if "fire_boss_shot" in boss_actions else None,
            }
            state["build_shot_choices"] = dict(evaluation, choices=evaluation["offer_choices"]) if evaluation else {
                "model": "boss_shared_ccd_v1", "recommended": None, "choices": []}
        elif "evaluate_shots" in state.get("available_actions", []):
            evaluation = evaluate_shared_shots(state)
            state["shot_choices"] = evaluation
            state["shot_tactics"] = {"model": evaluation["model"], "use_tool": "fire_planned_shot"}
            state["build_shot_choices"] = dict(evaluation, choices=evaluation["offer_choices"])
        else:
            state["shot_tactics"] = cached_tactical(state, profile)
            state["build_shot_choices"] = cached_joint(state, profile)
        geometric = state["build_shot_choices"]
        last_candidate_generation.clear()
        if not state.get("boss_state"):
            last_candidate_generation.update({
                "sequence": state.get("sequence"),
                "candidate_generation": dict(
                    geometric.get("candidate_generation", {})
                ),
            })
        if geometric["recommended"] is not None:
            # 戦闘中の選択には実行可能なショットを使う。長期的なビルドの
            # 推奨は、取得と強化のために別途保持する。
            state["build_decision"]["offered_ball_choices"] = {
                "model": geometric["model"],
                "recommended": dict(geometric["recommended"], index=geometric["recommended"]["offer_index"]),
                "choices": [dict(c, index=c["offer_index"]) for c in geometric["choices"]],
            }
        if state.get("boss_state") or state.get("shot_choices"):
            boss_plan = geometric.get("recommended")
            state["recommended_action"] = (
                {"action": "fire_boss_shot" if state.get("boss_state") else "fire_planned_shot", "candidate_id": boss_plan["candidate_id"],
                 "state_key": geometric["state_key"]}
                if boss_plan and state["shot_tactics"]["use_tool"] else None
            )
        else:
            state["recommended_action"] = recommended_action(
                state, state["shot_tactics"], geometric,
            )
        current_ball = selected_ball(state)
        shot_debug(
            "state_recomputed", sequence=state.get("sequence"),
            selected_ball=current_ball.get("definition_id") if current_ball else None,
            selected_instance_id=current_ball.get("instance_id") if current_ball else None,
            reachable_targets=[c["target_id"] for c in state["shot_tactics"].get("recommendations", [])
                               if c.get("reachable")],
            recommended_action=state["recommended_action"],
        )
        state["stage_choice"] = build_stage_choice_context(
            state,
            profile,
        )
        state["route_evaluation"] = evaluate_route_options(
            state,
            build_profiles,
            build_profile_controller.profile_id,
            state["stage_choice"].get("recommended_wanted_rewards", []),
        )
        if state.get("scene") == "event":
            state["run_event_decision"] = evaluate_event_choices(
                state, build_profiles, build_profile_controller.profile_id,
            )
            state["recommended_action"] = state["run_event_decision"].get("next_action")
        return GameToolResult(result=state)

    def evaluate_shared_shots(state):
        if "evaluate_shots" not in state.get("available_actions", []):
            raise GameBridgeError("停止中の戦闘で評価してください。")
        result = store.submit_command("evaluate_shots", {})
        if not result.get("ok") or not isinstance(result.get("evaluation"), dict):
            raise GameBridgeError(result.get("message", "共通ショット予測に失敗しました。"))
        return result["evaluation"]

    @mcp.tool(
        title="通常戦闘の回復量とダメージを比較",
        description=("停止中の戦闘を共通CCD/TOI予測で比較します。候補ごとのmetrics.effective_healing（球の接触回復・上限適用後）、"
                     "potential_healing（上限前）、lost_healing（HP上限で失う量）、damage、"
                     "通常入球の残HP消滅pocket_removed_hp、HP減少合計total_hp_reduction、"
                     "終了時の緊急修理回復はend_of_shot_relic_healingへ独立して返します。"
                     "player_hp_afterはplayer_hp_scopeで示す終了時効果反映後・敵ターン前のHP、"
                     "expected_enemy_turn_damageは別の見積りです。治癒球は回復を主に、"
                     "吸血球は回復とダメージを評価します。ゲーム状態は変更しません。"
                     "candidate_idとstate_keyをfire_planned_shotへ渡せます。"),
        annotations=read_only, structured_output=True,
    )
    def evaluate_shots() -> GameToolResult:
        return GameToolResult(result=evaluate_shared_shots(read_control_state()))

    @mcp.tool(
        title="共通予測で評価したショットを実行",
        description="evaluate_shotsのcandidate_idとstate_keyで球を選択し、照準・パワーの誤差を加えず予測どおり発射します。古い盤面の候補は拒否します。",
        annotations=local_write, structured_output=True,
    )
    def fire_planned_shot(candidate_id: str, state_key: str) -> GameToolResult:
        state = read_control_state()
        if "fire_planned_shot" not in state.get("available_actions", []):
            raise GameBridgeError("停止中の戦闘で実行してください。")
        if not candidate_id or not state_key:
            raise GameBridgeError("candidate_idとstate_keyを指定してください。")
        return GameToolResult(result=store.submit_command("fire_planned_shot", {
            "candidate_id": candidate_id, "state_key": state_key}))

    @mcp.tool(
        title="最終ボスのショット候補を評価",
        description=("停止中の最終ボス戦を共通CCD/TOIで予測します。ボール候補、中立球の押し込み、"
                     "Armor破壊、Break中の直接攻撃、次の攻撃位置を比較します。"
                     "recommended/choicesのcandidate_idとstate_keyをfire_boss_shotへ渡してください。"
                     "状態を変更しません。次ショットの位置価値は概算です。"),
        annotations=read_only, structured_output=True,
    )
    def evaluate_boss_shots() -> GameToolResult:
        return GameToolResult(result=evaluate_boss_choices(store, read_control_state()))

    @mcp.tool(
        title="最終ボスの評価済みショットを実行",
        description=("評価結果の候補を実行します。必要なボール選択も同時に行います。"
                     "黄色い球への押し込み、本体攻撃、次の押し込みのための移動が選べます。"
                     "盤面や候補球が変わった古い評価は拒否します。"
                     "C++ AIと同じ決定的な評価で、プレイヤーレベル別の照準誤差は加えません。"),
        annotations=local_write, structured_output=True,
    )
    def fire_boss_shot(candidate_id: str, state_key: str) -> GameToolResult:
        return GameToolResult(result=fire_boss_choice(store, read_control_state(), candidate_id, state_key))

    @mcp.tool(
        title="ビルド完成のためのリスクを評価",
        description=(
            "HP消費や敵強化を伴う将来の選択について、期待する"
            "ビルド利益と生存リスクを比較します。benefit_scoreは"
            "候補評価の上昇量、enemy_strength_increaseは0.0～1.0を"
            "目安に指定します。実際のゲーム状態は変更しません。"
        ),
        annotations=read_only,
        structured_output=True,
    )
    def evaluate_build_risk(
        benefit_score: float,
        hp_cost: int = 0,
        enemy_strength_increase: float = 0.0,
        floors_to_recovery: int = 1,
    ) -> GameToolResult:
        if hp_cost < 0:
            raise GameBridgeError("hp_costは0以上で指定してください。")
        if enemy_strength_increase < 0.0:
            raise GameBridgeError(
                "enemy_strength_increaseは0以上で指定してください。"
            )
        if floors_to_recovery < 0:
            raise GameBridgeError(
                "floors_to_recoveryは0以上で指定してください。"
            )
        return GameToolResult(
            result=evaluate_risk_tradeoff(
                store.read_state(),
                benefit_score,
                hp_cost,
                enemy_strength_increase,
                floors_to_recovery,
            )
        )

    @mcp.tool(
        title="プレイヤーレベルを設定",
        description=(
            "AIの操作レベルを変更します。beginnerは直射のみ、"
            "intermediateは状況に応じて1回反射、advancedは"
            "直射と1回反射を積極的に比較します。"
            "ユーザーがレベル変更を指示したときに使用します。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def set_player_level(
        player_level: Literal[
            "beginner",
            "intermediate",
            "advanced",
        ],
    ) -> GameToolResult:
        profile = profile_controller.set_level(player_level)
        composed = control_profile()
        return GameToolResult(
            result={
                "ok": True,
                "message": (
                    f"プレイヤーレベルを{profile['label']}に"
                    "変更しました。"
                ),
                "mcp_control": composed,
            }
        )

    @mcp.tool(
        title="ビルド方針を設定",
        description=(
            "次のランで使用するビルド方針を設定します。standard、"
            "heavy、pierce、bounce、anchorから選択します。"
            "操作精度を決めるplayer_levelとは独立しています。"
            "ラン途中の方針変更はログ比較を壊すため拒否されます。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def set_build_profile(
        build_profile: Literal[
            "standard",
            "heavy",
            "pierce",
            "bounce",
            "anchor",
        ],
    ) -> GameToolResult:
        state = store.read_state()
        if state.get("scene") not in {"title", "result"}:
            raise GameBridgeError(
                "build_profileはタイトルまたはリザルト画面で"
                "変更してください。"
            )
        selected = build_profile_controller.set_profile(build_profile)
        return GameToolResult(
            result={
                "ok": True,
                "message": (
                    f"ビルド方針を{selected.get('label', build_profile)}に"
                    "変更しました。"
                ),
                "mcp_control": control_profile(),
            }
        )

    @mcp.tool(title="ステージエディターを開く", annotations=local_write, structured_output=True)
    def open_stage_editor() -> GameToolResult:
        """タイトル画面から配置編集を開きます。通常ランの進行中は利用できません。"""
        return GameToolResult(result=store.submit_command("open_stage_editor"))

    @mcp.tool(title="ステージ編集状態を取得", annotations=read_only, structured_output=True)
    def get_stage_editor() -> GameToolResult:
        """配置のdraft/revision、敵カタログ、盤面寸法、検証結果、AI案を取得します。

        layoutはid, stage_type(normal/midBoss/boss), difficulty, par,
        enemies:[{enemy_id,x,z}]。評価値は幾何的な目安で、勝率ではありません。
        """
        editor = store.read_state().get("stage_editor")
        if not editor:
            raise GameBridgeError("タイトル画面でopen_stage_editorを実行してください。")
        return GameToolResult(result=editor)

    @mcp.tool(title="ステージ配置を検証", annotations=local_write, structured_output=True)
    def validate_stage_layout(layout: dict[str, Any]) -> GameToolResult:
        """get_stage_editorのdraftと同じ形式の候補を検証します。配置やファイルは変更しません。

        ゲーム側の共通検証を使用するため、エディターを開いてから呼び出してください。
        """
        return GameToolResult(result=store.submit_command("validate_stage_layout", {"layout": layout}))

    @mcp.tool(title="ステージ配置のAI案を提示", annotations=local_write, structured_output=True)
    def propose_stage_layout(layout: dict[str, Any], expected_revision: int) -> GameToolResult:
        """get_stage_editorで取得したrevisionを指定し、検証済み候補を黄色の輪で表示します。

        draftと同じ形式のlayoutを送信してください。人が編集中なら古いrevisionを拒否します。
        配置案は画面で採用・試遊・保存します。このツール自体はdraftやファイルを変更しません。
        """
        if expected_revision < 0:
            raise GameBridgeError("expected_revisionは0以上です。")
        return GameToolResult(result=store.submit_command("propose_stage_layout", {
            "layout": layout, "expected_revision": expected_revision,
        }))

    @mcp.tool(
        title="次のステージ配置を設定",
        description=(
            "次の戦闘で生成するステージの敵種類・数・位置を"
            "一回だけ上書きします。enemy_idはget_game_stateの"
            "stage_layout_control.allowed_enemy_idsから選び、"
            "各敵のx/z座標を指定します。1～12体、盤面外、"
            "プレイヤー初期位置や敵同士との重なりはゲーム側で拒否されます。"
            "現在進行中の戦闘には影響しません。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def set_next_stage_layout(
        enemies: list[StageEnemyPlacement],
        stage_type: Literal[
            "normal",
            "midboss",
            "boss",
        ] = "normal",
        difficulty: int = 1,
        par: int = 4,
        layout_id: str = "mcp_custom",
    ) -> GameToolResult:
        if not 1 <= len(enemies) <= 12:
            raise GameBridgeError(
                "enemiesは1～12体で指定してください。"
            )
        if not 1 <= difficulty <= 99:
            raise GameBridgeError(
                "difficultyは1～99で指定してください。"
            )
        if not 1 <= par <= 99:
            raise GameBridgeError(
                "parは1～99で指定してください。"
            )
        if (
            not 1 <= len(layout_id) <= 64
            or any(
                not (
                    character.isalnum()
                    or character in "_.-"
                )
                for character in layout_id
            )
        ):
            raise GameBridgeError(
                "layout_idは英数字と_・-・.を使った1～64文字で"
                "指定してください。"
            )
        for enemy in enemies:
            if not math.isfinite(enemy.x) or not math.isfinite(enemy.z):
                raise GameBridgeError(
                    "敵のx/z座標には有限値を指定してください。"
                )

        return GameToolResult(
            result=store.submit_command(
                "set_next_stage_layout",
                {
                    "layout_id": layout_id,
                    "stage_type": stage_type,
                    "difficulty": difficulty,
                    "par": par,
                    "enemies": [
                        {
                            "enemy_id": enemy.enemy_id,
                            "x": enemy.x,
                            "z": enemy.z,
                        }
                        for enemy in enemies
                    ],
                },
            )
        )

    @mcp.tool(
        title="次のステージ配置を解除",
        description=(
            "set_next_stage_layoutで予約した一回限りの"
            "ステージ上書きを解除し、通常のステージ抽選へ戻します。"
            "現在進行中の戦闘には影響しません。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def clear_next_stage_layout() -> GameToolResult:
        return GameToolResult(
            result=store.submit_command(
                "clear_next_stage_layout"
            )
        )

    @mcp.tool(
        title="新しいランを開始",
        description=(
            "タイトルまたはリザルト画面から新しいランを開始します。"
            "combat_modeはlegacyまたはphaseを明示指定でき、省略時はlegacyです。"
            "phaseを指定した場合はフェーズ制通常戦の検証ランを開始します。"
            "phase_progression_modeはencounterで通常戦の遭遇順、routeで"
            "旧来の全体進行度を使う比較条件です。"
            "mcp_shot_policyはstandardで旧来選択、tacticalで物理予測と"
            "特殊効果の合計スコアをそのまま比較します。"
            "validation_variantは独立したバランス検証条件です。"
            "ascensionは0から10までの解放済み難易度を明示指定でき、省略時は従来どおりA0です。"
            "MCPランは難易度を指定しても恒久報酬の対象外です。"
            "現在の進行を置き換えるため、ユーザーが明示した場合だけ使用します。"
        ),
        annotations=destructive_write,
        structured_output=True,
    )
    def start_new_run(
        run_seed: int | None = None,
        validation_variant: str = "",
        combat_mode: Literal["legacy", "phase"] = "legacy",
        phase_progression_mode: Literal["encounter", "route"] = "encounter",
        mcp_shot_policy: Literal["standard", "tactical"] = "standard",
        ascension: Annotated[StrictInt, Field(ge=0, le=10)] | None = None,
    ) -> GameToolResult:
        nonlocal deterministic_shot_random, current_shot_policy
        if run_seed is not None and not 0 <= run_seed <= 0xFFFFFFFF:
            raise GameBridgeError(
                "run_seedは0以上4294967295以下で指定してください。"
            )
        if ascension is not None and (type(ascension) is not int or not 0 <= ascension <= 10):
            raise GameBridgeError("ascensionは0以上10以下の整数で指定してください。")
        build_profile = build_profile_controller.snapshot()
        arguments: dict[str, Any] = {
            "controller_profile": profile_controller.level,
            "build_profile": build_profile["id"],
            "build_profile_settings_hash": (
                build_profile["settings_hash"]
            ),
            "combat_mode": combat_mode,
            "phase_progression_mode": phase_progression_mode,
            "mcp_shot_policy": mcp_shot_policy,
        }
        if run_seed is not None:
            arguments["run_seed"] = run_seed
        if validation_variant:
            arguments["validation_variant"] = validation_variant
        if ascension is not None:
            arguments["ascension"] = ascension
        result = store.submit_command("start_new_run", arguments)
        if result.get("ok", False):
            current_shot_policy = mcp_shot_policy
            deterministic_shot_random = (
                random.Random(run_seed ^ 0xC2B2AE35)
                if run_seed is not None
                else None
            )
        return GameToolResult(result=result)

    @mcp.tool(
        title="次の行き先を選択",
        description=(
            "ステージ選択画面で、get_game_stateの"
            "route_optionsに提示されたノードから1つを選びます。"
            "wanted_rewardsにmoney、new_ball、ball_upgrade、"
            "hp_recovery、relicを現在欲しい順で指定できます。"
            "省略した場合は既定順を使用し、一部だけ指定した場合は"
            "不足項目をサーバーが補完します。サーバーは先頭から"
            "現在のroute_optionsと照合し、対応ステージがない、"
            "またはそこで希望報酬を得られない場合は次順位へ"
            "フォールバックします。マップ式ではrun_map.nodesのnext_node_idsで先の経路を確認し、"
            "route_optionsのroute_indexで行き先を明示してください。"
            "route_indexを明示した場合もその経路を希望値として評価し、"
            "安全性と2～3ステージ先の統合価値が上回る場合は補正します。"
            "受け取った順位は現在のneed_signalsで再評価し、"
            "必要な項目をHP回復、レリック、ボール強化、"
            "新ボール、Moneyの優先度で前へ移動します。"
            "HP25以下で休憩所がある場合は休憩を優先し、"
            "購入もボール削除もできないショップは選択しません。"
            "安全ポリシーで選択が補正された場合は、応答の"
            "route_policyに要求値・実行値・理由が入ります。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def choose_destination(
        wanted_rewards: list[
            Literal[
                "money",
                "new_ball",
                "ball_upgrade",
                "hp_recovery",
                "relic",
            ]
        ] | None = None,
        route_index: int = -1,
    ) -> GameToolResult:
        state = store.read_state()
        route_policy = resolve_mcp_stage_choice(
            state,
            wanted_rewards,
            control_profile(),
            route_index,
            build_profiles,
            build_profile_controller.profile_id,
        )
        result = store.submit_command(
            "choose_destination",
            {
                "route_index": route_policy[
                    "effective_route_index"
                ],
                "route_policy": route_policy,
            },
        )
        result["route_policy"] = route_policy
        return GameToolResult(result=result)

    @mcp.tool(
        title="使用するボールを選択",
        description=(
            "戦闘の照準待ち中に、offered_ballsのindexで"
            "次のショットに使うボールを選択します。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def select_ball(
        offer_index: int,
        decision_reason: str = "",
    ) -> GameToolResult:
        if offer_index < 0:
            raise GameBridgeError(
                "offer_indexは0以上で指定してください。"
            )
        state = read_control_state()
        current = next((ball for ball in state.get("offered_balls", [])
                        if ball.get("selected")), None)
        if current and current.get("index") == offer_index:
            shot_debug("selection_unchanged", ball=current.get("definition_id"),
                       instance_id=current.get("instance_id"), offer_index=offer_index)
            return GameToolResult(result={
                "ok": True, "action": "select_ball", "status": "already_selected",
                "offer_index": offer_index, "shot_tactics_refresh_required": False,
            })
        shot_debug("select_ball", previous_ball=current.get("definition_id") if current else None,
                   previous_instance_id=current.get("instance_id") if current else None,
                   offer_index=offer_index, shot_tactics_refresh_required=True)
        result = store.submit_command(
                "select_ball",
                {
                    "offer_index": offer_index,
                    "decision_context": {
                        "action": "select_ball",
                        "reason": decision_reason,
                        "build_profile": (
                            build_profile_controller.profile_id
                        ),
                    },
                },
            )
        result["shot_tactics_refresh_required"] = bool(result.get("ok", False))
        return GameToolResult(result=result)

    @mcp.tool(
        title="ショットを実行",
        description=(
            "Armorボス戦では専用のevaluate_boss_shots/fire_boss_shotを推奨します。"
            "この旧ツールでもボスまたは中立球のtarget_idから共通物理予測の候補を選び、"
            "推奨候補の球を選択して誤差なしに実行します。ボス指定では中立球や位置取りも選びます。"
            "ボス戦のautoは推奨候補の直射・反射を使い、明示条件に候補がなければ"
            "requested_boss_plan_unavailableとrecommended_planを返します。"
            "以下は通常戦・中ボス戦の規則です。照準待ち中にenemies[].target_idを指定して撃ちます。"
            "先にget_game_stateのbuild_shot_choicesでボールと標的を比較し、"
            "select_ball後は状態を再取得してください。"
            "指定した敵や経路が到達不能なら選択中の球で別候補を探し、"
            "全滅ならretryableとnext_actionを返します。"
            "shot_type=autoは直射と1回反射を比較し、direct/bankは経路を固定します。"
            "power_mode=autoでは、現在のボールの摩擦・質量・貫通回数・減速、"
            "敵配置とHP、レリックから接触点とパワーを再評価します。"
            "貫通の後続命中、敵同士の衝突、反射の増加ダメージ、アンカーの"
            "接触時停止と被害軽減をビルド別の評価軸で採点します。"
            "shot_goal=autoは通常攻撃・連鎖接触・ポケット制御を比較します。"
            "damage/pocketやdirect/bankは優先条件で、到達不能なら別候補へ切り替えます。"
            "manualのpower値は切り替え後も維持します。"
            "推定値はshot_plan.build_evaluationに記録され、実行には"
            "プレイヤーレベル別の照準・パワー誤差が加わります。"
            "任意の空間座標は指定できず、生存中の敵に接触する経路が必要です。"
            "初心者は直射のみ。wall_index=-1は候補の壁を比較します。"
            "旧target_enemy_idには同じtarget_idを指定できます。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def fire_shot(
        power: float | None = None,
        power_mode: Literal["auto", "manual"] = "auto",
        target_id: str = "",
        target_enemy_id: str = "",
        shot_type: Literal["auto", "direct", "bank"] = "auto",
        wall_index: int = -1,
        shot_goal: Literal["auto", "damage", "pocket"] = "auto",
        pocket_index: int = -1,
        ball_selection_reason: str = "",
    ) -> GameToolResult:
        state = read_control_state()
        if state.get("boss_state"):
            # キャッシュ済みツール一覧がボス用ツールの追加前のクライアントとの互換処理。
            requested = resolve_target_id_argument(target_id, target_enemy_id)
            allowed = {state["boss_state"]["target_id"]} | {
                ball["target_id"] for ball in state.get("break_balls", []) if ball.get("active")}
            if requested not in allowed:
                raise GameBridgeError("現在のボスまたは有効なブレイク球のtarget_idを指定してください。")
            if wall_index != -1 or pocket_index != -1:
                raise GameBridgeError("ボス用候補は壁・ポケット番号の指定に対応していません。専用候補IDを使用してください。")
            evaluation = evaluate_boss_choices(store, state)
            selected = next((ball for ball in state.get("offered_balls", []) if ball.get("selected")), {})
            choices = [choice for choice in evaluation["choices"]
                       if choice["offer_index"] == selected.get("index")]
            if requested.startswith("break_ball:"):
                choices = [choice for choice in choices if choice["target_id"] == requested]
            if shot_goal == "pocket":
                raise GameBridgeError("ボス戦ではポケット目標は使用できません。")
            if shot_type == "bank": choices = [c for c in choices if c["contact_kind"] == "bank"]
            if shot_type == "direct": choices = [c for c in choices if c["contact_kind"] != "bank"]
            if power_mode == "manual":
                if power is None or not math.isfinite(power):
                    raise GameBridgeError("manualでは有限のpowerを指定してください。")
                choices = [c for c in choices if abs(c["power"] - power) < 0.001]
            if shot_type == "auto" and power_mode == "auto" and requested == state["boss_state"]["target_id"]:
                recommended = evaluation.get("recommended")
                if recommended:
                    choices = [recommended]
            if not choices:
                recommended = evaluation.get("recommended")
                recommended_plan = None if recommended is None else {
                    "candidate_id": recommended["candidate_id"],
                    "state_key": evaluation["state_key"],
                    "offer_index": recommended["offer_index"],
                    "target_id": recommended["target_id"],
                    "contact_kind": recommended["contact_kind"],
                    "shot_type": "bank" if recommended["contact_kind"] == "bank" else "direct",
                }
                return GameToolResult(result={
                    "ok": False, "reason": "requested_boss_plan_unavailable",
                    "retryable": recommended_plan is not None,
                    "recommended_plan": recommended_plan,
                    "message": "指定条件の候補はありません。recommended_planかfire_boss_shotを使用してください。",
                })
            choice = choices[0]
            result = fire_boss_choice(store, state, choice["candidate_id"], evaluation["state_key"])
            result["shot_plan"] = {"model": evaluation["model"], "boss_evaluation": choice,
                                   "deterministic": True, "legacy_tool_compatibility": True,
                                   "shot_type": "bank" if choice["contact_kind"] == "bank" else "direct"}
            return GameToolResult(result=result)
        resolved_target_id = resolve_target_id_argument(
            target_id,
            target_enemy_id,
        )
        profile = control_profile()
        if state.get("game_state") not in (None, "aiming_direction"):
            return GameToolResult(result={
                "ok": False, "reason": "state_not_ready", "retryable": True,
                "game_state": state.get("game_state"),
                "message": "物理シミュレーション中です。get_game_stateで照準待ちを確認してください。",
            })
        current_ball = selected_ball(state)
        requested = {
            "target_id": resolved_target_id, "shot_goal": shot_goal,
            "shot_type": shot_type, "wall_index": wall_index,
            "pocket_index": pocket_index, "power_mode": power_mode,
        }
        if current_ball and current_ball.get("status"):
            # get_game_state で公開した提示候補全体の候補生成数を、実際に発射した
            # ショットの計測情報にも同じ値で保持する。
            # この処理がない場合、plan_build_shot は生のブリッジ状態を受け取り、
            # そこには導出済みの build_shot_choices スナップショットが含まれない。
            joint_context = cached_joint(state, profile)
            candidate_generation = {}
            if last_candidate_generation.get("sequence") == state.get("sequence"):
                candidate_generation = dict(
                    last_candidate_generation.get("candidate_generation", {})
                )
            if not candidate_generation:
                candidate_generation = dict(
                    joint_context.get("candidate_generation", {})
                )
            state = dict(state)
            state["build_shot_choices"] = {
                "candidate_generation": candidate_generation
            }
            if power_mode == "manual" and (
                power is None or not math.isfinite(power) or not 1 <= power <= 8
            ):
                raise GameBridgeError("manual power must be between 1 and 8.")
            candidates = fallback_shot_candidates(
                state, profile, resolved_target_id, shot_goal, shot_type,
                wall_index, pocket_index,
                power if power_mode == "manual" else None,
            )
            shot_debug(
                "candidate_search", selected_ball=current_ball.get("definition_id"),
                selected_instance_id=current_ball.get("instance_id"),
                requested=requested, reachable_count=len(candidates),
                before_candidates=[{
                    "target_id": c["target_id"], "shot_goal": c["shot_goal"],
                    "shot_type": c["shot_type"], "score": c["score"],
                } for c in candidates[:5]],
            )
            shot_plan = None
            used = None
            for choice in candidates:
                try:
                    shot_plan = plan_build_shot(
                        state, choice["target_id"], profile,
                        power_mode=power_mode, power=power,
                        shot_type=choice["shot_type"],
                        wall_index=choice["wall_index"],
                        shot_goal=choice["shot_goal"],
                        pocket_index=choice["pocket_index"],
                        random_source=deterministic_shot_random,
                    )
                except UnreachableShotError as error:
                    shot_debug("candidate_invalidated", target_id=choice["target_id"],
                               shot_goal=choice["shot_goal"], shot_type=choice["shot_type"],
                               reason=str(error))
                    continue
                used = choice
                break
            if shot_plan is None or used is None:
                joint = cached_joint(state, profile)
                next_action = recommended_action(
                    state, {"recommended_target_id": None}, joint,
                )
                can_retry = bool(next_action and next_action["action"] == "select_ball")
                reason = "unreachable_shot" if can_retry else "no_reachable_shot"
                shot_debug("no_reachable_shot", selected_ball=current_ball.get("definition_id"),
                           selected_instance_id=current_ball.get("instance_id"),
                           requested=requested, next_action=next_action)
                return GameToolResult(result={
                    "ok": False, "reason": reason, "retryable": can_retry,
                    "selected_ball": current_ball.get("definition_id"),
                    "selected_instance_id": current_ball.get("instance_id"),
                    "requested": requested, "next_action": next_action,
                })
            shot_plan["shot_plan"]["requested_shot_goal"] = shot_goal
            shot_plan["shot_plan"]["requested_shot_type"] = shot_type
            shot_plan["shot_plan"]["fallback"] = {
                "requested": requested,
                "used": {key: used[key] for key in (
                    "target_id", "shot_goal", "shot_type", "wall_index", "pocket_index",
                )},
                "changed": (
                    used["target_id"] != resolved_target_id
                    or (shot_goal != "auto" and used["shot_goal"] != shot_goal)
                    or (shot_type != "auto" and used["shot_type"] != shot_type)
                    or (wall_index >= 0 and used["wall_index"] != wall_index)
                    or (pocket_index >= 0 and used["pocket_index"] != pocket_index)
                ),
            }
            selection_diagnostics = dict(
                joint_context.get("selection_diagnostics", {})
            )
            selection_diagnostics["actual_selected_definition_id"] = (
                current_ball.get("definition_id")
            )
            selection_diagnostics["actual_selected_instance_id"] = (
                current_ball.get("instance_id")
            )
            recommended_instance_id = selection_diagnostics.get(
                "selected_instance_id"
            )
            selection_diagnostics["actual_matches_recommendation"] = (
                recommended_instance_id == current_ball.get("instance_id")
            )
            if not selection_diagnostics["actual_matches_recommendation"]:
                selection_diagnostics["actual_selection_reason"] = (
                    "caller_selected_ball"
                )
            else:
                selection_diagnostics["actual_selection_reason"] = (
                    "policy_recommendation"
                )
            shot_plan["shot_plan"]["mcp_shot_policy"] = (
                joint_context.get("selection_policy", current_shot_policy)
            )
            shot_plan["shot_plan"]["candidate_comparison"] = (
                selection_diagnostics
            )
            shot_debug("candidate_selected", selected_ball=current_ball.get("definition_id"),
                       selected_instance_id=current_ball.get("instance_id"),
                       requested=requested, used=shot_plan["shot_plan"]["fallback"]["used"],
                       reachable=True)
        else:
            # 選択した球の仕組みが分からなければ、サーバーは接触までの経路を証明できない。
            # 発射方向を推測で生成しない。
            joint = cached_joint(state, profile)
            next_action = recommended_action(
                state, {"recommended_target_id": None}, joint,
            )
            shot_debug("ball_mechanics_unavailable", requested=requested,
                       next_action=next_action)
            return GameToolResult(result={
                "ok": False, "reason": "ball_selection_required",
                "retryable": bool(next_action and next_action["action"] == "select_ball"),
                "requested": requested, "next_action": next_action,
            })
        build_profile = build_profile_controller.snapshot()
        shot_plan["arguments"]["telemetry"] = {
            "controller_profile": profile_controller.level,
            "build_profile": build_profile["id"],
            "build_profile_settings_hash": build_profile["settings_hash"],
            "ball_selection_reason": ball_selection_reason,
            **shot_plan["shot_plan"],
        }
        result = store.submit_command(
            "fire_shot",
            shot_plan["arguments"],
        )
        result["shot_plan"] = shot_plan["shot_plan"]
        if not result.get("ok", False):
            result["retryable"] = True
            result["reason"] = result.get("reason", "game_rejected_shot")
            shot_debug("shot_rejected", requested=requested,
                       used=shot_plan["shot_plan"].get("fallback", {}).get("used"),
                       game_result=result)
        return GameToolResult(result=result)

    @mcp.tool(
        title="プレイヤーを回復",
        description=(
            "休憩所でプレイヤーHPを最大HPの25%回復します。"
            "回復量は切り上げ、最大HPを超える分は切り捨てます。"
            "HPが減っている場合だけ成功します。"
            "HPが40%未満なら最優先で使い、強化可能なボールがなくHPが減っている場合は、"
            "休憩ボーナスを捨てないためのフォールバックとして使います。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def heal() -> GameToolResult:
        return GameToolResult(
            result=store.submit_command("heal")
        )

    @mcp.tool(
        title="ボールを強化",
        description=(
            "休憩所でdeck_ballsのinstance_idを指定し、"
            "そのボールを1段階強化します。deck_ballsのcan_upgradeが"
            "trueのボールを指定できます。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def upgrade_ball(
        instance_id: int,
        decision_reason: str = "",
    ) -> GameToolResult:
        if instance_id <= 0:
            raise GameBridgeError(
                "instance_idは正の整数で指定してください。"
            )
        return GameToolResult(
            result=store.submit_command(
                "upgrade_ball",
                {
                    "instance_id": instance_id,
                    "decision_context": {
                        "action": "upgrade_ball",
                        "reason": decision_reason,
                        "build_profile": (
                            build_profile_controller.profile_id
                        ),
                    },
                },
            )
        )

    @mcp.tool(
        title="ショップのボールを購入",
        description=(
            "ショップでshop_ball_offersのoffer_indexを指定し、"
            "手動ショップと同じ20 Moneyで購入します。"
            "売り切れた枠は一覧から消え、残りの在庫は元のoffer_indexを使います。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def buy_ball(offer_index: int) -> GameToolResult:
        if offer_index < 0:
            raise GameBridgeError(
                "offer_indexは0以上で指定してください。"
            )
        return GameToolResult(
            result=store.submit_command(
                "buy_ball",
                {"offer_index": offer_index},
            )
        )

    @mcp.tool(
        title="ボールを削除",
        description=(
            "ショップでdeck_ballsのinstance_idを指定し、"
            "15 Moneyを支払ってデッキから削除します。"
            "任意のボールを指定できますが、デッキは最低5個必要です。"
            "元に戻しにくいため、"
            "ユーザーの確認後に使用します。"
        ),
        annotations=destructive_write,
        structured_output=True,
    )
    def remove_ball(instance_id: int) -> GameToolResult:
        if instance_id <= 0:
            raise GameBridgeError(
                "instance_idは正の整数で指定してください。"
            )
        return GameToolResult(
            result=store.submit_command(
                "remove_ball",
                {"instance_id": instance_id},
            )
        )

    @mcp.tool(
        title="レリックを購入",
        description=(
            "ショップでrelicsのindexを指定し、表示価格を支払って"
            "shop_offeredがtrueの未所持レリックを購入します。"
            "入荷中の未所持レリックを所持金の範囲で複数購入できます。購入前にget_game_stateで"
            "Money、価格、ownedを確認します。"
            "購入直前に最新のHPとdeck_ballsの平均attackを再確認し、"
            "低HPでは回復・防御系、攻撃不足では攻撃系の"
            "購入可能なレリックへ自動補正します。"
            "判定結果はrelic_policyに含まれます。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def buy_relic(relic_index: int) -> GameToolResult:
        if relic_index < 0:
            raise GameBridgeError(
                "relic_indexは0以上で指定してください。"
            )
        state = store.read_state()
        relic_policy = resolve_mcp_relic_choice(
            state,
            relic_index,
            control_profile(),
        )
        result = store.submit_command(
            "buy_relic",
            {
                "relic_index": relic_policy[
                    "effective_relic_index"
                ],
                "relic_policy": relic_policy,
                "decision_context": {
                    "action": "buy_relic",
                    "reason": relic_policy["reason"],
                    "build_profile": (
                        build_profile_controller.profile_id
                    ),
                },
            },
        )
        result["relic_policy"] = relic_policy
        return GameToolResult(result=result)

    @mcp.tool(
        title="中ボスレリックを選択",
        description=(
            "中ボス撃破後、relicsのmidboss_offeredがtrueの"
            "3候補から1つを無料で獲得します。"
            "通常のクリア報酬より先に実行します。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def choose_relic(
        relic_index: int,
        decision_reason: str = "",
    ) -> GameToolResult:
        if relic_index < 0:
            raise GameBridgeError(
                "relic_indexは0以上で指定してください。"
            )
        return GameToolResult(
            result=store.submit_command(
                "choose_relic",
                {
                    "relic_index": relic_index,
                    "decision_context": {
                        "action": "choose_relic",
                        "reason": decision_reason,
                        "build_profile": (
                            build_profile_controller.profile_id
                        ),
                    },
                },
            )
        )

    @mcp.tool(
        title="イベントの対象・費用・変換を比較",
        description=(
            "イベントの全選択肢を現在のデッキとビルド方針で比較します。"
            "固定対象、選択素材、生成先、HP・最大HP・Money・枚数の見込みと"
            "拒否理由、次の単一操作を返します。ゲーム状態は変更しません。"
            "推奨は見積りです。run_eventのcomparisonと無効理由を確認して選択します。"
        ),
        annotations=read_only,
        structured_output=True,
    )
    def evaluate_run_event() -> GameToolResult:
        return GameToolResult(result=evaluate_event_choices(
            read_control_state(), build_profiles, build_profile_controller.profile_id,
        ))

    @mcp.tool(
        title="イベントの選択肢を選ぶ",
        description=(
            "イベント画面でrun_event.choicesにあるchoice_indexを指定します。"
            "球を選ぶ選択肢では、同じ選択肢のtargetsにあるtarget_indexも指定します。"
            "選択結果に応じてHP、Money、デッキが変化します。"
            "required_targetsが正の場合、対象を1個ずつ指定して選択状態を切り替え、"
            "target_index=-1で確定、-2で取消します。選択中の個体IDはselected_instance_idsに表示されます。"
            "複数素材の確定前にcomparisonの素材・生成先・資源の前後とcan_confirmを確認してください。"
            "応答のevent_action_statusで選択変更・取消・適用を区別できます。"
            "効果適用後はcontinue_run_eventで進みます。研磨台は結果確認後に再選択できます。"
        ),
        annotations=destructive_write,
        structured_output=True,
    )
    def choose_run_event(
        choice_index: int, target_index: int = -1,
    ) -> GameToolResult:
        if choice_index < 0 or target_index < -2:
            raise GameBridgeError("choice_indexまたはtarget_indexが範囲外です。")
        return GameToolResult(
            result=store.submit_command(
                "choose_run_event",
                {"choice_index": choice_index, "target_index": target_index},
            )
        )

    @mcp.tool(
        title="イベントの結果を確認して進む",
        description=(
            "イベント結果待ちのときだけ使います。結果を確認してマップへ進みます。"
            "result.starts_battleがtrueなら通常戦闘へ進みます。"
            "研磨結果でさらに強化したい場合だけrepeat=trueを指定すると再選択へ戻ります。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def continue_run_event(repeat: bool = False) -> GameToolResult:
        return GameToolResult(result=store.submit_command("continue_run_event", {"repeat": repeat}))

    @mcp.tool(
        title="マップに戻る",
        description=(
            "休憩所、ショップ、イベント画面からマップへ戻ります。"
            "休憩所では、利用可能な回復または強化を1つ選んだ後にだけ使用します。"
            "イベントの選択中は立ち去る結果を表示し、結果待ちなら確認して進みます。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def continue_to_battle(
        stage_type: Literal[
            "normal",
            "midboss",
            "boss",
        ] = "normal",
        override_stage_schedule: bool = False,
    ) -> GameToolResult:
        return GameToolResult(
            result=store.submit_command(
                "continue_to_battle",
                {
                    "stage_type": stage_type,
                    "override_stage_schedule": override_stage_schedule,
                },
            )
        )

    @mcp.tool(
        title="クリア報酬を選択",
        description=(
            "クリア報酬画面で任意の新規ボール購入と、既存ボール強化または追加Moneyの"
            "追加報酬1つを別々に選択します。順序は自由で、bonus_chosenで受取済みを確認します。"
            "球の価格はclear_reward_rule.new_ball_priceです。新規ボールには"
            "clear_reward_ball_offersにあるoffer_index、強化には"
            "instance_idが必要です。新規ボールはランダムな3候補から選び、"
            "同じボールが複数候補に含まれる場合があります。"
            "catalog_indexは旧クライアント互換用で、現在の候補にある場合だけ有効です。"
            "強化ではdeck_ballsのcan_upgradeがtrueかつ"
            "clear_reward_upgrade_affordableがtrueのボールを指定します。"
            "0から+1は15 Money、+1から+2は30 Moneyを消費します。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def choose_reward(
        reward: Literal[
            "new_ball",
            "upgrade_ball",
            "extra_money",
        ],
        offer_index: int = -1,
        catalog_index: int = -1,
        instance_id: int = 0,
        decision_reason: str = "",
        decision_details: dict[str, Any] | None = None,
    ) -> GameToolResult:
        decision_context = {
            "action": "choose_reward",
            "reason": decision_reason,
            "build_profile": build_profile_controller.profile_id,
        }
        if decision_details:
            decision_context["details"] = decision_details
        return GameToolResult(
            result=store.submit_command(
                "choose_reward",
                {
                    "reward": reward,
                    "offer_index": offer_index,
                    "catalog_index": catalog_index,
                    "instance_id": instance_id,
                    "decision_context": decision_context,
                },
            )
        )

    @mcp.tool(
        title="報酬選択後に進む",
        description=(
            "クリア報酬を選択した後、ステージ選択画面へ進みます。"
        ),
        annotations=local_write,
        structured_output=True,
    )
    def continue_after_reward() -> GameToolResult:
        return GameToolResult(
            result=store.submit_command(
                "continue_after_reward"
            )
        )

    return mcp


def main() -> None:
    args = parse_arguments()
    player_profiles = load_player_profiles(
        args.player_profiles.resolve()
    )
    build_profiles, default_build_profile = load_build_profiles(
        args.build_profiles.resolve()
    )
    store = GameBridgeStore(
        args.bridge_directory,
        args.command_timeout_seconds,
        args.maximum_state_age_seconds,
    )
    server = create_server(
        store,
        args.host,
        args.port,
        player_profiles,
        args.player_level,
        build_profiles,
        args.build_profile or default_build_profile,
    )
    print(
        "DX22 Game MCP server: "
        f"http://{args.host}:{args.port}/mcp"
    )
    print(f"Server source: {Path(__file__).resolve()}")
    print("start_new_run combat_mode: legacy | phase")
    print(f"Bridge directory: {store.bridge_directory}")
    print(
        "Player level: "
        f"{args.player_level} "
        f"(profiles: {args.player_profiles.resolve()})"
    )
    print(
        "Build profile: "
        f"{args.build_profile} "
        f"(profiles: {args.build_profiles.resolve()})"
    )
    server.run(transport="streamable-http")


if __name__ == "__main__":
    main()
