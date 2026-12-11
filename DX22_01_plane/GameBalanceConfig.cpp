#include "Game.h"

#include "GameBattleState.h"
#include "GameBalanceRuntime.h"
#include "GamePersistenceRuntime.h"
#include "GameRunDefaults.h"
#include "GameRewardState.h"
#include "GameEncounterBalance.h"
#include "GameStageOverrideState.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "RunController.h"
#include "RunAscensionRules.h"
#include "RunProgressConstants.h"
#include "StageSelector.h"

#pragma execution_character_set("utf-8")
#include "json/json.hpp"
#include "GameDebugController.h"
#include "RunProgressController.h"
#include "BalanceLogger.h"
#include "BallPhysicsWorld.h"

#include "PlayerBallDataLoader.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <utility>

/// <summary>
/// 自動プレイの有効状態と停止要求など、動作の状態を取得する。
/// </summary>
GameBalanceAutomationSnapshot
GameBalanceRuntime::CaptureAutomationSnapshot() const
{
	GameBalanceAutomationSnapshot snapshot;
	snapshot.enabled = autoPlayer.IsEnabled();
	snapshot.stopAfterCurrentRunRequested =
		autoPlayer.IsStopAfterCurrentRunRequested();
	snapshot.stopAfterCurrentRunDefault =
		autoPlayer.IsStopAfterCurrentRunDefault();
	snapshot.runCount = autoPlayer.GetRunCount();
	snapshot.maximumRuns = autoPlayer.GetMaximumRuns();
	return snapshot;
}

/// <summary>
/// 現在の進行度に対する難度補正、適用中の設定、自動プレイの情報をまとめる。
/// </summary>
GameBalanceReadSnapshot GameBalanceRuntime::CaptureReadSnapshot(
	int progress,
	int clearedStageCountValue) const
{
	GameBalanceReadSnapshot snapshot;
	snapshot.automation = CaptureAutomationSnapshot();
	snapshot.pendingBallAdjustments = autoPlayer.GetPendingBallAdjustments();

	snapshot.progressionScalingEnabled =
		scaling.IsProgressionScalingEnabled();
	snapshot.currentProgress = progress;
	snapshot.nextEnemyHpDelta =
		scaling.CalculateProgressionHpModifier(progress);
	snapshot.progressionHpStart = scaling.GetProgressionHpStart();
	snapshot.progressionHpInterval = scaling.GetProgressionHpInterval();
	snapshot.progressionHpStep = scaling.GetProgressionHpStep();
	snapshot.progressionHpMaximumDelta =
		scaling.GetProgressionHpMaximumDelta();
	snapshot.nextEnemyAttackDelta =
		scaling.CalculateProgressionAttackModifier(progress);
	snapshot.progressionAttackStart = scaling.GetProgressionAttackStart();
	snapshot.progressionAttackInterval = scaling.GetProgressionAttackInterval();
	snapshot.progressionAttackStep = scaling.GetProgressionAttackStep();
	snapshot.progressionAttackMaximumDelta =
		scaling.GetProgressionAttackMaximumDelta();

	snapshot.baselineDifficultyProfile = baselineDifficultyProfile;
	snapshot.baselineEnemyHpMultiplier = baselineEnemyHpMultiplier;
	snapshot.baselineEnemyAttackDelta = baselineEnemyAttackDelta;

	snapshot.validationEnabled = validation.IsEnabled();
	snapshot.validationExperimentId = validation.GetExperimentId();
	snapshot.validationVariantId = validation.GetCurrentVariantId();
	snapshot.validationVariantIndex = validation.GetVariantIndex();
	snapshot.validationVariantCount = validation.GetVariants().size();
	snapshot.runRandomSeed = runRandomSeed;
	snapshot.stageSelectionSeed = stageSelectionSeed;
	snapshot.routeSelectionSeed = routeSelectionSeed;
	snapshot.validationSeedIndex = validation.GetSeedIndex();
	snapshot.validationSeedCount = validation.GetSeedCount();
	snapshot.validationMaximumClearedStages =
		validation.GetMaximumClearedStages();
	snapshot.validationEnduranceMode = validation.IsEnduranceMode();
	snapshot.validationAdjustedEarlyStages =
		validation.UsesAdjustedEarlyStages();
	snapshot.validationAdjustedMidStages =
		validation.UsesAdjustedMidStages();
	snapshot.validationNormalPlayBalance =
		validation.UsesNormalPlayBalance();
	snapshot.validationBalanceOverrideActive =
		validation.HasActiveBalanceOverride();
	snapshot.validationTacticalAi = validation.UsesTacticalAi();
	snapshot.validationTacticalAiProfile =
		validation.GetTacticalAiProfile();
	snapshot.validationEarlyAttackBudget =
		validation.GetAttackBudget(progress);
	snapshot.validationAttackBudget =
		validation.GetAttackBudget(progress);
	snapshot.effectiveBalanceSource = GetEffectiveBalanceSource();
	snapshot.effectiveNormalStagePoolId = normalPlay.GetStagePoolId(progress);
	snapshot.effectiveAttackBudget =
		GetEnemyActionMaximumBudget(progress);
	snapshot.clearedStageCount = clearedStageCountValue;
	return snapshot;
}

