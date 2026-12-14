#pragma once

#include "CollisionVfxSystem.h"
#include "CombatPresentationRules.h"
#include "PlayerAuraEffect.h"
#include "ClearRewardPresentation.h"

#include "SettingsManager.h"

#include <SimpleMath.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class Game;
struct ImVec2;
struct ImFont;
struct CollisionImpactEvent;
struct AxisResourceChangedEvent;
struct AxisAbilityResolvedEvent;
struct EnemyAbilityStateChangedEvent;
struct ShotResolvedEvent;
enum class ChargeInterruptReason;
enum class BattleState;
struct PlayerBallData;
struct RelicDefinition;

struct CombatReactionDiagnostics
{
	int hitFlashRequests = 0;
	int hitFlashesTriggered = 0;
	int zeroDamageFlashesSuppressed = 0;
	int hitFlashesSkipped = 0;
	int activeHitFlashes = 0;
	int maximumActiveHitFlashes = 0;
	int defeatRequests = 0;
	int uniqueDefeats = 0;
	int duplicateDefeatsSuppressed = 0;
	int multiDefeatDisplays = 0;
};

struct PausePresentationModel
{
	GameSettings settings{};
	bool debugMode = false;
	bool confirmReturnToTitle = false;
	bool battleScene = false;
	bool clearRewardActive = false;
    bool titleScene = false;
	bool stagePractice = false;
};

struct PausePresentationIntent
{
	GameSettings settings{};
	bool settingsChanged = false;
	bool previewSceneTransition = false;
	bool resume = false;
	bool applyDisplay = false;
	bool requestDebugExit = false;
	bool requestReturnConfirmation = false;
	bool saveAndReturnToTitle = false;
	bool cancelReturnToTitle = false;
};

struct BallSelectionPresentationModel
{
	std::vector<const PlayerBallData*> offers;
	std::vector<int> effectiveAttacks;
	std::vector<std::string> abilityHints;
	std::vector<bool> abilityReady;
	std::vector<bool> abilityOvercharged;
	int selectedOfferIndex = 0;
	int selectedHoldIndex = -1;
	float handHiddenRatio = 0.0f;
	bool selectionInteractive = true;
	bool selectionVisible = false;
};

struct BallSelectionPresentationIntent
{
	int selectedOfferIndex = 0;
	int selectedHoldIndex = -1;
	bool selectionChanged = false;
	bool confirmSelection = false;
};

// プレイヤー向けのチュートリアル、戦闘フィードバック、バランス可視化を扱う。
// 自動ランの決定性を保つため、ゲームルールから分離する。
class GamePresentation final
{
public:
	static std::unique_ptr<GamePresentation> Create();
	void Initialize(Game& game);
	void Update(Game& game, float deltaSeconds);
	void Draw(Game& game);
	PausePresentationIntent DrawPause(const PausePresentationModel& model);
	BallSelectionPresentationIntent DrawBallSelection(
		const BallSelectionPresentationModel& model);
	/// <summary>
	/// クリア報酬画面を描画し、選択された操作を返す。
	/// </summary>
	ClearRewardPresentationIntent DrawClearReward(
		const ClearRewardPresentationModel& model)
	{ return ClearRewardUi::Draw(model, m_RewardPurchaseOfferIndex, m_RewardDeckGallery); }
	/// <summary>
	/// デッキ、レリック一覧、ダッシュボードのいずれかが開いているかを返す。
	/// </summary>
	bool IsBattleInteractionBlocked() const noexcept
	{
		return m_DeckListOpen || m_RelicListOpen || m_DashboardOpen;
	}
	bool IsBattleDeckGalleryOpen() const noexcept { return m_DeckListOpen; }

