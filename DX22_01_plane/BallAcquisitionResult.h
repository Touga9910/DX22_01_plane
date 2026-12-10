#pragma once

#include <cstdint>
#include <string>

// 新規取得に対して一度だけ適用した携帯研磨台の結果。表示・MCPはこの値を読むだけ。
struct BallAcquisitionResult
{
    bool acquired = false;
    bool autoUpgradeTriggered = false;
    int hpCost = 0;
    std::uint64_t instanceId = 0;
    std::string ballId;
    std::string ballName;
    int upgradeLevelBefore = 0;
    int upgradeLevelAfter = 0;
};

inline std::string BallAcquisitionMessage(const BallAcquisitionResult& result)
{
    if (!result.acquired) return {};
    std::string message = reinterpret_cast<const char*>(u8"獲得：") + result.ballName;
    message += " +" + std::to_string(result.upgradeLevelAfter);
    if (result.autoUpgradeTriggered)
    {
        message += reinterpret_cast<const char*>(u8" ／携帯研磨台：強化 ");
        message += std::to_string(result.upgradeLevelBefore) + reinterpret_cast<const char*>(u8"→") +
            std::to_string(result.upgradeLevelAfter) + " (HP -" + std::to_string(result.hpCost) + ")";
    }
    return message;
}