/// <summary>
/// バランス検証用の自動プレイが有効かを返す。
/// </summary>
bool GameBalanceRuntime::IsAutoPlayEnabled() const
{
	return autoPlayer.IsEnabled();
}

/// <summary>
/// バランス検証用の自動プレイの有効状態を設定する。
/// </summary>
void GameBalanceRuntime::SetAutoPlayEnabled(bool enabled)
{
	autoPlayer.SetEnabled(enabled);
}

/// <summary>
/// 現在のランが終わった時点で自動プレイを停止する要求を設定する。
/// </summary>
void GameBalanceRuntime::SetStopAfterCurrentRunRequested(bool requested)
{
	autoPlayer.SetStopAfterCurrentRunRequested(requested);
}

/// <summary>
/// バランス検証が有効かを返す。
/// </summary>
bool GameBalanceRuntime::IsValidationEnabled() const
{
	return validation.IsEnabled();
}

/// <summary>
/// バランス検証の有効状態を設定する。
/// </summary>
void GameBalanceRuntime::SetValidationEnabled(bool enabled)
{
	validation.SetEnabled(enabled);
}

/// <summary>
/// 指定したIDの検証条件が登録されているかを返す。
/// </summary>
bool GameBalanceRuntime::HasValidationVariant(
	const std::string& variantId) const
{
	return validation.HasVariant(variantId);
}

/// <summary>
/// 検証条件または通常プレイの設定から、進行度に応じた通常ステージ候補を取得する。
/// </summary>
std::vector<std::string>
GameBalanceRuntime::GetAllowedNormalStageIds(int progress) const
{
	if (validation.HasActiveBalanceOverride() &&
		!validation.UsesNormalPlayBalance())
	{
		return validation.GetAllowedNormalStageIds(progress);
	}
	return normalPlay.GetAllowedNormalStageIds(progress);
}

/// <summary>
/// 検証条件または通常プレイの設定から、進行度に応じた敵の行動予算上限を取得する。
/// </summary>
int GameBalanceRuntime::GetEnemyActionMaximumBudget(int progress) const
{
	if (validation.HasActiveBalanceOverride() &&
		!validation.UsesNormalPlayBalance())
	{
		return validation.GetAttackBudget(progress);
	}
	return normalPlay.GetEnemyActionMaximumBudget(progress);
}

/// <summary>
/// 通常プレイ、通常設定を使う検証、固有条件を使う検証のうち、適用中の設定元を返す。
/// </summary>
std::string GameBalanceRuntime::GetEffectiveBalanceSource() const
{
	if (!validation.HasActiveBalanceOverride())
	{
		return "normal_play";
	}
	return validation.UsesNormalPlayBalance()
		? "validation_normal_play"
		: "validation_variant";
}

