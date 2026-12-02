#pragma once

#include <algorithm>

// Shared screen-local geometry for the hand and the enemy-label exclusion.
// Keep its visible bounds in sync while cards slide out for shot preparation.
struct BattleHandLayout
{
    static constexpr float Gap = 14.0f;
    static constexpr float CardAspectRatio = 3.0f / 4.0f;
    static constexpr float HoverScale = 1.07f;
    static constexpr float HoverLift = 8.0f;

    float cardWidth = 0.0f;
    float cardHeight = 0.0f;
    float cardHeightLimit = 0.0f;
    float cardBottom = 0.0f;
    float cardsWidth = 0.0f;
    float cardsStartX = 0.0f;
    float hoverTopAllowance = 0.0f;
    float panelTop = 0.0f;
    float panelHeight = 0.0f;

    bool HasVisibleCards(float height, float hiddenRatio) const noexcept
    {
        return hiddenRatio < 1.0f && cardWidth > 0.0f &&
            cardBottom - cardHeight - hoverTopAllowance < height;
    }

    static BattleHandLayout Calculate(float width, float height, int offerCount,
        float hiddenRatio = 0.0f) noexcept
    {
        BattleHandLayout result{};
        if (offerCount <= 0) return result;
        hiddenRatio = std::clamp(hiddenRatio, 0.0f, 1.0f);
        const float eased = hiddenRatio * hiddenRatio * (3.0f - 2.0f * hiddenRatio);
        const float horizontalPadding = std::clamp(width * 0.105f, 70.0f, 132.0f);
        result.cardHeightLimit = std::clamp(height * 0.31f, 228.0f, 280.0f);
        result.cardBottom = height - 12.0f + eased * (result.cardHeightLimit + 52.0f);
        const float availableWidth = (width - horizontalPadding * 2.0f -
            Gap * static_cast<float>((std::max)(0, offerCount - 1))) / static_cast<float>(offerCount);
        result.cardWidth = (std::max)(0.0f, (std::min)({210.0f, availableWidth,
            result.cardHeightLimit * CardAspectRatio}));
        result.cardHeight = result.cardWidth / CardAspectRatio;
        result.cardsWidth = result.cardWidth * static_cast<float>(offerCount) +
            Gap * static_cast<float>((std::max)(0, offerCount - 1));
        result.cardsStartX = (width - result.cardsWidth) * 0.5f;
        result.hoverTopAllowance = result.cardHeight * (HoverScale - 1.0f) + HoverLift + 4.0f;
        result.panelTop = result.cardBottom - result.cardHeight - 12.0f - result.hoverTopAllowance;
        result.panelHeight = result.cardHeight + 24.0f + result.hoverTopAllowance;
        return result;
    }
};
