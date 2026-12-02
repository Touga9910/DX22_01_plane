#pragma once

#include "BattleHandLayout.h"
#include "BattleViewportLayout.h"
#include "EnemyInfoLayout.h"

#include <optional>
#include <array>
#include <cfloat>
#include <vector>

// UI geometry only: the callers supply their current hand state and the same
// measured ready-panel rectangle they draw. No Game, camera or renderer state.
namespace BattleHudReservations
{
    struct FloatingFeedbackPlacement
    {
        ImVec2 position{};
        ImVec4 bounds{};
        bool hidden = true;
    };

    inline FloatingFeedbackPlacement PlaceFloatingFeedback(ImVec2 viewportPosition, ImVec2 viewportSize,
        ImVec2 preferred, ImVec2 textSize, bool followsDamageTarget,
        const std::vector<ImVec4>& protectedHud, const std::vector<ImVec4>& occupied,
        ImVec2 padding = {5.0f, 3.0f})
    {
        FloatingFeedbackPlacement result;
        const ImVec2 minimum(viewportPosition.x + 12.0f, viewportPosition.y + 28.0f);
        const ImVec2 maximum(viewportPosition.x + viewportSize.x - textSize.x - 12.0f,
            viewportPosition.y + viewportSize.y - textSize.y - 18.0f);
        if (textSize.x <= 0.0f || textSize.y <= 0.0f ||
            maximum.x < minimum.x || maximum.y < minimum.y) return result;
        const auto overlaps = [](const ImVec4& a, const ImVec4& b) {
            return a.x < b.z && a.z > b.x && a.y < b.w && a.w > b.y;
        };
        float bestScore = FLT_MAX;
        const auto consider = [&](ImVec2 candidate, float distancePenalty) {
            candidate.x = std::clamp(candidate.x, minimum.x, maximum.x);
            candidate.y = std::clamp(candidate.y, minimum.y, maximum.y);
            const ImVec4 rectangle(candidate.x - padding.x, candidate.y - padding.y,
                candidate.x + textSize.x + padding.x, candidate.y + textSize.y + padding.y);
            for (const auto& region : protectedHud)
                if (overlaps(rectangle, region)) return;
            float overlapArea = 0.0f;
            for (const auto& placed : occupied)
            {
                const float width = (std::max)(0.0f,
                    (std::min)(rectangle.z, placed.z) - (std::max)(rectangle.x, placed.x));
                const float height = (std::max)(0.0f,
                    (std::min)(rectangle.w, placed.w) - (std::max)(rectangle.y, placed.y));
                overlapArea += width * height;
            }
            const float score = overlapArea * 12.0f + distancePenalty;
            if (score < bestScore)
            {
                bestScore = score;
                result = {candidate, rectangle, false};
            }
        };
        // Preserve the existing local offsets and target-following preference.
        const std::array<ImVec2, 24> offsets = {
            ImVec2(0,0), ImVec2(-34,-26), ImVec2(34,-26), ImVec2(-62,-10), ImVec2(62,-10),
            ImVec2(-42,28), ImVec2(42,28), ImVec2(0,46), ImVec2(-78,34), ImVec2(78,34),
            ImVec2(-96,0), ImVec2(96,0), ImVec2(-72,68), ImVec2(72,68), ImVec2(0,76),
            ImVec2(-108,58), ImVec2(108,58), ImVec2(-120,18), ImVec2(120,18),
            ImVec2(-45,98), ImVec2(45,98), ImVec2(0,112), ImVec2(-105,96), ImVec2(105,96)};
        const std::array<ImVec2, 7> targetOffsets = {
            ImVec2(0,0), ImVec2(-18,-12), ImVec2(18,-12), ImVec2(-28,8),
            ImVec2(28,8), ImVec2(0,-22), ImVec2(0,20)};
        const auto* candidates = followsDamageTarget ? targetOffsets.data() : offsets.data();
        const auto count = followsDamageTarget ? targetOffsets.size() : offsets.size();
        const float distanceWeight = followsDamageTarget ? 0.08f : 0.012f;
        for (std::size_t index = 0; index < count; ++index)
        {
            const auto& offset = candidates[index];
            consider({preferred.x + offset.x, preferred.y + offset.y},
                (offset.x * offset.x + offset.y * offset.y) * distanceWeight);
        }
        if (!result.hidden) return result;
        // A returning hand or earlier labels can cover every local candidate.
        // Their exposed edges provide space without covering controls or text.
        for (const auto& region : protectedHud)
        for (float x : {preferred.x, region.x - textSize.x - padding.x - 2.0f,
                       region.z + padding.x + 2.0f})
        for (float y : {preferred.y, region.y - textSize.y - padding.y - 2.0f,
                       region.w + padding.y + 2.0f})
        {
            const float dx = x - preferred.x, dy = y - preferred.y;
            consider({x,y}, (dx * dx + dy * dy) * distanceWeight);
        }
        return result;
    }