/// <summary>
/// 検証が耐久モードで行われているかを返す。
/// </summary>
bool Game::IsEnduranceMode() const
{
	return m_BalanceRuntime->validation.IsEnduranceMode();
}

/// <summary>
/// プレイヤーと球の基本データ、球カタログ、初期デッキを設定ファイルから読み込む。
/// </summary>
void Game::LoadPlayerStatusFromJson(
	const std::string& filePath,
	const std::string& deckFilePath)
{
	PlayerBallDataLoadResult loadResult =
		PlayerBallDataLoader::Load(
			filePath,
			m_RunDefaults->PlayerBallStatus(),
			m_RunDefaults->PlayerStatus()
		);

	m_RunDefaults->PlayerBallStatus() = loadResult.defaultBallStatus;
	m_RunDefaults->PlayerStatus() = NormalizePlayerRunStatus(
		loadResult.defaultRunStatus
	);
	m_RunController->RestHealRatio() = loadResult.restHealRatio;
	m_PersistenceRuntime->DefaultRestHealRatio() = loadResult.restHealRatio;
	HeavyCollisionRules::SetDistancePerStack(
		m_BattleState->heavyCollisions,
		loadResult.heavyStackDistancePerStack);
	HeavyCollisionRules::SetGainLimitPerTurn(
		m_BattleState->heavyCollisions,
		loadResult.heavyStackGainLimitPerTurn);
	std::vector<PlayerBallData> unlockedCatalog;
	for (const auto& ball : loadResult.ballDefinitions)
		if (!IsEventExclusiveBall(ball.definitionId) && m_PersistenceRuntime->Profile().IsBallUnlocked(ball.definitionId))
			unlockedCatalog.push_back(ball);
	m_RunController->Deck().SetCatalog(unlockedCatalog);
	m_RunController->Deck().SetEventDefinitions(loadResult.ballDefinitions);

	std::vector<PlayerBallData> defaultDeck =
		PlayerBallDataLoader::LoadDeck(
			deckFilePath,
			loadResult.ballDefinitions
		);
	m_RunController->Deck().SetDefaultDeck(defaultDeck);

	ResetPlayerRuntimeStatus();
}
/// <summary>
/// プレイヤーと戦闘中の一時状態を新規ラン開始時の値へ戻す。
/// </summary>
void Game::ResetPlayerRuntimeStatus()
{
	m_PersistenceRuntime->ClearBattleCheckpoint();
	// プレイヤーとラン進行に属する一時状態を新規ラン開始前の値へ戻す。
	m_RunController->ResetRuntimeState(m_RunDefaults->PlayerStatus());
	ResetShotRelicState();
	m_BattleState->cushionCharges = {};
	m_BattleState->cushionBoostConsumedThisShot = false;
	m_BattleState->cushionStrongUsesThisShot = 0;
	m_BattleState->synergyDamageBonusThisShot = 0;
	HeavyCollisionRules::Reset(m_BattleState->heavyCollisions);
	m_BattleState->pierceTraces = {};
	m_BattleState->anchorStacks = {};
	m_BattleState->piercedEnemiesThisShot.clear();
	m_BattleState->anchorContactTarget = nullptr;
	m_BattleState->playerShield = 0;
	m_RewardState->ResetForRun();
	m_RunController->Progress().Reset(0);
	m_BalanceRuntime->autoPlayer.ResetPendingBallAdjustments();
	StageData legacyStage{};
	legacyStage.stageType = StageType::Normal;
	m_BattleState->controller.BeginStage(legacyStage);
	m_StageOverrideState->ClearCurrent();
	m_DebugController->ResetDiagnostics("ラン初期化");
}

