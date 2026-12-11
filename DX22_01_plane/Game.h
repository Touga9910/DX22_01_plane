#pragma once
#include "BattleTypes.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include <string>

#include "CushionChargeRules.h"
#include "PierceTraceRules.h"
#include "GameTypes.h"
#include "GameEvent.h"
#include "RunEventView.h"
#include "json/json_fwd.hpp"

class EnemyBall;
class BattleController;
struct EnemyActionConfig;
class BallComponent;
class Camera;
class Component;
struct EnemyData;
class BossShotPlanner;
class GameDebugController;
class GameDebugHost;
struct GameBattleState;
class GameBalanceRuntime;
class GameMcpBridge;
class GameMcpCommands;
class GameMcpReadView;
class GamePresentation;
class AudioFeedback;
struct CollisionImpactEvent;
struct AudioFeedbackDiagnostics;
struct CollisionVfxDiagnostics;
struct CombatReactionDiagnostics;
struct FrameTimingSnapshot;
struct AimingPerformanceSnapshot;
struct EnemyHpDisplaySettings;
struct SceneTransitionTiming;
class GameObject;
class GameRuntime;
class GameRuntimeState;
class GameSettingsRuntime;
class GamePersistenceRuntime;
class GameRunDefaults;
class GameRunSession;
class GameRewardState;
class GameEncounterBalance;
class GameBallSelectionState;
class GamePauseState;
class GameStageOverrideState;
class ProgressionProfile;
struct PlayerBallData;
struct BallAcquisitionResult;
struct RunEventViewSnapshot;
struct StageData;
enum class StageType;
struct RunResultSnapshot;
struct GameRunRestoreRequest;
struct GameRunSaveSnapshot;
class PlayerBall;
class Scene;
class RunMap;
class RunController;
struct ShotRelicRules;
namespace AnchorStackRules { struct State; }
namespace HeavyCollisionRules { struct State; }

class Game
{
private:
	void UpdateSceneCamera();
	// ===== ゲーム全体の基盤 =====
	// 唯一のGameインスタンスと、シーン・カメラ・ゲーム空間を管理
	static Game* m_Instance;//ゲームインスタンス

	std::unique_ptr<GameRuntimeState> m_RuntimeState;

	// カメラ
	Camera& m_Camera;

	// ===== 戦闘状態とショット中の効果 =====
	// 詳細型をGame.hの利用側へ波及させない戦闘ランタイム境界。
	std::unique_ptr<GameBattleState> m_BattleState;

	// 直近に確定した戦闘結果。
	// MCPやResult側から参照できるようGameが履歴だけ保持
	BattleResult m_LastBattleResult = BattleResult::None;

	// ClearRewardは戦闘内部状態ではないため専用の進行状態で保持
	static constexpr int kClearRewardBallOfferSize = 3;
	std::unique_ptr<GameRewardState> m_RewardState;

	// ===== 固定ステップ物理更新 =====
	// 表示フレームレートに依存せず物理演算を進め、実行回数や上限到達を計測
	void UpdateFixedPhysics(double elapsedSeconds);
	void InitializeBattleController();
	void InitializeBattleSceneFactory();

	// ===== プレイヤー状態とラン進行 =====
	// 初期ステータス、デッキ・所持金・マップ進行、MCPからのステージ差し替えを管理
	std::unique_ptr<GameRunDefaults> m_RunDefaults;
	std::unique_ptr<GameRunSession> m_RunSession;
	std::unique_ptr<RunController> m_RunController;
	int m_RunEventActions = 0;
	std::string m_RunEventId;
	RunEventResult m_RunEventResult;
	std::string m_DebugRunEventId;
	std::unique_ptr<GameStageOverrideState> m_StageOverrideState;
	bool m_PhaseTestRunRequested = false;
	RunCombatMode m_LastRequestedRunCombatMode = RunCombatMode::Legacy;

	// ===== ボスAIとボール選択UI =====
	// ボスのショット計画と、手球候補の選択・ホールド位置を保持
	std::unique_ptr<BossShotPlanner> m_BossShotPlanner;
	std::unique_ptr<GameBallSelectionState> m_BallSelectionState;

	// ===== 報酬・ショップUI =====
	// 報酬種別、対象ボール、レリック候補の選択状態はGameRewardStateが保持
	static constexpr int kClearRewardExtraMoney = 10;

