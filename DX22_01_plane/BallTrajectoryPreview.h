#pragma once

#include "BallPhysicsRules.h"
#include "Collision.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class BallComponent;
class GameWorld;
class Pocket;
class TableFrame;

namespace BallTrajectoryPreview
{
	struct BallSnapshot final
	{
		BallPhysicsRules::Body physics;
		DirectX::SimpleMath::Vector3 acceleration =
			DirectX::SimpleMath::Vector3::Zero;
		bool active = true;
		bool guideEnemy = false;
		bool guideChainCenter = false;
	};

	struct Input final
	{
		std::vector<BallSnapshot> balls;
		std::vector<Collision::Segment> walls;
		std::vector<Collision::Sphere> pockets;
		std::uintptr_t playerId = 0;
	};

	struct ContactGuide final
	{
		bool hitBall = false;
		bool hitEnemy = false;
		bool chainImpactCenter = false;
		DirectX::SimpleMath::Vector3 playerPosition =
			DirectX::SimpleMath::Vector3::Zero;
		DirectX::SimpleMath::Vector3 ballPosition =
			DirectX::SimpleMath::Vector3::Zero;
		DirectX::SimpleMath::Vector3 ballDirection =
			DirectX::SimpleMath::Vector3::Zero;
	};

	struct Result final
	{
		std::vector<DirectX::SimpleMath::Vector3> path;
		ContactGuide initialContactGuide;
		bool reachedBlockingContact = false;
		bool complete = false;
		bool pathTruncated = false;
		int ticks = 0;
		std::size_t copiedBalls = 0;
		double milliseconds = 0.0;
	};

	// 最初の進路を遮る接触までに必要な物理値だけを取得する。
	// HP、ダメージ、強化効果、報酬、ショット評価は対象外とする。
	Input Capture(
		const std::vector<BallComponent*>& balls,
		const std::vector<TableFrame*>& tableFrames,
		const std::vector<Pocket*>& pockets,
		const BallComponent& player,
		int pierceMaximumUses,
		float pierceSpeedRetention);
	Input Capture(
		const GameWorld& world,
		const BallComponent& player,
		int pierceMaximumUses,
		float pierceSpeedRetention);

	// 表示する進入軌道だけをシミュレートする。
	// 共通の衝突・摩擦ルールを使い、戦闘状態や接触後の連鎖は生成しない。
	Result Predict(
		Input input,
		const DirectX::SimpleMath::Vector3& velocity,
		bool skipFirstPlayerFriction);

	// Allocation-free signature used by the per-frame preview cache check.
	std::uint64_t WorldKey(
		const GameWorld& world,
		int pierceMaximumUses,
		float pierceSpeedRetention);
}
