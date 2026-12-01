#pragma once

#include "DebugBattleSetup.h"
#include "StageLayoutEditor.h"
#include "DebugRunSetup.h"
#include "DebugRunPreset.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

class EnemyBall;
class Game;
class PlayerBall;

// State that must be restored when an isolated debug battle ends.
struct DebugRunSnapshot
{
	ProgressionProfile progressionProfile{};
	bool autoPlayEnabled = false;
	bool validationEnabled = false;
};

// Owns debug battles, stage editing, combat forecasts, and their UI state.
class GameDebugController
{
public:
	/// <summary>
	/// デバッグモードが現在有効かを返す。
	/// </summary>
	bool IsActive() const { return m_DebugMode; }
	/// <summary>
	/// デバッグモードでランが進行中かを返す。
	/// </summary>
	bool IsRunActive() const { return m_DebugMode && m_DebugRunActive; }
	bool IsPracticeMode() const { return m_PracticeMode; }
	/// <summary>
	/// デバッグエディターが開いているかを返す。
	/// </summary>
	bool IsEditorOpen() const { return m_DebugEditorOpen; }
	/// <summary>
	/// デバッグ戦闘が終了したかを返す。
	/// </summary>
	bool IsBattleFinished() const { return m_DebugBattleFinished; }

	void Open(Game& game);
	void OpenPractice(Game& game);
	bool Update(Game& game);
	void Draw(Game& game);
	void DrawDiagnostics(Game& game);
	void End(Game& game);
	void FinishBattle(Game& game, bool victory);
	void ApplyRunSettings(Game& game);
	void ApplyBattlePlayer(PlayerBall* player);
	void ApplyBattleEnemy(EnemyBall* enemy, std::size_t index);
	/// <summary>
	/// 現在のデバッグ設定におけるブレイク用の球の配置を取得する。
	/// </summary>
	const std::vector<DirectX::SimpleMath::Vector3>& GetActiveBreakBallPositions() const
	{
		return m_DebugActiveSetup.breakBallPositions;
	}

	/// <summary>
	/// デバッグ戦闘またはランの開始を要求する。
	/// </summary>
	void RequestStart() { m_DebugRequest = 1; }
	/// <summary>
	/// デバッグモードの終了を要求する。
	/// </summary>
	void RequestExit() { m_DebugRequest = 2; }
	bool LoadPreset();
	void SavePreset();

	void InvalidateCombatForecast(const char* reason);
	void RefreshCombatForecast(Game& game);
	int BeginEnemyAttackForecast(Game& game);
	void EndEnemyAttackForecast(int predictedDamage, int actualDamage);
	void RecordPlayerDamage(
		const std::string& source,
		const std::string& sourceId,
		int damage,
		int hpBefore,
		int hpAfter);
	void ResetDiagnostics(const char* reason);

	float StageEditorPlayerRadius() const;
	/// <summary>
	/// 参照専用のステージ配置エディターを取得する。
	/// </summary>
	const StageLayoutEditor& GetStageEditor() const { return m_StageEditor; }
	/// <summary>
	/// 編集可能なステージ配置エディターを取得する。
	/// </summary>
	StageLayoutEditor& GetStageEditor() { return m_StageEditor; }
	/// <summary>
	/// デバッグエディターで使用する敵データの一覧を取得する。
	/// </summary>
	const std::vector<EnemyData>& GetEnemyCatalog() const { return m_DebugEnemyCatalog; }

private:
	struct EnemyCombatSnapshot
	{
		std::string id;
		int currentHp = 0;
		int maxHp = 0;
		int attack = 0;
		int damageBeforeMinimum = 0;
		int expectedDamage = 0;
		bool minimumDamageApplied = false;
		bool defeated = false;
		bool pocketed = false;
		bool canAttack = false;
		std::string state;
	};

	struct CombatForecastSnapshot
	{
		bool hasPlayer = false;
		int playerCurrentHp = 0;
		int playerMaxHp = 0;
		int playerShield = 0;
		int theoreticalDamage = 0;
		int expectedDamage = 0;
		int overkillDamage = 0;
		int attackerCount = 0;
		int hpAfterAttack = 0;
		bool lethal = false;
		std::vector<EnemyCombatSnapshot> enemies;
		std::uint64_t updateRevision = 0;
		std::string updateReason = "initial";
	};