	// ===== 自動検証・MCP連携・再現用テレメトリ =====
	// 自動プレイ、外部AI連携、画面表示、ショット記録、再現可能な乱数シードを管理
	std::unique_ptr<GameBalanceRuntime> m_BalanceRuntime;
	std::unique_ptr<GameSettingsRuntime> m_SettingsRuntime;
	std::unique_ptr<GamePersistenceRuntime> m_PersistenceRuntime;
	std::unique_ptr<GameMcpBridge> m_GameMcpBridge;
	std::unique_ptr<GamePresentation> m_GamePresentation;
	std::unique_ptr<AudioFeedback> m_AudioFeedback;
	std::unique_ptr<nlohmann::json> m_PendingShotTelemetry;
	std::unique_ptr<GameEncounterBalance> m_EncounterBalance;

	// ===== 難易度とエンカウントバランス =====
	// ラン開始時の基準難易度と、敵編成・配置ごとの脅威度計算条件を保持
	// 基準難易度はラン中に固定し、進行度に応じた敵補正を適用
	// エンカウントの脅威度コストは、単純な敵数とは分けてログへ記録

	// ===== 固定難易度・セーブ・永続進行 =====
	// 進行度補正、ラン復元、統計、解放状態、アセンション、ゲーム設定を管理
	bool IsRunSessionActive() const;
	void BeginRunSession();
	void ActivateRunSession();
	void DeactivateRunSession();
	void CompleteRunSession(RunResultSnapshot result);

	// ===== デバッグモード =====
	// デバッグ戦闘の起動・表示・終了と、検証用設定の保存・復元を行う。
	std::unique_ptr<GameDebugController> m_DebugController;
	void DrawDebugMode();
	bool UpdateDebugMode();
	void EndDebugMode();
	void FinishDebugBattle(bool victory);
	void ApplyDebugRunSettings();
	bool LoadDebugPreset();

	// ===== ポーズ・入力要求・ラン結果 =====
	// UIから受けた操作要求を次回更新で処理し、直近の確定済みラン結果を保持
	std::unique_ptr<GamePauseState> m_PauseState;
	void SetPaused(bool paused);
	void ResumeAndDismissPause();

	// ===== 密接に連携するサブシステム =====
	// 専用境界への移行が未完了の開発・外部連携だけに内部アクセスを限定する。
	friend class GameMcpCommands;
	friend class GameMcpReadView;
	friend class GameDebugHost;
	friend class GameRuntime;

	// ===== 戦闘終了とクリア報酬 =====
	// 敗北終了、勝利報酬の開始・更新・描画、ボール選択とプレビューを行う。
	void ProcessGameOver();
	void StartClearReward();
	void RollClearRewardBallOffers();
	void UpdateClearReward();
	void DrawClearRewardUI();
	bool BeginBallSelection();
	void UpdateBallSelection(float deltaSeconds);
	void DrawBallSelectionUI();
	void ApplySelectedBallPreview();

	// ===== プレイヤーボール・デッキ・レリック適用 =====
	// ラン中ステータスの反映、レリック候補の抽選と付与、ショット効果の開始・終了処理を行う。
	void ApplyPlayerRunStatusTo(PlayerBall* player);
	void ApplyRelicModifiersTo(PlayerBall* player);
	std::vector<int> RollRelicOffers(int count, bool midBoss);
	bool GrantRelic(int relicIndex, const char* source);
	ShotRelicRules CaptureShotRelicRules() const;
	void CommitShotRelicRules(const ShotRelicRules& rules);
	void ResetShotRelicState(PlayerBall* player = nullptr);
	void ApplyEndOfShotRelicEffects(PlayerBall* player);

	// ===== デッキ循環とステージ報酬 =====
	// 現在ボールの状態を保存し、山札・捨て札を更新して次のボールを準備し、報酬金を集計
	void SaveDebugSnapshot();
	void CaptureCurrentPlayerStatus();
	void DiscardCurrentPlayerBall();
	bool PrepareNextPlayerBall();
	int CalculateStageRewardMoney() const;
	void CollectStageRewardMoney();

