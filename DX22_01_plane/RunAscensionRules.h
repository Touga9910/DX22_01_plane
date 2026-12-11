#pragma once

#include "ProgressionProfile.h"
#include "json/json.hpp"

#include <cstdint>
#include <optional>
#include <string>

// 明示指定の検証と既定値の選択を共有し、保存上の選択難易度は変更しない。
namespace RunAscensionRules
{
enum class Error { None, IntegerRequired, OutOfRange, Locked };

struct Request
{
    std::optional<int> value;
    Error error = Error::None;
};

inline Error Validate(int level, int highestUnlocked)
{
    if (level < 0 || level > ProgressionProfile::MaximumAscension) return Error::OutOfRange;
    if (level > highestUnlocked) return Error::Locked;
    return Error::None;
}

inline std::string ErrorMessage(Error error)
{
    switch (error)
    {
    case Error::IntegerRequired: return "ascension must be an integer.";
    case Error::OutOfRange:
        return "ascension must be between 0 and " + std::to_string(ProgressionProfile::MaximumAscension) + ".";
    case Error::Locked: return "ascension has not been unlocked in the current profile.";
    default: return {};
    }
}

inline Request ParseMcpRequest(const nlohmann::json& arguments, int highestUnlocked)
{
    if (!arguments.contains("ascension")) return {};
    const auto& value = arguments["ascension"];
    if (!value.is_number_integer()) return {std::nullopt, Error::IntegerRequired};
    int level = 0;
    if (value.is_number_unsigned())
    {
        const auto number = value.get<std::uint64_t>();
        if (number > static_cast<std::uint64_t>(ProgressionProfile::MaximumAscension))
            return {std::nullopt, Error::OutOfRange};
        level = static_cast<int>(number);
    }
    else
    {
        const auto number = value.get<std::int64_t>();
        if (number < 0 || number > ProgressionProfile::MaximumAscension)
            return {std::nullopt, Error::OutOfRange};
        level = static_cast<int>(number);
    }
    const auto error = Validate(level, highestUnlocked);
    return error == Error::None ? Request{level, error} : Request{std::nullopt, error};
}

inline int Resolve(bool useSelectedAscension, int selectedAscension, std::optional<int> requested)
{
    return requested.value_or(useSelectedAscension ? selectedAscension : 0);
}
}