	void OnBattleStarted(bool firstBattleOfRun);
	void OnShotFired(int ballCategory);
	void OnCollisionImpact(const CollisionImpactEvent& event);
	/// <summary>
	/// 衝突演出の診断情報を返す。
	/// </summary>
	const CollisionVfxDiagnostics& GetCollisionVfxDiagnostics() const noexcept
	{
		return m_CollisionVfx.GetDiagnostics();
	}
	/// <summary>
	/// 戦闘反応演出の診断情報を返す。
	/// </summary>
	const CombatReactionDiagnostics& GetCombatReactionDiagnostics() const noexcept
	{
		return m_CombatReactionDiagnostics;
	}
	/// <summary>
	/// 重量系の物理連鎖を検出した回数を返す。
	/// </summary>
	int GetHeavyPhysicsChainCount() const noexcept
	{
		return m_HeavyPhysicsChainCount;
	}
	void OnCombatFeedback(
		const DirectX::SimpleMath::Vector3& worldPosition,
		int damage,
		bool defeated,
		bool enemyEnemyCollision,
		std::uintptr_t targetKey,
		const std::string& targetEnemyId);
	void OnChainImpact(
		const DirectX::SimpleMath::Vector3& worldPosition,
		float radius,
		int hitCount);
	void OnPocketFeedback(
		const DirectX::SimpleMath::Vector3& worldPosition,
		bool playerPocket,
		bool finisher,
		int damage,
		std::uintptr_t targetKey,
		const std::string& targetEnemyId);
    void OnEnemyAttackLaunched(const DirectX::SimpleMath::Vector3& start,
        const DirectX::SimpleMath::Vector3& target);
    void OnEnemyAttackImpact(int hpDamage, int shieldAbsorbed);
	void OnPlayerDamage(int damage, const std::string& source);
	void OnChargeInterrupted(
		const DirectX::SimpleMath::Vector3& worldPosition,
		ChargeInterruptReason reason);
	void OnEnemyAbilityStateChanged(
		const EnemyAbilityStateChangedEvent& event);
	void OnAxisResourceChanged(const AxisResourceChangedEvent& event);
	void OnAxisAbilityResolved(const AxisAbilityResolvedEvent& event);
	void OnShotResolved(const ShotResolvedEvent& event);

private:
	enum class TutorialStep
	{
		PracticeShot,
		WatchShot,
		ReadResult,
	};

	struct TutorialMessageFrame
	{
		bool visible = false;
		std::array<float, 4> bounds{};
		const char* message = nullptr;
		const char* detail = nullptr;
		ImFont* font = nullptr;
		float fontSize = 0.0f;
		float wrapWidth = 0.0f;
		float messageHeight = 0.0f;
	};

	struct FloatingFeedback
	{
		DirectX::SimpleMath::Vector3 worldPosition{};
		std::string text;
		float lifetime = 1.0f;
		float totalLifetime = 1.0f;
		unsigned int color = 0xffffffffu;
		bool drawRing = false;
		bool playerHudMessage = false;
		bool enemyEnemyCollision = false;
		float fontScale = 1.0f;
		unsigned long long createdFrame = 0;
		float createdTimeSeconds = 0.0f;
		std::uintptr_t targetKey = 0;
		float targetFollowLifetime = 0.0f;
		bool followsDamageTarget = false;
		int resourceAxis = -1;
		int resourceOwner = 0;
		int resourceBefore = 0;
		int resourceAfter = 0;
		int resourceReason = 0;
		bool finisher = false;
	};

	struct ChainRangeFeedback
	{
		DirectX::SimpleMath::Vector3 worldPosition{};
		float radius = 0.0f;
		float lifetime = 1.0f;
		float totalLifetime = 1.0f;
		int hitCount = 0;
	};

	struct HitReaction
	{
		std::uintptr_t targetKey = 0;
		float lifetime = 0.0f;
		float totalLifetime = 0.0f;
		float intensity = 0.0f;
		bool active = false;
	};

	struct EnemyHpVisual
	{
		std::uintptr_t targetKey = 0;
		int currentHp = 0;
		int maximumHp = 1;
		float trailingHp = 0.0f;
		float damageHold = 0.0f;
	};

	struct EnemyInfoLayoutVisual
	{
		std::uintptr_t targetKey = 0;
		DirectX::SimpleMath::Vector2 position{};
		bool initialized = false;
	};

	struct DashboardMetric
	{
		std::string id;
		std::string label;
		float value = 0.0f;
		float targetMin = 0.0f;
		float targetMax = 1.0f;
		bool percentage = false;
		bool inRange = false;
	};