    inline std::vector<ImVec4> Calculate(ImVec2 workPosition, ImVec2 workSize,
        int offerCount, float handHiddenRatio, std::optional<ImVec4> readyPanel = std::nullopt)
    {
        std::vector<ImVec4> regions;
        const auto battleLayout = BattleViewportLayout::Calculate(workSize.x, workSize.y);
        regions.emplace_back(workPosition.x, workPosition.y,
            workPosition.x + workSize.x, workPosition.y + battleLayout.hudHeight);
        const auto hand = BattleHandLayout::Calculate(workSize.x, workSize.y,
            offerCount, handHiddenRatio);
        if (hand.HasVisibleCards(workSize.y, handHiddenRatio))
        {
            const float sideOverflow = hand.cardWidth * (BattleHandLayout::HoverScale - 1.0f) * 0.5f;
            regions.emplace_back(workPosition.x + hand.cardsStartX - sideOverflow,
                workPosition.y + hand.cardBottom - hand.cardHeight - hand.hoverTopAllowance,
                workPosition.x + hand.cardsStartX + hand.cardsWidth + sideOverflow,
                workPosition.y + hand.cardBottom + 4.0f);
        }
        const float pileHeight = BattleViewportLayout::CalculatePileHeight(workSize.y);
        const float pileTop = workPosition.y + workSize.y - pileHeight - BattleViewportLayout::BottomHudMargin;
        regions.emplace_back(workPosition.x + 16.0f, pileTop,
            workPosition.x + 16.0f + pileHeight, pileTop + pileHeight);
        regions.emplace_back(workPosition.x + workSize.x - pileHeight - 16.0f, pileTop,
            workPosition.x + workSize.x - 16.0f, pileTop + pileHeight);
        if (readyPanel) regions.push_back(*readyPanel);
        return regions;
    }

    inline EnemyInfoPlacement PlacePlayerResources(ImVec2 viewportPosition, ImVec2 viewportSize,
        float safeTop, ImVec2 ballCenter, float radius, ImVec2 rowSize,
        const std::vector<ImVec4>& hudRegions)
    {
        auto protectedRegions = hudRegions;
        protectedRegions.emplace_back(ballCenter.x - radius, ballCenter.y - radius,
            ballCenter.x + radius, ballCenter.y + radius);
        const EnemyInfoLayout::BodyRegions empty;
        EnemyInfoLayout layout(viewportPosition, viewportSize, safeTop, empty, protectedRegions);
        return layout.Resolve({ballCenter.x - rowSize.x * 0.5f, ballCenter.y + radius + 7.0f},
            rowSize.x, rowSize.y, false, 0, ballCenter, radius);
    }

    inline EnemyInfoPlacement PlaceShotSummary(ImVec2 viewportPosition, ImVec2 viewportSize,
        float safeTop, ImVec2 summarySize, const std::vector<ImVec4>& hudRegions,
        const EnemyInfoLayout::BodyRegions& bodies)
    {
        auto protectedRegions = hudRegions;
        for (const auto& [key, body] : bodies) protectedRegions.push_back(body);
        const EnemyInfoLayout::BodyRegions empty;
        EnemyInfoLayout layout(viewportPosition, viewportSize, safeTop, empty, protectedRegions);
        const ImVec2 preferred(viewportPosition.x + viewportSize.x - 26.0f - summarySize.x,
            viewportPosition.y + 270.0f);
        return layout.Resolve(preferred, summarySize.x, summarySize.y, false, 0, preferred, 0);
    }

    inline EnemyInfoPlacement PlaceTutorialMessage(ImVec2 viewportPosition, ImVec2 viewportSize,
        float safeTop, ImVec2 messageSize, const std::vector<ImVec4>& hudRegions,
        const EnemyInfoLayout::BodyRegions& bodies)
    {
        auto protectedRegions = hudRegions;
        for (const auto& [key, body] : bodies) protectedRegions.push_back(body);
        const EnemyInfoLayout::BodyRegions empty;
        EnemyInfoLayout layout(viewportPosition, viewportSize, safeTop, empty, protectedRegions);
        const ImVec2 preferred(viewportPosition.x + 12.0f, safeTop + 4.0f);
        return layout.Resolve(preferred, messageSize.x, messageSize.y, false, 0, preferred, 0);
    }
}
