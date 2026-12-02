#pragma once

#include <array>
#include <string>
#include <utility>
#include <vector>

// Presentation consumes applied facts. It never estimates kills from damage.
namespace ShotResultPresentation
{
    struct AxisOutcome
    {
        int gained = 0;
        int consumed = 0;
        int hits = 0;
        int defeats = 0;
        int appliedDamage = 0;
        int launches = 0;
        bool finisher = false;
        int abilityConsumed = 0;
    };

    inline std::vector<std::string> BuildAxisLines(
        const std::array<AxisOutcome, 4>& outcomes,
        const std::array<std::string, 4>& labels)
    {
        std::vector<std::string> lines;
        for (std::size_t index = 0; index < outcomes.size(); ++index)
        {
            const auto& value = outcomes[index];
            if (value.gained <= 0 && value.consumed <= 0 && value.abilityConsumed <= 0 && value.hits <= 0 &&
                value.defeats <= 0 && value.appliedDamage <= 0 && value.launches <= 0 && !value.finisher)
                continue;
            std::string line = value.finisher ? "FINISH " + labels[index] : labels[index];
            if (index == 3)
            {
                const int selfDelta = value.gained - value.consumed;
                if (selfDelta != 0) line += std::string(selfDelta > 0 ? " SELF+" : " SELF") + std::to_string(selfDelta);
            }
            else if (value.gained > 0) line += " +" + std::to_string(value.gained);
            const int cost = index == 3 ? value.abilityConsumed :
                value.abilityConsumed > 0 ? value.abilityConsumed : value.consumed;
            if (cost > 0) line += (index == 3 ? " MARK" : " COST") + std::to_string(cost);
            if (value.launches > 0) line += " -> SHOT x" + std::to_string(value.launches);
            if (value.hits > 0) line += " -> AREA x" + std::to_string(value.hits);
            if (value.appliedDamage > 0 && value.hits <= 0) line += " / DMG " + std::to_string(value.appliedDamage);
            if (value.defeats > 0) line += " / BREAK x" + std::to_string(value.defeats);
            lines.push_back(std::move(line));
        }
        return lines;
    }
}
