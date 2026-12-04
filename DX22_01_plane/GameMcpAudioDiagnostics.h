#pragma once

#include "AudioFeedback.h"
#include "json/json.hpp"

// 演出の診断専用。実行時の分類を列挙し、SE の追加時に実際の要求や再生が
// MCP の公開情報から気付かないまま漏れることを防ぐ。
namespace GameMcpAudioDiagnostics
{
    inline nlohmann::json Categories(const AudioFeedbackDiagnostics& audio)
    {
        auto categories = nlohmann::json::object();
        for (std::size_t index = 0;
            index < static_cast<std::size_t>(CombatSeCategory::Count); ++index)
        {
            const auto category = static_cast<CombatSeCategory>(index);
            categories[CombatAudioRules::CategoryId(category)] = {
                {"requests", audio.categoryRequests[index]},
                {"played", audio.categoryPlayed[index]},
            };
        }
        return categories;
    }
}
