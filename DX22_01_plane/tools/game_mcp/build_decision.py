"""MCPゲーム操作向けの、説明可能で状態依存のビルド判断。"""

from __future__ import annotations

import math
from typing import Any
from axis_ability_rules import effective_minion_consume, heavy_finisher_preview
from relic_rules import RELIC_NAME_ALIASES as CURRENT_RELIC_ALIASES, relic_acquisition_context

DECISION_MODEL_VERSION = "build_strategy_v10_owned_role_equivalence"

# Only possession requirements accept these substitutes. Actual card IDs,
# instance counts, material eligibility and shot rules remain unchanged.
OWNED_REQUIREMENT_BASE_IDS = {
    "player_ultimate_standard": "player_standard",
    "player_ultimate_guard": "player_guard",
}

BALL_METADATA: dict[str, dict[str, Any]] = {
    "player_standard": {
        "standalone_value": 18.0,
        "tags": ("generic", "direct"),
    },
    "player_heavy": {
        "standalone_value": 11.0,
        "tags": ("heavy", "collision_chain"),
    },
    "player_pierce": {
        "standalone_value": 10.0,
        "tags": ("pierce", "line"),
    },
    "player_bounce": {
        "standalone_value": 8.0,
        "tags": ("bounce", "bank"),
    },
    "player_cushion_charge": {
        "standalone_value": 10.0,
        "tags": ("bounce", "bank", "setup"),
    },
    "player_anchor": {
        "standalone_value": 13.0,
        "tags": ("anchor", "defense", "control"),
    },
    "player_chain_impact": {
        "standalone_value": 15.0,
        "tags": ("heavy", "chain", "collision"),
    },
    "player_refractive_pierce": {
        "standalone_value": 13.0,
        "tags": ("pierce", "precision", "chain"),
    },
    "player_stop_shield": {
        "standalone_value": 14.0,
        "tags": ("anchor", "defense", "control"),
    },
	"player_minion_finisher": {
		"standalone_value": 14.0,
		"tags": ("pierce", "trace", "finisher"),
	},
	"player_pierce_finisher": {
		"standalone_value": 14.0,
		"tags": ("pierce", "trace", "finisher"),
	},
	"player_ricochet_finisher": {
		"standalone_value": 14.0,
		"tags": ("bounce", "bank", "finisher"),
	},
	"player_anchor_finisher": {
		"standalone_value": 14.0,
		"tags": ("anchor", "control", "finisher"),
	},
}

# 役割は見た目のカテゴリではなく、実行時の効果に基づく。生成する
# 資源には、支援球が実装する別軸の資源獲得も含む。
BALL_ROLES: dict[str, dict[str, tuple[str, ...]]] = {
    "player_standard": {"roles": ("Support",), "supports": ("standard",)},
    "player_guard": {"roles": ("Support",), "supports": ()},
    "player_healing": {"roles": ("Support",), "supports": ()},
    "player_vampire": {"roles": ("Support",), "supports": ()},
    "player_ultimate_standard": {"roles": ("Support",), "supports": ("standard",)},
    "player_ultimate_guard": {"roles": ("Support",), "supports": ()},
    "player_heavy": {"roles": ("Generator",), "generates": ("heavy",)},
    "player_chain_impact": {"roles": ("Finisher",), "generates": ("heavy",), "consumes": ("heavy",)},
    "player_collision_boost": {
        "roles": ("Support",), "generates": ("heavy", "bounce"), "consumes": ("heavy",),
    },
    "player_lightweight": {
        "roles": ("Generator", "Support"), "generates": ("heavy", "pierce"),
    },
    "player_pierce": {"roles": ("Generator",), "generates": ("pierce",)},
    "player_refractive_pierce": {
        "roles": ("Generator", "Support"), "generates": ("pierce",),
    },
    "player_pierce_finisher": {
        "roles": ("Generator",),
        "generates": ("pierce",),
    },
    "player_minion_finisher": {
        "roles": ("Generator", "Finisher"),
        "generates": ("pierce",), "consumes": ("pierce",),
    },
    "player_bounce": {"roles": ("Finisher",), "generates": ("bounce",), "consumes": ("bounce",)},
    "player_cushion_charge": {
        "roles": ("Generator",), "generates": ("bounce",),
    },
    "player_ricochet_finisher": {
        "roles": ("Finisher",), "generates": ("bounce",), "consumes": ("bounce",),
    },
    "player_reflection_setup": {
        "roles": ("Generator", "Support"), "generates": ("bounce", "heavy"),
    },
    "player_anchor": {"roles": ("Generator",), "generates": ("anchor",)},
    "player_stop_shield": {
        "roles": ("Support",), "generates": ("anchor", "bounce"), "consumes": ("anchor",),
    },
    "player_anchor_finisher": {
        "roles": ("Finisher",), "generates": ("anchor",), "consumes": ("anchor",),
    },
    "player_origin_anchor": {
        "roles": ("Generator", "Support"), "generates": ("anchor", "pierce"),
    },
}

PROFILE_RESOURCE = {
    "standard": "standard", "heavy": "heavy", "pierce": "pierce",
    "bounce": "bounce", "anchor": "anchor",
}

CORE_RELICS: dict[str, tuple[str, ...]] = {
    "standard": ("Power Core",),
    "heavy": ("Impact Accelerator",),
    "pierce": ("Power Core",),
    "bounce": ("Bank Shot",),
    "anchor": ("Emergency Repair Kit",),
}

RELIC_NAME_ALIASES = {
    **CURRENT_RELIC_ALIASES,
    # 古い診断入力は維持するが、廃止済みのレリックは現在の
    # プロファイルの目標にも、所持金を確保する理由にも含めない。
    "Guard Core": "Guard Core",
    "防御コア": "Guard Core",
}

RELIC_STANDALONE_VALUE = {
    "Power Core": 22.0,
    "Guard Core": 20.0,
    "Impact Accelerator": 21.0,
    "Bank Shot": 14.0,
    "Emergency Repair Kit": 18.0,
    "Precision Scope": 10.0,
    "Heavy Impactor": 10.0,
    "Pierce Charger": 10.0,
    "High Tension Spring": 10.0,
    "Anchor Chain": 10.0,
    "Bounty List": 10.0,
    "Expanded Ball Rack": 10.0,
    "Ball Merchant": 10.0,
}


def _clamp(value: float, minimum: float, maximum: float) -> float:
    return max(minimum, min(maximum, value))


def _as_list(value: Any) -> list[Any]:
    return value if isinstance(value, list) else []


def _as_dict(value: Any) -> dict[str, Any]:
    return value if isinstance(value, dict) else {}


def _canonical_relic_name(name: Any) -> str:
    value = str(name or "")
    return RELIC_NAME_ALIASES.get(value, value)


def _ball_counts(state: dict[str, Any]) -> dict[str, int]:
    counts: dict[str, int] = {}
    for ball in _as_list(state.get("deck_balls")):
        if not isinstance(ball, dict):
            continue
        definition_id = str(ball.get("definition_id", ""))
        if definition_id:
            counts[definition_id] = counts.get(definition_id, 0) + 1
    return counts


def _satisfies_owned_requirement(actual: str, required: str) -> bool:
    return actual == required or OWNED_REQUIREMENT_BASE_IDS.get(actual) == required


def _owned_requirement_count(counts: dict[str, int], *required: str) -> int:
    # Count each actual definition once, even when alternatives overlap.
    return sum(count for actual, count in counts.items()
               if any(_satisfies_owned_requirement(actual, part) for part in required))


def _owned_requirement_aliases(state: dict[str, Any]) -> list[dict[str, Any]]:
    aliases = []
    for actual, required in OWNED_REQUIREMENT_BASE_IDS.items():
        owned = [ball for ball in _as_list(state.get("deck_balls"))
                 if isinstance(ball, dict) and ball.get("definition_id") == actual]
        if owned:
            aliases.append({"actual_definition_id": actual,
                "required_definition_id": required, "count": len(owned),
                "instance_ids": [ball["instance_id"] for ball in owned
                                 if type(ball.get("instance_id")) is int],
                "scope": "owned_requirement_only_actual_card_ids_unchanged"})
    return aliases


def would_lose_last_guard_at_low_hp(state: dict[str, Any], remaining: list[dict[str, Any]]) -> bool:
    """Protect the final ordinary/ultimate guard at the existing 60% boundary."""
    _, hp, maximum, _ = _player_status(state)
    return (hp * 100 <= maximum * 60
            and _owned_requirement_count(_ball_counts(state), "player_guard") > 0
            and _owned_requirement_count(_ball_counts({"deck_balls": remaining}), "player_guard") == 0)


def _owned_relic_names(state: dict[str, Any]) -> set[str]:
    return {
        _canonical_relic_name(relic.get("name"))
        for relic in _as_list(state.get("relics"))
        if isinstance(relic, dict) and bool(relic.get("owned", False))
    }


def _priority_rank(definition_id: str, priorities: list[str]) -> int:
    try:
        return priorities.index(definition_id)
    except ValueError:
        return len(priorities)


def _priority_fit(definition_id: str, priorities: list[str]) -> float:
    if not priorities:
        return 0.0
    rank = _priority_rank(definition_id, priorities)
    if rank >= len(priorities):
        return 0.0
    return 1.0 - rank / max(1, len(priorities) - 1)


def _player_status(state: dict[str, Any]) -> tuple[float, int, int, int]:
    player = _as_dict(state.get("player"))
    current_hp = max(0, int(player.get("current_hp", 0)))
    maximum_hp = max(1, int(player.get("max_hp", max(1, current_hp))))
    money = max(0, int(player.get("money", 0)))
    return current_hp / maximum_hp, current_hp, maximum_hp, money


def _build_parts(profile: dict[str, Any]) -> tuple[list[str], list[str]]:
    core = [str(value) for value in _as_list(profile.get("core_parts"))]
    support = [
        str(value) for value in _as_list(profile.get("support_parts"))
    ]
    if not core:
        priorities = [
            str(value)
            for value in _as_list(profile.get("new_ball_priority"))
        ]
        core = priorities[:1]
    return core, support


FUNCTIONAL_PART_GROUPS = {
    "standard": {"Support": ("player_standard",)},
    "heavy": {"Generator": ("player_heavy", "player_lightweight", "player_chain_impact", "player_collision_boost"),
              "Consumer": ("player_chain_impact", "player_collision_boost")},
    # 別軸の資源獲得では軌跡は生成されない。支援球が数値上のスタック数を
    # 供給できる場合でも、軌跡を生成する球が必要になる。
    "pierce": {"Generator": ("player_pierce", "player_refractive_pierce",
                              "player_pierce_finisher", "player_minion_finisher"),
               "Consumer": ("player_minion_finisher",)},
    "bounce": {"Generator": ("player_cushion_charge", "player_reflection_setup", "player_bounce", "player_ricochet_finisher"),
               "Consumer": ("player_bounce", "player_ricochet_finisher")},
    "anchor": {"Generator": ("player_anchor", "player_origin_anchor", "player_stop_shield", "player_anchor_finisher"),
               "Consumer": ("player_stop_shield", "player_anchor_finisher")},
}

