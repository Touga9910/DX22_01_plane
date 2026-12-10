#pragma once

#include "PlayerBallData.h"
#include "BallAcquisitionResult.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct RunEventDefinition
{
	const char* id;
	const char* title;
	bool oncePerRun = false;
};

inline const std::array<RunEventDefinition, 14>& RunEventDefinitions()
{
	static const std::array<RunEventDefinition, 14> events{{
		{ "polishing_table", reinterpret_cast<const char*>(u8"熱を帯びる研磨台") },
		{ "water_station", reinterpret_cast<const char*>(u8"道端の給水所") },
		{ "lost_ball_locker", reinterpret_cast<const char*>(u8"忘れ物ロッカー") },
		{ "ball_recycler", reinterpret_cast<const char*>(u8"古球回収所") },
		{ "trade_workshop", reinterpret_cast<const char*>(u8"下取り工房") },
		{ "pendulum_safe", reinterpret_cast<const char*>(u8"振り子金庫") },
		{ "twin_altar", reinterpret_cast<const char*>(u8"双子の祭壇"), true },
		{ "crumbling_bridge", reinterpret_cast<const char*>(u8"崩れかけの橋"), true },
		{ "kind_spirit", reinterpret_cast<const char*>(u8"親切な精霊"), true },
		{ "life_spring", reinterpret_cast<const char*>(u8"生命の泉"), true },
		{ "blood_pact", reinterpret_cast<const char*>(u8"血の契約"), true },
		{ "forest_rest", reinterpret_cast<const char*>(u8"森の休息地") },
		{ "four_crests", reinterpret_cast<const char*>(u8"四つの紋章"), true },
		{ "ultimate_forge", reinterpret_cast<const char*>(u8"極致の鍛造炉"), true },
	}};
	return events;
}

inline const RunEventDefinition* FindRunEventDefinition(std::string_view id)
{
	for (const auto& event : RunEventDefinitions())
	{
		if (id == event.id) return &event;
	}
	return nullptr;
}

inline constexpr int NoTreasureRelic = -1;
inline constexpr int InvalidTreasureRelic = -2;

inline int ParseTreasureRelic(std::string_view id, int relicCount)
{
    constexpr std::string_view prefix = "treasure/";
    if (!id.starts_with(prefix)) return InvalidTreasureRelic;
    id.remove_prefix(prefix.size());
    int index = InvalidTreasureRelic;
    const auto [end, error] = std::from_chars(id.data(), id.data() + id.size(), index);
    return error == std::errc{} && end == id.data() + id.size() && index >= -1 && index < relicCount
        ? index : InvalidTreasureRelic;
}

struct RunEventTarget
{
	int index = -1;
	std::string label;
	std::string detail;
	std::uint64_t instanceId = 0;
};

// 実効果を独立したラン状態へ試した結果。未確定の抽選は結果範囲だけを公開する。
struct RunEventPreview
{
	bool available = false;
	bool uncertain = false;
	int hpBefore = 0;
	int hpAfter = 0;
	int maxHpBefore = 0;
	int maxHpAfter = 0;
	int moneyBefore = 0;
	std::optional<int> moneyAfter;
	int moneyAfterMin = 0;
	int moneyAfterMax = 0;
	int deckCountBefore = 0;
	int deckCountAfter = 0;
	int outputCount = 0;
	std::optional<PlayerBallData> outputBall;
	BallAcquisitionResult acquisition;
};

struct RunEventChoice
{
	std::string label;
	std::string detail;
	bool enabled = false;
	std::vector<RunEventTarget> targets;
	bool requiresConfirmation = false;
	std::string effectId;
	int hpCost = 0;
	int moneyCost = 0;
	int amount = 0;
	int catalogIndex = -1;
	int requiredTargets = 0;
	std::optional<PlayerBallData> ballPreview;
	std::string disabledReason;
	int gambleSuccessPercent = 0;
	int gambleSuccessMoney = 0;
	std::optional<RunEventPreview> preview;
};

// プレイヤーが確認するまで保持する。この値を保存することで、チェックポイントの
// 読み込み後に、適用済みの選択が再度適用されることを防ぐ。
struct RunEventResult
{
	bool pending = false;
	bool repeatable = false;
	std::string eventId;
	std::string title;
	std::string detail;
	int hpBefore = 0;
	int hpAfter = 0;
	int moneyBefore = 0;
	int moneyAfter = 0;
	bool startsBattle = false;
	int maxHpBefore = 0;
	int maxHpAfter = 0;
	BallAcquisitionResult acquisition;
};

struct RunEventViewSnapshot
{
	std::string title;
	int hp = 0;
	int maxHp = 0;
	int money = 0;
	std::vector<RunEventChoice> choices;
	std::string eventId;
	RunEventResult result;
	std::vector<RunEventTarget> deck;
    int treasureRelicIndex = InvalidTreasureRelic;
    int selectionChoice = -1;
    std::vector<std::uint64_t> selectedInstances;
};
