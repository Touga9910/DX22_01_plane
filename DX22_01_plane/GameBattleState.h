#pragma once

#include "AnchorStackRules.h"
#include "AxisSupportRules.h"
#include "BattleController.h"
#include "CushionChargeRules.h"
#include "HeavyCollisionRules.h"
#include "PierceTraceRules.h"

#include <array>
#include <cstdint>
#include <unordered_set>

class EnemyBall;

// 戦闘やショットを処理している間だけ存在する可変状態。
// この集約は Game が所有し、引き続き処理統括の境界となる一方、
// Game.h の利用側は個々の戦闘ルールの型を解析しなくてよくなる。
struct GameBattleState final
{
    BattleController controller;
    CushionChargeRules::State cushionCharges{};
    bool cushionBoostConsumedThisShot = false;
    int cushionStrongUsesThisShot = 0;
    int synergyDamageBonusThisShot = 0;
    HeavyCollisionRules::State heavyCollisions{};
    PierceTraceRules::State pierceTraces{};
    AnchorStackRules::State anchorStacks{};
    bool heavyFinisherConsumedThisShot = false;
	bool pierceFinisherPresentedThisShot = false;
	bool anchorFinisherTriggeredThisShot = false;
    EnemyBall* anchorContactTarget = nullptr;
    std::unordered_set<const EnemyBall*> piercedEnemiesThisShot;
    int playerShield = 0;
	// 支援球は別の軸へ橋渡しできるが、その軸専用の生成役を置き換えない。
	// ショット開始時にリセットし、全ての橋渡し箇所で共有する。
	int crossAxisSupportGeneratedThisTurn = 0;
	static constexpr int CrossAxisSupportLimitPerTurn = AxisSupportRules::LimitPerShot;
	bool originAnchorCrossAxisBridgePending = false;

	// ショット終了時の演出スナップショットのためだけに収集する値。
	// 物理、ダメージ、ルールの判断はこれらのフィールドを参照しない。
	int presentationHitCount = 0;
	int presentationDamage = 0;
	int presentationDefeatCount = 0;
	int presentationChargeInterruptions = 0;
	std::array<int, 4> presentationResourceGained{};
	std::array<int, 4> presentationResourceConsumed{};
	std::uint32_t presentationFinisherMask = 0;
	std::array<int, 4> presentationAbilityHits{};
	std::array<int, 4> presentationAbilityDefeats{};
	std::array<int, 4> presentationAbilityDamage{};
	std::array<int, 4> presentationAbilityConsumed{};
	int presentationMinionsLaunched = 0;
	std::uint64_t presentationCollisionEpisodeId = 0;
};