	// ===== バランス設定の読み込み =====
	// 難易度、エンカウント脅威度、ポケットルールをJSONから構築
	void LoadDifficultyProfileConfig(
		const std::string& filePath =
			"assets/data/difficulty_profiles.json");
	void LoadEncounterBalanceConfig(
		const std::string& filePath =
			"assets/data/encounter_balance.json");
	void LoadPocketRulesConfig(
		const std::string& filePath =
			"assets/data/pocket_rules.json");

	// ===== ポケット後のプレイヤーボール復帰 =====
	// ポケットに落ちたプレイヤーを安全な位置へ戻す。
	void RestorePocketedPlayer();

	// ===== 自動プレイの報酬選択 =====
	// 次のステージ種別を判定し、自動検証でのボール報酬・強化選択と保留候補を整理
	StageType GetScheduledStageType() const;
	void RemoveBalanceAutoPendingBall(std::uint64_t instanceId);
	void PruneBalanceAutoPendingBalls();

	// ===== 破棄オブジェクトの後処理 =====
	// 削除予定になったゲームオブジェクトをWorldから取り除く。
	void RemoveDestroyedGameObjects();

	// ===== セーブ・ポーズ・ラン結果とルート遷移 =====
	// チェックポイント保存、タイトル復帰、ラン結果確定、永続進行記録、次ルートへの遷移を行う。
	bool SaveRunCheckpoint(
		SceneType sceneType,
		bool sceneAlreadyActive,
		bool showNotification);
	void SetSaveLoadMessage(const std::string& message);
	bool CanPause() const;
	bool SaveAndReturnToTitle();
	void DrawPauseUI();
	void FinalizeRunResult(bool completed);
	void RecordPersistentProgress();
	void CompleteNormalRouteArea(const char* areaType);
	void EnterNextRouteAfterArea();
	void CompleteFinalBossRun();

	// ===== イベント配信とデバッグ戦闘情報 =====
	// 戦闘イベントを各記録系へ通知し、予測値とプレイヤー被弾履歴を更新
	void PublishGameEvent(const GameEvent& event);
	void NotifyAxisResourceChanged(
		AxisResourceKind axis,
		AxisResourceOwner owner,
		int valueBefore,
		int valueAfter,
		AxisResourceChangeReason reason,
		const std::string& abilityId,
		bool finisher,
		const DirectX::SimpleMath::Vector3& worldPosition,
		const EnemyBall* target = nullptr);
	void RecordDebugPlayerDamage(
		const std::string& source,
		const std::string& sourceId,
		int damage,
		int hpBefore,
		int hpAfter);

public:
	// ===== デバッグ機能の公開操作 =====
	// デバッグモードの起動・状態取得と、検証用のプレイヤー・敵・ブレイクボール設定を反映
	void OpenDebugMode();
	void OpenStagePractice();
	bool IsStagePracticeMode() const;
	// デバッグモードが有効かを返す。
	bool IsDebugMode() const;
	bool IsDebugRunMode() const;
	void ApplyDebugBattlePlayer(PlayerBall* player);
	void ApplyDebugBattleEnemy(EnemyBall* enemy, std::size_t index);
	const std::vector<DirectX::SimpleMath::Vector3>& GetDebugBreakBallPositions() const;

	// ===== ライフサイクル =====
	// Gameの生成・破棄と、初期化、フレーム更新、描画、終了処理を行う。
	Game(); // コンストラクタ
	~Game(); // デストラクタ

	static bool Init(); // 初期化
	static void Update(double elapsedSeconds); // 入力・表示フレームの更新
	static void ResetFrameTiming();
	static void Draw(); // 描画
	static void Uninit(); // 終了処理

	// ===== ゲーム空間とシーン管理 =====
	// Game本体の取得、オブジェクトの生成・削除、シーン切り替えを行う。
	static Game* GetInstance();
	GameObject* CreateGameObject(const std::string& name);

	void ChangeScene(SceneType sceneType);	//シーンを変更
	bool IsSceneTransitionActive() const;
	bool LoadSavedRunWithFade();
	const SceneTransitionTiming& GetSceneTransitionTiming() const;
	// 現在のシーンを読み取り用に返す。
	Scene* GetCurrentScene() const;
	// 現在のシーン種別を返す。
	SceneType GetCurrentSceneType() const;
	void DeleteGameObject(GameObject* gameObject);
	void DeleteAllGameObjects();