SETUP_GENERATORS = {
    "standard": (), "heavy": ("player_heavy", "player_lightweight"),
    "pierce": ("player_pierce", "player_refractive_pierce", "player_pierce_finisher"),
    "bounce": ("player_cushion_charge", "player_reflection_setup"),
    "anchor": ("player_anchor", "player_origin_anchor"),
}

# 共有資源の消費によって固有の成果を得る攻撃処理。基本的な消費役でも
# 機能上の循環は成立する。これらの目標は、プロファイルの既存の
# core_parts が実際に要求している場合だけ適用する。
RESOURCE_FINISHERS = frozenset({"player_chain_impact", "player_minion_finisher",
                               "player_ricochet_finisher", "player_anchor_finisher"})


def _fills_missing_setup_role(definition_id, progress):
    return progress.get("setup_generator_needed", False) and definition_id in progress.get("setup_generator_alternatives", [])


def _fills_missing_functional_role(definition_id: str, progress: dict[str, Any]) -> bool:
    return any(definition_id in group["alternatives"]
               for group in progress.get("functional_requirements", [])
               if not group["satisfied"])


def _fills_missing_resource_finisher(definition_id, progress):
    return definition_id in progress.get("missing_resource_finishers", [])


def _fills_missing_core_role(definition_id, progress):
    return (_fills_missing_functional_role(definition_id, progress)
            or _fills_missing_resource_finisher(definition_id, progress))


def _resource_readiness(state, profile_id, counts):
    synergies = _as_dict(state.get('ball_synergies'))
    ready = overcharge = False
    if profile_id == 'heavy':
        count = max(0, int(synergies.get('heavy_stacks', 0)))
        ready = count >= 3 and counts.get('player_collision_boost', 0) > 0
        for ball in _as_list(state.get('deck_balls')):
            if ball.get('definition_id') == 'player_chain_impact':
                status = _as_dict(ball.get('status'))
                used, _, _ = heavy_finisher_preview(count, status.get('heavyCollisionConsumeAmount', 5),
                    status.get('heavyFinisherDamagePerCollision', 1))
                ready |= used > 0
                overcharge |= used >= 5
    elif profile_id == 'pierce':
        count = max(0, int(synergies.get('pierce_stacks', 0)))
        traces = len(_as_list(synergies.get('pierce_traces')))
        consumed = effective_minion_consume(count, traces)
        ready = counts.get('player_minion_finisher', 0) > 0 and consumed > 0
        overcharge = ready and consumed == 15 and traces >= 3
    elif profile_id == 'bounce':
        reflection = _as_dict(synergies.get('reflection'))
        count = max(0, int(reflection.get('shared_stack_count', _as_dict(state.get('table')).get('reflection_stacks', 0))))
        ready = (count > 0 and counts.get('player_bounce', 0) > 0
                 or count >= 6 and counts.get('player_ricochet_finisher', 0) > 0)
        overcharge = count >= 6 and counts.get('player_ricochet_finisher', 0) > 0
    elif profile_id == 'anchor':
        marks = [max(0, int(row.get('stacks', 0))) for row in _as_list(synergies.get('enemy_anchor_stacks'))
                 if isinstance(row, dict)]
        count = max(marks, default=0)
        ready = count > 0 and any(counts.get(definition, 0) > 0 for definition in FUNCTIONAL_PART_GROUPS['anchor']['Consumer'])
        for ball in _as_list(state.get('deck_balls')):
            if ball.get('definition_id') == 'player_anchor_finisher':
                threshold = int(_as_dict(ball.get('status')).get('anchorFinisherAoeThreshold', 5))
                radius = float(_as_dict(ball.get('status')).get('anchorFinisherAoeRadius', 8))
                overcharge |= threshold > 0 and radius > 0 and count >= threshold
    else:
        count = 0
        ready = profile_id == 'standard'
    return {'resource_count': count, 'finisher_resource_ready': bool(ready),
            'overcharge_resource_ready': bool(overcharge),
            'scope': 'resource_conditions_only_not_target_geometry_or_future_draw'}


def resource_finisher_acquisition_context(state, ball, profiles, profile_id, *, acquisition_source=None):
    """Bound optional expansion by owned preparation, without changing shot scores.

    Category minimum generation remains a basic function. It does not promise
    that an expensive off-axis payoff can be prepared before that battle ends.
    """
    definition = str(ball.get('definition_id', ''))
    result = {'eligible': True, 'reason': 'not_resource_finisher',
              'scope': 'owned_preparation_not_geometry_or_draw_probability'}
    if definition not in RESOURCE_FINISHERS:
        return result
    resource = next(iter(_role_data(definition).get('consumes', ())), '')
    status = _as_dict(ball.get('status'))
    owned = {str(b.get('definition_id', '')): b for b in _as_list(state.get('deck_balls'))
             if isinstance(b, dict)}
    setup = sorted(set(owned) & set(SETUP_GENERATORS.get(resource, ())))
    progress = build_progress_snapshot(state, profiles, profile_id)
    primary_established = bool(progress['owned_setup_generators'] or progress['owned_resource_finishers'])
    off_axis = resource != PROFILE_RESOURCE.get(profile_id, profile_id)
    bridges = []
    # 受け取り先のカテゴリがあるだけで連携を成立させず、対応する供給源と、
    # その発動条件を満たす手段の両方を所持している場合だけ有効にする。
    if resource == 'bounce':
        marks = sorted(set(owned) & {'player_anchor', 'player_origin_anchor', 'player_anchor_finisher'})
        heavy = sorted(set(owned) & set(SETUP_GENERATORS['heavy']) | (set(owned) & {'player_chain_impact'}))
        if 'player_stop_shield' in owned and marks:
            bridges.append({'source': 'player_stop_shield', 'preparation': marks,
                            'condition': 'consume_enemy_marks_and_gain_shield', 'guaranteed': False})
        if 'player_collision_boost' in owned and heavy:
            bridges.append({'source': 'player_collision_boost', 'preparation': heavy,
                            'condition': 'successfully_spend_heavy_at_shot_start', 'guaranteed': False})
    elif resource == 'pierce':
        for source, condition in (('player_lightweight', 'positive_unique_contact_heavy_gain'),
                                  ('player_origin_anchor', 'successful_return_to_shot_start')):
            if source in owned:
                bridges.append({'source': source, 'condition': condition, 'guaranteed': False})
    elif resource == 'heavy' and 'player_reflection_setup' in owned:
        bridges.append({'source': 'player_reflection_setup',
                        'condition': 'reserved_setup_triggers_on_next_valid_wall', 'guaranteed': False})
    counts = _ball_counts(state)
    count = _resource_readiness(state, resource, counts)['resource_count']
    requirement = {'heavy': 1, 'pierce': 1,
                   'bounce': max(1, int(status.get('ricochetStackConsume', 6))),
                   'anchor': max(1, int(status.get('anchorFinisherAoeThreshold', 5)))}.get(resource, 1)
    # 報酬画面やショップの資源残量は、直前に終了した戦闘のもの。GameBattleStart による
    # 資源の初期化後に使う購入品の燃料として扱わない。
    persists_until_use = (acquisition_source is None and state.get('scene') == 'battle'
        and state.get('game_state') in {'aiming_direction', 'aiming_power', 'balls_moving'}
        and not state.get('clear_reward_active', False))
    traces = len(_as_list(_as_dict(state.get('ball_synergies')).get('pierce_traces')))
    current_ready = persists_until_use and count >= requirement and (resource != 'pierce' or traces > 0)
    intrinsic = {'basic_generation': True, 'setup_uses_to_payoff': None,
                 'condition': '', 'reaches_finisher_without_other_supply': False}
    if resource == 'bounce':
        per_use = max(1, int(status.get('cushionStackGenerateAmount', 0)))
        uses = (requirement + per_use - 1) // per_use
        intrinsic.update(amount_per_setup_use=per_use, setup_uses_to_payoff=uses,
                         condition='valid_wall_on_each_selected_shot',
                         reaches_finisher_without_other_supply=True)
    elif resource == 'pierce':
        intrinsic.update(setup_uses_to_payoff=1, condition='pierce_live_enemy_and_leave_trace_then_draw_again',
                         reaches_finisher_without_other_supply=True)
    elif resource == 'heavy':
        intrinsic.update(setup_uses_to_payoff=1, condition='travel_required_distance_before_impact',
                         reaches_finisher_without_other_supply=True)
    else:
        intrinsic.update(condition='basic_single_mark_recovery_is_not_aoe_preparation',
                         basic_single_mark_recovery_possible=True)
    fast_self = (intrinsic['reaches_finisher_without_other_supply']
                 and intrinsic['setup_uses_to_payoff'] == 1)
    prepared = bool(setup or bridges or current_ready or fast_self)
    optional_duplicate = primary_established and off_axis and counts.get(definition, 0) > 0
    eligible = not (optional_duplicate or primary_established and off_axis and not prepared)
    reason = ('optional_off_axis_duplicate_finisher' if optional_duplicate else
              'primary_finisher_or_same_axis' if not off_axis else
              'exploratory_foundation' if not primary_established else
              'owned_independent_preparation' if setup else
              'conditional_owned_cross_axis_supply' if bridges else
              'usable_current_resource' if current_ready else
              'intrinsic_single_setup_payoff' if fast_self else
              'optional_finisher_needs_preparation')
    result.update(eligible=eligible, reason=reason, resource=resource, off_axis=off_axis,
                  owned_same_definition_count=counts.get(definition, 0),
                  optional_off_axis_duplicate=optional_duplicate,
                  primary_established=primary_established, independent_setup_owned=setup,
                  conditional_cross_axis_supply=bridges, current_resource_count=count,
                  current_resource_usable_without_reset=persists_until_use,
                  current_resource_ready=current_ready, resource_requirement=requirement,
                  acquisition_source=acquisition_source or 'diagnostic',
                  intrinsic_generation=intrinsic, support_limit_per_shot=2,
                  future_activation_guaranteed=False)
    return result


def _apply_acquisition_preparation(state, profiles, profile_id, catalog, source):
    offers = {b.get('offer_index', b.get('index', -1)): b
              for b in _as_list(state.get(source)) if isinstance(b, dict)}
    for choice in catalog['choices']:
        offer = offers[choice.get('offer_index', choice['index'])]
        choice['acquisition_preparation'] = resource_finisher_acquisition_context(
            state, offer, profiles, profile_id, acquisition_source=source)
    catalog['recommended'] = next((c for c in catalog['choices']
        if c['acquisition_preparation']['eligible']), None)


