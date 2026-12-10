#pragma once

#include "GameTypes.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cmath>

// コードで生成する共通のレリック画像。ここでは描画プリミティブの登録だけを行い、
// アイテムID、操作範囲の矩形、名前、説明は呼び出し側で管理する。
namespace RelicSymbolPresentation
{
    inline void Draw(ImDrawList* draw, RelicType type, ImVec2 position, ImVec2 size,
        bool muted = false)
    {
        if (draw == nullptr || !std::isfinite(size.x) || !std::isfinite(size.y) ||
            size.x <= 0 || size.y <= 0) return;
        const float side = (std::min)(size.x,size.y);
        const float x = position.x+(size.x-side)*.5f, y = position.y+(size.y-side)*.5f;
        const float stroke = std::clamp(side*.028f,1.0f,4.0f);
        const ImU32 ink = muted ? IM_COL32(201,201,193,255) : IM_COL32(244,207,105,255);
        const ImU32 paper = muted ? IM_COL32(75,77,75,255) : IM_COL32(38,53,48,255);
        const auto p = [=](float u,float v) { return ImVec2(x+u*side,y+v*side); };
        const auto line = [&](float a,float b,float c,float d)
            { draw->AddLine(p(a,b),p(c,d),ink,stroke); };
        const auto ring = [&](float a,float b,float radius)
            { draw->AddCircle(p(a,b),radius*side,ink,24,stroke); };
        const auto box = [&](float a,float b,float c,float d)
            { draw->AddRect(p(a,b),p(c,d),ink,side*.025f,0,stroke); };
        const auto arrow = [&](float a,float b,float c,float d)
        {
            line(a,b,c,d);
            const float length = std::hypot(c-a,d-b);
            if (length < .0001f) return;
            const float u=(c-a)/length,v=(d-b)/length;
            draw->AddTriangleFilled(p(c,d),p(c-u*.11f-v*.055f,d-v*.11f+u*.055f),
                p(c-u*.11f+v*.055f,d-v*.11f-u*.055f),ink);
        };
        draw->AddCircleFilled(p(.5f,.5f),side*.44f,paper,40);
        draw->AddCircle(p(.5f,.5f),side*.44f,ink,40,stroke*.65f);
        switch (type)
        {
        case RelicType::AllBallAttackUp:
            for(float u:{.31f,.5f,.69f}) ring(u,.66f,.09f);
            arrow(.5f,.51f,.5f,.21f);
            break;
        case RelicType::CollisionAttackUp:
            ring(.28f,.53f,.13f); ring(.72f,.53f,.13f);
            line(.5f,.33f,.5f,.72f); line(.42f,.39f,.58f,.66f);
            line(.58f,.39f,.42f,.66f);
            break;
        case RelicType::BankShot:
            line(.78f,.22f,.78f,.79f);
            line(.22f,.72f,.70f,.43f); arrow(.70f,.43f,.36f,.23f);
            ring(.22f,.72f,.045f);
            break;
        case RelicType::EmergencyRepairKit:
            box(.23f,.34f,.77f,.75f); box(.39f,.22f,.61f,.34f);
            line(.5f,.44f,.5f,.65f); line(.39f,.545f,.61f,.545f);
            break;
        case RelicType::StandardBallScope:
            ring(.5f,.5f,.235f); ring(.5f,.5f,.07f);
            line(.5f,.16f,.5f,.35f); line(.5f,.65f,.5f,.84f);
            line(.16f,.5f,.35f,.5f); line(.65f,.5f,.84f,.5f);
            break;
        case RelicType::HeavyBallCore:
            draw->AddRectFilled(p(.28f,.23f),p(.72f,.42f),ink,side*.025f);
            box(.46f,.42f,.56f,.73f);
            line(.3f,.79f,.7f,.79f); line(.31f,.66f,.37f,.72f); line(.69f,.66f,.63f,.72f);
            break;
        case RelicType::PierceBallCharger:
            for(float u:{.34f,.5f,.66f}) line(u,.29f,u,.73f);
            arrow(.18f,.51f,.83f,.51f);
            break;
        case RelicType::BounceBallSpring:
        {
            line(.32f,.21f,.68f,.21f); line(.32f,.79f,.68f,.79f);
            const std::array<ImVec2,8> spring={{p(.5f,.21f),p(.39f,.3f),p(.61f,.38f),
                p(.39f,.46f),p(.61f,.54f),p(.39f,.62f),p(.61f,.70f),p(.5f,.79f)}};
            draw->AddPolyline(spring.data(),static_cast<int>(spring.size()),ink,0,stroke);
            break;
        }
        case RelicType::AnchorBallChain:
            ring(.5f,.24f,.075f); line(.5f,.315f,.5f,.76f); line(.33f,.43f,.67f,.43f);
            draw->PathArcTo(p(.5f,.54f),side*.235f,0,3.14159265359f,20);
            draw->PathStroke(ink,0,stroke);
            arrow(.265f,.61f,.265f,.49f); arrow(.735f,.61f,.735f,.49f);
            break;
        case RelicType::BountyList:
            box(.26f,.2f,.74f,.8f);
            line(.34f,.32f,.65f,.32f); line(.34f,.43f,.54f,.43f);
            ring(.55f,.61f,.12f); line(.55f,.54f,.55f,.68f);
            break;
        case RelicType::ExpandedBallOffer:
            for(float v:{.35f,.57f}) for(float u:{.29f,.5f,.71f}) ring(u,v,.073f);
            ring(.5f,.79f,.073f);
            break;
        case RelicType::PortableGrindstone:
            ring(.51f,.46f,.22f);
            ring(.51f,.46f,.06f);
            box(.25f,.68f,.77f,.77f);
            line(.29f,.34f,.21f,.25f);
            line(.18f,.46f,.28f,.46f);
            break;
        case RelicType::BallMerchant:
            draw->AddTriangle(p(.2f,.4f),p(.5f,.21f),p(.8f,.4f),ink,stroke);
            box(.25f,.4f,.75f,.76f); line(.25f,.53f,.75f,.53f);
            ring(.4f,.65f,.055f); arrow(.53f,.65f,.7f,.65f);
            break;
        default:
            ring(.5f,.5f,.18f);
            break;
        }
    }
}