	// ===== ポーズ中の入力要求 =====
	// ポーズ・セーブ・全画面切り替えを次回更新へ予約
	/// <summary>
	/// 現在の状態でポーズメニューを開けるかを返す。
	/// </summary>
	bool CanOpenPauseMenu() const { return CanPause(); }
	// 次回更新時のポーズ切り替えを要求
	void RequestPauseToggle();
	// 次回更新時の手動セーブを要求
	void RequestManualSave();
	// 次回更新時の全画面切り替えを要求
	void RequestFullscreenToggle();
	// ゲームがポーズ中かを返す。
	bool IsPaused() const;

	// ===== 戦闘状態の参照 =====
	// 現在の戦闘フェーズ・結果・稼働状態と、報酬UIやボール停止状態を返す。
	// BattleStateを取得する
	BattleState GetBattleState() const;
	const BattleController* GetBattleControllerDiagnostics() const;
	EnemyActionConfig GetEnemyActionConfig() const;

	/// <summary>
	/// 直前の戦闘結果を取得する。
	/// </summary>
	BattleResult GetLastBattleResult() const
	{
		return m_LastBattleResult;
	}

	bool IsClearRewardActive() const;
	int GetClearRewardBallOfferCount() const;
	int GetClearRewardBallOfferCatalogIndex(int offerIndex) const;
	const PlayerBallData* GetClearRewardBallOffer(int offerIndex) const;
	bool AddClearRewardBallOffer(int offerIndex);
	bool IsClearRewardBallAcquired() const;
	/// <summary>
	/// クリア報酬の球を購入するために必要な金額を返す。
	/// </summary>
	int GetClearRewardBallCost() const { return 25; }
	int GetSelectedBallOfferIndex() const;
	int GetHeldBallOfferIndex() const;
	float GetBallHandHiddenRatio() const;
	bool IsShotPreparationInputEnabled() const;

	bool AreAllBallsStopped() const;
	// バランス検証用の自動プレイが有効かを返す。
	bool IsBalanceAutoPlayEnabled() const;
	bool IsDebugEditorOpen() const;
	bool IsMidBossRelicSelectionActive() const;
	bool IsClearRewardChosen() const;
	int GetBallShotCount(const std::string& definitionId) const;
	bool GrantBalanceAutoMoney(int amount);
	void NotifyBallAcquired(const std::string& definitionId);
    const BallAcquisitionResult& GetLastBallAcquisition() const;
	void ApplyBalanceAutoBallSelection(int offerIndex);
	void MarkBalanceAutoRewardChosen(
		int rewardIndex,
		int rewardBallIndex,
		const std::string& message);
	int GetClearRewardUpgradeCost(int ballIndex) const;
	bool ApplyClearRewardUpgrade(int ballIndex, int& chargedCost);

	// ===== コンポーネント所属確認 =====
	// 指定コンポーネントが現在のWorldに存在するかを返す。
	bool ContainsComponent(const Component* component) const;

	// ===== ランの初期化・セーブ・統計 =====
	// プレイヤー初期データの読み込み、新規ラン開始、セーブ復元、ラン統計の参照を行う。
	void LoadPlayerStatusFromJson(
		const std::string& filePath = "assets/data/player_status.json",
		const std::string& deckFilePath = "assets/data/player_deck.json");
	void ResetPlayerRuntimeStatus();
	void StartNewRun(
		const std::string& controllerType = std::string(),
		const std::string& controllerProfile = std::string(),
		const std::string& buildProfile = std::string(),
		const std::string& buildProfileSettingsHash = std::string(),
		std::optional<std::uint32_t> forcedRandomSeed = std::nullopt,
		const std::string& forcedValidationVariant = std::string(),
		std::optional<RunCombatMode> forcedRunCombatMode = std::nullopt,
		std::optional<PhaseRunProgressionMode> forcedPhaseProgressionMode =
			std::nullopt,
		const std::string& mcpShotPolicy = std::string(),
		std::optional<int> forcedAscension = std::nullopt);
	bool HasValidRunSave() const;
	std::string GetRunSaveSummary() const;
	// 直近のセーブ・ロード結果メッセージを返す。
	const std::string& GetSaveLoadMessage() const;
	bool SaveCurrentRun();
	bool LoadSavedRun();
	// セーブ形式から切り離した型付きラン状態の取得と一括復元。
	GameRunSaveSnapshot CaptureRunSaveSnapshot() const;
	void RestoreRunSaveSnapshot(GameRunRestoreRequest request);
	bool IsEnduranceMode() const;
	// ===== ボスショットAI =====
	// 現在盤面の候補ショットを評価し、指定された計画を検証済み状態で実行
    nlohmann::json EvaluateBossShots();
    nlohmann::json EvaluateShots();
    bool FirePlannedShot(const std::string& candidateId, const std::string& stateKey);
    bool FireBossPlannedShot(const std::string& candidateId, const std::string& stateKey);
	int GetBallOfferCount() const;
	const PlayerBallData* GetBallOffer(int offerIndex) const;
	std::uint64_t GetTotalShotCount() const;
	// 自動プレイ・ボスAI・MCPが共有する検証済みの発射境界。
	bool TryFireAutomatedShot(
		const DirectX::SimpleMath::Vector3& velocity,
		int offerIndex = -1,
		const nlohmann::json* telemetry = nullptr);