def build_progress_snapshot(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    profile_id: str,
) -> dict[str, Any]:
    profile = profiles.get(profile_id, {})
    core_parts, support_parts = _build_parts(profile)
    counts = _ball_counts(state)
    owned_core = [part for part in core_parts if _owned_requirement_count(counts, part) > 0]
    missing_core = [part for part in core_parts if _owned_requirement_count(counts, part) == 0]
    owned_support = [
        part for part in support_parts if _owned_requirement_count(counts, part) > 0
    ]
    missing_support = [
        part for part in support_parts if _owned_requirement_count(counts, part) == 0
    ]
    total_parts = len(core_parts) + len(support_parts)
    completion_rate = (
        (len(owned_core) + len(owned_support)) / total_parts
        if total_parts
        else 1.0
    )
    core_completion_rate = (
        len(owned_core) / len(core_parts) if core_parts else 1.0
    )
    if not missing_core:
        phase = "reinforcement"
    elif not owned_core:
        phase = "foundation"
    else:
        phase = "synergy"
    functional = [
        {"role": role, "alternatives": list(alternatives),
         "owned": [part for part in alternatives if _owned_requirement_count(counts, part) > 0],
         "satisfied": _owned_requirement_count(counts, *alternatives) > 0}
        for role, alternatives in FUNCTIONAL_PART_GROUPS.get(profile_id, {
            part: (part,) for part in core_parts}).items()
    ]
    functional_missing = [group["role"] for group in functional if not group["satisfied"]]
    functional_rate = sum(group["satisfied"] for group in functional) / max(1, len(functional))
    setup_alternatives = SETUP_GENERATORS.get(profile_id, ())
    setup_owned = [definition for definition in setup_alternatives if _owned_requirement_count(counts, definition) > 0]
    consumer_present = any(group['role'] == 'Consumer' and group['satisfied'] for group in functional)
    needs_setup = bool(consumer_present and setup_alternatives and not setup_owned)
    finishers = [part for part in core_parts if part in RESOURCE_FINISHERS]
    owned_finishers = [part for part in finishers if _owned_requirement_count(counts, part) > 0]
    missing_finishers = [part for part in finishers if _owned_requirement_count(counts, part) == 0]
    result = {
        "profile_id": profile_id,
        "phase": phase,
        "build_complete": not missing_core,
        "completion_rate": round(completion_rate, 4),
        "core_completion_rate": round(core_completion_rate, 4),
        "owned_core_parts": owned_core,
        "missing_core_parts": missing_core,
        "owned_support_parts": owned_support,
        "missing_support_parts": missing_support,
        "missing_key_parts": [*missing_core, *missing_support],
        "collection_complete": not missing_core,
        "functional_completion": not functional_missing,
        "functional_completion_rate": round(functional_rate, 4),
        "functional_phase": "ready" if not functional_missing else "foundation" if functional_rate == 0 else "synergy",
        "functional_missing_roles": functional_missing,
        "functional_requirements": functional,
        "functional_scope": "owned_roles_not_current_activation",
        "setup_generator_alternatives": list(setup_alternatives),
        "owned_setup_generators": setup_owned,
        "setup_generator_needed": needs_setup,
        "setup_scope": "independent_preparation_not_minimum_category_generation",
        "resource_finisher_goals": finishers,
        "owned_resource_finishers": owned_finishers,
        "missing_resource_finishers": missing_finishers,
        "goal_completion": not functional_missing and not missing_finishers and not needs_setup,
        "goal_scope": "owned_basic_flow_setup_and_profile_finisher_not_activation",
        "resource_readiness": _resource_readiness(state, profile_id, counts),
    }
    aliases = _owned_requirement_aliases(state)
    if aliases:
        result["owned_requirement_aliases"] = aliases
    return result


def _reward_priority_bonus(
    profile: dict[str, Any],
    reward: str,
) -> float:
    reward = {
        "upgrade_ball": "ball_upgrade",
        "extra_money": "money",
    }.get(reward, reward)
    priorities = [
        str(value) for value in _as_list(profile.get("reward_priority"))
    ]
    try:
        rank = priorities.index(reward)
    except ValueError:
        return 0.0
    return float(max(0, len(priorities) - rank - 1) * 4)


def evaluate_build_hypotheses(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
) -> list[dict[str, Any]]:
    """指定ビルドを目的に保ちつつ、全ビルドの現在適合度も評価する。"""
    counts = _ball_counts(state)
    owned_relics = _owned_relic_names(state)
    hypotheses: list[dict[str, Any]] = []

    for profile_id, profile in profiles.items():
        priorities = [
            str(value)
            for value in _as_list(profile.get("new_ball_priority"))
        ]
        progress = build_progress_snapshot(state, profiles, profile_id)
        core_parts, _ = _build_parts(profile)
        core_ball = core_parts[0] if core_parts else ""
        core_ball_count = counts.get(core_ball, 0)
        ball_completion = float(progress["completion_rate"])
        core_relics = CORE_RELICS.get(profile_id, ())
        relic_matches = [
            relic for relic in core_relics if relic in owned_relics
        ]
        relic_completion = (
            len(relic_matches) / len(core_relics)
            if core_relics
            else 1.0
        )

        # 開始時に同じ汎用球を大量に持っていても、それだけでビルドとの適合度を
        # 恒久的に支配させない。各定義の寄与は最大 2 とする。
        capped_counts = {
            definition_id: min(count, 2)
            for definition_id, count in counts.items()
        }
        deck_count = sum(capped_counts.values())
        affinity = (
            sum(
                count * _priority_fit(definition_id, priorities)
                for definition_id, count in capped_counts.items()
            ) / deck_count
            if deck_count > 0
            else 0.0
        )
        completion = (float(progress["functional_completion_rate"]) * 0.75
                      + ball_completion * 0.10 + relic_completion * 0.15)
        preferred_bonus = 0.22 if profile_id == preferred_profile_id else 0.0
        commitment = _clamp(
            0.10 + completion * 0.68 + affinity * 0.14 + preferred_bonus,
            0.05,
            1.0,
        )
        fit_score = (
            completion * 55.0
            + affinity * 30.0
            + preferred_bonus * 400.0
        )

        missing = list(progress["missing_key_parts"])
        missing.extend(
            relic for relic in core_relics if relic not in owned_relics
        )
        hypotheses.append(
            {
                "id": profile_id,
                "label": str(profile.get("label", profile_id)),
                "preferred": profile_id == preferred_profile_id,
                "core_ball": core_ball,
                "core_ball_count": core_ball_count,
                "owned_core_relics": relic_matches,
                "missing_key_parts": missing,
                "phase": progress["phase"],
                "build_complete": progress["build_complete"],
                "completion_rate": progress["completion_rate"],
                "core_completion_rate": progress["core_completion_rate"],
                "functional_completion": progress["functional_completion"],
                "functional_completion_rate": progress["functional_completion_rate"],
                "functional_missing_roles": progress["functional_missing_roles"],
                "goal_completion": progress["goal_completion"],
                "owned_resource_finishers": progress["owned_resource_finishers"],
                "missing_resource_finishers": progress["missing_resource_finishers"],
                "owned_core_parts": progress["owned_core_parts"],
                "missing_core_parts": progress["missing_core_parts"],
                "owned_support_parts": progress["owned_support_parts"],
                "missing_support_parts": progress["missing_support_parts"],
                "completion": round(completion, 4),
                "affinity": round(affinity, 4),
                "commitment": round(commitment, 4),
                "fit_score": round(fit_score, 3),
            }
        )

    hypotheses.sort(
        key=lambda value: (
            float(value["fit_score"]),
            float(value["commitment"]),
            bool(value["preferred"]),
        ),
        reverse=True,
    )
    return hypotheses


def _immediate_ball_value(
    ball: dict[str, Any],
    living_enemy_count: int,
    hp_ratio: float,
) -> tuple[float, float]:
    status = _as_dict(ball.get("status"))
    attack = float(status.get("attack", 0))
    defense = float(status.get("defense", 0))
    mass = float(status.get("mass", 0))
    restitution = float(status.get("restitution", 0))
    immediate = (
        attack * 12.0
        + defense * 7.0
        + max(0.0, mass - 1.0) * 2.0
        + max(0.0, restitution) * 5.0
    )
    if bool(status.get("pierce", False)) and living_enemy_count > 1:
        immediate += 9.0
    if bool(status.get("anchor", False)):
        immediate += 7.0
    chain_radius = max(0.0, float(status.get("chainImpactRadius", 0.0)))
    if chain_radius > 0.0 and living_enemy_count > 1:
        immediate += min(16.0, chain_radius * 0.8)
    if bool(status.get("refractAfterPierce", False)) and living_enemy_count > 1:
        immediate += 10.0
    shield_per_stack = max(0.0, float(status.get("stopShieldPerStack", 0.0)))
    shield_capacity = max(0.0, float(status.get("stopShieldCapacity", 0.0)))
    shield = min(shield_capacity, shield_per_stack * 5.0)
    immediate += shield * 2.0
    survival = 0.0
    if hp_ratio < 0.5:
        urgency = (0.5 - hp_ratio) / 0.5
        survival = defense * 12.0 * urgency
        if bool(status.get("anchor", False)):
            survival += 12.0 * urgency
        survival += shield * 5.0 * urgency
    return immediate, survival


def _role_data(definition_id: str) -> dict[str, tuple[str, ...]]:
    return BALL_ROLES.get(
        definition_id,
        {"roles": ("Support",), "supports": ()},
    )


def _role_composition(
    state: dict[str, Any], profile_id: str,
) -> dict[str, Any]:
    resource = PROFILE_RESOURCE.get(profile_id, profile_id)
    generators: list[str] = []
    finishers: list[str] = []
    supports: list[str] = []
    consumers: list[str] = []
    setup_generators: list[str] = []
    for ball in _as_list(state.get("deck_balls")):
        if not isinstance(ball, dict):
            continue
        definition_id = str(ball.get("definition_id", ""))
        if definition_id in SETUP_GENERATORS.get(profile_id, ()):
            setup_generators.append(definition_id)
        data = _role_data(definition_id)
        roles = set(data.get("roles", ()))
        if resource in data.get("generates", ()):
            generators.append(definition_id)
        if "Finisher" in roles and resource in data.get("consumes", ()):
            finishers.append(definition_id)
        if resource in data.get("consumes", ()):
            consumers.append(definition_id)
        if (
            "Support" in roles
            and (
                resource in data.get("supports", ())
                or resource in data.get("generates", ())
                or resource in data.get("consumes", ())
            )
        ):
            supports.append(definition_id)
    return {
        "resource": resource,
        "Generator": generators,
        "Finisher": finishers,
        "Support": supports,
        "Consumer": consumers,
        "SetupGenerator": setup_generators,
        "counts": {
            "Generator": len(generators),
            "Finisher": len(finishers),
            "Support": len(supports),
            "Consumer": len(consumers),
            "SetupGenerator": len(setup_generators),
        },
    }


