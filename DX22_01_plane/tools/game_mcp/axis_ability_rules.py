"""Pure launch/activation definitions mirrored from the runtime axis rules.

These describe activation and launch geometry, never guaranteed future hits.
"""
from __future__ import annotations

import math

MAX_PIERCE_STACKS = 15
MAX_TRACE_COUNT = 3
FIRST_OVERCHARGE_STACK = 10
FULL_HEAVY_CONSUME = 5


def heavy_generation_preview(contacted_ids, living_enemy_distances, *, micro_per_enemy=0,
                             distance_per_stack=40., distance_bonus=0, gain_limit=10):
    """One prospective shot: BeginShot resets the budget, micro precedes EndShot.

    Mirrors HeavyCollisionRules' unique micro grants and per-enemy distance
    floors. Distances/contacts supplied by a geometric predictor remain
    estimates; this does not simulate motion or unmodeled cross-axis grants.
    """
    unique = {key for key in contacted_ids if key and key != 'player'}
    limit = max(0, int(gain_limit))
    micro_requested = len(unique) * max(0, int(micro_per_enemy))
    micro = min(limit, micro_requested)
    divisor = float(distance_per_stack)
    if not math.isfinite(divisor) or divisor <= 0:
        divisor = 40.
    distance_requested = 0
    for key, value in living_enemy_distances.items():
        if key == 'player':
            continue
        distance = float(value)
        if math.isfinite(distance) and distance > 0:
            distance_requested += max(0, math.floor(distance / divisor))
    if distance_requested:
        distance_requested += max(0, int(distance_bonus))
    distance = min(limit - micro, distance_requested)
    return {'micro_requested': micro_requested, 'micro_generated': micro,
            'distance_requested': distance_requested, 'distance_generated': distance,
            'generated_total': micro + distance,
            'discarded_by_turn_limit': micro_requested + distance_requested - micro - distance,
            'gain_limit_per_shot': limit,
            'remaining_generation_budget': limit - micro - distance}


def reflection_contact_resources(shared, *, reflected, bounce_category=False,
                                 generation_amount=0, generation_limit=0,
                                 consumption_limit=0, pending_setup=0, pinball_cost=0):
    """BeginShot -> first valid wall (consume, generate, setup) -> first contact.

    Only the explicitly planned first wall is known here. Later rebounds and
    post-activation pinball contacts remain a trajectory estimate.
    """
    remaining = max(0, int(shared))
    wall_consumed = generated = 0
    if reflected:
        if remaining > 0 and int(consumption_limit) > 0:
            wall_consumed = 1
            remaining -= 1
        amount = max(1 if bounce_category else 0, int(generation_amount))
        limit = max(1 if bounce_category else 0, int(generation_limit))
        if amount > 0 and limit > 0:
            generated += amount
        generated += max(0, int(pending_setup))
        remaining += generated
    before_contact = remaining
    pinball_cost = max(0, int(pinball_cost))
    activated = pinball_cost > 0 and remaining >= pinball_cost
    pinball_consumed = pinball_cost if activated else 0
    remaining -= pinball_consumed
    return {"generated": generated, "wall_consumed": wall_consumed,
            "before_contact": before_contact, "pinball_activated": activated,
            "pinball_consumed": pinball_consumed,
            "consumed": wall_consumed + pinball_consumed, "remaining": remaining,
            "cue_stops": activated}


def heavy_finisher_preview(stacks, consume_limit, damage_per_stack):
    consumed = min(max(0, int(stacks)), max(0, int(consume_limit)))
    bonus = max(0, int(math.floor(consumed * max(0., float(damage_per_stack)) + .5)))
    effective = consumed > 0 and bonus > 0
    return consumed if effective else 0, bonus, 3 if effective and consumed >= FULL_HEAVY_CONSUME else 2


def effective_minion_consume(stack_count, trace_count, consume_limit=15, finisher=True):
    traces = min(MAX_TRACE_COUNT, max(0, int(trace_count)))
    available = min(MAX_PIERCE_STACKS, max(0, int(stack_count)), max(0, int(consume_limit)))
    if not traces or not available:
        return 0
    useful = min(available, traces * 3)
    if finisher:
        for index in range(traces):
            threshold = FIRST_OVERCHARGE_STACK + index * 2
            if available >= threshold:
                useful = threshold
            if available >= threshold + 1:
                useful = threshold + 1
    return useful


def _xz(value):
    if isinstance(value, dict):
        return float(value.get("x", 0)), float(value.get("z", 0))
    if isinstance(value, (list, tuple)) and len(value) >= 3:
        return float(value[0]), float(value[2])
    return 0., 0.


def minion_launches(traces, consumed, finisher=True, radius=2.4):
    """Match PierceTraceRules::BuildMinionLaunches, including the two small branches."""
    if not isinstance(traces, list):
        return []
    count = min(len(traces), MAX_TRACE_COUNT, (max(0, int(consumed)) + 2) // 3)
    launches = []
    for index in range(count):
        trace = traces[-1-index]
        creation = index * 3 + 1
        attack = 1 + int(consumed >= creation + 1)
        attack += int(finisher and consumed >= FIRST_OVERCHARGE_STACK + index * 2)
        knockback = 1.5 if consumed >= creation + 2 else 1.
        if finisher and consumed >= FIRST_OVERCHARGE_STACK + 1 + index * 2:
            knockback *= 1.25
        launches.append({"start": _xz(trace.get("start")), "direction": _xz(trace.get("direction")),
                         "attack": attack, "knockback": knockback, "radius_scale": 1.})
    if finisher and consumed == MAX_PIERCE_STACKS and len(traces) >= MAX_TRACE_COUNT:
        newest = traces[-1]
        dx, dz = _xz(newest.get("direction"))
        size = math.hypot(dx, dz)
        if size > .001:
            forward, side = (dx / size, dz / size), (dz / size, -dx / size)
            start = _xz(newest.get("start"))
            radius = float(radius) if math.isfinite(float(radius)) and float(radius) > 0 else 2.4
            for sign in (-1., 1.):
                offset = sign * (radius * 1.6 + .1)
                launches.append({"start": (start[0] + side[0] * offset, start[1] + side[1] * offset),
                    "direction": (forward[0] * .9781476 + side[0] * sign * .2079117,
                                  forward[1] * .9781476 + side[1] * sign * .2079117),
                    "attack": 1, "knockback": 1., "radius_scale": .6})
    return launches