	// ===== 永続進行とアセンション =====
	// 直近のラン結果、解放済み要素、選択中のアセンションを参照・更新
	// 直近に確定したラン結果を返す。
	const RunResultSnapshot& GetLastRunResult() const;
	// 永続進行データを読み取り専用で返す。
	const ProgressionProfile& GetProgressionProfile() const;
	// 直近に解放された要素の一覧を返す。
	const std::vector<std::string>& GetLastProgressionUnlocks() const;
	// 現在適用中のアセンション値を返す。
	int GetActiveAscension() const;
	void SetSelectedAscension(int level);
	// ===== ゲーム設定と演出許可 =====
	// 現在の設定と、振動・画面フラッシュ・カメラ揺れの有効状態を返す。
	// 振動設定が有効かを返す。
	bool IsVibrationEnabled() const;
	// 画面フラッシュ設定が有効かを返す。
	bool IsScreenFlashEnabled() const;
	// カメラ揺れ設定が有効かを返す。
	bool IsCameraShakeEnabled() const;
	bool IsCollisionImpactEffectsEnabled() const;
	bool IsHeavyChainEffectsEnabled() const;
	bool IsEnemyHitFlashEnabled() const;
	bool IsDefeatVfxEnabled() const;
	bool IsMultiDefeatEffectsEnabled() const;
	bool IsFrameTimeMeasurementEnabled() const;
	int GetDecorativeRingAmount() const;
	const EnemyHpDisplaySettings& GetEnemyHpDisplaySettings() const;
	const CollisionVfxDiagnostics& GetCollisionVfxDiagnostics() const;
	const CombatReactionDiagnostics& GetCombatReactionDiagnostics() const;
	int GetHeavyPhysicsChainPresentationCount() const;
	const AudioFeedbackDiagnostics& GetAudioFeedbackDiagnostics() const;
	float GetSeVolume() const;
    void PlayTitleCue(bool shot, float strength);
    void PlayTitleCollision(const CollisionImpactEvent& event);
	const FrameTimingSnapshot& GetFrameTimingSnapshot() const;
	AimingPerformanceSnapshot GetAimingPerformanceSnapshot() const;

	// ===== プレイヤー状態とステージ遷移 =====
	// ボールとランのステータスを同期し、戦闘・ショップ・休憩・報酬間の遷移を進める。
	void ApplyPlayerStatusTo(PlayerBall* player);
	void CapturePlayerStatusFrom(const PlayerBall* player);
	void CompleteCurrentStage();
	void LeaveShop();
	void LeaveRestSite();
	RunEventViewSnapshot CaptureRunEvent(bool includePreviews = false) const;
	bool ChooseRunEvent(int choiceIndex, int targetIndex);
	void PrepareRunEvent();
	bool ContinueRunEvent(bool repeat = false);
	void ContinueAfterClearReward();
	void StartNextBattle();
	void StartNextBattle(StageType stageType);
	void OnBattleStageStarted(const StageData& stage);
    std::vector<EnemyBall*> SpawnBossMinions(int count, bool initialFormation = false, bool advanceFormation = false);
	// MCPで上書きされた現在のステージ情報を返す。
	const StageData* GetCurrentStageOverride() const;

