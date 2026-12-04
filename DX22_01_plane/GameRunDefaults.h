#pragma once

#include "BallStatus.h"
#include "PlayerRunStatus.h"

// ラン作成時に使う、設定由来の既定値を所有する。これらの値は、
// 進行中のランの可変な RunController 状態とは分離する。
class GameRunDefaults final
{
public:
	static constexpr int InitialMoney = 50;

	GameRunDefaults();
	BallStatus& PlayerBallStatus();
	const BallStatus& PlayerBallStatus() const;
	PlayerRunStatus& PlayerStatus();
	const PlayerRunStatus& PlayerStatus() const;
	float PlayerRadius() const;

private:
	BallStatus m_PlayerBallStatus{};
	PlayerRunStatus m_PlayerStatus{};
};
