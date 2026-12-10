#pragma once

#include "BallTrajectoryPreview.h"

#include <cstdint>

class PlayerBall;
struct PlayerBallData;

namespace DirectX::SimpleMath
{
    struct Vector3;
}

namespace BallShotPrediction
{
    struct Result;
}

// 有効なゲームコンテキストで共通のショット予測器を実行し、.
// プレイヤーの入力コンポーネントには Game の統括機能を公開しない.
class GameShotPrediction final
{
public:
	static BallTrajectoryPreview::Result Preview(
		const PlayerBall& player,
		const DirectX::SimpleMath::Vector3& velocity,
		bool skipFirstPlayerFriction);
	static std::uint64_t PreviewWorldKey();
    static BallShotPrediction::Result Predict(
        const PlayerBall& player,
        const DirectX::SimpleMath::Vector3& velocity,
        bool skipFirstPlayerFriction,
        const PlayerBallData* offer = nullptr);
    static std::uint64_t WorldKey();
    static void WriteVerification(
        const PlayerBall& player,
        const DirectX::SimpleMath::Vector3& velocity,
        bool skipFirstPlayerFriction);
    static void WriteVerificationActual(bool shotEndEffectsApplied = false);

    /// <summary>
    /// 静的なショット予測インターフェースのインスタンス化を禁止する。
    /// </summary>
    GameShotPrediction() = delete;
};
