#pragma once

#include "BattleTypes.h"

#include <cstdint>

// ゲームオブジェクトと描画コンポーネント用の、読み取り専用の戦闘値.
// 呼び出し側に Game の統括機能や可変のルール状態は不要.
class GameBattleView final
{
public:
    static BattleState State();
    static bool AcceptsHumanInput();
    static bool AcceptsDebugMovement();
    static bool ClearRewardActive();
    static int CushionRegionCount();
    static bool IsCushionChargeActive(int region);
    static int CurrentShotCollisionAttackBonus();
    static int CurrentShotImpactAttack();
    static int PierceMaximumUses();
    static float PierceSpeedRetention();
	static int ScaleEnemyCollisionDamage(int damage);
    static bool IsCurrentShotPierceCategory();
	static bool IsCurrentShotBounceCategory();
	static bool IsPinballTarget(std::uintptr_t targetId);

    /// <summary>
    /// 戦闘参照用の静的インターフェースをインスタンス化できないようにする。
    /// </summary>
    GameBattleView() = delete;
};