	// ===== ショットと戦闘イベント通知 =====
	// 照準・威力決定・発射・衝突・撃破を戦闘ルール、レリック、統計、演出へ通知
	void OnPlayerShotFired(PlayerBall* player);
	void NotifyBattleAimDirectionStarted();
	void NotifyBattlePowerSelectionStarted();
	void NotifyBattleShotCancelled();
	void NotifyBattlePlayerDefeated();	
	void NotifyPlayerWallCollision(
		int cushionRegion,
		const DirectX::SimpleMath::Vector3& playerPosition,
		DirectX::SimpleMath::Vector3& reflectedVelocity);
	int NotifyEnemyEnemySynergyCollision(
		EnemyBall* first,
		EnemyBall* second,
		const DirectX::SimpleMath::Vector3& firstVelocityBefore,
		const DirectX::SimpleMath::Vector3& secondVelocityBefore);
	PlayerEnemySynergyResult NotifyPlayerEnemySynergyCollision(
		EnemyBall* enemy,
		const DirectX::SimpleMath::Vector3& enemyVelocityBefore);
	void NotifyEnemyWallCollision(
		EnemyBall* enemy,
		const DirectX::SimpleMath::Vector3& velocityBefore,
		DirectX::SimpleMath::Vector3& velocityAfter);
	int ScaleEnemyCollisionDamage(int damage) const;
	void NotifyPlayerPiercedEnemy(
		EnemyBall* enemy,
		const DirectX::SimpleMath::Vector3& playerPosition,
		const DirectX::SimpleMath::Vector3& direction);
	void NotifyPlayerDirectionChange(
		const DirectX::SimpleMath::Vector3& playerPosition);
	void NotifyTraceMovement(
		BallComponent& ball,
		const DirectX::SimpleMath::Vector3& from,
		const DirectX::SimpleMath::Vector3& to);
	void NotifyPlayerChainImpact(
		EnemyBall* directTarget,
		int attackDamage,
		float radius);
	void NotifyPlayerChainImpact(
		const DirectX::SimpleMath::Vector3& center,
		const EnemyBall* excludedTarget,
		int attackDamage,
		float radius);
	void NotifyAnchorStopped(EnemyBall* directTarget = nullptr);
	void NotifyEnemyDefeated(EnemyBall* enemy, const EnemyDefeatSnapshot& snapshot);
	int ConsumeBankShotDamageMultiplier();
	int ConsumePlayerEnemyRelicDamageBonus();
	int GetPierceMaximumUses() const;
	float GetPierceSpeedRetention() const;
	bool ResolveEventBallContact(bool direct);
	bool HealingBallUsed() const;
	void NotifyDamageBallCollision(DamageBallCollisionType collisionType);
	void NotifyCombatFeedback(
		const DirectX::SimpleMath::Vector3& worldPosition,
		int damage,
		bool defeated,
		bool enemyEnemyCollision,
		const EnemyBall* target);
	void NotifyCollisionImpact(
		const DirectX::SimpleMath::Vector3& worldPosition,
		const DirectX::SimpleMath::Vector3& firstTargetPosition,
		const DirectX::SimpleMath::Vector3& secondTargetPosition,
		float relativeApproachSpeed,
		CombatCollisionKind collisionKind,
		int damage,
		bool defeated,
		const EnemyBall* firstTarget,
		const EnemyBall* secondTarget);
	void NotifyWallImpact(
		const DirectX::SimpleMath::Vector3& worldPosition,
		float relativeApproachSpeed,
		const void* target);
	void NotifyEnemyAbilityStateChanged(
		const EnemyAbilityStateChangedEvent& event);
	void NotifyPocketFeedback(
		const DirectX::SimpleMath::Vector3& worldPosition,
		bool playerPocket,
		bool finisher,
		int damage = 0,
		const EnemyBall* target = nullptr);
	void NotifyPlayerDamage(
		const std::string& source,
		int damage,
		const std::string& sourceId = std::string(),
		int hpBefore = -1,
		int hpAfter = -1);
	void NotifyChargeInterrupted(
		const EnemyBall& enemy,
		const ChargeInterruptionResult& result);
	void InvalidateDebugCombatForecast(const char* reason);

	// ===== ポケット判定と復帰位置 =====
	// 敵の即撃破、プレイヤーの復帰位置と落下ダメージを決定
	void HandleEnemyPocket(EnemyBall* enemy);
	DirectX::SimpleMath::Vector3 FindPlayerPocketReturnPosition(
		const PlayerBall* player);
	bool IsEnemyPocketFinisherEligible(const EnemyBall* enemy) const;
	int GetPlayerPocketDamageAmount() const;

