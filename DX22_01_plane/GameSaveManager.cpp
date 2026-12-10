#include "GameSaveManager.h"

#pragma execution_character_set("utf-8")

#include "json/json.hpp"
#include "GameRunSaveState.h"
#include "ProgressionProfile.h"
#include "RelicSaveData.h"
#include "RunProgressController.h"
#include "PlayerBallSaveData.h"
#include "BallAcquisitionResultJson.h"
#include "UiText.h"

#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

using nlohmann::json;

namespace
{
	constexpr int kSchemaVersion = 1;
	constexpr int kBallCatalogVersion = 2;
	constexpr int kRemovedTraceDriverCatalogIndex = 9;
	constexpr int kMinionFinisherCatalogIndex = 14;
	const std::filesystem::path kSavePath =
		std::filesystem::path("saves") / "run_save.json";

	json SaveEventResult(const RunEventResult& result)
	{
		if (!result.pending) return nullptr;
		return { {"event_id", result.eventId}, {"title", result.title}, {"detail", result.detail},
			{"repeatable", result.repeatable}, {"hp_before", result.hpBefore}, {"hp_after", result.hpAfter},
			{"money_before", result.moneyBefore}, {"money_after", result.moneyAfter}, {"starts_battle", result.startsBattle},
			{"max_hp_before", result.maxHpBefore}, {"max_hp_after", result.maxHpAfter},
			{"acquisition", WriteBallAcquisitionResult(result.acquisition)} };
	}

	/// <summary>
	/// 再開時のシーン種別をセーブファイルの識別文字列へ変換する。
	/// </summary>
	std::string SceneToId(SceneType scene)
	{
		switch (scene)
		{
		case SceneType::Select: return "select";
		case SceneType::Battle: return "battle";
		case SceneType::RestSite: return "rest";
		case SceneType::Shop: return "shop";
		case SceneType::Event: return "event";
		default: return "invalid";
		}
	}

	/// <summary>
	/// セーブに記録された識別文字列を再開先のシーン種別へ変換する。
	/// </summary>
	SceneType SceneFromId(const std::string& id)
	{
		if (id == "select") return SceneType::Select;
		if (id == "battle") return SceneType::Battle;
		if (id == "rest") return SceneType::RestSite;
		if (id == "shop") return SceneType::Shop;
		if (id == "event") return SceneType::Event;
		throw std::runtime_error(UiText::InvalidSaveData);
	}

	/// <summary>
	/// 乱数生成器の現在の内部状態を保存可能な文字列へ変換する。
	/// </summary>
	template<typename Engine>
	std::string SerializeEngine(const Engine& engine)
	{
		std::ostringstream stream;
		stream << engine;
		return stream.str();
	}

	/// <summary>
	/// 保存された文字列から乱数生成器の状態を復元し、読み取りに失敗した場合は例外を送出する。
	/// </summary>
	template<typename Engine>
	Engine DeserializeEngine(const std::string& value)
	{
		Engine engine;
		std::istringstream stream(value);
		stream >> engine;
		if (stream.fail())
		{
			throw std::runtime_error(UiText::RandomRestoreFailed);
		}
		return engine;
	}

	/// <summary>
	/// 現在時刻をセーブに記録するUTCの日時文字列へ変換する。
	/// </summary>
	std::string MakeUtcTimestamp()
	{
		const std::time_t now = std::chrono::system_clock::to_time_t(
			std::chrono::system_clock::now());
		std::tm utc{};
		gmtime_s(&utc, &now);
		std::ostringstream stream;
		stream << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
		return stream.str();
	}

	/// <summary>
	/// セーブのJSONデータから整合性確認に使うチェックサムを計算する。
	/// </summary>
	std::string CalculateChecksum(const json& payload)
	{
		const std::string bytes = payload.dump();
		std::uint64_t hash = 14695981039346656037ull;
		for (const unsigned char value : bytes)
		{
			hash ^= value;
			hash *= 1099511628211ull;
		}
		std::ostringstream stream;
		stream << std::hex << std::setw(16) << std::setfill('0') << hash;
		return stream.str();
	}

	using PlayerBallSaveData::BallToJson;
	using PlayerBallSaveData::BallFromJson;

	/// <summary>
	/// 球のインスタンスの一覧をセーブ用のJSON配列に変換する。
	/// </summary>
	json BallListToJson(const std::vector<PlayerBallData>& balls)
	{
		json result = json::array();
		for (const PlayerBallData& ball : balls)
		{
			result.push_back(BallToJson(ball));
		}
		return result;
	}

	/// <summary>
	/// JSON配列の形式と球の情報を検証して、球のインスタンス一覧を復元する。
	/// </summary>
	std::vector<PlayerBallData> BallListFromJson(const json& values)
	{
		if (!values.is_array() || values.size() > 200)
		{
			throw std::runtime_error(UiText::InvalidSaveData);
		}
		std::vector<PlayerBallData> result;
		result.reserve(values.size());
		for (const json& value : values)
		{
			result.push_back(BallFromJson(value));
		}
		return result;
	}

