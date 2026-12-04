#pragma once

#include "BallPhysicsRules.h"
#include "AxisSupportRules.h"
#include "ShotRelicRules.h"
#include "BossCombatRules.h"
#include "BossEncounterRules.h"
#include "CushionChargeRules.h"
#include "HeavyCollisionRules.h"
#include "PierceTraceRules.h"
#include "EnemyBoardAbilityRules.h"
#include "PlayerBallData.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class BallComponent;
class Pocket;
class PlayerBall;
class TableFrame;

namespace BallShotPrediction
{
    struct Ball
    {
        BallPhysicsRules::Body physics;
        DirectX::SimpleMath::Vector3 acceleration = DirectX::SimpleMath::Vector3::Zero;
        int hp = 0, maxHp = 1, attack = 0, defense = 0;
		int anchorStacks = 0;
        std::string enemyId;
        float frontalMultiplier = 1.0f, pocketDamageRatio = 0.0f;
        std::vector<float> collisionDamageMultipliers;
        EnemyBoardAbilityType boardAbility = EnemyBoardAbilityType::None;
        float boardAbilityRadius = 0.0f;
        int protectionDamageReduction = 0;
        int collisionStage = 0, collisionGraceTicks = 0;
        std::unordered_map<std::uintptr_t, int> collisionGraceByBall;
        bool active = true, defeated = false, pocketed = false, playerSimulation = true;
        int stopCount = 0;
        BossCombatRules::State bossState;
        BossEncounterRules::TurnState bossTurn;
        bool bossMinion = false;
        int plannedAttackDamage = 0;
        bool hasPlannedAttack = false;
        bool breakBallUsed = false;
        bool nuisanceBall = false;
    };

    struct ContactGuide
    {
        bool hitBall = false;
        bool hitEnemy = false;
        bool chainImpactCenter = false;
        DirectX::SimpleMath::Vector3 playerPosition = DirectX::SimpleMath::Vector3::Zero;
        DirectX::SimpleMath::Vector3 ballPosition = DirectX::SimpleMath::Vector3::Zero;
        DirectX::SimpleMath::Vector3 ballDirection = DirectX::SimpleMath::Vector3::Zero;
    };

    struct Result
    {
        std::vector<DirectX::SimpleMath::Vector3> path;
        // 壁または貫通しない球と新たに接触すると、接触後の軌道区間が始まる。
        // AI はシミュレーション結果と軌道の全体を参照できる。
        std::vector<std::size_t> reflectionPathIndices;
        ContactGuide initialContactGuide;
        std::vector<Ball> balls;
		ShotRelicRules shot;
		CushionChargeRules::State cushionCharges{};
		bool cushionBoostConsumed = false;
        bool complete = false, pathTruncated = false;
        int ticks = 0, substeps = 0, damage = 0;
        int bossFixedDamage = 0, breakBallHits = 0;
        int bossPocketDamage = 0, bossPocketCount = 0;
        // 物理シミュレーションの終点はそのまま保持する。以下は、
        // 敵の攻撃や次のプレイヤーショットの前に起きるショット終了時の遷移を表す。
        bool bossEncounterCleared = false;
        bool bossCoreDefeated = false;
        bool bossPendingPhases = false;
        int bossRemainingOrdinaryEnemies = 0;
        int expectedEnemyTurnDamage = 0;
        int bossMinionsRetiredAfterShot = 0;
        bool bossRecoveryStrongAttackAnnounced = false;
        bool bossAdvanceSupplyAttemptedIfTurnContinues = false;
        int bossAdvanceSupplyRequestedIfTurnContinues = 0;
		int chainImpactHits = 0;
        int stopShieldGranted = 0;
        int playerShieldRemaining = 0;
        int playerShieldAbsorbed = 0;
		BallStatus shotStatus{};
        BallCategory shotCategory = BallCategory::Standard;
		PierceTraceRules::State pierceTraces{};
		HeavyCollisionRules::State heavyCollisions{};
		AxisSupportRules::DeckCategories deckCategories{};
		int crossAxisSupportGeneratedThisShot = 0;
		int heavyCollisionCount = 0;
		int playerAnchorStacks = 0;
		int anchorConversionProgress = 0;
        int anchorNextGrantBonus = 0;
		int cushionStrongUses = 0;
		int synergyDamageBonus = 0;
		bool cushionStrongConsumed = false;
		bool heavyFinisherConsumed = false;
		bool anchorFinisherTriggered = false;
		bool anchorGrantCommitted = false;
		std::unordered_set<std::uintptr_t> uniquePiercedEnemies;
        double milliseconds = 0.0;

        /// <summary>
        /// 指定した反射回数までの表示に使う軌跡の点数を返す。
        /// </summary>
        std::size_t PreviewPointCount(std::size_t reflections) const
        {
            return reflectionPathIndices.size() > reflections
                ? (std::min)(path.size(), reflectionPathIndices[reflections] + 1)
                : path.size();
        }
        /// <summary>
        /// 軌跡が指定の反射回数より先まで記録されているかを返す。
        /// </summary>
        bool PreviewReachesLimit(std::size_t reflections) const
        {
            return reflectionPathIndices.size() > reflections;
        }
    };

    // 同期予測の直前に取得する、ゲーム側の読み取り専用の値と順序が固定されたワールド内オブジェクトの一覧。
    // 予測処理は一覧と取得済みの値を使い、
    // 進行管理を担う Game にアクセスしない。
    struct Input
    {
        std::vector<BallComponent*> balls;
        std::vector<TableFrame*> tableFrames;
        std::vector<Pocket*> pockets;
        CushionChargeRules::State cushionCharges{};
        PierceTraceRules::State pierceTraces{};
        ShotRelicRules shot{};
        int currentBallCategory = -1;
        float pierceSpeedRetention = 1.0f;
        int playerPocketDamage = 0;
        int pierceMaximumUses = 0;
        int relicAttackBonus = 0;
		HeavyCollisionRules::State heavyCollisions{};
        AxisSupportRules::DeckCategories deckCategories{};
        int playerAnchorStacks = 0;
		int anchorConversionProgress = 0;
        int anchorNextGrantBonus = 0;
        int playerEnemyContacts = 0;
        int enemyEnemyContacts = 0;
        bool hasCurrentBall = false;
        bool hasPierceBallCharger = false;
        bool cushionBoostConsumed = false;
        bool phaseBattle = false;
        bool previewPhaseActions = false;
        int currentPhase = 0, totalPhases = 0;
        float chargeDamageMultiplier = 2.0f;
    };

    // 回復、再出現、敵のターンが始まる前の最後の物理更新まで予測する。
    // マウスで撃つ場合は従来どおり初回の摩擦を省略し、AI が撃つ場合は初回から摩擦を適用する。
    Result Predict(const Input& input, const PlayerBall& player,
        const DirectX::SimpleMath::Vector3& velocity, bool skipFirstPlayerFriction, const PlayerBallData* offer = nullptr);
    std::uint64_t WorldKey(const Input& input);

    // Debug-only, opt-in isolated runtime comparison; never invoked in normal play.
    void WriteVerificationPrediction(const Input& input, const PlayerBall& player,
        const DirectX::SimpleMath::Vector3& velocity, bool skipFirstPlayerFriction);
    void WriteVerificationActual(const Input& input);
}
