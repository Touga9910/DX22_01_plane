#pragma once

#include "SimpleMath.h"

class EnemyBall;
class BreakBall;
class Game;
class PlayerBall;
class NuisanceBall;
class PierceMinion;
struct BallStatus;
struct EnemyData;
struct NuisanceBallData;

// 共通の状態、物理、コライダー、描画、衝突、BallComponent の構成で
// 各ボールの GameObject を生成する。
class BallFactory final
{
public:
    // プレイヤー球を生成する。
    static PlayerBall* CreatePlayer(Game& game);

    // 指定したインデックスのブレイク球を生成する。
    static BreakBall* CreateBreakBall(Game& game, int index);

    // 敵球とその攻撃コンポーネントを生成する。
    static EnemyBall* CreateEnemy(Game& game, const EnemyData& data);

    // 指定した位置に妨害球を生成する。
    static NuisanceBall* CreateNuisanceBall(
        const NuisanceBallData& data,
        const DirectX::SimpleMath::Vector3& position);

	static PierceMinion* CreatePierceMinion(
		Game& game,
		const BallStatus& status,
		const DirectX::SimpleMath::Vector3& position,
		const DirectX::SimpleMath::Vector3& direction,
		float launchSpeed);
};
