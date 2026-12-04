#pragma once

#include "AudioFeedback.h"
#include "json/json.hpp"

// Presentation diagnostics only. Iterate the runtime categories so adding an
// SE cannot silently leave its real requests/plays out of the MCP publication.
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
