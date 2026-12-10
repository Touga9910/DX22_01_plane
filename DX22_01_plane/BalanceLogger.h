#pragma once

#include "PierceAttackTelemetry.h"
#include "ShotPhysicsTelemetry.h"
#include "json/json.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

enum class BalanceCollisionType
{
	PlayerEnemy,
	EnemyEnemy,
};

struct BalanceBallSnapshot
{
	std::string id;
	std::uint64_t instanceId = 0;
	int upgradeLevel = 0;
	int attack = 0;
	float mass = 0.0f;
	float radius = 0.0f;
	float restitution = 0.0f;
	float friction = 0.0f;
	bool split = false;
	bool pierce = false;
	bool anchor = false;
};

struct BalanceEnemySnapshot
{
	std::string id;
	int maxHp = 0;
	int attack = 0;
	int defense = 0;
	float mass = 0.0f;
	float radius = 0.0f;
	float restitution = 0.0f;
	float friction = 0.0f;
	float positionX = 0.0f;
	float positionY = 0.0f;
	float positionZ = 0.0f;
};

using BalanceShotEnemySnapshot = ShotPhysicsTelemetry::EnemyDescriptor;

class BalanceLogger final
{
public:
	// 追加形式の診断仕様。旧ログで版が省略されている場合は旧版の 1 を使う.
	static constexpr int EnemyDamageMeasurementSchemaVersion = 2;
	static BalanceLogger& GetInstance();

	void BeginRun(
		int playerMaxHp,
		int playerCurrentHp,
		const std::vector<BalanceBallSnapshot>& deck,
		const std::string& controllerType,
		const nlohmann::json& runContext = nlohmann::json::object());

	void BeginStage(
		const std::string& stageId,
		const std::string& stageType,
		int difficulty,
		int playerCurrentHp,
		int playerMaxHp,
		const std::vector<BalanceEnemySnapshot>& enemies,
		const nlohmann::json& stageContext = nlohmann::json::object());

	void BeginShot(
		const std::string& ballId,
		int upgradeLevel,
		float power,
		float positionX,
		float positionY,
		float positionZ,
		float velocityX,
		float velocityY,
		float velocityZ,
		int playerHp,
		int enemiesAlive,
		int enemiesDefeatedTotal,
		const std::vector<BalanceShotEnemySnapshot>& enemies,
		const nlohmann::json& shotContext = nlohmann::json::object());

	void RecordDamageCollision(
		BalanceCollisionType collisionType,
		int damageToFirstEnemy = -1,
		int damageToSecondEnemy = -1);
	void RecordEnemyEnemyCollision(
		std::uintptr_t firstEnemyKey,
		const std::string& firstEnemyId,
		std::uintptr_t secondEnemyKey,
		const std::string& secondEnemyId,
		float approachSpeed,
		float positionX,
		float positionZ);
	void RecordEnemyMovement(
		std::uintptr_t enemyKey,
		const std::string& enemyId,
		float distance);
	void RecordPhysicsStep(long long processingMicroseconds);
	void RecordWallReflection(
		int wallIndex,
		const std::string& wallGroup,
		const std::string& ballKind,
		float positionX,
		float positionZ,
		float velocityBeforeX,
		float velocityBeforeZ,
		float velocityAfterPhysicsX,
		float velocityAfterPhysicsZ,
		float velocityAfterEffectsX,
		float velocityAfterEffectsZ);
	void RecordBounceSpecialDamage(
		int damageStage,
		int calculatedDamage,
		int appliedHpDamage);
	void RecordPierceMinionSpawn(
		std::uintptr_t minionKey,
		int attack,
		float spawnX,
		float spawnZ,
		float directionX,
		float directionZ,
		float launchSpeed);
	void RecordPierceMinionMovement(
		std::uintptr_t minionKey,
		float distance);
	void RecordPierceMinionDestroyed(
		std::uintptr_t minionKey,
		const std::string& reason);
	void RecordPierceAttack(
		PierceAttackSource source,
		std::uintptr_t sourceKey,
		std::uintptr_t targetKey,
		int calculatedDamage,
		int appliedHpDamage,
		bool targetWasAlive);
	void RecordPlayerDamage(
		const std::string& source,
		int damage,
		const std::string& sourceId = std::string());
	void RecordEnemyDamage(
		const std::string& enemyId,
		int damage);
    void RecordNonCollisionEnemyDamage(const std::string& source,
        const std::string& enemyId, int damage);
	void RecordEvent(
		const std::string& eventType,
		const nlohmann::json& details = nlohmann::json::object());
	/// <summary>
	/// 保存待ちの記録を書き出す。ラン、ステージ、ショットの計測は終了しない。
	/// </summary>
	void Flush();

	void EndShot(
		int playerHp,
		int enemiesAlive,
		int enemiesDefeatedTotal);