/// <summary>
/// ラン設定と乱数シードを確定し、プレイヤー状態と戦闘進行を初期化して新しいランを開始する。
/// </summary>
void Game::StartNewRun(
	const std::string& controllerType,
	const std::string& controllerProfile,
	const std::string& buildProfile,
	const std::string& buildProfileSettingsHash,
	std::optional<std::uint32_t> forcedRandomSeed,
	const std::string& forcedValidationVariant,
	std::optional<RunCombatMode> forcedRunCombatMode,
	std::optional<PhaseRunProgressionMode> forcedPhaseProgressionMode,
	const std::string& mcpShotPolicy,
	std::optional<int> forcedAscension)
{
	if (forcedAscension.has_value())
	{
		const auto error = RunAscensionRules::Validate(forcedAscension.value(),
			m_PersistenceRuntime->Profile().highestUnlockedAscension);
		if (error != RunAscensionRules::Error::None)
			throw std::invalid_argument(RunAscensionRules::ErrorMessage(error));
	}
	m_DebugRunEventId.clear();
	m_RunEventActions = 0;
	m_RunEventId.clear();
	m_RunEventResult = {};
	if (!IsDebugMode()) LoadPlayerStatusFromJson(); // 新たな実績を達成した後にカタログを更新する。
	ResetPlayerRuntimeStatus();
	const RunCombatMode runCombatMode = forcedRunCombatMode.value_or(
		m_PhaseTestRunRequested
			? RunCombatMode::PhaseTest
			: RunCombatMode::Legacy);
	m_LastRequestedRunCombatMode = runCombatMode;
	m_RunController->SetCombatMode(runCombatMode);
	const PhaseRunProgressionMode phaseProgressionMode =
		forcedPhaseProgressionMode.value_or(
			PhaseRunProgressionMode::EncounterCount);
	m_RunController->SetPhaseProgressionMode(phaseProgressionMode);
	const std::string effectiveControllerType = !controllerType.empty()
		? controllerType
		: (m_BalanceRuntime->autoPlayer.IsEnabled() ? "autoplay" : "human");
	m_PersistenceRuntime->PersistentProgressEligible() =
		effectiveControllerType == "human" && !IsDebugMode() &&
		runCombatMode == RunCombatMode::Legacy &&
		!m_BalanceRuntime->autoPlayer.IsEnabled() &&
		!m_BalanceRuntime->validation.IsEnabled();
	m_PersistenceRuntime->ActiveAscension() = RunAscensionRules::Resolve(
		m_PersistenceRuntime->PersistentProgressEligible(),
		m_PersistenceRuntime->Profile().selectedAscension, forcedAscension);
	auto& status = m_RunController->Status();
	status.currentHp = ProgressionProfile::StartingHp(
		status.maxHp, m_PersistenceRuntime->ActiveAscension());
	m_RunController->RestHealRatio() = m_PersistenceRuntime->DefaultRestHealRatio();
	m_PersistenceRuntime->Statistics().Reset();
	BeginRunSession();
	ResumeAndDismissPause();
	*m_PendingShotTelemetry = nlohmann::json::object();
	const BalanceValidationRun validationRun =
		m_BalanceRuntime->validation.OnRunStarted(
			forcedValidationVariant,
			forcedRandomSeed);
	if (validationRun.enabled)
	{
		m_BalanceRuntime->runRandomSeed = validationRun.seed;
	}
	else if (m_BalanceRuntime->autoPlayer.IsEnabled())
	{
		m_BalanceRuntime->runRandomSeed =
			m_BalanceRuntime->autoPlayer.GetRandomSeed() +
			static_cast<std::uint32_t>(m_BalanceRuntime->autoPlayer.GetRunCount());
	}
	else
	{
		m_BalanceRuntime->runRandomSeed = std::random_device{}();
	}
	if (forcedRandomSeed.has_value())
	{
		m_BalanceRuntime->runRandomSeed = forcedRandomSeed.value();
	}
	m_RunController->Deck().Seed(m_BalanceRuntime->runRandomSeed ^ 0x165667b1u);
	// ResetPlayerRuntimeStatusは通常乱数で初期化されるため、
	// ランシード確定後に山札を再構成し、前後比較を再現可能にする。
	m_RunController->Deck().ResetToDefault();
	m_BalanceRuntime->stageSelectionSeed = m_BalanceRuntime->runRandomSeed ^ 0x9e3779b9u;
	m_BalanceRuntime->routeSelectionSeed = m_BalanceRuntime->runRandomSeed ^ 0x85ebca6bu;
	m_BalanceRuntime->routeSelectionCounter = 0;
	m_RunController->Progress().Reset(m_BalanceRuntime->routeSelectionSeed);
	m_RunController->StageSelection().Seed(m_BalanceRuntime->stageSelectionSeed);
	m_BalanceRuntime->autoPlayer.SeedRandom(m_BalanceRuntime->runRandomSeed ^ 0xc2b2ae35u);
	m_BattleState->controller.PocketRandomEngine().seed(m_BalanceRuntime->runRandomSeed ^ 0x27d4eb2fu);
	m_RunController->SeedRelics(m_BalanceRuntime->runRandomSeed ^ 0xd3a2646cu);
	if (IsDebugMode()) ApplyDebugRunSettings();

	std::vector<BalanceBallSnapshot> deck;
	deck.reserve(static_cast<size_t>(
		m_RunController->Deck().GetRewardTargetCount()));

	for (int index = 0;
		index < m_RunController->Deck().GetRewardTargetCount();
		index++)
	{
		const PlayerBallData* ball =
			m_RunController->Deck().GetRewardTarget(index);
		if (ball == nullptr)
		{
			continue;
		}

		BalanceBallSnapshot snapshot;
		snapshot.id = ball->definitionId;
		snapshot.instanceId = ball->instanceId;
		snapshot.upgradeLevel = ball->upgradeLevel;
		snapshot.attack = ball->status.attack;
		snapshot.mass = ball->status.mass;
		snapshot.radius = ball->status.radius;
		snapshot.restitution = ball->status.restitution;
		snapshot.friction = ball->status.friction;
		snapshot.split = ball->status.abilities.split;
		snapshot.pierce = ball->status.abilities.pierce;
		snapshot.anchor = ball->status.abilities.anchor;
		deck.push_back(std::move(snapshot));
	}

	const nlohmann::json runContext =
	{
		{ "run_combat_mode", ToString(runCombatMode) },
		{ "requested_combat_mode", ToString(runCombatMode) },
		{ "applied_combat_mode", ToString(m_RunController->GetCombatMode()) },
		{ "phase_progression_mode", ToString(phaseProgressionMode) },
		{ "mcp_shot_policy", mcpShotPolicy.empty()
			? std::string("not_applicable")
			: mcpShotPolicy },
		{ "debug_sandbox", IsDebugMode() },
		{ "debug_run", IsDebugRunMode() },
		{ "physics_model", BallPhysicsWorld::ModelName },
		{ "controller_profile", controllerProfile },
		{ "build_profile", buildProfile },
		{ "build_profile_settings_hash", buildProfileSettingsHash },
		{
			"randomness",
			{
				{ "run_seed", m_BalanceRuntime->runRandomSeed },
				{ "autoplay_seed", m_BalanceRuntime->runRandomSeed ^ 0xc2b2ae35u },
				{ "stage_selection_seed", m_BalanceRuntime->stageSelectionSeed },
				{ "route_selection_seed", m_BalanceRuntime->routeSelectionSeed },
			}
		},
		{
			"validation",
			{
				{ "enabled", m_BalanceRuntime->validation.IsEnabled() },
				{ "experiment_id", m_BalanceRuntime->validation.GetExperimentId() },
				{ "variant_id", m_BalanceRuntime->validation.GetCurrentVariantId() },
				{ "variant_index", m_BalanceRuntime->validation.GetVariantIndex() },
				{ "variant_count", m_BalanceRuntime->validation.GetVariants().size() },
				{ "maximum_cleared_stages",
					m_BalanceRuntime->validation.GetMaximumClearedStages() },
				{
					"dynamic_balance_forced_off",
					true
				},
				{ "fixed_stage_schedule", m_BalanceRuntime->validation.UsesFixedStageSchedule() },
				{ "endurance_mode", m_BalanceRuntime->validation.IsEnduranceMode() },
				{ "adjusted_early_stages",
					m_BalanceRuntime->validation.UsesAdjustedEarlyStages() },
				{ "adjusted_mid_stages",
					m_BalanceRuntime->validation.UsesAdjustedMidStages() },
				{ "normal_play_balance",
					m_BalanceRuntime->validation.UsesNormalPlayBalance() },
				{ "balance_override_active",
					m_BalanceRuntime->validation.HasActiveBalanceOverride() },
				{ "tactical_ai",
					m_BalanceRuntime->validation.UsesTacticalAi() },
				{ "tactical_ai_profile",
					m_BalanceRuntime->validation.GetTacticalAiProfile() },
				{ "early_attack_budget",
					m_BalanceRuntime->validation.GetAttackBudget(
						m_RunController->Status().progress) },
				{ "attack_budget",
					m_BalanceRuntime->validation.GetAttackBudget(
						m_RunController->Status().progress) },
				{ "seed_suite_index", m_BalanceRuntime->validation.GetSeedIndex() },
				{ "seed_suite_size", m_BalanceRuntime->validation.GetSeedCount() },
			}
		},
		{
			"effective_balance",
			{
				{ "source", m_BalanceRuntime->GetEffectiveBalanceSource() },
				{ "normal_play_config_loaded",
					m_BalanceRuntime->normalPlay.IsLoadedFromData() },
				{ "normal_stage_pool_id",
					m_BalanceRuntime->normalPlay.GetStagePoolId(
						m_RunController->Status().progress) },
				{ "allowed_normal_stage_ids",
					m_BalanceRuntime->GetAllowedNormalStageIds(
						m_RunController->Status().progress) },
				{ "enemy_action_maximum_budget",
					m_BalanceRuntime->GetEnemyActionMaximumBudget(
						m_RunController->Status().progress) },
			}
		},
		{
			"baseline_difficulty",
			{
				{ "profile", m_BalanceRuntime->baselineDifficultyProfile },
				{ "enemy_hp_multiplier", m_BalanceRuntime->baselineEnemyHpMultiplier },
				{ "enemy_attack_delta", m_BalanceRuntime->baselineEnemyAttackDelta },
			}
		},
		{ "dynamic_balance_enabled_at_start", false },
		{ "dynamic_balance_level_at_start", 0 },
		{ "initial_money", m_RunController->Status().money },
		{ "initial_progress", m_RunController->Status().progress },
		{ "ascension", m_PersistenceRuntime->ActiveAscension() },
		{ "area_goal", kNormalRouteAreaGoal },
		{ "run_map", m_RunController->Progress().GetMap().Snapshot() },
		{ "run_phase", ToString(m_RunController->Progress().GetPhase()) },
	};

	BalanceLogger::GetInstance().BeginRun(
		m_RunController->Status().maxHp,
		m_RunController->Status().currentHp,
		deck,
		effectiveControllerType,
		runContext);
}

