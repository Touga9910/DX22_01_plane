#pragma once

#include "BattleTypes.h"

// Phase enemies use their own countdown rather than the legacy group budget.
// The same read-only action decision serves execution, preview and telemetry.
namespace EnemyPhaseActionRules
{
    inline EnemyActionType ReadyAction(bool timerReady, bool chargeEnabled, bool charging) noexcept
    {
        if (!timerReady) return EnemyActionType::Wait;
        if (!chargeEnabled) return EnemyActionType::NormalAttack;
        return charging ? EnemyActionType::ChargeAttack : EnemyActionType::ChargeStart;
    }

    inline EnemyActionType Preview(EnemyActionType plannedAction, bool usesPhaseAttackTiming,
        int turnsUntilAttack, bool stunned, bool chargeEnabled, bool charging) noexcept
    {
        if (!usesPhaseAttackTiming) return plannedAction;
        if (stunned) return EnemyActionType::Wait;
        if (plannedAction != EnemyActionType::Wait) return plannedAction;
        return ReadyAction(turnsUntilAttack <= 1, chargeEnabled, charging);
    }

    inline EnemyDefeatSnapshot PreviewDefeat(EnemyDefeatSnapshot snapshot,
        bool usesPhaseAttackTiming, float chargeDamageMultiplier) noexcept
    {
        const EnemyActionType action = Preview(snapshot.plannedAction, usesPhaseAttackTiming,
            snapshot.turnsUntilAttack, snapshot.stunned, snapshot.chargeEnabled, snapshot.charging);
        // A phase action is committed only after the shot. A synthesized
        // ChargeAttack therefore needs the configured multiplier, not Wait's 1.
        if (action == EnemyActionType::ChargeAttack && snapshot.plannedAction == EnemyActionType::Wait)
            snapshot.plannedDamageMultiplier = chargeDamageMultiplier;
        snapshot.plannedAction = action;
        return snapshot;
    }
}
