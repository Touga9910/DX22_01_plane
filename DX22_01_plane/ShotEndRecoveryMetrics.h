#pragma once

#include "BallShotPrediction.h"
#include "json/json.hpp"

#include <algorithm>

// 接触時のイベント球回復と、終了時レリック回復の観測を混ぜない。
namespace ShotEndRecoveryMetrics
{
inline constexpr const char* HpScope = "after_shot_end_effects_before_enemy_turn";
inline constexpr const char* PhysicalStopHpScope = "physical_stop_before_shot_end_effects";

inline const char* Scope(const BallShotPrediction::Result& result)
{
    return result.endOfShotRelicRecoveryResolved ? HpScope : PhysicalStopHpScope;
}

inline nlohmann::json Write(const BallShotPrediction::Result& result)
{
    const auto& recovery = result.endOfShotRelicHealing;
    return {{"source", "emergency_repair_kit"},
        {"resolved", result.endOfShotRelicRecoveryResolved},
        {"triggered", recovery.effective > 0},
        {"potential_healing", recovery.potential},
        {"effective_healing", recovery.effective},
        {"lost_healing", recovery.lost}};
}

inline void Append(nlohmann::json& metrics, const BallShotPrediction::Result& result,
    int hpBefore, int hpAfter)
{
    metrics["end_of_shot_relic_healing"] = Write(result);
    metrics["player_hp_scope"] = Scope(result);
    metrics["player_hp_before"] = hpBefore;
    metrics["player_hp_after"] = hpAfter;
    metrics["net_healing"] = (std::max)(0, hpAfter - hpBefore);
}
}