/// <summary>
/// 選択された難度プロファイルと進行度ごとの補正をJSONから読み込む。
/// </summary>
void Game::LoadDifficultyProfileConfig(
	const std::string& filePath)
{
	std::ifstream file(filePath);
	if (!file)
	{
		std::cout << "[DifficultyProfile] Config not found: "
			<< filePath << std::endl;
		return;
	}

	try
	{
		nlohmann::json config;
		file >> config;
		const std::string selected = config.value(
			"selected_profile",
			std::string("normal"));
		const nlohmann::json& profiles = config.at("profiles");
		if (!profiles.contains(selected) ||
			!profiles[selected].is_object())
		{
			throw std::runtime_error(
				"selected_profile does not exist in profiles");
		}
		const nlohmann::json& profile = profiles[selected];
		m_BalanceRuntime->baselineDifficultyProfile = selected;
		m_BalanceRuntime->baselineEnemyHpMultiplier = std::clamp(
			profile.value("enemy_hp_multiplier", 1.0f),
			0.25f,
			4.0f);
		m_BalanceRuntime->baselineEnemyAttackDelta = std::clamp(
			profile.value("enemy_attack_delta", 0),
			-10,
			10);
		std::cout << "[DifficultyProfile] " << selected
			<< " / HP x" << m_BalanceRuntime->baselineEnemyHpMultiplier
			<< " / ATK " << m_BalanceRuntime->baselineEnemyAttackDelta
			<< std::endl;
	}
	catch (const std::exception& error)
	{
		std::cerr << "[DifficultyProfile] Invalid config: "
			<< error.what() << std::endl;
	}
}

