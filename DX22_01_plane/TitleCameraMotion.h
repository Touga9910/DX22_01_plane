#pragma once

#include <algorithm>
#include <cmath>

// タイトル専用。待機視点から手球が手前に見える初期視点へ、最短角で復帰する。
namespace TitleCameraMotion
{
    inline constexpr float Pi=3.14159265358979323846f;
    inline constexpr float FullTurn=2.0f*Pi;
    inline constexpr float MinimumApproachSeconds=.8f;
    inline constexpr float MaximumApproachSeconds=1.8f;
    inline constexpr float ShortReturnAngle=Pi/6.0f;

    /// @brief 同じ向きを表す[-pi, pi]内の最短復帰角を返す。非有限値は初期視点として扱う。
    inline float NormalizeYaw(float yaw)
    {
        return std::isfinite(yaw)?std::remainder(yaw,FullTurn):0.0f;
    }

    /// @brief 30度以内は従来の0.8秒を使い、180度では1.8秒になる開始時の接近時間を返す。
    inline float ApproachSeconds(float startYaw)
    {
        const float angle=std::abs(NormalizeYaw(startYaw));
        const float t=std::clamp((angle-ShortReturnAngle)/(Pi-ShortReturnAngle),0.0f,1.0f);
        const float eased=t*t*(3.0f-2.0f*t);
        return MinimumApproachSeconds+(MaximumApproachSeconds-MinimumApproachSeconds)*eased;
    }

    /// @brief easing済みの接近率で、開始角から最短方向にyaw=0へ戻す。easingは重ねない。
    /// @param approachBlend TitleSequence::CameraBlend()が返す0から1の値。非有限値では開始角を保つ。
    inline float YawAtBlend(float startYaw,float approachBlend)
    {
        const float blend=std::isfinite(approachBlend)?std::clamp(approachBlend,0.0f,1.0f):0.0f;
        if(blend>=1.0f)return 0.0f;
        return NormalizeYaw(startYaw)*(1.0f-blend);
    }
}
