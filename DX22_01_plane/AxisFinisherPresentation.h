#pragma once
#include "GameEvent.h"
#include "PierceTraceRules.h"

// 演出の可否は確定した発動から判断し、その発動に伴う
// リソース変化・帰還・移動の通知からは判断しない。
namespace AxisFinisherPresentation
{
    inline const char* MinionLaunchLabel(const AxisAbilityResolvedEvent& event)
    {
        if (event.finisher && event.consumed >= PierceTraceRules::FirstOverchargeStack)
            return "PIERCE OVERCHARGE";
        return event.enhanced ? reinterpret_cast<const char*>(u8"\u5f37\u5316\u30df\u30cb\u30aa\u30f3 \u767a\u9032")
            : reinterpret_cast<const char*>(u8"\u30df\u30cb\u30aa\u30f3 \u767a\u9032");
    }

    inline int Tier(const AxisAbilityResolvedEvent& event)
    {
        if (!event.finisher) return 0;
        switch (event.action)
        {
        case AxisAbilityAction::HeavyFinisherImpact:
        case AxisAbilityAction::PierceMinionLaunched:
        case AxisAbilityAction::PierceFinisherHit:
        case AxisAbilityAction::ReflectionPinballActivated:
        case AxisAbilityAction::AnchorFinisherArea:
            break;
        default: return 0;
        }
        if (event.amount <= 0 && event.consumed <= 0 && event.affectedCount <= 0 && event.appliedDamage <= 0)
            return 0;
        const bool maximumLaunch = event.action == AxisAbilityAction::PierceMinionLaunched &&
            event.consumed >= PierceTraceRules::MaxStackCount &&
            event.affectedCount > static_cast<int>(PierceTraceRules::MaxTraceCount);
        if (maximumLaunch || (event.action != AxisAbilityAction::PierceMinionLaunched &&
            (event.defeatCount >= 2 || event.affectedCount >= 3))) return 3;
        return event.enhanced ? 2 : 1;
    }

    inline bool ClaimFirstFinisher(const AxisAbilityResolvedEvent& event, bool& presentedThisShot)
    {
        if (Tier(event) <= 0 || presentedThisShot) return false;
        presentedThisShot = true;
        return true;
    }

    inline bool ShowCaption(const AxisAbilityResolvedEvent& event, bool firstFinisher)
    {
        // ShotFired は一括発射前にフラグをリセットする。各発射には
        // 一括処理の合計が含まれるため、最初のイベントから正しい段階が分かる。
        // 他の能力の説明表示は、共有の画面揺れ制限とは独立させる。
        return event.action != AxisAbilityAction::PierceMinionLaunched ||
            Tier(event) <= 0 || firstFinisher;
    }
}
