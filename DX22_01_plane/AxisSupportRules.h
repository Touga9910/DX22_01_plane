#pragma once

#include "CushionChargeRules.h"
#include "HeavyCollisionRules.h"
#include "PierceTraceRules.h"
#include "PlayerBallData.h"

// Shared value-only support grants. A grant uses the common per-shot budget
// only after its target resource actually increases.
namespace AxisSupportRules
{
    inline constexpr int LimitPerShot = 2;
    inline constexpr float BaselineEnemyCollisionMultiplier = 1.10f;

    struct DeckCategories
    {
        bool heavy = false;
        bool pierce = false;
        bool reflection = false;

        void Include(BallCategory category)
        {
            heavy |= category == BallCategory::Heavy;
            pierce |= category == BallCategory::Pierce;
            reflection |= category == BallCategory::Bounce;
        }
    };

    inline bool GenerateReflection(
        CushionChargeRules::State& state, int& generated, bool present)
    {
        if (!present || generated >= LimitPerShot) return false;
        ++state.stackCount;
        ++generated;
        return true;
    }

    inline bool GeneratePierce(
        PierceTraceRules::State& state, int& generated, bool present)
    {
        if (!present || generated >= LimitPerShot ||
            state.stackCount >= PierceTraceRules::MaxStackCount) return false;
        ++state.stackCount;
        ++generated;
        return true;
    }

    inline int GenerateHeavy(
        HeavyCollisionRules::State& state, int& generated, bool present)
    {
        if (!present || generated >= LimitPerShot) return 0;
        const int amount = HeavyCollisionRules::ApplyGain(state, 1).granted;
        if (amount > 0) ++generated;
        return amount;
    }

    inline int PrepareEnemyCollisionBoost(
        HeavyCollisionRules::State& state, const BallStatus& status)
    {
        if (status.heavySetupStackConsume <= 0) return 0;
        if (state.stackCount >= status.heavySetupStackConsume)
        {
            const int consumed = HeavyCollisionRules::Consume(
                state, status.heavySetupStackConsume);
            HeavyCollisionRules::ArmNextEnemyCollisionMultiplier(
                state, status.heavyEnemyCollisionMultiplier);
            return consumed;
        }
        HeavyCollisionRules::ArmNextEnemyCollisionMultiplier(
            state, BaselineEnemyCollisionMultiplier);
        return 0;
    }
}
