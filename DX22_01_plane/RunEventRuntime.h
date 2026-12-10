#pragma once

#include "RunEventView.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <span>
#include <vector>

class PlayerDeck;
class RunController;
class RunMap;
struct RunMapNode;
struct PlayerRunStatus;

// UI、MCP、テストで、提示内容の検証と効果の実行を共用する。
namespace RunEvents
{
enum class Effect { Leave, Upgrade, Heal, Acquire, Remove, Trade, Money, Gamble,
	Duplicate, Sell, Reroll, MaxHp, AcquireDefinition, GrantGrindstone, ForestBattle, BloodPact, Forge };

struct Option
{
	RunEventChoice choice;
	Effect effect = Effect::Leave;
	int hpCost = 0;
	int moneyCost = 0;
	int amount = 0;
	std::string definitionId;
};

struct Offer
{
	std::string id;
	std::string title;
	std::vector<Option> options;
};

struct Application
{
	struct TransformedBall
	{
		std::uint64_t instanceId = 0;
		std::string definitionId;
		int upgradeLevel = 0;
		std::uint64_t resultInstanceId = 0;
	};
	std::uint64_t targetInstanceId = 0;
	std::string acquiredBallId;
	std::string effectId;
	int moneyAward = 0;
	int autoUpgradeHpCost = 0;
	std::vector<TransformedBall> transformedInstances;
};

void PrepareTargets(RunController& run, const RunMapNode& node, int actions, std::string_view eventId);

std::string SelectEventId(const RunMap& map, const RunMapNode& node,
	const PlayerRunStatus& status, const PlayerDeck& deck, bool hasGrindstone = false);
Offer Build(const RunMap& map, const RunMapNode& node,
	const PlayerRunStatus& status, const PlayerDeck& deck, int polishActions,
	std::string_view eventId, bool hasGrindstone = false);
std::vector<RunEventTarget> CaptureDeck(const PlayerDeck& deck);
RunEventPreview Preview(const RunMap& map, const RunMapNode& node,
	const RunController& run, int polishActions, std::string_view eventId,
	int choiceIndex, std::span<const std::uint64_t> selected = {});
bool Apply(const RunMap& map, const RunMapNode& node, std::string_view eventId,
	RunController& run, int& polishActions, RunEventResult& result,
	int choiceIndex, int targetIndex, Application& application, std::span<const std::uint64_t> selected = {});
}