	struct StageSummary
	{
		std::string id;
		std::string displayName;
		std::string type;
		int sampleCount = 0;
		float clearRate = 0.0f;
		float medianShots = 0.0f;
		float remainingHpRate = 0.0f;
		float balanceScore = 0.0f;
		std::string judgement;
	};

	struct DashboardVersionData
	{
		std::string version;
		std::string lastMeasuredAt;
		std::string configurationFingerprint;
		std::string conditionSignature;
		std::string conditionSummary;
		std::string historyReason;
		std::string historyTarget;
		bool hasData = false;
		bool current = false;
		bool smallSampleWarning = false;
		bool mixedConfigurationWarning = false;
		bool heterogeneousConditionsWarning = false;
		int runCount = 0;
		int terminalRunCount = 0;
		int totalShotCount = 0;
		float clearRate = 0.0f;
		float averageDamage = 0.0f;
		float averageShots = 0.0f;
		float averageBattleTurns = 0.0f;
		float reflectionSuccessRate = 0.0f;
		bool hasClearRate = false;
		bool hasAverageDamage = false;
		bool hasAverageShots = false;
		bool hasAverageBattleTurns = false;
		bool hasReflectionSuccessRate = false;
		std::array<int, 4> axisGained{};
		std::array<int, 4> axisConsumed{};
		std::array<int, 4> axisFinishers{};
		std::array<bool, 4> hasAxisGained{};
		std::array<bool, 4> hasAxisConsumed{};
		std::array<bool, 4> hasAxisFinishers{};
	};

	struct DashboardData
	{
		bool loaded = false;
		std::string error;
		std::string generatedAt;
		std::string warning;
		std::string judgement;
		std::string currentBalanceVersion;
		std::string selectedBalanceVersion;
		std::string latestMeasuredBalanceVersion;
		bool currentVersionHasData = false;
		int selectedVersionIndex = 0;
		int comparisonVersionIndex = -1;
		int analyzedRuns = 0;
		int balanceSamples = 0;
		float balanceScore = 0.0f;
		float heavyShotShare = 0.0f;
		float standardShotShare = 0.0f;
		float tacticalPocketRate = 0.0f;
		float averageMoneyPerRun = 0.0f;
		std::vector<DashboardMetric> metrics;
		std::vector<StageSummary> stages;
		std::vector<DashboardVersionData> versions;
	};

	void StartTutorial(bool openedManually);
	void ToggleTutorial();
	void DrawTutorial(Game& game);
	void PrepareTutorialMessage(Game& game);
	void DrawTutorialBallChoice(ImVec2 cardTopCenter);
	void DrawTutorialShotHint(BattleState state);
	void DrawFeedback(Game& game);
	void DrawScreenFlashes(Game& game);
	void DrawWorldFeedback(Game& game);
	void DrawHeavyChainBanner(Game& game);
	void DrawMultiDefeatBanner(Game& game);
	void DrawFloatingFeedback(Game& game);
	void DrawFeedbackDiagnostics(Game& game);
	void PrepareShotSummary(Game& game);
	std::vector<std::array<float, 4>> CollectProjectedBattleBodyBounds() const;
	void DrawShotSummary();
	void DrawPierceTraces(Game& game);
	void UpdatePlayerAura(Game& game, float deltaSeconds);
	void DrawPlayerAura(Game& game);
	void DrawEnemyStatusEffects(Game& game);
	void DrawPlayerResourceBadges(Game& game);
	void DrawDashboard();
	void DrawBattleHud(Game& game);
	void DrawDeckList(Game& game);
	void DrawRelicList(Game& game);
	void LoadDashboard();
	bool IsBattleScene(const Game& game) const;
	void BeginHitReaction(std::uintptr_t targetKey, int damage, bool defeated);
	bool BeginDefeatReaction(
		const DirectX::SimpleMath::Vector3& worldPosition,
		std::uintptr_t targetKey);
	bool HasTrackedDefeat(std::uintptr_t targetKey) const;
	void UpdateHitReactions(Game& game, float deltaSeconds);
	void UpdateEnemyHpVisuals(float deltaSeconds);
	void ClearHitReactions();