	struct PlayerDamageRecord
	{
		std::uint64_t sequence = 0;
		std::string source;
		std::string sourceId;
		int damage = 0;
		int hpBefore = -1;
		int hpAfter = -1;
	};

	bool StartBattle(Game& game);
	bool PreparePracticeDeck();
	void DrawPractice(Game& game);
	void DrawStageEditor(Game& game);
	void TestStageEditorLayout();
	void RequestReplay();
	bool StartRun(Game& game);
	void DrawRunTools(Game& game);
	void DrawRunPresets(Game& game);
	void RefreshRunPresets();
	void SelectRunPreset(const std::string& name);
	void RenameRunPreset();
	void DuplicateRunPreset(bool editCopy);
	void DeleteRunPreset();
	void DrawRunPresetPreview();
	void DrawRunPresetComparison();
	void RefreshRunPresetComparison();
	void SaveRunPreset(Game& game, bool currentRun);
	bool LoadRunPreset(bool startRun);

	bool m_DebugMode = false;
	static constexpr std::size_t PracticeMaximumDeckSize = 64;
	bool m_PracticeMode = false;
	std::size_t m_PracticeStageIndex = 0;
	std::size_t m_PracticeActiveStageIndex = 0;
	std::vector<PlayerBallData> m_PracticeDefaultDeck;
	bool m_DebugRunActive = false;
	DebugRunSetup m_DebugRunSetup;
	bool m_DebugRunInfiniteMoneyActive = false;
	bool m_DebugSelectRunTab = false;
	char m_DebugRunPresetName[129] = "default";
	char m_DebugRunPresetRename[129] = {};
	char m_DebugRunPresetCopyName[129] = {};
	std::string m_DebugRunPresetSelected;
	std::string m_DebugRunPresetDeleteTarget;
	std::optional<DebugRunPreset> m_DebugRunPresetPreview;
	std::string m_DebugRunPresetPreviewError;
	std::vector<std::string> m_DebugRunPresetNames;
	std::string m_DebugRunPresetMessage;
	bool m_DebugRunPresetCompareOpen = false;
	bool m_DebugRunPresetCompareChangesOnly = true;
	std::string m_DebugRunPresetCompareNames[2];
	std::string m_DebugRunPresetCompareError;
	std::vector<DebugRunPresetComparisonRow> m_DebugRunPresetCompareRows;
	bool m_DebugEditorOpen = false;
	bool m_DebugBattleFinished = false;
	std::optional<DebugRunSnapshot> m_DebugPreviousRun;
	int m_DebugRequest = 0;
	DebugBattleSetup m_DebugSetup;
	DebugBattleSetup m_DebugActiveSetup;
	std::vector<PlayerBallData> m_DebugBallCatalog;
	std::vector<EnemyData> m_DebugEnemyCatalog;
	std::vector<StageData> m_DebugStages;
	std::string m_DebugMessage;
	StageLayoutEditor m_StageEditor;
	std::optional<StageData> m_DebugStageOverride;
	std::optional<StageData> m_DebugActiveStage;
	bool m_DebugUseStageLayout = true;
	int m_DebugDeckDragCatalog = -1;
	int m_DebugDeckDragSlot = -1;
	int m_DebugEnemyDragCatalog = -1;

	CombatForecastSnapshot m_DebugCombatForecast{};
	bool m_DebugCombatForecastDirty = true;
	std::string m_DebugCombatForecastPendingReason = "initial";
	std::deque<PlayerDamageRecord> m_DebugPlayerDamageHistory;
	std::uint64_t m_DebugDamageSequence = 0;
	bool m_DebugLastEnemyAttackComparisonValid = false;
	int m_DebugLastEnemyAttackPredictedDamage = 0;
	int m_DebugLastEnemyAttackActualDamage = 0;
	bool m_DebugShowDefeatedEnemies = true;
	bool m_DebugShowPocketedEnemies = true;
	bool m_DebugOnlyAttackers = false;
	int m_DebugEnemySortMode = 0;
};