/// <summary>
/// 遭遇戦の脅威度を評価するための設定ファイルを読み込む。
/// </summary>
void Game::LoadEncounterBalanceConfig(
	const std::string& filePath)
{
	m_EncounterBalance->Load(filePath);
}

/// <summary>
/// ポケット時の処理に適用するルールをJSONから読み込む。
/// </summary>
void Game::LoadPocketRulesConfig(const std::string& filePath)
{
	std::ifstream file(filePath);
	if (!file)
	{
		std::cout << "[PocketRules] Config not found: "
			<< filePath << std::endl;
		return;
	}

	try
	{
		nlohmann::json config;
		file >> config;
		auto& rules = m_BattleState->controller.PocketRules();
		rules.enemyInstantDefeat = config.value(
			"enemy_instant_defeat", true);
		rules.playerDamageRatio = std::clamp(
			config.value("player_max_hp_damage_ratio",
				rules.playerDamageRatio),
			0.0f,
			1.0f);
		const nlohmann::json playerReturn = config.value(
			"player_return_region",
			nlohmann::json::object());
		rules.playerReturnHalfWidth = (std::max)(
			0.0f,
			playerReturn.value(
				"half_width", rules.playerReturnHalfWidth));
		rules.playerReturnHalfDepth = (std::max)(
			0.0f,
			playerReturn.value(
				"half_depth", rules.playerReturnHalfDepth));
	}
	catch (const nlohmann::json::exception& error)
	{
		std::cerr << "[PocketRules] Invalid config: "
			<< error.what() << std::endl;
	}
}

