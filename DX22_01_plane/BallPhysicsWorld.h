#pragma once

#include "ContinuousBallStepper.h"

#include <functional>

class BallComponent;
class GameWorld;

namespace DirectX::SimpleMath
{
    struct Vector3;
}

struct BallPhysicsWorldContext
{
    GameWorld& world;
    std::function<bool()> shouldContinue;
    std::function<void(
        BallComponent&,
        const DirectX::SimpleMath::Vector3&,
        const DirectX::SimpleMath::Vector3&)> traceMovement;
};

class BallPhysicsWorld final
{
public:
    static constexpr const char* ModelName = "synchronized_ccd_toi_v1";
    // 全コンポーネントが当該ティックの摩擦・停止状態を準備した後に一度呼び出す。
    static ContinuousBallStepper::Result Step(
        const BallPhysicsWorldContext& context);
};
