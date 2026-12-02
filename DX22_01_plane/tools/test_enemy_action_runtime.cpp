#include "../EnemyActionPlanner.h"
#include "../EnemyChargeRules.h"
#include "../EnemyBoardAbilityRules.h"
#include "../EnemyPhaseActionRules.h"

#include <SimpleMath.h>

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <unordered_set>
#include "test_checks.h"

namespace
{
    /// <summary>
    /// 計画内で指定された行動を割り当てられた敵の数を返す。
    /// </summary>
    int Count(
        const EnemyActionTurnPlan& plan,
        EnemyActionType action)
    {
        int count = 0;
        for (const PlannedEnemyAction& assignment : plan.actions)
        {
            if (assignment.action == action)
            {
                ++count;
            }
        }
        return count;
    }

    /// <summary>
    /// 計画内で指定の行動を割り当てられた敵の識別子を集める。
    /// </summary>
    std::unordered_set<std::uintptr_t> ActorsWith(
        const EnemyActionTurnPlan& plan,
        EnemyActionType action)
    {
        std::unordered_set<std::uintptr_t> result;
        for (const PlannedEnemyAction& assignment : plan.actions)
        {
            if (assignment.action == action)
            {
                result.insert(assignment.id);
            }
        }
        return result;
    }
}

/// <summary>
/// 敵行動の予算と公平性、溜めの割り当て、中断の規則を検証する。
/// </summary>
int main()
{
    using EnemyPhaseActionRules::Preview;
    using EnemyPhaseActionRules::PreviewDefeat;
    using EnemyPhaseActionRules::ReadyAction;
    assert(ReadyAction(false, false, false) == EnemyActionType::Wait);
    assert(ReadyAction(true, false, false) == EnemyActionType::NormalAttack);
    assert(ReadyAction(true, true, false) == EnemyActionType::ChargeStart);
    assert(ReadyAction(true, true, true) == EnemyActionType::ChargeAttack);
    for (bool chargeEnabled : {false, true})
    for (bool charging : {false, true})
    {
        assert(Preview(EnemyActionType::Wait, true, 2, false, chargeEnabled, charging) == EnemyActionType::Wait);
        assert(Preview(EnemyActionType::Wait, true, 1, false, chargeEnabled, charging) ==
            ReadyAction(true, chargeEnabled, charging));
        assert(Preview(EnemyActionType::Wait, true, 1, true, chargeEnabled, charging) == EnemyActionType::Wait);
        // A legacy budget's committed Wait must never inherit another action.
        assert(Preview(EnemyActionType::Wait, false, 1, false, chargeEnabled, charging) == EnemyActionType::Wait);
    }
    EnemyDefeatSnapshot pendingCharge{EnemyActionType::Wait, 7, 1.0f, true, 1, true, false};
    const auto nextCharge = PreviewDefeat(pendingCharge, true, 2.0f);
    assert(nextCharge.plannedAction == EnemyActionType::ChargeAttack);
    assert(nextCharge.plannedDamageMultiplier == 2.0f);
    assert(std::lround(nextCharge.attack * nextCharge.plannedDamageMultiplier) == 14);
    assert(pendingCharge.plannedAction == EnemyActionType::Wait && pendingCharge.turnsUntilAttack == 1);
    const auto legacyWait = PreviewDefeat(pendingCharge, false, 2.0f);
    assert(legacyWait.plannedAction == EnemyActionType::Wait && legacyWait.plannedDamageMultiplier == 1.0f);
    pendingCharge.plannedAction = EnemyActionType::ChargeAttack;
    pendingCharge.plannedDamageMultiplier = 2.5f;
    assert(PreviewDefeat(pendingCharge, false, 2.0f).plannedDamageMultiplier == 2.5f);

	const std::array<int, 3> swarmAttack{ 1, 2, 3 };
	assert(EnemyBoardAbilityRules::SwarmStage(0) == 0);
	assert(EnemyBoardAbilityRules::SwarmStage(1) == 0);
	assert(EnemyBoardAbilityRules::SwarmStage(2) == 1);
	assert(EnemyBoardAbilityRules::SwarmStage(3) == 1);
	assert(EnemyBoardAbilityRules::SwarmStage(4) == 2);
	assert(EnemyBoardAbilityRules::SwarmStage(10) == 2);
	assert(EnemyBoardAbilityRules::SwarmAttack(8, swarmAttack, 3) == 3);
	assert(!EnemyBoardAbilityRules::QualifiesForBrittle(5.99f, 6.0f));
	assert(EnemyBoardAbilityRules::QualifiesForBrittle(6.0f, 6.0f));
	assert(EnemyBoardAbilityRules::ApplyProtectionReduction(3, 1) == 2);
	assert(EnemyBoardAbilityRules::ApplyProtectionReduction(1, 1) == 0);
	assert(EnemyBoardAbilityRules::ApplyProtectionReduction(0, 1) == 0);

    EnemyActionPlanner planner;
    // The runner supplies copied assets in its private working directory.
    // __FILE__ is UTF-8 with /utf-8; converting its Japanese checkout path via
    // filesystem::path's system code page can throw before the test starts.
    const std::filesystem::path configPath = "assets/data/enemy_action_rules.json";
    assert(planner.LoadConfig(configPath.string()));
    assert(planner.Config().maximumBudget == 5);
    assert(planner.Config().normalAttackCost == 2);
    assert(planner.Config().chargeStartCost == 1);
    assert(planner.Config().chargeAttackCost == 3);
    assert(std::abs(planner.Config().chargeDamageMultiplier - 2.0f) < 0.0001f);
    assert(std::abs(planner.Config().heavyInterruptDiameterMultiplier - 1.0f) < 0.0001f);
    assert(std::abs(planner.Config().pierceInterruptMaxHpRatio - 0.25f) < 0.0001f);

    std::vector<EnemyActionCandidate> enemies;
    for (std::uintptr_t id = 1; id <= 8; ++id)
    {
        enemies.push_back({ id, true, false, id == 1 });
    }

    const EnemyActionTurnPlan first = planner.PlanTurn(enemies);
    assert(first.budgetLimit == 5);
    assert(first.budgetSpent == 5);
    assert(first.reservedChargeAttackBudget == 3);
    assert(Count(first, EnemyActionType::NormalAttack) == 2);
    assert(Count(first, EnemyActionType::ChargeStart) == 1);
    assert(Count(first, EnemyActionType::Wait) == 5);
    assert(first.actions[0].action == EnemyActionType::ChargeStart);

    // The committed plan is a value.  Later defeat/interruption cannot cause
    // another candidate to inherit its already-spent budget.
    enemies[1].canAct = false;
    assert(first.actions[1].action == EnemyActionType::NormalAttack);

    enemies[0].charging = true;
    enemies[1].canAct = true;
    const EnemyActionTurnPlan second = planner.PlanTurn(enemies);
    assert(second.budgetSpent == 5);
    assert(second.reservedChargeAttackBudget == 0);
    assert(Count(second, EnemyActionType::ChargeAttack) == 1);
    assert(Count(second, EnemyActionType::NormalAttack) == 1);
    assert(second.actions[0].action == EnemyActionType::ChargeAttack);

    // After the Charge resolves, the next turn gets a fresh budget and the
    // normal round-robin continues after previously selected actors.
    enemies[0].charging = false;
    const EnemyActionTurnPlan third = planner.PlanTurn(enemies);
    assert(third.budgetSpent == 5);
    assert(third.actions[0].action == EnemyActionType::ChargeStart);
    const auto firstNormals = ActorsWith(first, EnemyActionType::NormalAttack);
    const auto thirdNormals = ActorsWith(third, EnemyActionType::NormalAttack);
    for (const std::uintptr_t id : thirdNormals)
    {
        assert(!firstNormals.contains(id));
    }

    // Even if external/debug state creates multiple Charging enemies, the
    // planner never exceeds the budget and does not start another Charge while
    // a prepared attack had to wait.
    planner.Reset();
    enemies[0].charging = true;
    enemies[1].charging = true;
    const EnemyActionTurnPlan crowdedCharge = planner.PlanTurn(enemies);
    assert(crowdedCharge.budgetSpent <= crowdedCharge.budgetLimit);
    assert(Count(crowdedCharge, EnemyActionType::ChargeAttack) == 1);
    assert(Count(crowdedCharge, EnemyActionType::ChargeStart) == 0);

    // Phase timers do not spend the legacy group budget. Even a zero-budget
    // legacy configuration does not change a due phase enemy's preview.
    EnemyActionConfig noBudget = planner.Config();
    noBudget.maximumBudget = 0;
    planner.SetConfigForTesting(noBudget);
    const auto zeroBudgetPlan = planner.PlanTurn({{1, true, false, false}});
    assert(zeroBudgetPlan.budgetSpent == 0 && zeroBudgetPlan.actions[0].action == EnemyActionType::Wait);
    assert(Preview(EnemyActionType::Wait, true, 1, false, false, false) == EnemyActionType::NormalAttack);

    using DirectX::SimpleMath::Vector3;
    auto below = EnemyChargeRules::EvaluateShot(
        true, true, Vector3::Zero,
        Vector3(3.99f, 0.0f, 0.0f), 2.0f, 20, 1.0f, 0.25f, 0);
    assert(!below.WasInterrupted());

    auto atDiameter = EnemyChargeRules::EvaluateShot(
        true, true, Vector3::Zero,
        Vector3(4.0f, 50.0f, 0.0f), 2.0f, 20, 1.0f, 0.25f, 0);
    assert(atDiameter.reason == ChargeInterruptReason::Movement);

    auto nonHeavy = EnemyChargeRules::EvaluateShot(
        true, false, Vector3::Zero,
        Vector3(20.0f, 0.0f, 0.0f), 2.0f, 20, 1.0f, 0.25f, 0);
    assert(!nonHeavy.WasInterrupted());

    int pierceDamage = 0;
    pierceDamage = EnemyChargeRules::AccumulateAppliedDamage(
        pierceDamage, EnemyDamageKind::Other, 100);
    pierceDamage = EnemyChargeRules::AccumulateAppliedDamage(
        pierceDamage, EnemyDamageKind::PierceAxis, 2);
    pierceDamage = EnemyChargeRules::AccumulateAppliedDamage(
        pierceDamage, EnemyDamageKind::PierceAxis, 3);
    auto pierce = EnemyChargeRules::EvaluateShot(
        true, false, Vector3::Zero, Vector3::Zero,
        2.0f, 20, 1.0f, 0.25f, pierceDamage);
    assert(pierce.reason == ChargeInterruptReason::PierceDamage);
    assert(pierce.pierceDamage == 5);
    assert(std::abs(pierce.pierceDamageThreshold - 5.0f) < 0.0001f);

    // Inactive shots never inherit a previous accumulator.
    auto reset = EnemyChargeRules::EvaluateShot(
        false, false, Vector3::Zero, Vector3::Zero,
        2.0f, 20, 1.0f, 0.25f, pierceDamage);
    assert(!reset.WasInterrupted() && reset.pierceDamage == 0);

    std::cout << "Enemy action budget, Charge reservation, fairness and interruption rules: passed\n";
    return 0;
}