def role_composition_snapshot(
    state: dict[str, Any], profile_id: str,
) -> dict[str, Any]:
    return _role_composition(state, profile_id)


def _dynamic_role_adjustment(
    definition_id: str,
    profile_id: str,
    composition: dict[str, Any],
    needs_resource_finisher: bool = False,
) -> tuple[float, float, list[str]]:
    """Return missing-role bonus, duplicate-generator penalty and role labels."""
    data = _role_data(definition_id)
    resource = PROFILE_RESOURCE.get(profile_id, profile_id)
    roles = list(data.get("roles", ()))
    generates_target = resource in data.get("generates", ())
    finishes_target = (
        "Finisher" in roles and resource in data.get("consumes", ())
    )
    supports_target = (
        "Support" in roles and (
            resource in data.get("supports", ())
            or generates_target
            or resource in data.get("consumes", ())
        )
    )
    counts = _as_dict(composition.get("counts"))
    generator_count = int(counts.get("Generator", 0))
    finisher_count = int(counts.get("Finisher", 0))
    consumer_count = int(counts.get("Consumer", finisher_count))
    support_count = int(counts.get("Support", 0))
    setup_count = int(counts.get("SetupGenerator", 0))
    bonus = 0.0
    penalty = 0.0

    # Standard は攻撃の安定性を重視するプロファイルとして維持し、
    # 通常球が専門資源を生成するとみなさない。
    if profile_id == "standard":
        if definition_id == "player_standard":
            bonus = 55.0 if support_count == 0 else 0.0
        return bonus, penalty, roles

    if generator_count == 0:
        if generates_target:
            bonus += 115.0
        elif finishes_target:
            bonus += 42.0
        elif supports_target:
            bonus += 32.0
    else:
        # 基本的な消費役で最小限の資源循環を成立させても、要求された
        # 攻撃用フィニッシャーがビルドに欠けている場合はある。
        if (consumer_count == 0 or needs_resource_finisher) and finishes_target:
            bonus += 92.0
        if support_count == 0 and supports_target:
            bonus += 68.0 if finisher_count > 0 else 50.0
        if generates_target:
            penalty = 30.0
            # 生成役 1 つだけでは、消費量の多い消費役 2 つを支えられない。
            if finisher_count > generator_count:
                penalty = 0.0
                bonus += 45.0
        if consumer_count > 0 and setup_count == 0 and definition_id in SETUP_GENERATORS.get(profile_id, ()):
            bonus += 80.0
    return bonus, penalty, roles


def evaluate_ball_choices(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
    source: str = "offered_balls",
) -> dict[str, Any]:
    hypotheses = evaluate_build_hypotheses(
        state,
        profiles,
        preferred_profile_id,
    )
    preferred_build_id = (
        preferred_profile_id
        if preferred_profile_id in profiles
        else (str(hypotheses[0]["id"]) if hypotheses else "")
    )
    preferred_profile = profiles.get(preferred_build_id, {})
    preferred_hypothesis = next(
        (
            hypothesis
            for hypothesis in hypotheses
            if hypothesis["id"] == preferred_build_id
        ),
        hypotheses[0] if hypotheses else {},
    )
    progress = build_progress_snapshot(
        state,
        profiles,
        preferred_build_id,
    )
    preferred_priorities = [
        str(value)
        for value in _as_list(preferred_profile.get("new_ball_priority"))
    ]
    core_parts, support_parts = _build_parts(preferred_profile)
    target_parts = set(core_parts) | set(support_parts)
    missing_core = set(progress["missing_core_parts"])
    missing_support = set(progress["missing_support_parts"])
    build_complete = bool(progress["goal_completion"])
    preferred_commitment = float(
        preferred_hypothesis.get("commitment", 0.1)
    )
    hp_ratio, _, _, _ = _player_status(state)
    living_enemy_count = sum(
        not bool(enemy.get("defeated", False))
        and not bool(enemy.get("pocketed", False))
        for enemy in _as_list(state.get("enemies"))
        if isinstance(enemy, dict)
    )
    counts = _ball_counts(state)
    role_composition = _role_composition(state, preferred_build_id)
    choices: list[dict[str, Any]] = []

    for ball in _as_list(state.get(source)):
        if not isinstance(ball, dict):
            continue
        definition_id = str(ball.get("definition_id", ""))
        immediate, survival = _immediate_ball_value(
            ball,
            living_enemy_count,
            hp_ratio,
        )
        metadata = BALL_METADATA.get(definition_id, {})
        standalone = float(metadata.get("standalone_value", 6.0))
        flexibility_count = sum(
            _priority_rank(
                definition_id,
                [
                    str(value)
                    for value in _as_list(
                        profiles.get(str(hypothesis["id"]), {}).get(
                            "new_ball_priority"
                        )
                    )
                ],
            ) <= 1
            for hypothesis in hypotheses
        )
        preferred_fit = _priority_fit(
            definition_id,
            preferred_priorities,
        )
        synergy = preferred_fit * (
            16.0 + preferred_commitment * 20.0
        )
        if build_complete:
            synergy *= 0.55
        key_part = 0.0
        support_part = 0.0
        future_synergy = 0.0
        needed_functional_part = _fills_missing_functional_role(definition_id, progress)
        needed_resource_finisher = _fills_missing_resource_finisher(definition_id, progress)
        needed_core_part = needed_functional_part or needed_resource_finisher
        needed_setup_part = _fills_missing_setup_role(definition_id, progress)
        if needed_core_part:
            key_part = 140.0 + (
                1.0 - float(progress["functional_completion_rate"])
            ) * 30.0
            future_synergy = 28.0
        elif needed_setup_part or definition_id in missing_support:
            support_part = 52.0
            future_synergy = 18.0

        preferred_bonus = 0.0
        if definition_id in target_parts:
            preferred_bonus = 18.0 if not build_complete else 4.0

        definition_weights = _as_dict(
            preferred_profile.get("ball_score_weights")
        )
        raw_definition_bonus = float(
            _as_dict(definition_weights.get("definition_bonus")).get(
                definition_id,
                0.0,
            )
        )
        if needed_core_part:
            definition_scale = 0.22
        elif needed_setup_part or definition_id in missing_support:
            definition_scale = 0.14
        elif definition_id in target_parts and not build_complete:
            definition_scale = 0.08
        elif definition_id in target_parts:
            definition_scale = 0.04
        else:
            definition_scale = 0.0
        definition_bonus = raw_definition_bonus * definition_scale

        alternative_synergy = 0.0
        alternative_build_id = ""
        for hypothesis in hypotheses:
            profile_id = str(hypothesis["id"])
            if profile_id == preferred_build_id:
                continue
            profile = profiles.get(profile_id, {})
            priorities = [
                str(value)
                for value in _as_list(profile.get("new_ball_priority"))
            ]
            fit = _priority_fit(definition_id, priorities)
            candidate_alternative = fit * (
                8.0 + float(hypothesis["commitment"]) * 12.0
            )
            if candidate_alternative > alternative_synergy:
                alternative_synergy = candidate_alternative
                alternative_build_id = profile_id
        alternative_cap = 32.0 if build_complete else 10.0
        alternative_synergy = min(alternative_synergy, alternative_cap)

        flexibility = min(5.0, flexibility_count * 2.5)
        if not build_complete and definition_id not in target_parts:
            flexibility *= 0.5
        generic_factor = 1.35 if build_complete else 0.75
        generic_value = standalone * (
            1.0 - min(preferred_commitment, 0.75)
        ) * generic_factor
        if not build_complete and definition_id not in target_parts:
            generic_value *= 0.55
        same_count = counts.get(definition_id, 0)
        redundancy = max(0, same_count - 2) * 9.0
        missing_role_bonus, duplicate_generator_penalty, roles = (
            _dynamic_role_adjustment(
                definition_id,
                preferred_build_id,
                role_composition,
                needs_resource_finisher=needed_resource_finisher,
            )
        )
        if needed_resource_finisher:
            # カテゴリ共通の資源生成を理由に、不足している攻撃の
            # 成果をもたらす球を、余分な準備球と判定しない。
            duplicate_generator_penalty = 0.0
        total = (
            immediate
            + survival
            + generic_value
            + flexibility
            + synergy
            + key_part
            + support_part
            + future_synergy
            + preferred_bonus
            + definition_bonus
            + alternative_synergy
            + missing_role_bonus
            - redundancy
            - duplicate_generator_penalty
        )
        chosen_build_id = (
            preferred_build_id
            if definition_id in target_parts or synergy >= alternative_synergy
            else alternative_build_id or preferred_build_id
        )
        choice = {
                "index": int(ball.get("index", -1)),
                "instance_id": ball.get("instance_id", 0),
                "definition_id": definition_id,
                "score": round(total, 3),
                "chosen_build_id": chosen_build_id,
                "construction_phase": progress["phase"],
                "build_completion": progress["completion_rate"],
                "functional_completion": progress["functional_completion"],
                "fills_missing_functional_role": needed_functional_part,
                "fills_missing_setup_role": needed_setup_part,
                "fills_missing_resource_finisher": needed_resource_finisher,
                "goal_completion": progress["goal_completion"],
                "missing_resource_finishers": progress["missing_resource_finishers"],
                "missing_key_parts": progress["missing_key_parts"],
                "roles": roles,
                "role_composition": role_composition["counts"],
                "breakdown": {
                    "immediate_power": round(immediate, 3),
                    "survival": round(survival, 3),
                    "generic_early_value": round(generic_value, 3),
                    "flexibility": round(flexibility, 3),
                    "synergy": round(synergy, 3),
                    "key_part": round(key_part, 3),
                    "support_part": round(support_part, 3),
                    "future_synergy": round(future_synergy, 3),
                    "preferred_build": round(preferred_bonus, 3),
                    "definition_bonus": round(definition_bonus, 3),
                    "alternative_synergy": round(alternative_synergy, 3),
                    "missing_role_bonus": round(missing_role_bonus, 3),
                    "duplicate_generator_penalty": round(
                        -duplicate_generator_penalty, 3
                    ),
                    "redundancy": round(-redundancy, 3),
                },
            }
        if "offer_index" in ball:
            choice["offer_index"] = int(ball.get("offer_index", -1))
        if "catalog_index" in ball:
            choice["catalog_index"] = int(ball.get("catalog_index", -1))
        choices.append(choice)

    choices.sort(key=lambda value: float(value["score"]), reverse=True)
    return {
        "source": source,
        "preferred_build_id": preferred_build_id,
        "build_progress": progress,
        "role_composition": role_composition,
        "recommended": choices[0] if choices else None,
        "choices": choices,
    }


