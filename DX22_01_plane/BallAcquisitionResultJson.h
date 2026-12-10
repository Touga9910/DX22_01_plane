#pragma once

#include "BallAcquisitionResult.h"
#include "json/json.hpp"
#include <utility>

inline nlohmann::json WriteBallAcquisitionResult(const BallAcquisitionResult& result)
{
    return {
        {"acquired", result.acquired},
        {"auto_upgrade_triggered", result.autoUpgradeTriggered},
        {"hp_cost", result.hpCost},
        {"instance_id", result.instanceId},
        {"ball_id", result.ballId},
        {"ball_name", result.ballName},
        {"upgrade_level_before", result.upgradeLevelBefore},
        {"upgrade_level_after", result.upgradeLevelAfter},
    };
}

inline bool ReadBallAcquisitionResult(const nlohmann::json& json, BallAcquisitionResult& result)
{
    if (!json.is_object()) return false;
    try
    {
        BallAcquisitionResult restored;
        restored.acquired = json.at("acquired").get<bool>();
        restored.autoUpgradeTriggered = json.at("auto_upgrade_triggered").get<bool>();
        restored.hpCost = json.at("hp_cost").get<int>();
        restored.instanceId = json.at("instance_id").get<std::uint64_t>();
        restored.ballId = json.at("ball_id").get<std::string>();
        restored.ballName = json.at("ball_name").get<std::string>();
        restored.upgradeLevelBefore = json.at("upgrade_level_before").get<int>();
        restored.upgradeLevelAfter = json.at("upgrade_level_after").get<int>();
        if (restored.hpCost < 0 || restored.upgradeLevelBefore < 0 || restored.upgradeLevelBefore > 2 ||
            restored.upgradeLevelAfter < restored.upgradeLevelBefore || restored.upgradeLevelAfter > 2 ||
            (restored.acquired && (restored.instanceId == 0 || restored.ballId.empty())) ||
            (restored.autoUpgradeTriggered && (!restored.acquired || restored.hpCost != 2 ||
                restored.upgradeLevelAfter != restored.upgradeLevelBefore + 1)) ||
            (!restored.autoUpgradeTriggered && (restored.hpCost != 0 ||
                restored.upgradeLevelAfter != restored.upgradeLevelBefore))) return false;
        result = std::move(restored);
        return true;
    }
    catch (const nlohmann::json::exception&) { return false; }
}