	// ===== 難易度補正とバランス検証 =====
	// 検証イベントを記録し、敵データへ固定難易度と進行度の補正を適用
	void RecordBalanceEvent(
		const std::string& eventType,
		const nlohmann::json& details);
	void ApplyEnemyDifficultyScaling(EnemyData& enemyData) const;
	void NotifyBalanceAutoFullHpEnemySurvived();

	// ===== ルート選択用乱数とデッキ枚数 =====
	// 山札と捨て札の枚数を返す。
	// 山札に残っているボール数を返す。
	int GetPlayerDeckCount() const;
	// 捨て札にあるボール数を返す。
	int GetPlayerDiscardCount() const;

	// ===== 戦闘対象 =====
	// 敵全滅を判定する。
	bool AreAllEnemiesDefeated() const;

	// ===== プレイヤー資源とランマップ進行 =====
	// 所持金・HP・休憩回復量を参照し、現在の進行と選択可能なマップノードを管理
	// プレイヤーの所持金を返す。
	int GetPlayerMoney() const;
	// プレイヤーの現在HPを返す。
	int GetPlayerCurrentHp() const;
	// プレイヤーの最大HPを返す。
	int GetPlayerMaxHp() const;
	int GetRestHealAmount() const;
	int GetRestHealPercent() const;
	// 休憩による回復を利用できるかを返す。
	bool CanRestHeal() const;
	// 通常ルートの現在進行数を返す。
	int GetAreaProgress() const;
	// 現在のランマップを読み取り専用で返す。
	const RunMap& GetRunMap() const;
	// 選択可能なマップノードを選ぶ。
	bool ChooseMapNode(int nodeId);
	// 通常ルートの完了目標エリア数を返す。
	int GetNormalRouteAreaGoal() const;
	// 現在のランフェーズを返す。
	RunPhase GetRunPhase() const;
	RunCombatMode GetRunCombatMode() const;
	PhaseRunProgressionMode GetPhaseProgressionMode() const;
	int GetPhaseNormalBattleEncounterCount() const;
	RunCombatMode GetLastRequestedRunCombatMode() const;
	RunCombatMode GetNextRunDefaultCombatMode() const;
	// 最終ボス前の準備フェーズかを返す。
	bool IsBossPreparation() const;
	// 最終ボスを選択可能なフェーズかを返す。
	bool IsFinalBossRoute() const;
	// 現在選択されているステージIDを返す。
	const std::string& GetSelectedStageId() const;

	// ===== デッキ・クッション効果・シールド =====
	// 報酬対象のボールとデッキ下限を参照し、クッション蓄積とシールドによるダメージ軽減を管理
	// 報酬対象となるデッキ内ボール数を返す。
	int GetDeckBallCount() const;
	
	// デッキの最小構成数
	int GetMinimumDeckSize() const;
	
	// 指定位置のデッキ内ボールを返す
	const PlayerBallData* GetDeckBall(int index) const;
	// 山札・捨て札の指定位置を読み取り専用で返す。
	const PlayerBallData* GetDrawPileBall(int index) const;
	const PlayerBallData* GetDiscardPileBall(int index) const;
	
	// 現在のショットに割り当てられたボールを返す
	const PlayerBallData* GetCurrentPlayerBallData() const;
	bool IsCurrentPlayerBallUsed() const;
	
	const CushionChargeRules::State& GetCushionCharges() const;
	bool WasCushionBoostConsumedThisShot() const;
	const PierceTraceRules::State& GetPierceTraceState() const;

	// 各スタックを返す
	int GetHeavyCollisionCount() const;
	const HeavyCollisionRules::State& GetHeavyCollisionState() const;
	int GetPlayerAnchorStacks() const;
	int GetAnchorConversionProgress() const;
	const AnchorStackRules::State& GetAnchorStackState() const;
	
	int GetCushionStrongUsesThisShot() const;
	int GetPlayerShield() const;
	int AbsorbPlayerShieldDamage(int damage);
	void GrantPlayerShield(int amount, const char* source);