def _event_ball_upgrade_recovery(ball: dict[str, Any]) -> dict[str, Any] | None:
    """Report native per-contact recovery; never infer missing rules from levels."""
    definition = str(ball.get("definition_id", ""))
    if definition not in {"player_healing", "player_vampire"}:
        return None
    healing_only = definition == "player_healing"
    result = {
        "available": False,
        "source": "native_current_and_next_upgrade_recovery",
        "gain_scope": "hp_per_valid_contact_not_predicted_encounter_total",
        "one_shot_per_battle": healing_only,
        "max_shots_per_battle": 1 if healing_only else None,
        "damage_replaced_by_healing": healing_only,
        "reason": "missing_next_upgrade_recovery",
        "legacy_score_fallback": True,
    }
    next_recovery = ball.get("next_upgrade_recovery")
    if not isinstance(next_recovery, dict):
        return result
    fields = ("direct_contact_heal", "enemy_contact_heal")
    for values in (ball, next_recovery):
        if any(isinstance(values.get(key), bool)
               or not isinstance(values.get(key), (int, float))
               or not math.isfinite(float(values[key]))
               or float(values[key]) < 0. for key in fields):
            result["reason"] = "missing_or_invalid_native_recovery"
            return result
    before = {key: float(ball[key]) for key in fields}
    after = {key: float(next_recovery[key]) for key in fields}
    gains = {key: max(0., after[key] - before[key]) for key in fields}
    # Same normal-HP recovery coefficients as shared ShotRecoveryEvaluation.h.
    # A single valid contact is valued, without guessing contacts/turns per run.
    weight = 4. if healing_only else 2.
    result.update(available=True, reason="native_recovery_delta",
                  legacy_score_fallback=False, before=before, after=after,
                  gains=gains, contact_value_weight=weight,
                  permanent_effect_value=round(sum(gains.values()) * weight, 3))
    return result


def upgrade_effect_snapshot(ball: dict[str, Any]) -> dict[str, Any]:
    """Value actual next-level changes; acquisition bonuses do not apply twice."""
    current = _as_dict(ball.get("status"))
    next_status = ball.get("next_upgrade")
    if not isinstance(next_status, dict):
        fallback = {"source": "legacy_missing_next_upgrade", "attack_gain": 0.0,
                    "improved_fields": [], "deltas": {},
                    "effect_value": float(24 - min(2, int(ball.get("upgrade_level", 0))) * 4)}
        recovery = _event_ball_upgrade_recovery({**ball, "next_upgrade_recovery": None})
        if recovery is not None:
            recovery["reason"] = "missing_next_upgrade_status"
            fallback["recovery_upgrade"] = recovery
        return fallback
    weights = {
        "attack": 12., "impactAttack": 5., "defense": 7., "shotShield": 3.,
        "enemyCollisionShield": 4., "knockbackTransfer": 10.,
        "pierceMaxUses": 8., "pierceSpeedRetention": 12.,
        "pierceFinisherBaseBonus": 8., "pierceFinisherMultiTargetBonus": 12.,
        "eventStackGenerationBonus": 6., "chainImpactRadius": 1.,
        "heavyFinisherDamagePerCollision": 10., "heavyEnemyCollisionMultiplier": 8.,
        "cushionStackGenerateAmount": 5., "cushionReflectionLimit": 2.,
        "cushionConsumptionLimit": 3., "cushionBounceAttackBonus": 5.,
        "cushionChargeSpeedMultiplier": 3., "reflectionSetupAmount": 5.,
        "pinballSpeedRetention": 8., "stopShieldPerStack": 5., "stopShieldCapacity": 1.,
        "anchorEnemyStackGenerate": 6., "anchorFinisherDamagePerStack": 8.,
        "anchorFinisherAoeRadius": 1., "nextAnchorGrantBonus": 4.,
        "lightweightKnockbackMultiplier": 5., "lightweightSpeedLossReduction": 4.,
        "restitution": 4.,
    }
    deltas = {}
    value = 0.
    for key, weight in weights.items():
        before, after = current.get(key, 0), next_status.get(key, current.get(key, 0))
        if isinstance(before, (int, float)) and isinstance(after, (int, float)):
            delta = max(0., float(after) - float(before))
            if delta:
                deltas[key] = round(delta, 5)
                value += delta * weight
    for key, weight in {"anchorFinisherAoeThreshold": 12., "anchorPlayerStacksPerBonus": 3.,
                        "pinballCollisionsPerStage": 6., "heavySetupStackConsume": 6.,
                        "ricochetStackConsume": 6.}.items():
        before, after = float(current.get(key, 0)), float(next_status.get(key, current.get(key, 0)))
        if before > 0 and 0 < after < before:
            deltas[key] = round(after - before, 5)
            value += (before - after) * weight
    if str(ball.get("definition_id", "")) in {"player_heavy", "player_chain_impact"}:
        mass_gain = max(0., float(next_status.get("mass", current.get("mass", 1))) - float(current.get("mass", 1)))
        if mass_gain:
            deltas["mass"] = round(mass_gain, 5)
            value += mass_gain * 2.
    snapshot = {"source": "next_upgrade_delta", "attack_gain": deltas.get("attack", 0.),
                "improved_fields": list(deltas), "deltas": deltas, "effect_value": round(value, 3)}
    recovery = _event_ball_upgrade_recovery(ball)
    if recovery is not None:
        snapshot["recovery_upgrade"] = recovery
        if recovery["available"]:
            non_recovery_value = value
            snapshot["stat_deltas_scope"] = "raw_player_ball_status_changes_not_enemy_damage_output"
            snapshot["damage_stat_gains"] = {
                key: 0. if recovery["damage_replaced_by_healing"] else deltas.get(key, 0.)
                for key in ("attack", "impactAttack")
            }
            if recovery["damage_replaced_by_healing"]:
                # Healing uses attack/impactAttack as recovery amounts. Their
                # raw stat changes must not also be valued as enemy HP damage.
                non_recovery_value -= deltas.get("attack", 0.) * weights["attack"]
                non_recovery_value -= deltas.get("impactAttack", 0.) * weights["impactAttack"]
                snapshot["attack_gain"] = 0.
            snapshot["non_recovery_effect_value"] = round(non_recovery_value, 3)
            snapshot["recovery_effect_value"] = recovery["permanent_effect_value"]
            snapshot["effect_value"] = round(non_recovery_value + recovery["permanent_effect_value"], 3)
    return snapshot


