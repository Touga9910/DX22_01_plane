#pragma once

#include "PlayerBallData.h"
#include "AnchorStackRules.h"
#include "AxisSupportRules.h"
#include "imgui/imgui.h"
#include <cfloat>
#include <string>
#include <vector>

// Display-only evaluation. Copies shared rules' state before querying a
// consumption outcome; no resources, targets or shot selection are changed.
namespace BallAbilityReadiness
{
    struct Context
    {
        int heavyStacks = 0;
        const PierceTraceRules::State* pierce = nullptr;
        int reflectionStacks = 0;
        int playerAnchorStacks = 0;
        std::vector<int> livingEnemyMarks;
    };
    struct Result
    {
        std::string hint;
        bool ready = false;
        bool overcharged = false;
    };
    inline const char* Text(const char8_t* value) { return reinterpret_cast<const char*>(value); }

    inline bool AnchorAreaAvailable(const PlayerBallData& ball, int marks, int playerStacks)
    {
        if (ball.definitionId != "player_anchor_finisher" || marks <= 0) return false;
        const auto& status = ball.status;
        const int consumed = status.anchorFinisherStackConsume <= 0 ? marks
            : (std::min)(marks, status.anchorFinisherStackConsume);
        const int bonus = consumed * AnchorStackRules::FinisherDamagePerEnemyStack(playerStacks);
        return consumed >= status.anchorFinisherAoeThreshold && bonus / 2 > 0 &&
            status.anchorFinisherAoeRadius > 0.0f;
    }

    inline Result Evaluate(const PlayerBallData& ball, const Context& context)
    {
        Result result;
        const auto& status = ball.status;
        const auto number = [](int value) { return std::to_string((std::max)(0, value)); };
        if (ball.definitionId == "player_chain_impact")
        {
            HeavyCollisionRules::State state;
            state.stackCount = (std::max)(0, context.heavyStacks);
            const auto consume = HeavyCollisionRules::ConsumeForFinisher(state,
                status.heavyFinisherDamagePerCollision, status.heavyCollisionConsumeAmount);
            result.ready = consume.bonusDamage > 0 && status.chainImpactRadius > 0;
            result.overcharged = result.ready && status.heavyCollisionConsumeAmount > 1 &&
                consume.consumed >= status.heavyCollisionConsumeAmount;
            result.hint = Text(u8"\u91cd\u91cf") + number(context.heavyStacks) + "/" +
                number(status.heavyCollisionConsumeAmount) +
                Text(result.ready ? u8" \u547d\u4e2d+\u5468\u56f2\u6575" : u8" \u84c4\u7a4d\u5f85\u3061");
        }
        else if (ball.definitionId == "player_collision_boost")
        {
            HeavyCollisionRules::State state;
            state.stackCount = (std::max)(0, context.heavyStacks);
            result.ready = AxisSupportRules::PrepareEnemyCollisionBoost(state, status) > 0;
            result.hint = Text(u8"\u91cd\u91cf") + number(context.heavyStacks) + "/" +
                number(status.heavySetupStackConsume) +
                Text(result.ready ? u8" \u6b21\u7403\u5f37\u5316" : u8" \u4e0d\u8db3\u6642\u306f\u5f31\u5f37\u5316");
        }
        else if (ball.definitionId == "player_minion_finisher")
        {
            const PierceTraceRules::State empty;
            const auto& state = context.pierce ? *context.pierce : empty;
            const int consumed = PierceTraceRules::CalculateEffectiveMinionStackConsume(
                state, PierceTraceRules::MaxStackCount, true);
            const int launches = static_cast<int>(
                PierceTraceRules::BuildMinionLaunches(state, consumed, true).size());
            result.ready = launches > 0;
            result.overcharged = launches > static_cast<int>(PierceTraceRules::MaxTraceCount);
            result.hint = result.ready
                ? Text(u8"\u5c04\u51fa") + number(launches) + Text(u8"\u4f53 \u75d5") + number(static_cast<int>(state.traces.size())) +
                    Text(u8"/\u84c4") + number(state.stackCount)
                : state.traces.empty() ? Text(u8"\u5c04\u51fa\u306b\u306f\u75d51+\u84c41")
                : Text(u8"\u5c04\u51fa\u306b\u306f\u84c4\u7a4d1\u4ee5\u4e0a");
        }
        else if (ball.definitionId == "player_ricochet_finisher")
        {
            result.ready = status.ricochetStackConsume > 0 &&
                context.reflectionStacks >= status.ricochetStackConsume && status.pinballCollisionsPerStage > 0;
            result.hint = Text(u8"\u53cd\u5c04") + number(context.reflectionStacks) + "/" +
                number(status.ricochetStackConsume) +
                Text(result.ready ? u8" \u547d\u4e2d\u2192\u8df3\u5f3e" : u8" \u84c4\u7a4d\u5f85\u3061");
        }
        else if (ball.definitionId == "player_anchor_finisher")
        {
            int maximum = 0;
            for (int marks : context.livingEnemyMarks)
            {
                maximum = (std::max)(maximum, marks);
                result.ready |= AnchorAreaAvailable(ball, marks, context.playerAnchorStacks);
            }
            result.overcharged = result.ready &&
                AnchorStackRules::FinisherDamagePerEnemyStack(context.playerAnchorStacks) >
                    AnchorStackRules::FinisherDamagePerEnemyStack(0);
            const bool areaReady = result.ready;
            result.ready |= maximum > 0;
            result.hint = areaReady
                ? Text(u8"\u5370") + number(status.anchorFinisherAoeThreshold) + Text(u8"+\u6575 \u547d\u4e2d\u2192\u7bc4\u56f2")
                : maximum > 0
                ? Text(u8"\u5370") + number(maximum) + Text(u8" \u5358\u4f53\u8ffd\u6483\u53ef/\u7bc4\u56f2") + number(status.anchorFinisherAoeThreshold)
                : Text(u8"\u6575\u53700 \u5148\u306b\u5370\u3092\u4ed8\u4e0e");
        }
        else if (ball.definitionId == "player_stop_shield")
        {
            int maximum = 0;
            for (int marks : context.livingEnemyMarks) maximum = (std::max)(maximum, marks);
            const int consumed = status.anchorEnemyConsumeLimit <= 0 ? maximum
                : (std::min)(maximum, status.anchorEnemyConsumeLimit);
            result.ready = consumed > 0 && status.stopShieldPerStack > 0 && status.stopShieldCapacity > 0;
            result.hint = Text(u8"\u6575\u5370") + number(maximum) +
                Text(result.ready ? u8" \u547d\u4e2d\u2192\u76fe\u5909\u63db" : u8" \u5909\u63db\u5f85\u3061");
        }
        return result;
    }

    struct BadgeLayout { ImVec2 minimum{}, maximum{}; float fontSize = 0; };
    inline BadgeLayout LayoutBadge(ImVec2 cardPosition, ImVec2 cardSize, const char* hint)
    {
        BadgeLayout result;
        result.minimum = {cardPosition.x + cardSize.x * .10f, cardPosition.y + cardSize.y * .53f - 20};
        result.maximum = {cardPosition.x + cardSize.x * .90f, cardPosition.y + cardSize.y * .53f - 2};
        result.fontSize = 13;
        const float width = (std::max)(1.0f, result.maximum.x - result.minimum.x - 8);
        const float measured = ImGui::GetFont()->CalcTextSizeA(result.fontSize, FLT_MAX, 0, hint).x;
        if (measured > width) result.fontSize *= width / measured;
        return result;
    }
}