	// ===== ショップと休憩所のボール操作 =====
	// ボールの候補取得、購入・削除・強化と、休憩所で実行できる回復・強化を管理
	static constexpr int kShopBallOfferSize = 3;
	// ショップの商品候補となるボール数を返す。
	int GetShopBallCount() const;
	// 指定位置のショップ用ボール情報を返す。
	const PlayerBallData* GetShopBall(int index) const;
	void RollShopBallOffers();
	int GetShopBallOfferCount() const;
	int GetShopBallOfferCatalogIndex(int offerIndex) const;
	const PlayerBallData* GetShopBallOffer(int offerIndex) const;
	bool IsBallAdjustmentCandidate(std::uint64_t instanceId) const;
	bool HasAvailableRestBenefit() const;
	bool RestHeal();
	bool RestUpgradeBall(int ballIndex);
	bool BuyShopBallOffer(int offerIndex, int cost);
	bool BuyShopBallOffer(int offerIndex, int cost, int expectedCatalogIndex);
	bool RemoveShopBall(int ballIndex, int cost);

	// ===== レリック所持とステータス補正 =====
	// レリック定義と所持状態を参照し、予測用ショットルールと攻防補正値を生成
	/// <summary>
	/// レリックカタログに登録されている定義の件数を返す。
	/// </summary>
	int GetRelicCount() const
	{
		return static_cast<int>(RelicCatalog.size());
	}
	/// <summary>
	/// 指定位置のレリック定義を返し、範囲外ならヌルポインタを返す。
	/// </summary>
	const RelicDefinition* GetRelic(int index) const
	{
		return index >= 0 && index < GetRelicCount()
			? &RelicCatalog[static_cast<std::size_t>(index)]
			: nullptr;
	}
	// 指定したレリックを所持しているかを返す。
	bool HasRelic(RelicType type) const;
	int GetOwnedRelicCount() const;
	ShotRelicRules MakePredictionShotRules(float launchPower) const;
	int GetRelicAttackBonus() const;

	// ===== 現在ショットのレリック実績 =====
	// 衝突ボーナス、衝突回数、バンクショット効果の残り状態と、有効な攻防値を返す。
	// 現在ショットの衝突攻撃ボーナスを返す。
	int GetCurrentShotCollisionAttackBonus() const;
	// 現在ショットのプレイヤー対敵衝突数を返す。
	int GetCurrentShotPlayerEnemyCollisionCount() const;
	// 現在ショットの敵同士の衝突数を返す。
	int GetCurrentShotEnemyEnemyCollisionCount() const;
	// 現在ショットの全ボール衝突数を返す。
	int GetCurrentShotBallCollisionCount() const;
	// バンクショット効果をまだ消費可能かを返す。
	bool IsCurrentShotBankShotReady() const;
	int GetEffectivePlayerBallAttack(const PlayerBallData* ball) const;
	/// <summary>
	/// 球候補を追加するレリックの有無に応じて提示する球の数を返す。
	/// </summary>
	int GetBallOfferSize() const
	{
		return HasRelic(RelicType::ExpandedBallOffer) ? 7 : 5;
	}

	// ===== ショップのレリック候補 =====
	// ショップ用の候補を抽選し、表示位置から定義を取得して購入を適用
	void RollShopRelicOffers();
	// ショップに提示中のレリック数を返す。
	int GetShopRelicOfferCount() const;
	// ショップ提示位置に対応するレリック番号を返す。
	int GetShopRelicOfferCatalogIndex(int offerIndex) const;
	// ショップ提示位置に対応するレリック定義を返す。
	const RelicDefinition* GetShopRelicOffer(int offerIndex) const;
	bool IsShopRelicOffered(int relicIndex) const;
	bool BuyShopRelicOffer(int offerIndex);
	bool BuyShopRelic(int relicIndex);

	// ===== 中ボス報酬のレリック候補 =====
	// 中ボス報酬用の候補を抽選し、表示位置から定義を取得して無料獲得を適用
	void RollMidBossRelicOffers();
	// 中ボス報酬として提示中のレリック数を返す。
	int GetMidBossRelicOfferCount() const;
	// 中ボス提示位置に対応するレリック番号を返す。
	int GetMidBossRelicOfferCatalogIndex(int offerIndex) const;
	// 中ボス提示位置に対応するレリック定義を返す。
	const RelicDefinition* GetMidBossRelicOffer(int offerIndex) const;
	bool AcquireMidBossRelicOffer(int offerIndex);
	bool AcquireMidBossRelic(int relicIndex);
	bool BuyRelic(int relicIndex);
};
