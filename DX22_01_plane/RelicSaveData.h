#pragma once

#include "GameTypes.h"
#include "UiText.h"
#include "json/json.hpp"

#include <array>
#include <stdexcept>

namespace RelicSaveData
{
    inline constexpr int Unversioned = 1;
    inline constexpr int CurrentVersion = 3;
    inline constexpr int PreviousCount = 11;
    inline constexpr int RemovedDefenseIndex = 1;
    static_assert(static_cast<int>(RelicType::BallMerchant) == PreviousCount);

    enum class Layout { BeforeMerchant, LegacyDefense, BeforeGrindstone, Current };

    using OwnedRelics = std::array<bool, static_cast<std::size_t>(RelicType::Count)>;

    inline Layout ResolveLayout(const nlohmann::json& values, int version, bool allowOldPrefix = false)
    {
        if (!values.is_array()) throw std::runtime_error(UiText::InvalidSaveData);
        if (version == CurrentVersion && values.size() == OwnedRelics{}.size()) return Layout::Current;
        if (version == 2 && values.size() == static_cast<std::size_t>(RelicType::PortableGrindstone))
            return Layout::BeforeGrindstone;
        if (version == Unversioned)
        {
            // 元の12枠では、廃止された防御レリックがインデックス1に含まれていた。
            if (values.size() == PreviousCount + 1) return Layout::LegacyDefense;
            if (values.size() == PreviousCount || (allowOldPrefix && values.size() < PreviousCount))
                return Layout::BeforeMerchant;
        }
        throw std::runtime_error(UiText::InvalidSaveData);
    }

    inline int ResolveIndex(int index, Layout layout)
    {
        if (layout != Layout::LegacyDefense || index < RemovedDefenseIndex) return index;
        return index == RemovedDefenseIndex ? -1 : index - 1;
    }

    inline OwnedRelics ReadOwnedRelics(const nlohmann::json& values, Layout layout)
    {
        OwnedRelics relics{};
        for (int index = 0; index < static_cast<int>(values.size()); ++index)
        {
            const int target = ResolveIndex(index, layout);
            if (target >= 0) relics[target] = values[index].get<bool>();
        }
        return relics;
    }
}
