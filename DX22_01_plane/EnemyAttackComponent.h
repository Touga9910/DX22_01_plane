#pragma once

#include "Component.h"

class EnemyBall;
class PlayerBall;

// EnemyBall の既存の攻撃値を PlayerBall へ適用する。
class EnemyAttackComponent final : public Component
{
public:
	// 同じ GameObject に付いた EnemyBall をキャッシュする。
    void Awake() override;

	// 任意の行動倍率を使って現在の攻撃値を適用する。
    void Attack(PlayerBall* player, float damageMultiplier = 1.0f);
    int CalculateDamage(float damageMultiplier = 1.0f) const;

private:
	EnemyBall* m_Enemy = nullptr;
};
