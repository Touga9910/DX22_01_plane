#pragma once

#include "SimpleMath.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

// Value-only area rules, shared by the live arena and disposable prediction.
namespace AreaImpactRules
{
    using DirectX::SimpleMath::Vector3;

    struct Target
    {
        std::size_t index = 0;
        float distanceSquared = 0.0f;
        std::size_t stableOrder = 0;
    };

    inline bool NearerFirst(const Target& first, const Target& second)
    {
        if (first.distanceSquared != second.distanceSquared)
            return first.distanceSquared < second.distanceSquared;
        return first.stableOrder < second.stableOrder;
    }

    inline bool AnchorAreaReady(int consumed, int threshold, int areaDamage, float radius)
    {
        return consumed > 0 && consumed >= (std::max)(0, threshold) &&
            areaDamage > 0 && radius > 0.0f;
    }

    inline constexpr float MaximumAddedSpeed = 1.2f;
    inline constexpr float MaximumPlanarSpeed = 4.0f;

    // Zero applied damage never pushes. A lethal hit may push the newly gray
    // ball; the caller marks the impulse as player-driven for physical relays.
    inline Vector3 OutwardVelocity(const Vector3& center, const Vector3& position,
        const Vector3& velocity, int appliedDamage, std::size_t stableEnemyOrder)
    {
        if (appliedDamage <= 0) return velocity;
        Vector3 direction = position - center;
        direction.y = 0.0f;
        if (direction.LengthSquared() <= 0.000001f)
        {
            switch (stableEnemyOrder % 4)
            {
            case 0: direction = Vector3::UnitX; break;
            case 1: direction = Vector3::UnitZ; break;
            case 2: direction = -Vector3::UnitX; break;
            default: direction = -Vector3::UnitZ; break;
            }
        }
        direction.Normalize();
        const float addedSpeed = (std::min)(MaximumAddedSpeed,
            0.4f + 0.1f * static_cast<float>((std::min)(8, appliedDamage)));
        const float beforeSpeed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        Vector3 result = velocity + direction * addedSpeed;
        const float afterSpeed = std::sqrt(result.x * result.x + result.z * result.z);
        const float speedLimit = (std::max)(MaximumPlanarSpeed, beforeSpeed);
        if (afterSpeed > speedLimit)
        {
            result.x *= speedLimit / afterSpeed;
            result.z *= speedLimit / afterSpeed;
        }
        return result;
    }
}