	void EndStage(
		const std::string& result,
		int playerHp,
		int playerMaxHp,
		int enemiesDefeatedTotal);

	void EndRun(
		const std::string& result,
		int playerHp,
		int playerMaxHp,
		int clearedStageCount);

	/// <summary>
	/// ランの計測が進行中かを返す。
	/// </summary>
	bool IsRunActive() const { return m_RunActive; }
	/// <summary>
	/// ステージの計測が進行中かを返す。
	/// </summary>
	bool IsStageActive() const { return m_StageActive; }
	/// <summary>
	/// ショットの計測が進行中かを返す。
	/// </summary>
	bool IsShotActive() const { return m_ShotActive; }
	/// <summary>
	/// 現在のランのログファイルパスを返す。
	/// </summary>
	const std::filesystem::path& GetLogPath() const { return m_LogPath; }
	/// <summary>
	/// 直近のショットの物理計測データを返す。
	/// </summary>
	const nlohmann::json& GetLatestShotPhysicsTelemetry() const
	{
		return m_LatestShotPhysicsTelemetry;
	}
	/// <summary>
	/// 直近のショットの貫通攻撃の計測データを返す。
	/// </summary>
	const nlohmann::json& GetLatestShotPierceAttackTelemetry() const
	{
		return m_LatestShotPierceAttackTelemetry;
	}
	/// <summary>
	/// 直近のショットの反射の計測データを返す。
	/// </summary>
	const nlohmann::json& GetLatestShotBounceTelemetry() const
	{
		return m_LatestShotBounceTelemetry;
	}
	/// <summary>
	/// 直近のショットの戦闘結果を返す。
	/// </summary>
	const nlohmann::json& GetLatestShotCombatResult() const
	{
		return m_LatestShotCombatResult;
	}
	/// <summary>
	/// 現在記録しているバランス設定のメタデータを返す。
	/// </summary>
	const nlohmann::json& GetBalanceMetadata() const
	{
		return m_BalanceMetadata;
	}

private:
	BalanceLogger();

	void Save();
	nlohmann::json* GetCurrentStage();

	static long long GetEpochMilliseconds();
	static std::string MakeUtcTimestamp();
	static std::string MakeRunId();
	static double CalculateShotScore(int collisionEffect);
	static nlohmann::json LoadBalanceMetadata();
	static nlohmann::json MakeConfigurationSnapshot();
	static nlohmann::json MakeFileFingerprint(
		const std::filesystem::path& path);

private:
	static constexpr std::size_t NoStage =
		static_cast<std::size_t>(-1);

	nlohmann::json m_Root;
	nlohmann::json m_PendingShot;
	nlohmann::json m_LatestShotPhysicsTelemetry;
	nlohmann::json m_LatestShotPierceAttackTelemetry;
	nlohmann::json m_LatestShotBounceTelemetry;
	nlohmann::json m_LatestShotCombatResult;
	nlohmann::json m_BalanceMetadata;
	std::filesystem::path m_LogPath;
	ShotPhysicsTelemetry m_ShotPhysicsTelemetry;
	PierceAttackTelemetry m_PierceAttackTelemetry;

	std::size_t m_CurrentStageIndex = NoStage;
	long long m_RunStartedMs = 0;
	long long m_StageStartedMs = 0;
	long long m_ShotStartedMs = 0;

	int m_PlayerEnemyHitCount = 0;
	int m_EnemyEnemyHitCount = 0;
	int m_PlayerEnemyDamage = 0;
	int m_EnemyEnemyDamage = 0;
	bool m_PlayerEnemyDamageObserved = false;
	bool m_EnemyEnemyDamageObserved = false;
	BalanceCollisionType m_CurrentDamageCollisionType =
		BalanceCollisionType::PlayerEnemy;
	bool m_HasCurrentDamageCollision = false;
	int m_DefeatedAtShotStart = 0;
	int m_BounceSpecialDamageEventCount = 0;
	int m_BounceSpecialCalculatedDamage = 0;
	int m_BounceSpecialAppliedDamage = 0;
	int m_BounceMaximumDamageStage = 0;
	int m_BounceTimelineNextEventIndex = 0;
	int m_BouncePhysicalReflectionsSoFar = 0;
	int m_BouncePlayerReflectionsSoFar = 0;
	int m_BouncePinballReflectionsSoFar = 0;
	int m_BounceNextTargetIndex = 0;
	nlohmann::json m_BounceAttackTimeline = nlohmann::json::array();
	std::unordered_map<std::uintptr_t, int> m_BounceTargetIndices;
	std::unordered_map<std::uintptr_t, int> m_BouncePendingEmpoweredBonuses;

	bool m_RunActive = false;
	bool m_StageActive = false;
	bool m_ShotActive = false;
	bool m_SavePending = false;
};
