#pragma once

#include "imgui/imgui.h"
#include "BallCardPresentation.h"
#include <algorithm>

// 提供されたマップと報酬画像で共用する、縦横比を維持するキャンバス。
namespace IllustratedUi
{
    constexpr ImU32 Cream = IM_COL32(255, 239, 198, 255);
    constexpr ImU32 Gold = IM_COL32(255, 207, 103, 255);
    constexpr ImU32 Ink = IM_COL32(42, 27, 49, 255);

    void ResetResources();
    void Image(ImDrawList* draw, const char* path, ImVec2 lo, ImVec2 hi,
        ImU32 tint = IM_COL32_WHITE, bool trimPadding = true, bool grayscale = false);
    void ImageRegion(ImDrawList* draw, const char* path, ImVec2 lo, ImVec2 hi,
        ImVec2 uvMin, ImVec2 uvMax, bool grayscale = false);

    struct CardTextHoverFrame
    {
        int frame = -1;
        ImGuiContext* context = nullptr;
        bool active = false;
    };
    inline CardTextHoverFrame& CardTextHoverState()
    {
        static CardTextHoverFrame state;
        return state;
    }

    // 報酬・ショップのカードを、戦闘と同じ画像と文字のまま拡大する。
    // 呼び出し側で元のカードのホバーを確認してから使用する。
    inline void DrawBallCardHoverPreview(const PlayerBallData& ball, int attack,
        const ImVec2& sourcePosition, const ImVec2& sourceSize)
    {
        const auto& textHover = CardTextHoverState();
        if (textHover.active && textHover.context == ImGui::GetCurrentContext() &&
            textHover.frame == ImGui::GetFrameCount()) return;
        const auto* viewport = ImGui::GetMainViewport();
        const float height = (std::min)({440.0f, (std::max)(360.0f, sourceSize.y * 1.5f),
            viewport->WorkSize.y - 32.0f, (viewport->WorkSize.x - 32.0f) * 4.0f / 3.0f});
        if (height <= 0.0f) return;
        const ImVec2 cardSize(height * 3.0f / 4.0f, height);
        const ImVec2 windowSize(cardSize.x + 16.0f, cardSize.y + 16.0f);
        const ImVec2 minimum(viewport->WorkPos.x + 8.0f, viewport->WorkPos.y + 8.0f);
        const ImVec2 maximum(viewport->WorkPos.x + viewport->WorkSize.x - windowSize.x - 8.0f,
            viewport->WorkPos.y + viewport->WorkSize.y - windowSize.y - 8.0f);
        float x = sourcePosition.x + sourceSize.x + 12.0f;
        if (x > maximum.x) x = sourcePosition.x - windowSize.x - 12.0f;
        const ImVec2 position(std::clamp(x, minimum.x, maximum.x),
            std::clamp(sourcePosition.y + (sourceSize.y - windowSize.y) * 0.5f,
                minimum.y, maximum.y));
        ImGui::SetNextWindowPos(position);
        ImGui::SetNextWindowSize(windowSize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
        if (ImGui::BeginTooltip())
        {
            // 本文倍率はカード幅でも拡大されるため、基準18pxから一度だけ拡大する。
            ImGui::PushFont(nullptr, 18.0f);
            BallCardPresentation::DrawBallCardArtwork(ball, attack,
                ImGui::GetCursorScreenPos(), cardSize);
            ImGui::Dummy(cardSize);
            ImGui::PopFont();
            ImGui::EndTooltip();
        }
        ImGui::PopStyleVar();
    }

    struct Canvas
    {
        ImVec2 origin;
        float scale = 1.0f;
        Canvas(const char* id, float width, float height,
            ImU32 backdropColor = IM_COL32(16, 16, 30, 255));
        ~Canvas();
        ImVec2 At(float x, float y) const;
        ImVec2 Size(float width, float height) const;
        void Art(const char* path, float x, float y, float width, float height,
            ImU32 tint = IM_COL32_WHITE, bool trimPadding = true) const;
        void Text(const char* text, float x, float y, float width, float height,
            float fontSize, ImU32 color = Cream, bool centered = true) const;
        bool Hit(const char* id, float x, float y, float width, float height) const;
        void Highlight(float x, float y, float width, float height, bool selected,
            bool hovered, bool enabled = true) const;
    };
}
