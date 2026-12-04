#pragma once

#include "GameTypes.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "RunProgressController.h"
#include "RunResultSnapshot.h"
#include "RunEventView.h"
#include "StageSelector.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

// ランのセーブ文書と Game 内部の所有者を結ぶ型付きの境界。
struct GameRunSaveSnapshot
{
	RunCombatMode runCombatMode = RunCombatMode::Legacy;
	PhaseRunProgressionMode phaseProgressionMode =
		PhaseRunProgressionMode::EncounterCount;
	PlayerRunStatus status{};
	RunProgressState progress{};
	std::array<bool, static_cast<std::size_t>(RelicType::Count)> relics{};
	PlayerDeckSnapshot deck{};
	StageSelectorSnapshot stageSelector{};
	std::vector<int> shopBallOffers{};
	std::vector<int> shopRelicOffers{};
	int runEventActions = 0;
	std::string runEventId;
	RunEventResult runEventResult;
	RunResultSnapshot statistics{};
	int activeAscension = 0;
	std::uint32_t runSeed = 0;
	std::uint32_t stageSelectionSeed = 0;
	std::uint32_t routeSelectionSeed = 0;
	std::uint32_t routeSelectionCounter = 0;
	std::mt19937 pocketRandomEngine{};
	std::mt19937 relicRandomEngine{};
};

// 復元の意図は Game の整合性を保つ境界を通じて適用する。
struct GameRunRestoreRequest
{
	GameRunSaveSnapshot snapshot{};
	SceneType resumeScene = SceneType::Select;
	bool restActionUsed = false;
	bool migratedToBossPreparation = false;
	bool hasRelicRandomState = false;
};