	/// <summary>
	/// 旧版の球カタログの位置を、廃止された球の置き換えも含めて現行の位置へ変換する。
	/// </summary>
	int MigrateLegacyCatalogIndex(int index)
	{
		if (index == kRemovedTraceDriverCatalogIndex)
		{
			return kMinionFinisherCatalogIndex;
		}
		return index > kRemovedTraceDriverCatalogIndex ? index - 1 : index;
	}

	/// <summary>
	/// セーブファイルを読み込み、形式、バージョン、チェックサムを検証する。
	/// </summary>
	json ReadAndValidateDocument()
	{
		std::ifstream file(kSavePath, std::ios::binary);
		if (!file)
		{
			throw std::runtime_error(UiText::NoSave);
		}
		json document;
		file >> document;
		if (document.at("schema_version").get<int>() != kSchemaVersion)
		{
			throw std::runtime_error(UiText::UnsupportedSaveData);
		}
		const json& payload = document.at("payload");
		if (document.at("checksum").get<std::string>() !=
			CalculateChecksum(payload))
		{
			throw std::runtime_error(UiText::CorruptedSaveData);
		}
		SceneFromId(payload.at("resume_scene").get<std::string>());
		const json& run = payload.at("run");
		const int maxHp = run.at("max_hp").get<int>();
		const int currentHp = run.at("current_hp").get<int>();
		const int floor = run.at("progress").get<int>();
		const int money = run.at("money").get<int>();
		if (maxHp < 1 || maxHp > 100000 || currentHp < 0 ||
			currentHp > maxHp || floor < 1 || floor > 1000000 ||
			money < 0 || money > PlayerRunStatus::MaximumMoney)
		{
			throw std::runtime_error(UiText::InvalidSaveData);
		}
		return payload;
	}

	/// <summary>
	/// 明示された生成版だけを互換条件に使い、版の欠落や不正値を旧版とみなさない。
	/// </summary>
	bool AllowsLegacySmallDeck(const json& map)
	{
		return map.is_object() && map.contains("version") &&
			map.at("version").is_number_integer() && map.at("version") == 1;
	}

	/// <summary>
	/// デッキ内の個体IDと個数を検証する。生成v1の非空小デッキだけを維持する。
	/// </summary>
	void ValidateUniqueInstances(const PlayerDeckSnapshot& deck, bool allowLegacySmallDeck)
	{
		std::set<std::uint64_t> ids;
		std::uint64_t maximumId = 0;
		std::size_t count = 0;
		auto addBall = [&](const PlayerBallData& ball)
		{
			if (ball.instanceId == 0 || !ids.insert(ball.instanceId).second)
			{
				throw std::runtime_error(UiText::InvalidSaveData);
			}
			maximumId = (std::max)(maximumId, ball.instanceId);
			++count;
		};
		for (const PlayerBallData& ball : deck.drawPile) addBall(ball);
		for (const PlayerBallData& ball : deck.discardPile) addBall(ball);
		for (const PlayerBallData& ball : deck.offeredBalls) addBall(ball);
		if (deck.heldBall.has_value()) addBall(*deck.heldBall);
		if (deck.currentBall.has_value()) addBall(*deck.currentBall);
		if (count == 0 || (count < PlayerDeck::MinimumDeckSize && !allowLegacySmallDeck) || count > 200 ||
			deck.nextInstanceId <= maximumId)
		{
			throw std::runtime_error(UiText::InvalidSaveData);
		}
	}
}

/// <summary>
/// セーブファイルの有無と妥当性を確認し、再開情報を返す。
/// </summary>
RunSaveInfo GameSaveManager::Inspect()
{
	RunSaveInfo info;
	info.exists = std::filesystem::exists(kSavePath);
	if (!info.exists)
	{
		return info;
	}
	try
	{
		const json payload = ReadAndValidateDocument();
		const json& run = payload.at("run");
		info.floor = run.at("progress").get<int>();
		info.currentHp = run.at("current_hp").get<int>();
		info.maxHp = run.at("max_hp").get<int>();
		info.money = run.at("money").get<int>();
		info.savedAt = payload.at("saved_at_utc").get<std::string>();
		info.valid = true;
	}
	catch (const std::exception& exception)
	{
		info.error = exception.what();
	}
	return info;
}

