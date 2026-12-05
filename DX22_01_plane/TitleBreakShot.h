#pragma once

#include "ShotPowerRules.h"
#include <SimpleMath.h>
#include <random>

// タイトル専用。ラックには確実に当てつつ、打点と威力の微差で散り方を変える。
namespace TitleBreakShot
{
    using Vector3=DirectX::SimpleMath::Vector3;
    inline constexpr float MaximumAimOffset=.75f;
    inline constexpr float MinimumPowerFraction=.93f;
    inline constexpr float MaximumPowerFraction=1.0f;

    inline Vector3 Velocity(const Vector3& cue,const Vector3& apex,std::mt19937& random)
    {
        std::uniform_real_distribution<float> aim(-MaximumAimOffset,MaximumAimOffset);
        std::uniform_real_distribution<float> power(MinimumPowerFraction,MaximumPowerFraction);
        auto direction=apex-cue;direction.y=0;direction.Normalize();
        const Vector3 sideways(-direction.z,0,direction.x);
        direction=apex+sideways*aim(random)-cue;direction.y=0;direction.Normalize();
        return direction*ShotPowerRules::AtFraction(power(random));
    }
}
