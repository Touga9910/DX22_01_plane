#pragma once

#include <string_view>

// 回復専用球では回復を主目的にし、吸血球では与ダメージも同じ候補の利益として残す。
namespace ShotRecoveryEvaluation
{
    inline float RecoveryWeight(std::string_view ballId, int hp)
    {
        const float urgency = hp <= 10 ? 3.0f : 1.0f;
        return (ballId == "player_healing" ? 4.0f : 2.0f) * urgency;
    }

    inline float DamageWeight(std::string_view ballId)
    {
        return ballId == "player_healing" ? 0.25f : 1.0f;
    }
}