def evaluate_upgrade_choices(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
    *, candidates: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    upgrade_state = dict(state)
    upgrade_state["upgrade_candidates"] = [
        ball
        for ball in (_as_list(state.get("deck_balls")) if candidates is None else candidates)
        if isinstance(ball, dict) and bool(ball.get("can_upgrade", False))
    ]
    result = evaluate_ball_choices(
        upgrade_state,
        profiles,
        preferred_profile_id,
        source="upgrade_candidates",
    )
    for choice in result["choices"]:
        ball = next(ball for ball in upgrade_state["upgrade_candidates"]
                    if ball.get("instance_id") == choice.get("instance_id"))
        effect = upgrade_effect_snapshot(ball)
        profile_id = str(result["preferred_build_id"])
        target_ids = {part for group in FUNCTIONAL_PART_GROUPS.get(profile_id, {}).values() for part in group}
        in_flow = str(ball.get("definition_id", "")) in target_ids
        affinity = 1.25 if in_flow else 1.
        reference = max(0., float(choice["score"])) * .05
        choice["acquisition_score_reference"] = choice["score"]
        choice["upgrade_effect"] = effect
        choice["breakdown"] = {key: 0. for key in choice["breakdown"]}
        choice["breakdown"].update(current_ball_reference=round(reference, 3),
            upgrade_gain=round(float(effect["effect_value"]) * affinity, 3),
            build_flow=8. if in_flow else 0.)
        recovery = effect.get("recovery_upgrade")
        if isinstance(recovery, dict) and recovery.get("available"):
            hp_ratio, current_hp, maximum_hp, _ = _player_status(state)
            # Upgrade value persists across encounters, including when a healing
            # ball was already fired. Only current-encounter urgency is limited.
            current_battle_used = bool(recovery["one_shot_per_battle"]
                and ball.get("used_this_battle", False)
                and state.get("scene") == "battle"
                and not state.get("clear_reward_active", False)
                and state.get("game_state") not in {"clear", "result"})
            urgency = 0. if current_battle_used else _clamp(1. - hp_ratio, 0., 1.) * .5
            permanent = float(recovery["permanent_effect_value"]) * affinity
            choice["breakdown"].update(
                upgrade_gain=round(float(effect["non_recovery_effect_value"]) * affinity, 3),
                permanent_recovery_gain=round(permanent, 3),
                recovery_urgency_gain=round(permanent * urgency, 3))
            recovery["valuation_context"] = {
                "hp_before": current_hp, "max_hp": maximum_hp,
                "missing_hp": max(0, maximum_hp - current_hp),
                "current_battle_used": current_battle_used,
                "permanent_value_retained": True,
                "urgency_extra_factor": round(urgency, 4),
                "scope": "permanent_upgrade_with_bounded_current_hp_urgency",
            }
        choice["score"] = round(sum(choice["breakdown"].values()), 3)
    result["choices"].sort(
        key=lambda value: float(value["score"]), reverse=True
    )
    result["recommended"] = (
        result["choices"][0] if result["choices"] else None
    )
    result["source"] = "upgrade_candidates"
    return result


def evaluate_relic_choices(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
) -> dict[str, Any]:
    hypotheses = evaluate_build_hypotheses(
        state,
        profiles,
        preferred_profile_id,
    )
    preferred_build_id = (
        preferred_profile_id
        if preferred_profile_id in profiles
        else (str(hypotheses[0]["id"]) if hypotheses else "")
    )
    progress = build_progress_snapshot(
        state,
        profiles,
        preferred_build_id,
    )
    preferred_hypothesis = next(
        (
            hypothesis
            for hypothesis in hypotheses
            if str(hypothesis["id"]) == preferred_build_id
        ),
        hypotheses[0] if hypotheses else {},
    )
    preferred_commitment = float(
        preferred_hypothesis.get("commitment", 0.1)
    )
    build_complete = bool(progress["functional_completion"])
    hp_ratio, _, _, _ = _player_status(state)
    player = _as_dict(state.get("player"))
    money = max(0, int(player.get("money", 0)))
    actions = set(state.get("available_actions", []))
    if "choose_relic" in actions:
        selection_context = "midboss_reward"
    elif state.get("scene") == "shop":
        selection_context = "shop"
    else:
        selection_context = "catalog"
    choices: list[dict[str, Any]] = []

    for relic in _as_list(state.get("relics")):
        if (
            not isinstance(relic, dict)
            or bool(relic.get("owned", False))
        ):
            continue
        price = int(relic.get("price", 0))
        if selection_context == "midboss_reward":
            selectable = bool(relic.get("midboss_offered", False))
        elif selection_context == "shop":
            selectable = (
                "buy_relic" in actions
                and bool(relic.get("shop_offered", False))
                and price <= money
            )
        else:
            selectable = price <= money
        canonical_name = _canonical_relic_name(relic.get("name"))
        effect_context = relic_acquisition_context(
            state, canonical_name, 0 if selection_context == "midboss_reward" else price,
        )
        relevance = float(effect_context["standalone_factor"])
        standalone = RELIC_STANDALONE_VALUE.get(canonical_name, 10.0) * relevance
        survival = 0.0
        if hp_ratio < 0.5 and canonical_name in {
            "Guard Core",
            "Emergency Repair Kit",
        }:
            survival = (0.5 - hp_ratio) / 0.5 * 28.0

        preferred_policy = _as_dict(
            profiles.get(preferred_build_id, {}).get("relic_policy")
        )
        preferred_priorities = [
            _canonical_relic_name(name)
            for name in _as_list(preferred_policy.get("attack_priority"))
        ]
        preferred_fit = _priority_fit(canonical_name, preferred_priorities)
        preferred_synergy = preferred_fit * (
            14.0 + preferred_commitment * 24.0
        )
        missing_preferred_relics = [
            name
            for name in CORE_RELICS.get(preferred_build_id, ())
            if name not in _owned_relic_names(state)
        ]
        key_part = (
            46.0 if canonical_name in missing_preferred_relics else 0.0
        )
        preferred_bonus = (
            10.0
            if canonical_name in CORE_RELICS.get(preferred_build_id, ())
            else 0.0
        )
        alternative_synergy = 0.0
        alternative_build_id = ""
        for hypothesis in hypotheses:
            profile_id = str(hypothesis["id"])
            if profile_id == preferred_build_id:
                continue
            profile = profiles.get(profile_id, {})
            policy = _as_dict(profile.get("relic_policy"))
            priority_names = [
                _canonical_relic_name(name)
                for name in _as_list(policy.get("attack_priority"))
            ]
            fit = _priority_fit(canonical_name, priority_names)
            synergy = fit * (
                8.0 + float(hypothesis["commitment"]) * 14.0
            )
            if canonical_name in CORE_RELICS.get(profile_id, ()):
                synergy += 12.0
            if synergy > alternative_synergy:
                alternative_synergy = synergy
                alternative_build_id = profile_id
        alternative_synergy = min(
            alternative_synergy,
            28.0 if build_complete else 8.0,
        )
        # 軸のラベルだけを理由に、通常球専用レリックをフィニッシャーへ適用しない。
        preferred_synergy *= relevance
        key_part *= relevance
        preferred_bonus *= relevance
        alternative_synergy *= relevance
        survival *= relevance
        build_value = (
            preferred_synergy
            + key_part
            + preferred_bonus
            + alternative_synergy
        )

        price_penalty = (
            0.0 if selection_context == "midboss_reward"
            else max(0, price - money // 2) * 0.3
        )
        total = standalone + survival + build_value - price_penalty
        chosen_build_id = (
            preferred_build_id
            if (
                canonical_name in CORE_RELICS.get(preferred_build_id, ())
                or preferred_synergy >= alternative_synergy
            )
            else alternative_build_id or preferred_build_id
        )
        choices.append(
            {
                "index": int(relic.get("index", -1)),
                "name": str(relic.get("name", "")),
                "canonical_name": canonical_name,
                "price": 0 if selection_context == "midboss_reward" else max(0, price),
                "score": round(total, 3),
                "selectable": selectable,
                "effect_context": effect_context,
                "currently_useful": bool(effect_context["applicable"]) and total > 0.0,
                "chosen_build_id": chosen_build_id,
                "construction_phase": progress["phase"],
                "build_completion": progress["completion_rate"],
                "missing_key_parts": [
                    *progress["missing_key_parts"],
                    *missing_preferred_relics,
                ],
                "breakdown": {
                    "standalone_value": round(standalone, 3),
                    "survival": round(survival, 3),
                    "preferred_synergy": round(preferred_synergy, 3),
                    "key_part": round(key_part, 3),
                    "preferred_build": round(preferred_bonus, 3),
                    "alternative_synergy": round(
                        alternative_synergy,
                        3,
                    ),
                    "synergy_and_key_part": round(build_value, 3),
                    "price_pressure": round(-price_penalty, 3),
                },
            }
        )

    choices.sort(key=lambda value: float(value["score"]), reverse=True)
    offered_choices = [choice for choice in choices if choice["selectable"]]
    return {
        "selection_context": selection_context,
        "preferred_build_id": preferred_build_id,
        "build_progress": progress,
        "recommended": offered_choices[0] if offered_choices else None,
        "choices": offered_choices,
        "offered_choices": offered_choices,
        "global_evaluation": choices,
    }


def evaluate_risk_tradeoff(
    state: dict[str, Any],
    benefit_score: float,
    hp_cost: int = 0,
    enemy_strength_increase: float = 0.0,
    floors_to_recovery: int = 1,
) -> dict[str, Any]:
    """将来のビルド利益を、HP消費と敵強化のリスクに対して評価する。"""
    hp_ratio, current_hp, maximum_hp, _ = _player_status(state)
    projected_hp = max(0, current_hp - max(0, hp_cost))
    projected_ratio = projected_hp / maximum_hp
    recovery_distance = max(0, floors_to_recovery)
    minimum_survival_ratio = _clamp(
        0.20 + recovery_distance * 0.04,
        0.20,
        0.40,
    )
    hp_penalty = max(0, hp_cost) / maximum_hp * 100.0
    enemy_penalty = max(0.0, enemy_strength_increase) * 24.0
    low_hp_penalty = (
        max(0.0, 0.45 - projected_ratio) * 70.0
    )
    risk_penalty = hp_penalty + enemy_penalty + low_hp_penalty
    net_value = float(benefit_score) - risk_penalty
    survival_floor_met = projected_ratio >= minimum_survival_ratio
    accept = survival_floor_met and net_value > 0.0
    return {
        "accept": accept,
        "benefit_score": round(float(benefit_score), 3),
        "risk_penalty": round(risk_penalty, 3),
        "net_value": round(net_value, 3),
        "current_hp_ratio": round(hp_ratio, 4),
        "projected_hp_ratio": round(projected_ratio, 4),
        "minimum_survival_ratio": round(minimum_survival_ratio, 4),
        "survival_floor_met": survival_floor_met,
        "breakdown": {
            "hp_cost": round(-hp_penalty, 3),
            "enemy_strength": round(-enemy_penalty, 3),
            "low_hp_exposure": round(-low_hp_penalty, 3),
        },
    }


def evaluate_clear_reward(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
) -> dict[str, Any]:
    player = _as_dict(state.get("player"))
    money = max(0, int(player.get("money", 0)))
    reward_rule = _as_dict(state.get("clear_reward_rule"))
    bonus_chosen = bool(reward_rule.get("bonus_chosen", False))
    new_ball_available = (not bool(reward_rule.get("new_ball_acquired", False))
                          and reward_rule.get("new_ball_available", True) is not False)
    budget_profile_id = preferred_profile_id if preferred_profile_id in profiles else (
        str(evaluate_build_hypotheses(state, profiles)[0]["id"]) if profiles else preferred_profile_id)
    future_role_budget = _future_role_budget(state, profiles, budget_profile_id)
    budget_progress = build_progress_snapshot(state, profiles, budget_profile_id)
    new_ball_source = (
        "clear_reward_ball_offers"
        if "clear_reward_ball_offers" in state
        else "catalog_balls"
    )
    reward_offer_state = dict(state)
    # 報酬球には有料の提示候補もある。採点前に購入可否を絞り込み、取得できない
    # 中核部品が、得点は低くても購入可能な候補を隠さないようにする。
    reward_offer_state[new_ball_source] = [
        ball for ball in _as_list(state.get(new_ball_source))
        if isinstance(ball, dict)
        and new_ball_available
        and ball.get("affordable", True) is not False
        and money >= max(0, int(ball.get("price", 0)))
        and (
            _fills_missing_core_role(str(ball.get('definition_id', '')),
                budget_progress)
            or _fills_missing_setup_role(str(ball.get('definition_id', '')),
                budget_progress)
            or money - max(0, int(ball.get('price', 0))) >= future_role_budget['reserved_money']
        )
    ]
    catalog = evaluate_ball_choices(
        reward_offer_state,
        profiles,
        preferred_profile_id,
        source=new_ball_source,
    )
    _apply_acquisition_preparation(reward_offer_state, profiles, budget_profile_id, catalog, new_ball_source)
    affordable_upgrade_balls: list[dict[str, Any]] = []
    for ball in ([] if bonus_chosen else _as_list(state.get("deck_balls"))):
        if not isinstance(ball, dict) or not bool(ball.get("can_upgrade", False)):
            continue
        level = int(ball.get("upgrade_level", 0))
        default_cost = 15 if level == 0 else 30 if level == 1 else -1
        raw_cost = ball.get("clear_reward_upgrade_cost", default_cost)
        upgrade_cost = int(raw_cost) if raw_cost is not None else -1
        if upgrade_cost < 0 or money - upgrade_cost < future_role_budget["reserved_money"]:
            continue
        candidate = dict(ball)
        candidate["clear_reward_upgrade_cost"] = upgrade_cost
        affordable_upgrade_balls.append(candidate)
    upgrades = evaluate_upgrade_choices(
        state,
        profiles,
        preferred_profile_id,
        candidates=affordable_upgrade_balls,
    )
    upgrade_prices = {ball.get("instance_id"): int(ball["clear_reward_upgrade_cost"])
                      for ball in affordable_upgrade_balls}
    for choice in upgrades["choices"]:
        choice["score_after_price"] = round(float(choice["score"])
            - upgrade_prices[choice["instance_id"]] * .6, 3)
    upgrades["choices"].sort(key=lambda choice: choice["score_after_price"], reverse=True)
    upgrades["recommended"] = upgrades["choices"][0] if upgrades["choices"] else None
    active_build = (
        preferred_profile_id
        if preferred_profile_id in profiles
        else str(catalog.get("preferred_build_id", preferred_profile_id))
    )
    active_profile = profiles.get(str(active_build), {})
    progress = build_progress_snapshot(
        state,
        profiles,
        str(active_build),
    )
    policy = _as_dict(active_profile.get("stage_choice_policy"))
    target_deck_size = max(1, int(policy.get("target_deck_size", 8)))
    deck_size = len(_as_list(state.get("deck_balls")))

    options: list[dict[str, Any]] = []
    if catalog["recommended"] is not None:
        selected_ball = catalog["recommended"]
        selected_offer = next((ball for ball in reward_offer_state[new_ball_source]
            if ball.get("index") == selected_ball.get("index")), {})
        selected_price = max(0, int(selected_offer.get("price", reward_rule.get("new_ball_price", 0))))
        # After a bonus, compare buying against keeping the Money; the claimed
        # bonus is no longer an alternative that can be selected again.
        remaining_purchase_cost = selected_price * .6 if bonus_chosen else 0.
        selected_definition = str(selected_ball.get("definition_id", ""))
        is_missing_core = _fills_missing_core_role(selected_definition, progress)
        is_missing_support = (_fills_missing_setup_role(selected_definition, progress)
                              or selected_definition in set(progress["missing_support_parts"]))
        deck_pressure_scale = (
            0.0 if is_missing_core else 0.35 if is_missing_support else 1.0
        )
        deck_pressure = (
            max(0, deck_size - target_deck_size + 1)
            * 25.0
            * deck_pressure_scale
        )
        new_ball_priority = _reward_priority_bonus(
            active_profile,
            "new_ball",
        )
        if is_missing_core:
            reason = "missing_core_part"
        elif is_missing_support:
            reason = "missing_support_part"
        else:
            reason = "build_fit_with_deck_pressure"
        options.append(
            {
                "reward": "new_ball",
                "score": round(
                    float(selected_ball["score"])
                    - deck_pressure
                    + new_ball_priority
                    - remaining_purchase_cost,
                    3,
                ),
                "price": selected_price,
                "offer_index": int(
                    selected_ball.get("offer_index", -1)
                ),
                "catalog_index": int(
                    selected_ball.get(
                        "catalog_index",
                        selected_ball["index"],
                    )
                ),
                "instance_id": 0,
                "definition_id": selected_definition,
                "chosen_build_id": str(active_build),
                "reason": reason,
                "breakdown": {
                    "ball_score": round(float(selected_ball["score"]), 3),
                    "deck_pressure": round(-deck_pressure, 3),
                    "reward_priority": round(new_ball_priority, 3),
                    "remaining_purchase_cost": round(-remaining_purchase_cost, 3),
                },
            }
        )
    if upgrades["recommended"] is not None:
        upgrade_instance_id = upgrades["recommended"]["instance_id"]
        upgrade_cost = next(
            int(ball["clear_reward_upgrade_cost"])
            for ball in affordable_upgrade_balls
            if ball.get("instance_id") == upgrade_instance_id
        )
        upgrade_priority = _reward_priority_bonus(
            active_profile,
            "upgrade_ball",
        )
        options.append(
            {
                "reward": "upgrade_ball",
                "score": round(
                    float(upgrades["recommended"]["score"])
                    + 8.0
                    - float(upgrade_cost) * 0.6
                    + upgrade_priority,
                    3,
                ),
                "catalog_index": -1,
                "instance_id": upgrade_instance_id,
                "upgrade_cost": upgrade_cost,
                "chosen_build_id": upgrades["recommended"][
                    "chosen_build_id"
                ],
                "reason": "paid_upgrade_without_deck_growth",
                "breakdown": {
                    "ball_score": round(
                        float(upgrades["recommended"]["score"]),
                        3,
                    ),
                    "upgrade_value": 8.0,
                    "upgrade_cost": round(-float(upgrade_cost) * 0.6, 3),
                    "reward_priority": round(upgrade_priority, 3),
                },
            }
        )
    money_value = 26.0 + (18.0 if money < 20 else 0.0)
    if deck_size >= target_deck_size:
        money_value += 12.0
    money_priority = _reward_priority_bonus(active_profile, "extra_money")
    money_value += money_priority
    if not bonus_chosen:
        options.append(
            {
                "reward": "extra_money",
                "score": round(money_value, 3),
                "catalog_index": -1,
                "instance_id": 0,
                "chosen_build_id": str(active_build),
                "reason": "flexible_future_value",
                "breakdown": {
                    "base_and_economy": round(money_value - money_priority, 3),
                    "reward_priority": round(money_priority, 3),
                },
            }
        )
    options.sort(key=lambda value: float(value["score"]), reverse=True)
    recommended = options[0] if options and (not bonus_chosen or float(options[0]["score"]) > 0) else None
    return {
        "recommended": recommended,
        "bonus_chosen": bonus_chosen,
        "new_ball_available": new_ball_available,
        "next_action": "choose_reward" if recommended else "continue_after_reward" if bonus_chosen else None,
        "skip_reason": "no_valuable_remaining_new_ball" if bonus_chosen and recommended is None else "",
        "options": options,
        "preferred_build_id": str(active_build),
        "construction_phase": progress["phase"],
        "build_progress": progress,
        "new_ball_choices": catalog["choices"],
        "upgrade_choices": upgrades["choices"],
        "target_deck_size": target_deck_size,
        "current_deck_size": deck_size,
        "future_role_budget": future_role_budget,
    }


def evaluate_shop_ball_removal(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
) -> dict[str, Any]:
    """Evaluate one explainable MCP-only deck compression at a shop."""
    profile_id = (
        preferred_profile_id
        if preferred_profile_id in profiles
        else str(evaluate_build_hypotheses(state, profiles)[0]["id"]) if profiles else preferred_profile_id
    )
    profile = profiles.get(profile_id, {})
    resource = PROFILE_RESOURCE.get(profile_id, profile_id)
    deck = [
        ball for ball in _as_list(state.get("deck_balls"))
        if isinstance(ball, dict)
    ]
    deck_before = [
        {
            "definition_id": str(ball.get("definition_id", "")),
            "instance_id": ball.get("instance_id", 0),
            "upgrade_level": int(ball.get("upgrade_level", 0)),
        }
        for ball in deck
    ]
    money = max(0, int(_as_dict(state.get("player")).get("money", 0)))
    removal_cost = 15
    minimum_deck_size = 5
    core_parts, support_parts = _build_parts(profile)
    counts = _ball_counts(state)
    composition = _role_composition(state, profile_id)
    progress = build_progress_snapshot(state, profiles, profile_id)

    desired_relics = set(CORE_RELICS.get(profile_id, ()))
    relic_policy = _as_dict(profile.get("relic_policy"))
    desired_relics.update(
        str(value)
        for key in ("attack_priority", "low_hp_priority")
        for value in _as_list(relic_policy.get(key))
    )
    future_role_budget = _future_role_budget(state, profiles, profile_id)
    # 提示済みレリックのために所持金を確保する既存処理は、モデル化済みで有用な
    # 現行効果に限って拡張する。すべてを中核レリックへ格上げするものではない。
    contextual_relics = {
        choice["canonical_name"]
        for choice in evaluate_relic_choices(state, profiles, profile_id)["offered_choices"]
        if choice["effect_context"].get("conditional_acquisition", False)
        and choice["currently_useful"]
        and money - choice["price"] >= future_role_budget["reserved_money"]
    }
    desired_relics.update(contextual_relics)
    offered_prices = [
        max(0, int(relic.get("price", 0)))
        for relic in _as_list(state.get("relics"))
        if isinstance(relic, dict)
        and bool(relic.get("shop_offered", False))
        and not bool(relic.get("owned", False))
        and _canonical_relic_name(relic.get("name")) in desired_relics
        and max(0, int(relic.get("price", 0))) <= money
    ]
    money_reserve = (min(offered_prices) if offered_prices else 0) + future_role_budget["reserved_money"]

    result: dict[str, Any] = {
        "build_profile": profile_id,
        "role_composition": composition,
        "deck_before": deck_before,
        "money_before": money,
        "removal_cost": removal_cost,
        "money_reserve": money_reserve,
        "contextual_relic_reservations": sorted(contextual_relics),
        "future_role_budget": future_role_budget,
        "candidates": [],
        "recommended": None,
        "skip_reason": "",
    }
    actions = set(_as_list(state.get("available_actions")))
    if state.get("scene") != "shop":
        result["skip_reason"] = "not_in_shop"
        return result
    if "remove_ball" not in actions:
        result["skip_reason"] = (
            "minimum_deck_size" if len(deck) <= minimum_deck_size
            else "insufficient_money_or_action_unavailable"
        )
        return result
    if len(deck) <= minimum_deck_size:
        result["skip_reason"] = "minimum_deck_size"
        return result
    if money < removal_cost + money_reserve:
        result["skip_reason"] = "money_reserved_for_relic"
        return result

    for ball in deck:
        definition_id = str(ball.get("definition_id", ""))
        instance_id = ball.get("instance_id", 0)
        level = max(0, int(ball.get("upgrade_level", 0)))
        data = _role_data(definition_id)
        roles = list(data.get("roles", ()))
        generates_target = resource in data.get("generates", ())
        consumes_target = resource in data.get("consumes", ())
        matched_requirements = [part for part in (*core_parts, *support_parts)
                                if _satisfies_owned_requirement(definition_id, part)]
        supports_target = (
            any(_satisfies_owned_requirement(definition_id, part) for part in support_parts)
            or (
                "Support" in roles
                and (generates_target or consumes_target)
            )
        )
        is_core = any(_satisfies_owned_requirement(definition_id, part) for part in core_parts)
        reasons: list[str] = []
        protected = False

        if profile_id == "standard" and _satisfies_owned_requirement(definition_id, "player_standard"):
            protected = _owned_requirement_count(counts, "player_standard") <= minimum_deck_size
            if protected:
                reasons.append("minimum_stable_attack_core")
        elif (is_core or supports_target) and (
            any(_owned_requirement_count(counts, part) <= 1 for part in matched_requirements)
            if matched_requirements else counts.get(definition_id, 0) <= 1
        ):
            protected = True
            reasons.append("last_core_or_required_support")
        if generates_target and len(composition["Generator"]) <= 1:
            protected = True
            reasons.append("last_main_or_cross_axis_generator")
        if consumes_target and len(composition["Finisher"]) <= 1:
            protected = True
            reasons.append("last_finisher_in_active_synergy")
        if definition_id in progress["resource_finisher_goals"] and counts.get(definition_id, 0) <= 1:
            protected = True
            reasons.append("last_profile_resource_finisher")

        remaining = [candidate for candidate in deck if candidate is not ball]
        if would_lose_last_guard_at_low_hp(state, remaining):
            protected = True
            reasons.append("last_guard_at_low_hp")
        remaining_attacks = [
            max(0, int(_as_dict(candidate.get("status")).get("attack", 0)))
            for candidate in remaining
        ]
        if (
            sum(attack > 0 for attack in remaining_attacks) < 3
            or sum(remaining_attacks) < minimum_deck_size
        ):
            protected = True
            reasons.append("minimum_attack_capacity")

        score = 0.0
        if definition_id == "player_standard":
            score += 70.0 if profile_id != "standard" else 48.0
            reasons.append("redundant_standard_ball")
        if not (is_core or supports_target or generates_target or consumes_target):
            score += 38.0
            reasons.append("outside_active_build_flow")
        if counts.get(definition_id, 0) > 1:
            score += 18.0
            reasons.append("duplicate_definition")
        score += 18.0 if level == 0 else -22.0 * level
        reasons.append("unupgraded_priority" if level == 0 else "upgrade_investment_preserved")
        score -= max(
            0.0,
            float(_as_dict(ball.get("status")).get("attack", 0)) * 2.0,
        )
        if protected:
            score = min(score, -100.0)

        result["candidates"].append({
            "definition_id": definition_id,
            "instance_id": instance_id,
            "upgrade_level": level,
            "roles": roles,
            "removal_score": round(score, 3),
            "protected": protected,
            "reasons": reasons,
        })

    result["candidates"].sort(
        key=lambda candidate: (
            float(candidate["removal_score"]),
            -int(candidate["upgrade_level"]),
        ),
        reverse=True,
    )
    best = result["candidates"][0] if result["candidates"] else None
    if best is None or bool(best["protected"]):
        result["skip_reason"] = "all_candidates_protected"
    elif float(best["removal_score"]) < 40.0:
        result["skip_reason"] = "removal_value_too_low"
    else:
        result["recommended"] = dict(best)
        result["recommended"]["reason"] = ";".join(best["reasons"])
    return result


def _future_shop_reachable(state: dict[str, Any], horizon: int = 3) -> bool:
    run_map = _as_dict(state.get("run_map"))
    nodes = {
        int(node.get("node_id")): node
        for node in _as_list(run_map.get("nodes"))
        if isinstance(node, dict) and isinstance(node.get("node_id"), int)
    }
    starts = [
        node_id for node_id, node in nodes.items()
        if bool(node.get("active", False))
    ]
    if not starts:
        path = _as_list(run_map.get("path"))
        starts = [int(path[-1])] if path else []
    frontier = starts
    seen = set(starts)
    for _ in range(max(0, horizon)):
        next_frontier: list[int] = []
        for node_id in frontier:
            for raw_next in _as_list(nodes.get(node_id, {}).get("next_node_ids")):
                next_id = int(raw_next)
                node = nodes.get(next_id)
                if node is None or next_id in seen or bool(node.get("visited", False)):
                    continue
                if node.get("reachable") is False:
                    continue
                if node.get("destination") == "shop":
                    return True
                seen.add(next_id)
                next_frontier.append(next_id)
        frontier = next_frontier
    return False


def _future_role_budget(state, profiles, profile_id):
    progress = build_progress_snapshot(state, profiles, profile_id)
    future_shop = _future_shop_reachable(state)
    missing = progress["functional_missing_roles"]
    hp_ratio, _, _, _ = _player_status(state)
    danger = float(_as_dict(profiles.get(profile_id, {}).get("stage_choice_policy")).get("danger_hp_ratio", .4))
    needs_setup = progress['setup_generator_needed']
    missing_finishers = progress['missing_resource_finishers']
    reserve = 20 if future_shop and (missing or needs_setup or missing_finishers) and hp_ratio > danger else 0
    return {"future_shop_reachable": future_shop, "missing_roles": missing,
            "reserved_money": reserve,
            "setup_generator_needed": needs_setup,
            "missing_resource_finishers": missing_finishers,
            "reason": "one_unknown_future_role_offer" if reserve else "no_future_role_reserve",
            "inventory_known": False}


def evaluate_shop_actions(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str,
) -> dict[str, Any]:
    """Rank removal, one useful ball purchase and a critical relic purchase."""
    if preferred_profile_id not in profiles and profiles:
        preferred_profile_id = str(evaluate_build_hypotheses(state, profiles)[0]["id"])
    profile = profiles.get(preferred_profile_id, {})
    money = max(0, int(_as_dict(state.get("player")).get("money", 0)))
    if state.get("scene") != "shop":
        return {
            "build_profile": preferred_profile_id,
            "money": money,
            "future_shop_reachable": False,
            "role_composition": _role_composition(state, preferred_profile_id),
            "removal_decision": {"recommended": None, "skip_reason": "not_in_shop"},
            "ball_purchase_decision": {"recommended": None, "choices": []},
            "relic_decision": {"recommended": None},
            "ranked_actions": [],
            "recommended": None,
            "skip_reason": "not_in_shop",
        }
    removal = evaluate_shop_ball_removal(
        state, profiles, preferred_profile_id,
    )
    shop_state = dict(state)
    shop_state["shop_ball_offers"] = [offer for offer in _as_list(state.get("shop_ball_offers"))
        if isinstance(offer, dict) and offer.get("affordable", True) is not False
        and money >= max(0, int(offer.get("price", 20)))]
    ball_choices = evaluate_ball_choices(
        shop_state, profiles, preferred_profile_id, source="shop_ball_offers",
    )
    _apply_acquisition_preparation(shop_state, profiles, preferred_profile_id, ball_choices, 'shop_ball_offers')
    progress = build_progress_snapshot(state, profiles, preferred_profile_id)
    counts = _ball_counts(state)
    future_shop = _future_shop_reachable(state)
    future_role_budget = _future_role_budget(state, profiles, preferred_profile_id)
    actions: list[dict[str, Any]] = []

    selected_ball = ball_choices.get("recommended")
    if isinstance(selected_ball, dict):
        definition_id = str(selected_ball.get("definition_id", ""))
        breakdown = _as_dict(selected_ball.get("breakdown"))
        missing_bonus = float(breakdown.get("missing_role_bonus", 0.0))
        missing_part = _fills_missing_core_role(definition_id, progress)
        missing_setup = _fills_missing_setup_role(definition_id, progress)
        duplicate = counts.get(definition_id, 0) > 0
        source_ball = next(offer for offer in shop_state["shop_ball_offers"]
            if offer.get("offer_index", offer.get("index", -1)) == selected_ball.get("offer_index", selected_ball.get("index", -1)))
        price = max(0, int(source_ball.get("price", 20)))
        affordable = money >= price and "buy_ball" in set(
            _as_list(state.get("available_actions"))
        )
        target_size = max(1, int(_as_dict(profile.get("stage_choice_policy")).get("target_deck_size", 8)))
        optional_room = len(_as_list(state.get("deck_balls"))) < target_size
        useful = (
            missing_part or missing_setup
            or (
                missing_bonus > 0.0
                and not (preferred_profile_id == "standard" and duplicate)
                and optional_room
            )
            or (not duplicate and optional_room)
            or float(breakdown.get("survival", 0)) >= 6.
        )
        if not (missing_part or missing_setup) and money - price < future_role_budget["reserved_money"]:
            useful = False
        if affordable and useful:
            generator_missing = (
                int(ball_choices["role_composition"]["counts"].get("Generator", 0)) == 0
                and "Generator" in set(selected_ball.get("roles", []))
            )
            value = (410.0 if missing_part else 280.0 if missing_setup else 70.0) + missing_bonus
            if duplicate:
                value -= 35.0
            if (
                generator_missing and future_shop and money < price + 15
            ):
                value += 150.0
            actions.append({
                "action": "buy_ball",
                "action_value": round(value, 3),
                "definition_id": definition_id,
                "offer_index": int(selected_ball.get("offer_index", selected_ball.get("index", -1))),
                "price": price,
                "roles": selected_ball.get("roles", []),
                "reason": (
                    "missing_generator_with_future_compression"
                    if generator_missing and future_shop and money < price + 15
                    else "missing_build_role" if missing_part or missing_bonus > 0.0
                    else "useful_nonduplicate_offer"
                ),
                "score_breakdown": breakdown,
            })

    recommended_removal = removal.get("recommended")
    if isinstance(recommended_removal, dict):
        value = 210.0 + float(recommended_removal.get("removal_score", 0.0))
        if money >= 35:
            value += 45.0
        actions.append({
            "action": "remove_ball",
            "action_value": round(value, 3),
            "definition_id": recommended_removal.get("definition_id"),
            "instance_id": recommended_removal.get("instance_id"),
            "price": 15,
            "reason": recommended_removal.get("reason", "deck_compression"),
        })

    relic_choices = evaluate_relic_choices(
        state, profiles, preferred_profile_id,
    )
    relic = relic_choices.get("recommended")
    if isinstance(relic, dict) and (
        not relic["effect_context"].get("conditional_acquisition", False)
        or relic["currently_useful"]
    ):
        canonical = str(relic.get("canonical_name", ""))
        critical = canonical in CORE_RELICS.get(preferred_profile_id, ())
        if critical or money - int(relic.get("price", 0)) >= future_role_budget["reserved_money"]:
            actions.append({
                "action": "buy_relic",
                "action_value": 430.0 if critical else 55.0,
                "relic_index": int(relic.get("index", -1)),
                "price": int(relic.get("price", 0)),
                "reason": "critical_core_relic" if critical else "relic_after_deck_actions",
            })

    actions.sort(key=lambda item: float(item["action_value"]), reverse=True)
    return {
        "build_profile": preferred_profile_id,
        "money": money,
        "future_shop_reachable": future_shop,
        "future_role_budget": future_role_budget,
        "role_composition": ball_choices.get("role_composition", {}),
        "removal_decision": removal,
        "ball_purchase_decision": ball_choices,
        "relic_decision": relic_choices,
        "ranked_actions": actions,
        "recommended": actions[0] if actions else None,
        "skip_reason": "no_valuable_affordable_action" if not actions else "",
    }


def build_decision_snapshot(
    state: dict[str, Any],
    profiles: dict[str, dict[str, Any]],
    preferred_profile_id: str = "",
) -> dict[str, Any]:
    """MCPと自動操作向けに、JSONへ変換可能な判断情報を1つ構築する。"""
    hypotheses = evaluate_build_hypotheses(
        state,
        profiles,
        preferred_profile_id,
    )
    active_build_id = (
        preferred_profile_id
        if preferred_profile_id in profiles
        else (
            str(hypotheses[0]["id"])
            if hypotheses
            else preferred_profile_id
        )
    )
    return {
        "model": DECISION_MODEL_VERSION,
        "preferred_build_id": preferred_profile_id,
        "active_build_id": active_build_id,
        "build_progress": build_progress_snapshot(
            state,
            profiles,
            active_build_id,
        ),
        "hypotheses": hypotheses,
        "offered_ball_choices": evaluate_ball_choices(
            state,
            profiles,
            preferred_profile_id,
            source="offered_balls",
        ),
        "catalog_ball_choices": evaluate_ball_choices(
            state,
            profiles,
            preferred_profile_id,
            source="catalog_balls",
        ),
        "upgrade_choices": evaluate_upgrade_choices(
            state,
            profiles,
            preferred_profile_id,
        ),
        "relic_choices": evaluate_relic_choices(
            state,
            profiles,
            preferred_profile_id,
        ),
        "clear_reward": evaluate_clear_reward(
            state,
            profiles,
            preferred_profile_id,
        ),
        "shop_ball_removal": evaluate_shop_ball_removal(
            state,
            profiles,
            preferred_profile_id,
        ),
        "shop_actions": evaluate_shop_actions(
            state,
            profiles,
            preferred_profile_id,
        ),
        "risk_context": evaluate_risk_tradeoff(
            state,
            benefit_score=0.0,
        ),
    }