	enum class DeckListView
	{
		All,
		DrawPile,
		DiscardPile,
	};

	bool m_TutorialActive = false;
	bool m_TutorialOpenedManually = false;
	TutorialStep m_TutorialStep = TutorialStep::PracticeShot;
	TutorialMessageFrame m_TutorialMessageFrame{};
	int m_PreviousBattleState = -1;
	bool m_DashboardOpen = false;
	float m_ImpactFlashLifetime = 0.0f;
	PlayerAuraEffect m_PlayerAura;
	int m_RewardPurchaseOfferIndex = -1;
	float m_DamageFlashLifetime = 0.0f;
	float m_HitSummaryLifetime = 0.0f;
	bool m_ShotSummaryVisible = false;
	std::array<float, 4> m_ShotSummaryBounds{};
	std::vector<std::string> m_ShotSummaryLines;
	float m_ShotSummaryLineAdvance = 22.0f;
	float m_CameraShakeLifetime = 0.0f;
	float m_CameraShakeStrength = 0.0f;
	float m_CameraShakePhase = 0.0f;
	int m_CurrentShotHitCount = 0;
	int m_CurrentShotDamage = 0;
	int m_CurrentShotChargeInterruptions = 0;
	std::array<int, 4> m_CurrentShotResourceGained{};
	std::array<int, 4> m_CurrentShotResourceConsumed{};
	unsigned int m_CurrentShotFinisherMask = 0;
	std::array<int, 4> m_CurrentShotAbilityHits{};
	std::array<int, 4> m_CurrentShotAbilityDefeats{};
	std::array<int, 4> m_CurrentShotAbilityDamage{};
	std::array<int, 4> m_CurrentShotAbilityConsumed{};
	int m_CurrentShotMinionsLaunched = 0;
	bool m_AxisFinisherPresentedThisShot = false;
	std::uint64_t m_LastCountedCollisionEpisodeId = 0;
	int m_BallDetailOfferIndex = -1;
	bool m_DeckListOpen = false;
	bool m_RelicListOpen = false;
	DeckListView m_DeckListView = DeckListView::All;
	std::vector<FloatingFeedback> m_Feedback;
	std::vector<EnemyHpVisual> m_EnemyHpVisuals;
	std::vector<EnemyInfoLayoutVisual> m_EnemyInfoLayouts;
    DirectX::SimpleMath::Vector3 m_AttackStart{}, m_AttackTarget{};
    float m_AttackFlightAge = -1.0f;
    int m_LastAttackShieldAbsorbed = 0;
	CollisionVfxSystem m_CollisionVfx;
	unsigned long long m_PresentationFrame = 0;
	float m_PresentationTimeSeconds = 0.0f;
	int m_CurrentShotBallCategory = 0;
	int m_HeavyPhysicsChainCount = 0;
	float m_HeavyChainDisplayLifetime = 0.0f;
	float m_HeavyChainDisplayTotalLifetime = 1.0f;
	bool m_HeavyChainMilestone = false;
	float m_ImpactFlashCooldown = 0.0f;
	float m_CameraShakeCooldown = 0.0f;
	std::vector<ChainRangeFeedback> m_ChainRanges;
	std::array<HitReaction, CombatPresentationRules::MaximumHitReactions>
		m_HitReactions{};
	std::array<std::uintptr_t, CombatPresentationRules::MaximumTrackedDefeats>
		m_DefeatKeys{};
	int m_TrackedDefeatCount = 0;
	int m_CurrentShotDefeatCount = 0;
	float m_MultiDefeatDisplayLifetime = 0.0f;
	float m_MultiDefeatDisplayTotalLifetime = 1.0f;
	std::array<float, 4> m_MultiDefeatFrameBounds{};
	bool m_MultiDefeatFrameVisible = false;
	CombatReactionDiagnostics m_CombatReactionDiagnostics{};
	DashboardData m_Dashboard;
	DeckGalleryPresentation::State m_BattleDeckGallery;
	ClearRewardUi::DeckState m_RewardDeckGallery;
};
