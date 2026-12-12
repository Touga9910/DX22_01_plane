#pragma once

#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// 上部HUD用の図形。ゲーム状態・操作の適用は呼び出し元が担当する。
namespace BattleHudIcons
{
    enum class Kind { Heart, Shield, Relic, Deck, Guide, Camera, Settings };
    constexpr ImU32 Gold = IM_COL32(246, 212, 135, 255);
    constexpr ImU32 Cream = IM_COL32(242, 237, 215, 255);

    inline void Draw(ImDrawList* draw, Kind kind, ImVec2 position, float size,
        ImU32 color = Cream, bool alternate = false)
    {
        if (!draw || size <= 0) return;
        const auto p = [=](float x, float y) { return ImVec2(position.x + x * size, position.y + y * size); };
        const float stroke = (std::max)(1.4f, size * .07f);
        const auto line = [&](float x, float y, float xx, float yy) { draw->AddLine(p(x,y), p(xx,yy), color, stroke); };
        switch (kind)
        {
        case Kind::Heart:
            draw->AddCircleFilled(p(.31f,.34f), size*.205f, color, 24);
            draw->AddCircleFilled(p(.69f,.34f), size*.205f, color, 24);
            draw->AddTriangleFilled(p(.12f,.39f), p(.88f,.39f), p(.5f,.89f), color);
            line(.20f,.34f,.28f,.25f);
            break;
        case Kind::Shield:
        {
            const ImVec2 points[]{p(.16f,.19f),p(.5f,.08f),p(.84f,.19f),p(.79f,.59f),p(.5f,.9f),p(.21f,.59f)};
            draw->AddConvexPolyFilled(points, 6, color);
            draw->AddLine(p(.5f,.22f),p(.5f,.7f),IM_COL32(16,42,47,255),stroke);
            break;
        }
        case Kind::Relic:
        {
            const ImVec2 points[]{p(.27f,.14f),p(.73f,.14f),p(.94f,.4f),p(.5f,.91f),p(.06f,.4f)};
            draw->AddPolyline(points, 5, color, ImDrawFlags_Closed, stroke);
            line(.08f,.4f,.92f,.4f); line(.27f,.16f,.38f,.4f); line(.73f,.16f,.62f,.4f);
            line(.38f,.4f,.5f,.88f); line(.62f,.4f,.5f,.88f);
            break;
        }
        case Kind::Deck:
            draw->AddRect(p(.25f,.09f),p(.88f,.79f),color,size*.06f,0,stroke);
            draw->AddRectFilled(p(.12f,.22f),p(.74f,.92f),IM_COL32(17,35,39,255),size*.06f);
            draw->AddRect(p(.12f,.22f),p(.74f,.92f),color,size*.06f,0,stroke);
            draw->AddCircle(p(.43f,.56f),size*.12f,color,20,stroke);
            break;
        case Kind::Guide:
            draw->AddCircle(p(.5f,.5f),size*.39f,color,32,stroke);
            draw->PathArcTo(p(.5f,.37f),size*.135f,3.5f,7.0f,16);
            draw->PathStroke(color,0,stroke);
            line(.61f,.45f,.5f,.57f); line(.5f,.57f,.5f,.62f);
            draw->AddCircleFilled(p(.5f,.75f),size*.04f,color,12);
            break;
        case Kind::Camera:
        {
            const ImVec2 points[]{p(alternate?.14f:.22f,.2f),p(.85f,.2f),p(alternate?.91f:.85f,.8f),p(alternate?.07f:.22f,.8f)};
            draw->AddPolyline(points,4,color,ImDrawFlags_Closed,stroke);
            draw->AddCircleFilled(p(.5f,.5f),size*.09f,color,20);
            line(.35f,.65f,.65f,.35f);
            break;
        }
        case Kind::Settings:
            for (int tooth=0; tooth<8; ++tooth)
            {
                const float a=static_cast<float>(tooth)*.78539816339f;
                draw->AddLine(p(.5f+std::cos(a)*.28f,.5f+std::sin(a)*.28f),
                    p(.5f+std::cos(a)*.43f,.5f+std::sin(a)*.43f),color,stroke*1.5f);
            }
            draw->AddCircle(p(.5f,.5f),size*.29f,color,32,stroke*1.4f);
            draw->AddCircle(p(.5f,.5f),size*.115f,color,24,stroke);
            break;
        }
    }

    inline void Status(Kind kind, ImU32 color, const char* tooltip, float size = 28.0f)
    {
        const ImVec2 position = ImGui::GetCursorScreenPos();
        ImGui::Dummy({size,size});
        Draw(ImGui::GetWindowDrawList(),kind,position,size,color);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",tooltip);
    }

    inline bool Button(const char* id, Kind kind, const char* tooltip, ImVec2 size,
        bool selected = false, int count = -1, bool alternate = false)
    {
        const ImVec2 position = ImGui::GetCursorScreenPos();
        const bool pressed = ImGui::InvisibleButton(id,size,ImGuiButtonFlags_EnableNav);
        const bool hovered = ImGui::IsItemHovered();
        const bool focused = ImGui::IsItemFocused();
        const auto faded = [](ImU32 value) {
            ImVec4 rgba = ImGui::ColorConvertU32ToFloat4(value);
            rgba.w *= ImGui::GetStyle().Alpha;
            return ImGui::ColorConvertFloat4ToU32(rgba);
        };
        const ImVec2 maximum(position.x+size.x,position.y+size.y);
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(position,maximum,faded(selected ? IM_COL32(35,69,66,255) :
            hovered ? IM_COL32(41,57,56,255) : IM_COL32(17,32,36,240)),7);
        draw->AddRect(position,maximum,faded(hovered || selected || focused ? Gold : IM_COL32(85,112,108,220)),7,0,hovered || focused?1.8f:1.0f);
        const float iconSize=(std::min)(24.0f,size.y-8.0f);
        const float left=count>=0 ? 8.0f : (size.x-iconSize)*.5f;
        Draw(draw,kind,{position.x+left,position.y+(size.y-iconSize)*.5f},iconSize,
            faded(hovered || selected ? Gold : Cream),alternate);
        if(count>=0)
        {
            char value[24]{}; std::snprintf(value,sizeof(value),"%d",count);
            const float font=(std::min)(ImGui::GetFontSize(),size.y-10.0f);
            draw->AddText(ImGui::GetFont(),font,{position.x+left+iconSize+6,
                position.y+(size.y-font)*.5f},faded(Cream),value);
        }
        if(hovered || (focused && ImGui::GetIO().NavVisible))
        {
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("%s",tooltip);
        }
        return pressed;
    }
}