/// <summary>
/// イベント種別と詳細をバランス調査ログに記録する。
/// </summary>
void Game::RecordBalanceEvent(
	const std::string& eventType,
	const nlohmann::json& details)
{
	BalanceLogger::GetInstance().RecordEvent(eventType, details);
}

// 敵データへ基準難易度と進行度の固定補正を適用する。

/// <summary>
/// 進行度、難度、アセンションなどに応じた強さの補正を敵データに適用する。
/// </summary>
void Game::ApplyEnemyDifficultyScaling(
	EnemyData& enemyData) const
{
	m_BalanceRuntime->scaling.ApplyToEnemyData(
		enemyData,
		m_BalanceRuntime->baselineEnemyHpMultiplier,
		m_BalanceRuntime->baselineEnemyAttackDelta,
		m_RunController->Status().progress,
		m_PersistenceRuntime->ActiveAscension(),
		IsDebugMode() && !IsDebugRunMode() && !IsStagePracticeMode());
}

// 無傷の敵が残ったことをバランス検証の自動プレイへ通知する。

/// <summary>
/// 現在の球を使ったショットで無傷の敵が残ったことを自動プレイに知らせる。
/// </summary>
void Game::NotifyBalanceAutoFullHpEnemySurvived()
{
	const PlayerBallData* currentBall =
		m_RunController->Deck().GetCurrent();
	m_BalanceRuntime->autoPlayer.NotifyFullHpEnemySurvived(currentBall);
}
