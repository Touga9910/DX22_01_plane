#pragma once

#include "BattleTypes.h"

// フェーズ制の敵は従来の集団予算ではなく、自身のカウントダウンを使う。
// 実行、プレビュー、計測で、同じ読み取り専用の行動判断を使う。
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
        // フェーズ行動はショット後にだけ確定する。そのため、補完した
        // ChargeAttack には Wait の 1 ではなく、設定された倍率が必要となる。
        if (action == EnemyActionType::ChargeAttack && snapshot.plannedAction == EnemyActionType::Wait)
            snapshot.plannedDamageMultiplier = chargeDamageMultiplier;
        snapshot.plannedAction = action;
        return snapshot;
    }
}