/// <summary>
/// 現在のランを再開先とともに検証して保存し、成否とメッセージを返す。
/// </summary>
bool GameSaveManager::Save(
	const GameRunSaveSnapshot& snapshot,
	SceneType resumeScene,
	bool debugMode,
	bool restActionUsed,
	std::string& message)
{
	if (debugMode) { message = "Debug battles do not overwrite run saves."; return false; }
	if (SceneToId(resumeScene) == "invalid")
	{
		message = UiText::SavingUnavailable;
		return false;
	}
	try
	{
		const json runMap = snapshot.progress.map.Save();
		ValidateUniqueInstances(snapshot.deck, AllowsLegacySmallDeck(runMap));
		json relics = json::array();
		for (const bool owned : snapshot.relics)
		{
			relics.push_back(owned);
		}
		const RunResultSnapshot& runStatistics = snapshot.statistics;
		json acquiredBalls = json::array();
		for (const std::string& ballId :
			runStatistics.acquiredBallIds)
		{
			acquiredBalls.push_back(ballId);
		}
		json ballUsage = json::object();
		for (const auto& [ballId, shotCount] :
			runStatistics.ballShotCounts)
		{
			ballUsage[ballId] = shotCount;
		}
		const PlayerDeckSnapshot& deck = snapshot.deck;
		const StageSelectorSnapshot& stageSelector = snapshot.stageSelector;
		const json payload = {
			{ "ball_catalog_version", kBallCatalogVersion },
			{ "relic_catalog_version", RelicSaveData::CurrentVersion },
			{ "run_map", runMap },
			{ "saved_at_utc", MakeUtcTimestamp() },
			{ "resume_scene", SceneToId(resumeScene) },
			{ "scene_state", {
				{ "rest_action_used", restActionUsed },
				{ "shop_ball_offers", snapshot.shopBallOffers },
				{ "shop_relic_offers", snapshot.shopRelicOffers },
				{ "run_event_actions", resumeScene == SceneType::Event ? snapshot.runEventActions : 0 },
				{ "run_event_id", resumeScene == SceneType::Event ? snapshot.runEventId : "" },
				{ "run_event_result", resumeScene == SceneType::Event ? SaveEventResult(snapshot.runEventResult) : json(nullptr) },
			} },
			{ "run", {
				{ "run_combat_mode", ToString(snapshot.runCombatMode) },
				{ "phase_progression_mode",
					ToString(snapshot.phaseProgressionMode) },
				{ "max_hp", snapshot.status.maxHp },
				{ "current_hp", snapshot.status.currentHp },
				{ "money", snapshot.status.money },
				{ "progress", snapshot.status.progress },
				{ "cleared_stage_count", snapshot.progress.clearedBattles },
				{ "phase_normal_battle_encounter_count",
					snapshot.progress.phaseNormalBattleEncounters },
				{ "area_progress", snapshot.progress.areaProgress },
				{ "ascension", snapshot.activeAscension },
				{ "run_phase", ToString(snapshot.progress.phase) },
				{ "selected_stage_id", snapshot.status.GetSelectedStageId() },
				{ "last_stage_id", snapshot.status.GetLastStageId() },
				{ "owned_relics", std::move(relics) },
			} },
			{ "random", {
				{ "run_seed", snapshot.runSeed },
				{ "stage_selection_seed", snapshot.stageSelectionSeed },
				{ "route_selection_seed", snapshot.routeSelectionSeed },
				{ "route_selection_counter", snapshot.routeSelectionCounter },
				{ "stage_selector_state", SerializeEngine(stageSelector.randomEngine) },
				{ "pocket_state", SerializeEngine(snapshot.pocketRandomEngine) },
				{ "relic_state", SerializeEngine(snapshot.relicRandomEngine) },
			} },
			{ "dynamic_balance", {
				{ "enabled", false },
				{ "level", 0 },
				{ "applied_enabled", false },
				{ "applied_level", 0 },
				{ "last_result", "not_evaluated" },
				{ "last_reason", "Dynamic difficulty was retired; fixed difficulty is active." },
			} },
			{ "run_statistics", {
				{ "reached_floor", runStatistics.reachedFloor },
				{ "area_progress", runStatistics.areaProgress },
				{ "total_battles", runStatistics.totalBattles },
				{ "midboss_challenges", runStatistics.midBossChallenges },
				{ "midboss_defeats", runStatistics.midBossDefeats },
				{ "final_boss_reached", runStatistics.finalBossReached },
				{ "final_boss_defeated", runStatistics.finalBossDefeated },
				{ "final_boss_id", runStatistics.finalBossId },
				{ "total_shots", runStatistics.totalShots },
				{ "total_damage", runStatistics.totalDamage },
				{ "current_turn_damage", runStatistics.currentTurnDamage },
				{ "maximum_turn_damage", runStatistics.maximumTurnDamage },
				{ "damage_taken", runStatistics.damageTaken },
				{ "active_frames", runStatistics.activeFrames },
				{ "acquired_ball_ids", std::move(acquiredBalls) },
				{ "ball_shot_counts", std::move(ballUsage) },
			} },
			{ "deck", {
				{ "draw_pile", BallListToJson(deck.drawPile) },
				{ "discard_pile", BallListToJson(deck.discardPile) },
				{ "offered_balls", BallListToJson(deck.offeredBalls) },
				{ "held_ball", deck.heldBall.has_value()
					? BallToJson(*deck.heldBall) : json(nullptr) },
				{ "current_ball", deck.currentBall.has_value()
					? BallToJson(*deck.currentBall) : json(nullptr) },
				{ "previous_held_offer_index", deck.previousHeldOfferIndex },
				{ "current_ball_used", deck.currentBallUsed },
				{ "healing_ball_used", deck.healingBallUsed },
				{ "next_instance_id", deck.nextInstanceId },
				{ "random_state", SerializeEngine(deck.randomEngine) },
			} },
		};
		const json document = {
			{ "schema_version", kSchemaVersion },
			{ "checksum", CalculateChecksum(payload) },
			{ "payload", payload },
		};

		std::filesystem::create_directories(kSavePath.parent_path());
		const std::filesystem::path temporaryPath = kSavePath.string() + ".tmp";
		{
			std::ofstream file(temporaryPath, std::ios::binary | std::ios::trunc);
			if (!file)
			{
				throw std::runtime_error(UiText::TemporarySaveFailed);
			}
			file << std::setw(2) << document << '\n';
			file.flush();
			if (!file)
			{
				throw std::runtime_error(UiText::SaveWriteFailed);
			}
		}
		if (!MoveFileExW(
			temporaryPath.c_str(),
			kSavePath.c_str(),
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			std::filesystem::remove(temporaryPath);
			throw std::runtime_error(UiText::SaveCommitFailed);
		}
		message = UiText::RunSaved;
		return true;
	}
	catch (const std::exception& exception)
	{
		message = std::string(UiText::SaveFailedPrefix) + exception.what();
		return false;
	}
}

/// <summary>
/// セーブを検証し、旧形式を必要に応じて変換してランのデータを復元する。
/// </summary>
bool GameSaveManager::Load(
	const GameRunLoadRules& rules,
	GameRunRestoreRequest& request,
	std::string& message)
{
	try
	{
		const json payload = ReadAndValidateDocument();
		const bool legacyBallCatalog =
			payload.value("ball_catalog_version", 1) < kBallCatalogVersion;
		SceneType resumeScene =
			SceneFromId(payload.at("resume_scene").get<std::string>());
		const json& run = payload.at("run");
		const RunCombatMode runCombatMode = RunCombatModeFromString(
			run.value("run_combat_mode", std::string("legacy")));
		const PhaseRunProgressionMode phaseProgressionMode =
			PhaseRunProgressionModeFromString(run.value(
				"phase_progression_mode",
				std::string("encounter")));
		const int activeAscension = std::clamp(run.value("ascension", 0), 0, ProgressionProfile::MaximumAscension);
		const json& random = payload.at("random");
		const json& deckJson = payload.at("deck");
		RunResultSnapshot restoredStatistics{};
		if (payload.contains("run_statistics"))
		{
			const json& statistics = payload.at("run_statistics");
			restoredStatistics.reachedFloor =
				statistics.value("reached_floor", 1);
			restoredStatistics.areaProgress =
				statistics.value("area_progress", 0);
			restoredStatistics.totalBattles =
				statistics.value("total_battles", 0);
			restoredStatistics.midBossChallenges =
				statistics.value("midboss_challenges", 0);
			restoredStatistics.midBossDefeats =
				statistics.value("midboss_defeats", 0);
			restoredStatistics.finalBossReached =
				statistics.value("final_boss_reached", false);
			restoredStatistics.finalBossDefeated =
				statistics.value("final_boss_defeated", false);
			restoredStatistics.finalBossId =
				statistics.value("final_boss_id", std::string());
			restoredStatistics.totalShots =
				statistics.value("total_shots", 0);
			restoredStatistics.totalDamage =
				statistics.value("total_damage", 0);
			restoredStatistics.currentTurnDamage =
				statistics.value("current_turn_damage", 0);
			restoredStatistics.maximumTurnDamage =
				statistics.value("maximum_turn_damage", 0);
			restoredStatistics.damageTaken =
				statistics.value("damage_taken", 0);
			restoredStatistics.activeFrames =
				statistics.value("active_frames", std::uint64_t{ 0 });
			if (statistics.contains("acquired_ball_ids"))
			{
				const json& acquired = statistics.at("acquired_ball_ids");
				if (!acquired.is_array() || acquired.size() > 200)
				{
					throw std::runtime_error(UiText::InvalidSaveData);
				}
				for (const json& value : acquired)
				{
					std::string ballId = value.get<std::string>();
					if (ballId.empty() || ballId.size() > 128)
					{
						throw std::runtime_error(UiText::InvalidSaveData);
					}
					if (ballId == "player_trace_driver")
					{
						ballId = "player_minion_finisher";
					}
					restoredStatistics.acquiredBallIds.push_back(ballId);
				}
			}
			if (statistics.contains("ball_shot_counts"))
			{
				const json& usage = statistics.at("ball_shot_counts");
				if (!usage.is_object() || usage.size() > 200)
				{
					throw std::runtime_error(UiText::InvalidSaveData);
				}
				for (const auto& [savedBallId, count] : usage.items())
				{
					const int shotCount = count.get<int>();
					if (savedBallId.empty() || savedBallId.size() > 128 ||
						shotCount < 0 || shotCount > 100000000)
					{
						throw std::runtime_error(UiText::InvalidSaveData);
					}
					const std::string ballId = savedBallId == "player_trace_driver"
						? "player_minion_finisher"
						: savedBallId;
					restoredStatistics.ballShotCounts[ballId] += shotCount;
				}
			}
			if (restoredStatistics.reachedFloor < 1 ||
				restoredStatistics.reachedFloor > 1000000 ||
				restoredStatistics.areaProgress < 0 ||
				restoredStatistics.areaProgress > 1000000 ||
				restoredStatistics.totalBattles < 0 ||
				restoredStatistics.midBossChallenges < 0 ||
				restoredStatistics.midBossDefeats < 0 ||
				restoredStatistics.midBossDefeats >
					restoredStatistics.midBossChallenges ||
				restoredStatistics.finalBossId.size() > 128 ||
				restoredStatistics.totalShots < 0 ||
				restoredStatistics.totalDamage < 0 ||
				restoredStatistics.currentTurnDamage < 0 ||
				restoredStatistics.maximumTurnDamage < 0 ||
				restoredStatistics.damageTaken < 0)
			{
				throw std::runtime_error(UiText::InvalidSaveData);
			}
		}

		PlayerRunStatus restoredStatus;
		restoredStatus.maxHp = run.at("max_hp").get<int>();
		restoredStatus.currentHp = run.at("current_hp").get<int>();
		restoredStatus.money = run.at("money").get<int>();
		restoredStatus.progress = run.at("progress").get<int>();
		restoredStatus.SetSelectedStageId(
			run.at("selected_stage_id").get<std::string>());
		restoredStatus.SetLastStageId(
			run.at("last_stage_id").get<std::string>());
		const int clearedStages = run.at("cleared_stage_count").get<int>();
		const int phaseNormalBattleEncounters = run.value(
			"phase_normal_battle_encounter_count",
			(std::max)(
				0,
				clearedStages - restoredStatistics.midBossDefeats));
		int areaProgress = run.value("area_progress", clearedStages);
		RunPhase runPhase = RunPhaseFromString(
			run.value("run_phase", std::string("normal_route")));
		if (clearedStages < 0 || clearedStages > 1000000 ||
			phaseNormalBattleEncounters < 0 ||
			phaseNormalBattleEncounters > 1000000 ||
			areaProgress < 0 || areaProgress > 1000000)
		{
			throw std::runtime_error(UiText::InvalidSaveData);
		}

		// 有限の終点を越えた旧来の通常ルートのセーブを、
		// 確実に配置されるボス準備用の休憩地点へ移行する。
		const bool migratedToBossPreparation =
			!rules.enduranceMode &&
			runPhase == RunPhase::NormalRoute &&
			areaProgress >= rules.normalRouteAreaGoal;
		if (migratedToBossPreparation)
		{
			areaProgress = rules.normalRouteAreaGoal;
			restoredStatus.progress = rules.normalRouteAreaGoal;
			restoredStatistics.areaProgress = rules.normalRouteAreaGoal;
			runPhase = RunPhase::BossPreparation;
			resumeScene = SceneType::RestSite;
		}

		const json& relicJson = run.at("owned_relics");
		const auto relicLayout = RelicSaveData::ResolveLayout(relicJson,
			payload.value("relic_catalog_version", RelicSaveData::Unversioned), true);
		const auto relics = RelicSaveData::ReadOwnedRelics(relicJson, relicLayout);

		PlayerDeckSnapshot restoredDeck;
		restoredDeck.drawPile = BallListFromJson(deckJson.at("draw_pile"));
		restoredDeck.discardPile = BallListFromJson(deckJson.at("discard_pile"));
		restoredDeck.offeredBalls = BallListFromJson(deckJson.at("offered_balls"));
		if (!deckJson.at("held_ball").is_null())
		{
			restoredDeck.heldBall = BallFromJson(deckJson.at("held_ball"));
		}
		if (!deckJson.at("current_ball").is_null())
		{
			restoredDeck.currentBall = BallFromJson(deckJson.at("current_ball"));
		}
		restoredDeck.previousHeldOfferIndex =
			deckJson.at("previous_held_offer_index").get<int>();
		restoredDeck.currentBallUsed =
			deckJson.at("current_ball_used").get<bool>();
		restoredDeck.healingBallUsed = deckJson.value("healing_ball_used", false);
		restoredDeck.nextInstanceId =
			deckJson.at("next_instance_id").get<std::uint64_t>();
		restoredDeck.randomEngine = DeserializeEngine<std::mt19937>(
			deckJson.at("random_state").get<std::string>());
		if (restoredDeck.previousHeldOfferIndex < -1 ||
			restoredDeck.previousHeldOfferIndex >=
				static_cast<int>(restoredDeck.offeredBalls.size()))
		{
			throw std::runtime_error(UiText::InvalidSaveData);
		}
		ValidateUniqueInstances(restoredDeck,
			payload.contains("run_map") && AllowsLegacySmallDeck(payload.at("run_map")));

		const std::uint32_t runSeed = random.at("run_seed").get<std::uint32_t>();
		const std::uint32_t stageSeed =
			random.at("stage_selection_seed").get<std::uint32_t>();
		const std::uint32_t routeSeed =
			random.at("route_selection_seed").get<std::uint32_t>();
		const std::uint32_t routeCounter =
			random.at("route_selection_counter").get<std::uint32_t>();
		const std::mt19937 stageEngine = DeserializeEngine<std::mt19937>(
			random.at("stage_selector_state").get<std::string>());
		const std::mt19937 pocketEngine = DeserializeEngine<std::mt19937>(
			random.at("pocket_state").get<std::string>());
		const bool hasRelicRandomState = random.contains("relic_state");
		const std::mt19937 relicEngine = hasRelicRandomState
			? DeserializeEngine<std::mt19937>(
				random.at("relic_state").get<std::string>())
			: std::mt19937(runSeed ^ 0xd3a2646cu);
		std::vector<int> shopBallOffers;
		std::vector<int> shopRelicOffers;
		int runEventActions = 0;
		std::string runEventId;
		RunEventResult runEventResult;
		bool needsLegacyEventId = resumeScene == SceneType::Event && !payload.contains("scene_state");
		if (payload.contains("scene_state"))
		{
			const json& sceneState = payload.at("scene_state");
			runEventActions = sceneState.value("run_event_actions", 0);
			runEventId = sceneState.value("run_event_id", std::string{});
			// 古いチェックポイントは研磨回数だけを保存していた。新たな候補群から
			// 抽選せず、その既存イベントを保持する。
			if (resumeScene == SceneType::Event && runEventId.empty())
			{
				if (runEventActions > 0) runEventId = "polishing_table";
				else if (!sceneState.contains("run_event_id"))
				{
					needsLegacyEventId = true;
				}
			}
			if ((!runEventId.empty() && FindRunEventDefinition(runEventId) == nullptr &&
				ParseTreasureRelic(runEventId, rules.relicCount) == InvalidTreasureRelic) ||
				(resumeScene != SceneType::Event && !runEventId.empty()))
				throw std::runtime_error(UiText::InvalidSaveData);
			if (sceneState.contains("run_event_result") && !sceneState.at("run_event_result").is_null())
			{
				const auto& saved = sceneState.at("run_event_result");
				runEventResult.pending = true;
				runEventResult.eventId = saved.at("event_id").get<std::string>();
				runEventResult.title = saved.at("title").get<std::string>();
				runEventResult.detail = saved.at("detail").get<std::string>();
				runEventResult.repeatable = saved.at("repeatable").get<bool>();
				runEventResult.startsBattle = saved.value("starts_battle", false);
				runEventResult.hpBefore = saved.at("hp_before").get<int>();
				runEventResult.hpAfter = saved.at("hp_after").get<int>();
				runEventResult.moneyBefore = saved.at("money_before").get<int>();
				runEventResult.moneyAfter = saved.at("money_after").get<int>();
				runEventResult.maxHpBefore = saved.value("max_hp_before", restoredStatus.maxHp);
				runEventResult.maxHpAfter = saved.value("max_hp_after", restoredStatus.maxHp);
				// 旧結果は最大HPの履歴を持たない。0も旧構造体の既定値として許容する。
				if (runEventResult.maxHpBefore == 0) runEventResult.maxHpBefore = restoredStatus.maxHp;
				if (runEventResult.maxHpAfter == 0) runEventResult.maxHpAfter = restoredStatus.maxHp;
				if (saved.contains("acquisition") && !ReadBallAcquisitionResult(saved.at("acquisition"), runEventResult.acquisition))
					throw std::runtime_error(UiText::InvalidSaveData);
				if (resumeScene != SceneType::Event || runEventId.empty() || runEventResult.eventId != runEventId ||
					runEventResult.title.empty() || runEventResult.title.size() > 512 || runEventResult.detail.size() > 16384 ||
					runEventResult.hpBefore <= 0 || runEventResult.hpBefore > (runEventId == "blood_pact" ? 100000 : restoredStatus.maxHp) ||
					runEventResult.hpAfter != restoredStatus.currentHp || runEventResult.moneyBefore < 0 ||
					runEventResult.moneyAfter != restoredStatus.money ||
					runEventResult.maxHpBefore < 1 || runEventResult.maxHpBefore > 100000 ||
					runEventResult.maxHpAfter != restoredStatus.maxHp ||
					(runEventResult.repeatable && runEventId != "polishing_table") ||
					(runEventResult.startsBattle && runEventId != "forest_rest"))
					throw std::runtime_error(UiText::InvalidSaveData);
			}
			if (runEventActions < 0 || runEventActions > 1000000 ||
				(runEventId == "crumbling_bridge" && runEventActions > 4095) ||
				(resumeScene != SceneType::Event && runEventActions != 0))
			{
				throw std::runtime_error(UiText::InvalidSaveData);
			}
			shopBallOffers = sceneState.value(
				"shop_ball_offers", std::vector<int>{});
			if (legacyBallCatalog)
			{
				for (int& ballIndex : shopBallOffers)
				{
					ballIndex = MigrateLegacyCatalogIndex(ballIndex);
				}
			}
			for (int ballIndex : shopBallOffers)
			{
				// -1 は売り切れた球の提示位置を保持する。
				if (ballIndex < -1 || ballIndex >= rules.ballCatalogCount)
				{
					throw std::runtime_error(UiText::InvalidSaveData);
				}
			}
			const auto savedRelicOffers = sceneState.value(
				"shop_relic_offers", std::vector<int>{});
			for (int index : savedRelicOffers)
			{
				if (index < 0) throw std::runtime_error(UiText::InvalidSaveData);
				const int relicIndex = RelicSaveData::ResolveIndex(index, relicLayout);
				if (relicIndex < 0) continue;
				if (relicIndex >= rules.relicCount ||
					relicIndex == static_cast<int>(RelicType::PortableGrindstone) || (relicLayout != RelicSaveData::Layout::Current &&
					relicIndex >= (relicLayout == RelicSaveData::Layout::BeforeGrindstone
						? static_cast<int>(RelicType::PortableGrindstone) : RelicSaveData::PreviousCount)))
				{
					throw std::runtime_error(UiText::InvalidSaveData);
				}
				shopRelicOffers.push_back(relicIndex);
			}
		}

		RunMap restoredMap;
		if (payload.contains("run_map"))
		{
			restoredMap = RunMap::Restore(payload.at("run_map"));
		}
		else
		{
			if (resumeScene == SceneType::Event)
			{
				throw std::runtime_error(UiText::InvalidSaveData);
			}
			// 過去の選択は不明なので、表示するマップをこのチェックポイントから始める。
			restoredMap.Generate(
				routeSeed,
				areaProgress,
				(std::max)(0, rules.normalRouteAreaGoal - areaProgress),
				2);
			if (runPhase == RunPhase::BossPreparation || runPhase == RunPhase::FinalBossReady || runPhase == RunPhase::FinalBoss)
			{
				restoredMap.Choose(0);
				if (runPhase != RunPhase::BossPreparation) restoredMap.CompleteActive();
				if (runPhase == RunPhase::FinalBoss) restoredMap.Choose(1);
			}
			else if (resumeScene != SceneType::Select)
			{
				restoredMap.MigrateEntry(resumeScene == SceneType::Shop ? StageRouteType::Shop :
					resumeScene == SceneType::RestSite ? StageRouteType::RestSite : StageRouteType::NormalBattle);
			}
		}
		const RunMapNode* activeMapNode = restoredMap.Node(restoredMap.Active());
		bool mapSceneValid = false;
		if (runPhase == RunPhase::NormalRoute)
		{
			mapSceneValid = resumeScene == SceneType::Select ? activeMapNode == nullptr && !restoredMap.Available().empty() :
				activeMapNode != nullptr && (
					(resumeScene == SceneType::Shop && activeMapNode->type == StageRouteType::Shop) ||
					(resumeScene == SceneType::RestSite && activeMapNode->type == StageRouteType::RestSite) ||
					(resumeScene == SceneType::Event && (
						(activeMapNode->type == StageRouteType::Event && !restoredMap.ActiveEventBattle() && !restoredMap.ActiveForestBattle() &&
							ParseTreasureRelic(runEventId, rules.relicCount) == InvalidTreasureRelic) ||
						(activeMapNode->type == StageRouteType::Treasure &&
							ParseTreasureRelic(runEventId, rules.relicCount) != InvalidTreasureRelic))) ||
					(resumeScene == SceneType::Battle && (activeMapNode->type == StageRouteType::NormalBattle ||
						activeMapNode->type == StageRouteType::MidBoss || restoredMap.ActiveEventBattle() || restoredMap.ActiveForestBattle())));
		}
		else if (runPhase == RunPhase::BossPreparation)
			mapSceneValid = resumeScene == SceneType::RestSite && activeMapNode && activeMapNode->type == StageRouteType::BossPreparation;
		else if (runPhase == RunPhase::FinalBossReady)
		{
			const std::vector<int> available = restoredMap.Available();
			const RunMapNode* next = available.size() == 1 ? restoredMap.Node(available.front()) : nullptr;
			mapSceneValid = resumeScene == SceneType::Select && !activeMapNode &&
				next && next->type == StageRouteType::FinalBoss;
		}
		else if (runPhase == RunPhase::FinalBoss)
			mapSceneValid = resumeScene == SceneType::Battle && activeMapNode && activeMapNode->type == StageRouteType::FinalBoss;
		if (restoredMap.CompletedAreas() != areaProgress || !mapSceneValid)
			throw std::runtime_error(UiText::InvalidSaveData);
		const int treasure = ParseTreasureRelic(runEventId, rules.relicCount);
		if (treasure >= 0 && (treasure == static_cast<int>(RelicType::PortableGrindstone) ||
			relics[treasure] != runEventResult.pending))
			throw std::runtime_error(UiText::InvalidSaveData);
		if (restoredMap.EventSelectionChoice() >= 0)
		{
			const bool forge = runEventId == "ultimate_forge";
			if (resumeScene != SceneType::Event || runEventResult.pending ||
				(!forge && runEventId != "blood_pact") ||
				(!forge && restoredMap.EventSelectionChoice() != 0) ||
				(forge && restoredMap.EventSelectedInstances().size() > 2))
				throw std::runtime_error(UiText::InvalidSaveData);
			const char* material = restoredMap.EventSelectionChoice() == 0 ? "player_standard" : "player_guard";
			for (auto id : restoredMap.EventSelectedInstances())
			{
				const auto isTarget = [&](const PlayerBallData& ball)
				{
					return ball.instanceId == id && (!forge || ball.definitionId == material);
				};
				const auto hasTarget = [&](const auto& cards)
				{
					return std::any_of(cards.begin(), cards.end(), isTarget);
				};
				if (!hasTarget(restoredDeck.drawPile) && !hasTarget(restoredDeck.discardPile) &&
					!hasTarget(restoredDeck.offeredBalls) &&
					(!restoredDeck.currentBall || !isTarget(*restoredDeck.currentBall)))
					throw std::runtime_error(UiText::InvalidSaveData);
			}
		}
		if (needsLegacyEventId)
		{
			std::seed_seq eventSeed{restoredMap.Seed(), static_cast<unsigned>(activeMapNode->id), 17u};
			std::mt19937 eventRandom(eventSeed);
			runEventId = RunEventDefinitions()[eventRandom() % 6u].id; // 旧形式の固定候補数
		}
		const auto& fixedDraw = restoredMap.EventDraw();
		if (!fixedDraw.eventId.empty())
		{
			if (fixedDraw.eventId != runEventId || fixedDraw.actions != runEventActions)
				throw std::runtime_error(UiText::InvalidSaveData);
			if (!runEventResult.pending)
				for (auto id : fixedDraw.targets)
				{
					if (id == 0 && fixedDraw.eventId == "kind_spirit") continue;
					const auto hasTarget = [id](const auto& cards) {
						return std::any_of(cards.begin(), cards.end(), [id](const auto& ball) { return ball.instanceId == id; });
					};
					if (!hasTarget(restoredDeck.drawPile) && !hasTarget(restoredDeck.discardPile) && !hasTarget(restoredDeck.offeredBalls) &&
						(!restoredDeck.currentBall || restoredDeck.currentBall->instanceId != id))
						throw std::runtime_error(UiText::InvalidSaveData);
				}
		}

		request = {};
		request.snapshot.runCombatMode = runCombatMode;
		request.snapshot.phaseProgressionMode = phaseProgressionMode;
		request.snapshot.status = std::move(restoredStatus);
		request.snapshot.progress = {
			std::move(restoredMap),
			clearedStages,
			areaProgress,
			runPhase,
			phaseNormalBattleEncounters,
		};
		request.snapshot.relics = relics;
		request.snapshot.deck = std::move(restoredDeck);
		request.snapshot.stageSelector = { stageEngine };
		request.snapshot.shopBallOffers = std::move(shopBallOffers);
		request.snapshot.shopRelicOffers = std::move(shopRelicOffers);
		request.snapshot.runEventActions = runEventActions;
		request.snapshot.runEventId = std::move(runEventId);
		request.snapshot.runEventResult = std::move(runEventResult);
		request.snapshot.statistics = std::move(restoredStatistics);
		request.snapshot.activeAscension = activeAscension;
		request.snapshot.runSeed = runSeed;
		request.snapshot.stageSelectionSeed = stageSeed;
		request.snapshot.routeSelectionSeed = routeSeed;
		request.snapshot.routeSelectionCounter = routeCounter;
		request.snapshot.pocketRandomEngine = pocketEngine;
		request.snapshot.relicRandomEngine = relicEngine;
		request.resumeScene = resumeScene;
		request.migratedToBossPreparation = migratedToBossPreparation;
		request.hasRelicRandomState = hasRelicRandomState;
		request.restActionUsed =
			!migratedToBossPreparation &&
			resumeScene == SceneType::RestSite &&
			payload.at("scene_state").at("rest_action_used").get<bool>();
		message = UiText::RunLoaded;
		return true;
	}
	catch (const std::exception& exception)
	{
		message = std::string(UiText::LoadFailedPrefix) + exception.what();
		return false;
	}
}

/// <summary>
/// ランのセーブファイルを削除し、失敗時には理由を出力する。
/// </summary>
bool GameSaveManager::Remove(std::string* error)
{
	std::error_code code;
	std::filesystem::remove(kSavePath, code);
	if (code)
	{
		if (error != nullptr)
		{
			*error = code.message();
		}
		return false;
	}
	return true;
}
