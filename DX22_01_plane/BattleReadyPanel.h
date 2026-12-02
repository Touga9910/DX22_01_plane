#pragma once

#include "BattleViewportLayout.h"
#include "PlayerBallText.h"
#include "imgui/imgui.h"

#include <algorithm>
#include <cstdio>

// Measure once through the same API for drawing and overlay reservations.
struct BattleReadyPanelLayout
{
    ImVec2 position;
    ImVec2 size;
    bool hintOnNewLine = false;
    char title[256]{};

    static constexpr ImVec2 Padding() noexcept { return {10.0f, 6.0f}; }
    static const char* Hint() noexcept
    {
        return reinterpret_cast<const char*>(u8"\u53f3\u30af\u30ea\u30c3\u30af: \u30ab\u30fc\u30c9\u9078\u629e\u306b\u623b\u308b");
    }

    static BattleReadyPanelLayout Calculate(const ImGuiViewport* viewport,
        const PlayerBallData* ball)
    {
        BattleReadyPanelLayout result{};
        if (ball == nullptr) return result;
        std::snprintf(result.title, sizeof(result.title), "%s  Lv.%d",
            PlayerBallText::GetName(ball->definitionId), ball->upgradeLevel);
        const float titleWidth = ImGui::CalcTextSize(result.title).x;
        const float hintWidth = ImGui::CalcTextSize(Hint()).x;
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float sideMargin = BattleViewportLayout::CalculatePileHeight(viewport->WorkSize.y) + 32.0f;
        const float maximumWidth = (std::max)(1.0f,
            (std::min)(760.0f, viewport->WorkSize.x - 2.0f * sideMargin));
        const float minimumWidth = (std::min)(maximumWidth,
            std::clamp(viewport->WorkSize.x * 0.30f, 280.0f, 460.0f));
        result.size.x = std::clamp(titleWidth + gap + hintWidth + Padding().x * 2.0f,
            minimumWidth, maximumWidth);
        result.hintOnNewLine = titleWidth + gap + hintWidth > result.size.x - Padding().x * 2.0f;
        const float contentHeight = result.hintOnNewLine
            ? ImGui::GetTextLineHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.y
            : ImGui::GetTextLineHeight();
        result.size.y = (std::max)(46.0f, contentHeight + Padding().y * 2.0f);
        result.position = ImVec2(viewport->WorkPos.x + (viewport->WorkSize.x - result.size.x) * 0.5f,
            viewport->WorkPos.y + viewport->WorkSize.y - result.size.y - BattleViewportLayout::BottomHudMargin);
        return result;
    }
};
