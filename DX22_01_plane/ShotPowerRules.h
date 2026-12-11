#pragma once
#include <algorithm>
#include <cmath>
namespace ShotPowerRules
{
    inline constexpr float Minimum=1.0f;
    inline constexpr float Maximum=8.0f;
    inline float FromMouseDrag(float dx, float dy)
    {
        constexpr float pixelsForMaximum = 300.0f;
        constexpr float previewStep = 0.1f;
        const float fraction = std::clamp(std::sqrt(dx * dx + dy * dy) / pixelsForMaximum, 0.0f, 1.0f);
        const float raw = Minimum + (Maximum - Minimum) * fraction;
        return std::clamp(std::floor(raw / previewStep + 0.5f) * previewStep, Minimum, Maximum);
    }

    /// <summary>
    /// 最大パワーに指定割合を掛け、発射可能なパワー範囲に制限する。
    /// </summary>
    constexpr float AtFraction(float ratio)
    { return std::clamp(Maximum*ratio,Minimum,Maximum); }
}
