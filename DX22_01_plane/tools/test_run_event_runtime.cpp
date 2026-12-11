#include "RunEventRuntime.h"
#include "PlayerBallText.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "RunController.h"
#include "RunMap.h"
#include "RunProgressController.h"
#include "RunEventMcpJson.h"
#include "BallStatusJson.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>
#include <sstream>
#include <chrono>

namespace
{
bool VerifyRestHealRounding()
{
	struct Case { int maxHp; float ratio; int expected; };
	const Case cases[] = {
		{50, .30f, 15}, {100, .30f, 30}, {51, .30f, 16},
		{50, .25f, 13}, {100, .33f, 33}, {100, .10f, 10},
		{50, .31f, 16}, {50, .30001f, 16},
		{50, std::nextafter(.30f, 1.0f), 16},
		{100, std::nextafter(.30f, 1.0f), 31},
		{50, 0.0f, 1}, {50, .0001f, 1}, {1, .30f, 1}, {50, 1.0f, 50},
	};
	RunController run;
	for (const auto& value : cases)
	{
		run.Status().maxHp = value.maxHp;
		run.Status().currentHp = 0;
		run.RestHealRatio() = value.ratio;
		const int actual = run.GetRestHealAmount();
		if (actual != value.expected || !run.RestHeal() ||
			run.Status().currentHp != (std::min)(value.maxHp, value.expected))
		{
			std::cerr << "Rest heal mismatch: maxHP=" << value.maxHp
				<< " ratio=" << value.ratio << " expected=" << value.expected
				<< " actual=" << actual << '\n';
			return false;
		}
	}
	run.Status().maxHp = 50;
	run.Status().currentHp = 29;
	run.RestHealRatio() = .30f;
	if (run.GetRestHealPercent() != 30 || !run.RestHeal() || run.Status().currentHp != 44)
		return false;
	run.Status().currentHp = 49;
	if (!run.RestHeal() || run.Status().currentHp != 50 || run.CanRestHeal() || run.RestHeal())
		return false;
	std::cout << "Rest healing: integer boundaries, ceil, one-ULP-above boundary, minimum and full-HP cap passed\n";
	return true;
}

PlayerBallData Ball(const char* id)
{
	PlayerBallData ball;
	ball.definitionId = id;
	ball.status.attack = 1;
	ball.upgradeTable[0].attack = 2;
	ball.upgradeTable[1].attack = 3;
	return ball;
}

void Configure(RunController& run, int count = 5)
{
	const auto basic = Ball("player_standard");
	run.Deck().SetDefaultDeck(std::vector<PlayerBallData>(count, basic));
	run.Deck().SetCatalog({ basic, Ball("player_pierce") });
	run.Deck().Seed(100);
	run.Deck().ResetToDefault();
	run.Status().maxHp = 40;
	run.Status().currentHp = 40;
	run.Status().money = 100;
}

int FindEffect(const RunEvents::Offer& offer, const char* effect)
{
	for (int i = 0; i < static_cast<int>(offer.options.size()); ++i)
		if (offer.options[i].choice.effectId == effect && offer.options[i].choice.enabled) return i;
	return -1;
}

void CheckExpandedEvents()
{
	RunMap map;
	map.Generate(407, 0, 15, 6);
	RunMapNode node;
	node.floor = 3;
	RunController run;
	Configure(run, 6);
	run.Deck().SetEventDefinitions({Ball("player_healing"), Ball("player_vampire"),
		Ball("player_ultimate_standard"), Ball("player_ultimate_guard"), Ball("player_heavy"),
		Ball("player_cushion_charge"), Ball("player_pierce"), Ball("player_anchor")});
	assert(RunEventDefinitions().size() == 14);
	RunEventResult result;
	RunEvents::Application applied;
	int actions = 0;
	auto build = [&](const char* id) {
		return RunEvents::Build(map, node, run.Status(), run.Deck(), actions, id,
			run.HasRelic(RelicType::PortableGrindstone));
	};
	auto apply = [&](const char* id, int choice, int target = -1, std::span<const std::uint64_t> ids = {}) {
		result = {};
		return RunEvents::Apply(map, node, id, run, actions, result, choice, target, applied, ids);
	};
	auto altar = build("twin_altar");
	assert(altar.options.size() == 3);
	assert(run.UpgradeBall(0));
	assert(apply("twin_altar", 0, 0));
	assert(run.Deck().LastAcquiredBall()->upgradeLevel == 1);
	assert(run.Deck().LastAcquiredBall()->instanceId != run.Deck().GetRewardTarget(0)->instanceId);
	assert(!result.repeatable);

	const auto grindstone = FindEffect(build("polishing_table"), "grant_relic");
	assert(grindstone >= 0 && apply("polishing_table", grindstone));
	const int hp = run.Status().currentHp;
	assert(apply("four_crests", 0));
	assert(run.Status().currentHp == hp - 2 && run.Deck().LastAcquiredBall()->upgradeLevel == 1);
	assert(applied.autoUpgradeHpCost == 2);
	assert(FindEffect(build("polishing_table"), "grant_relic") == -1);
	assert(run.BuyShopBall(1, 1));
	assert(run.Deck().LastAcquiredBall()->upgradeLevel == 1);

	const int sale = FindEffect(build("trade_workshop"), "sell");
	const auto saleOffer = build("trade_workshop");
	assert(sale >= 0 && saleOffer.options[sale].choice.targets.size() == 1);
	const int saleTarget = saleOffer.options[sale].choice.targets.front().index;
	assert(!apply("trade_workshop", sale, (saleTarget + 1) % run.Deck().GetRewardTargetCount()));
	const int money = run.Status().money;
	const int price = 10 + run.Deck().GetRewardTarget(saleTarget)->upgradeLevel * 3;
	assert(apply("trade_workshop", sale, saleTarget));
	assert(run.Status().money == money + price);

	std::vector<std::uint64_t> bridgeTargets;
	const int depth = run.Deck().GetRewardTargetCount();
	run.Status().maxHp = run.Status().currentHp = 100;
	for (int i = 0; i <= depth; ++i)
	{
		const auto bridge = build("crumbling_bridge");
		assert(bridge.options.size() == 2);
		const auto id = bridge.options[0].choice.targets.front().instanceId;
		if (i < depth) assert(std::find(bridgeTargets.begin(), bridgeTargets.end(), id) == bridgeTargets.end());
		else assert(bridgeTargets.back() != id);
		bridgeTargets.push_back(id);
		if (i < depth) assert(apply("crumbling_bridge", 1) && !result.pending);
	}

	actions = 0;
	auto forge = build("ultimate_forge");
	assert(forge.options[0].choice.requiredTargets == 2);
	const auto& materials = forge.options[0].choice.targets;
	assert(materials.size() >= 2);
	const std::array forgeIds{materials[0].instanceId, materials[1].instanceId};
	const std::array invalidIds{materials[0].instanceId, materials[0].instanceId};
	const int beforeForge = run.Deck().GetRewardTargetCount();
	assert(!apply("ultimate_forge", 0, -1, invalidIds));
	assert(run.Deck().GetRewardTargetCount() == beforeForge);
	const int forgeHp = run.Status().currentHp;
	assert(apply("ultimate_forge", 0, -1, forgeIds));
	assert(run.Deck().GetRewardTargetCount() == beforeForge - 1 && run.Status().currentHp == forgeHp);
	assert(applied.transformedInstances.size() == 2);
	for (const auto& transformed : applied.transformedInstances)
		assert(transformed.definitionId == "player_ultimate_standard" && transformed.resultInstanceId > 0);

	const auto pact = build("blood_pact");
	std::vector<std::uint64_t> pactIds;
	for (int i = 0; i < 5; ++i) pactIds.push_back(pact.options[0].choice.targets[i].instanceId);
	run.Status().maxHp = 101;
	run.Status().currentHp = 78;
	const int beforePact = run.Deck().GetRewardTargetCount();
	const int pactMoney = run.Status().money;
	const auto beforeSelection = run.Deck().CaptureSnapshot();
	assert(run.Progress().ToggleEventTarget(0, pactIds.front(), 5));
	run.Progress().ClearEventSelection();
	assert(run.Status().currentHp == 78 && run.Status().maxHp == 101 && run.Status().money == pactMoney);
	assert(run.Deck().CaptureSnapshot().nextInstanceId == beforeSelection.nextInstanceId);
	assert(!apply("blood_pact", 0, -1, std::span<const std::uint64_t>(pactIds.data(), 4)));
	assert(run.Status().currentHp == 78 && run.Status().maxHp == 101 && run.Status().money == pactMoney);
	assert(apply("blood_pact", 0, -1, pactIds));
	assert(run.Status().maxHp == 50 && run.Status().currentHp == 50);
	assert(result.maxHpBefore == 101 && result.maxHpAfter == 50 && applied.transformedInstances.size() == 5);
	for (int i = 0; i < 5; ++i)
		assert(applied.transformedInstances[i].instanceId == pactIds[i] &&
			applied.transformedInstances[i].definitionId == "player_vampire" && applied.transformedInstances[i].resultInstanceId > 0);
	assert(run.Deck().GetRewardTargetCount() == beforePact);
	for (int i = 0; i < 5; ++i)
	{
		const auto* ball = run.Deck().GetRewardTarget(i);
		assert(ball->definitionId == "player_vampire" && ball->upgradeLevel == 0);
	}
	assert(apply("life_spring", 1));
	assert(run.Deck().LastAcquiredBall()->definitionId == "player_healing");
	assert(run.Deck().LastAcquiredBall()->upgradeLevel == 1);
	assert(!build("life_spring").options[1].choice.enabled);
	assert(apply("forest_rest", 0));
	assert(result.startsBattle && run.Status().currentHp == run.Status().maxHp);

	PlayerDeck healing;
	const auto sample = Ball("player_healing");
	healing.SetDefaultDeck({sample, Ball("player_standard")});
	healing.SetCatalog({sample, Ball("player_standard")});
	assert(healing.GetCatalogCount() == 1);
	healing.ResetToDefault();
	assert(healing.PrepareOffer(2));
	int selected = healing.GetOffer(0)->definitionId == "player_healing" ? 0 : 1;
	assert(healing.SelectOffer(selected) && !healing.HealingBallUsed());
	healing.MarkCurrentUsed();
	assert(healing.DiscardCurrentIfUsed());
	assert(healing.PrepareOffer(2) && healing.GetOfferCount() == 1);
	auto saved = healing.CaptureSnapshot();
	assert(healing.RestoreSnapshot(std::move(saved)) && healing.HealingBallUsed());
	healing.Reset();
	assert(!healing.HealingBallUsed() && healing.PrepareOffer(2) && healing.GetOfferCount() == 2);
	assert(EventBallCollisionHealing("player_healing", 4, 2, false) == 2);
	assert(EventBallCollisionHealing("player_vampire", 4, 2, true) == 2);
	assert(EventBallCollisionHealing("player_vampire", 4, 2, false) == 0);
}

nlohmann::json PreviewBallJson(const PlayerBallData& ball, int index)
{
	return {{"index", index}, {"definition_id", ball.definitionId}, {"instance_id", ball.instanceId},
		{"upgrade_level", ball.upgradeLevel}, {"status", WritePlayerBallStatus(ball.status)}};
}

nlohmann::json FreezeEventState(const RunController& run)
{
	const auto deck = run.Deck().CaptureSnapshot();
	auto balls = nlohmann::json::array();
	for (const auto* pile : {&deck.drawPile, &deck.discardPile, &deck.offeredBalls})
	{
		auto pileJson = nlohmann::json::array();
		for (const auto& ball : *pile) pileJson.push_back(PreviewBallJson(ball, -1));
		balls.push_back(std::move(pileJson));
	}
	std::ostringstream deckRandom, relicRandom;
	deckRandom << deck.randomEngine;
	relicRandom << run.RelicRandomEngine();
	return {{"hp", run.Status().currentHp}, {"max_hp", run.Status().maxHp}, {"money", run.Status().money},
		{"deck", balls}, {"current", deck.currentBall ? PreviewBallJson(*deck.currentBall, -1) : nlohmann::json(nullptr)},
		{"next_instance", deck.nextInstanceId}, {"deck_random", deckRandom.str()}, {"relic_random", relicRandom.str()},
		{"relics", run.Relics()}, {"map", run.Progress().GetMap().Save()},
		{"encounters", run.Progress().GetPhaseNormalBattleEncounterCount()},
		{"shop_balls", run.ShopBallOffers()}, {"shop_relics", run.ShopRelicOffers()},
		{"acquisition", WriteBallAcquisitionResult(run.LastBallAcquisition())},
		{"healing_used", deck.healingBallUsed}, {"current_used", deck.currentBallUsed}};
}

RunEventViewSnapshot PreviewView(const RunController& run, const RunMap& map,
	const RunMapNode& node, const char* id, int selection = -1, std::vector<std::uint64_t> selected = {})
{
	auto offer = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, id, run.HasRelic(RelicType::PortableGrindstone));
	RunEventViewSnapshot view{offer.title, run.Status().currentHp, run.Status().maxHp, run.Status().money, {}, offer.id};
	view.selectionChoice = selection;
	view.selectedInstances = std::move(selected);
	for (int index = 0; index < static_cast<int>(offer.options.size()); ++index)
	{
		auto& choice = offer.options[index].choice;
		choice.preview = RunEvents::Preview(map, node, run, 0, id, index,
			index == selection ? std::span<const std::uint64_t>(view.selectedInstances) : std::span<const std::uint64_t>{});
		view.choices.push_back(std::move(choice));
	}
	return view;
}

nlohmann::json PreviewJson(const RunEventViewSnapshot& view, const RunController& run)
{
	return RunEventMcpJson::Write(view,
		[&](int index) { return run.Deck().GetRewardTarget(index); },
		[&](int index) { return run.Deck().GetCatalogBall(index); },
		[](const PlayerBallData& ball, int index) { return PreviewBallJson(ball, index); });
}

void CheckImmediateRemovalContract()
{
	struct Case { const char* eventId; int choiceIndex; int hpCost; int moneyCost; };
	for (const auto& test : {Case{"crumbling_bridge", 0, 0, 0}, {"kind_spirit", 0, 0, 0},
		{"ball_recycler", 0, 0, 10}, {"ball_recycler", 1, 7, 0}})
	{
		RunController run;
		Configure(run, 6);
		RunProgressState progress;
		progress.map.Generate(771, 3, 12, 6);
		run.Progress().Restore(std::move(progress));
		const auto node = *run.Progress().GetMap().Node(0);
		RunEvents::PrepareTargets(run, node, 0, test.eventId);
		const auto fixedIds = run.Progress().GetMap().EventDraw().targets;
		// The saved individual remains the target even when its deck position changes.
		auto reordered = run.Deck().CaptureSnapshot();
		std::reverse(reordered.drawPile.begin(), reordered.drawPile.end());
		assert(run.Deck().RestoreSnapshot(std::move(reordered)));
		const auto& map = run.Progress().GetMap();
		const auto before = FreezeEventState(run);
		const auto offer = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, test.eventId);
		const auto& option = offer.options[test.choiceIndex];
		assert(option.effect == RunEvents::Effect::Remove && option.choice.enabled &&
			!option.choice.requiresConfirmation && option.choice.requiredTargets == 0);
		const auto target = option.choice.targets.back();
		if (!fixedIds.empty()) assert(target.instanceId == fixedIds.front());
		const auto preview = RunEvents::Preview(map, node, run, 0, test.eventId, test.choiceIndex);
		assert(preview.available && preview.deckCountAfter == 5 &&
			preview.hpAfter == 40 - test.hpCost && preview.moneyAfter == 100 - test.moneyCost);
		assert(FreezeEventState(run) == before);

		int actions = 0;
		RunEventResult result;
		RunEvents::Application application;
		assert(!RunEvents::Apply(map, node, test.eventId, run, actions, result, test.choiceIndex, -1, application));
		assert(FreezeEventState(run) == before);
		assert(RunEvents::Apply(map, node, test.eventId, run, actions, result,
			test.choiceIndex, target.index, application));
		assert(result.pending && !result.repeatable && application.targetInstanceId == target.instanceId);
		assert(run.Status().currentHp == 40 - test.hpCost && run.Status().maxHp == 40 &&
			run.Status().money == 100 - test.moneyCost && run.Deck().GetRewardTargetCount() == 5);
		assert(result.hpBefore == 40 && result.hpAfter == 40 - test.hpCost &&
			result.moneyBefore == 100 && result.moneyAfter == 100 - test.moneyCost);
		const auto remaining = RunEvents::CaptureDeck(run.Deck());
		assert(std::none_of(remaining.begin(), remaining.end(), [&](const auto& ball) {
			return ball.instanceId == target.instanceId;
		}));
		assert(run.Deck().CaptureSnapshot().nextInstanceId == before["next_instance"].get<std::uint64_t>() &&
			map.Save() == before["map"]);
		const auto applied = FreezeEventState(run);
		assert(!RunEvents::Apply(map, node, test.eventId, run, actions, result,
			test.choiceIndex, target.index, application));
		assert(FreezeEventState(run) == applied);
		// Even a stale second press after clearing the result cannot reduce the deck below five.
		result = {};
		assert(FindEffect(RunEvents::Build(map, node, run.Status(), run.Deck(), actions, test.eventId), "remove") < 0);
		assert(!RunEvents::Apply(map, node, test.eventId, run, actions, result,
			test.choiceIndex, target.index, application));
		assert(FreezeEventState(run) == applied);
	}

	RunController run;
	Configure(run, 6);
	run.Deck().SetEventDefinitions({Ball("player_vampire"), Ball("player_ultimate_standard"), Ball("player_ultimate_guard")});
	RunProgressState progress;
	progress.map.Generate(771, 3, 12, 6);
	run.Progress().Restore(std::move(progress));
	auto node = *run.Progress().GetMap().Node(0);
	node.floor = 3;
	const auto workshop = RunEvents::Build(run.Progress().GetMap(), node, run.Status(), run.Deck(), 0, "trade_workshop");
	for (const char* effect : {"trade", "sell"})
	{
		const int index = FindEffect(workshop, effect);
		assert(index >= 0 && workshop.options[index].choice.requiresConfirmation);
	}
	// Material selection remains a pure staged operation until the separate final confirmation.
	for (const char* eventId : {"blood_pact", "ultimate_forge"})
	{
		const auto before = FreezeEventState(run);
		const auto offer = RunEvents::Build(run.Progress().GetMap(), node, run.Status(), run.Deck(), 0, eventId);
		const auto& choice = offer.options.front().choice;
		assert(choice.requiredTargets == (std::string_view(eventId) == "blood_pact" ? 5 : 2));
		for (int index = 0; index < choice.requiredTargets; ++index)
		{
			assert(run.Progress().ToggleEventTarget(0, choice.targets[index].instanceId, choice.requiredTargets));
			auto staged = FreezeEventState(run);
			staged["map"] = before["map"];
			assert(staged == before);
		}
		run.Progress().ClearEventSelection();
		assert(FreezeEventState(run) == before);
	}
}

void CheckMcpEventPreviews()
{
	RunMap map;
	map.Generate(313, 3, 12, 6);
	const auto node = *map.Node(0);
	RunController run;
	Configure(run, 8);
	run.Status().maxHp = 51;
	run.Status().currentHp = 47;
	run.Deck().SetEventDefinitions({Ball("player_healing"), Ball("player_vampire"),
		Ball("player_ultimate_standard"), Ball("player_ultimate_guard"), Ball("player_heavy"),
		Ball("player_cushion_charge"), Ball("player_pierce"), Ball("player_anchor")});
	run.Progress().Restore({map});
	run.ShopBallOffers() = {0, 1};
	run.ShopRelicOffers() = {1, 2};
	assert(run.GrantRelic(static_cast<int>(RelicType::PortableGrindstone)));
	const auto before = FreezeEventState(run);
	{
		auto isolated = run.CloneForEventPreview();
		isolated->Status().currentHp = 1;
		isolated->Deck().Seed(999);
		assert(isolated->Deck().RemoveRewardTarget(0));
		isolated->Relics()[0] = !isolated->Relics()[0];
		(void)isolated->RelicRandomEngine()();
		isolated->ShopBallOffers().clear();
		isolated->Progress().RecordEvent("blood_pact");
		assert(FreezeEventState(run) == before);
	}
	int checked = 0;
	const auto started = std::chrono::steady_clock::now();
	for (const auto& event : RunEventDefinitions())
	{
		const auto offer = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, event.id, true);
		for (int choiceIndex = 0; choiceIndex < static_cast<int>(offer.options.size()); ++choiceIndex)
		{
			const auto& choice = offer.options[choiceIndex].choice;
			const auto preview = RunEvents::Preview(map, node, run, 0, event.id, choiceIndex);
			assert(FreezeEventState(run) == before);
			if (!choice.enabled) { assert(!preview.available); continue; }
			assert(preview.available);
			auto actual = run.CloneForEventPreview();
			std::vector<std::uint64_t> selected;
			for (int index = 0; index < choice.requiredTargets; ++index) selected.push_back(choice.targets[index].instanceId);
			int actions = 0;
			RunEventResult result;
			RunEvents::Application applied;
			const int target = choice.requiredTargets > 0 || choice.targets.empty() ? -1 : choice.targets.front().index;
			assert(RunEvents::Apply(map, node, event.id, *actual, actions, result, choiceIndex, target, applied, selected));
			assert(preview.hpBefore == result.hpBefore && preview.hpAfter == result.hpAfter);
			assert(preview.maxHpBefore == result.maxHpBefore && preview.maxHpAfter == result.maxHpAfter);
			assert(preview.deckCountAfter == actual->Deck().GetRewardTargetCount());
			if (choice.effectId == "gamble")
			{
				assert(preview.uncertain && !preview.moneyAfter.has_value());
				assert(preview.moneyAfterMin == 95 && preview.moneyAfterMax == 115);
				assert(result.moneyAfter >= preview.moneyAfterMin && result.moneyAfter <= preview.moneyAfterMax);
			}
			else assert(preview.moneyAfter == result.moneyAfter && !preview.uncertain);
			assert(preview.acquisition.autoUpgradeTriggered == result.acquisition.autoUpgradeTriggered);
			assert(preview.acquisition.hpCost == result.acquisition.hpCost);
			assert(preview.acquisition.upgradeLevelAfter == result.acquisition.upgradeLevelAfter);
			assert(preview.acquisition.instanceId == 0);
			if (choice.effectId == "reroll") assert(!preview.outputBall && preview.outputCount == 0);
			++checked;
		}
	}
	assert(checked >= 30 && FreezeEventState(run) == before);
	const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
	std::cout << "Event previews: " << checked << " choices, actual effect agreement and state isolation, " << elapsed << "ms\n";

	const auto blood = PreviewView(run, map, node, "blood_pact");
	const auto data = PreviewJson(blood, run);
	assert(data["phase"] == "choices");
	const auto& comparison = data["choices"][0]["comparison"];
	assert(comparison["preview_available"] == true && comparison["can_confirm"] == false);
	assert(comparison["resources"]["max_hp_after"] == 25 && comparison["resources"]["hp_after"] == 25);
	assert(comparison["resources"]["deck_count_after"] == 8 && comparison["output_count"] == 5);
	assert(comparison["preview_acquisition"]["auto_upgrade_triggered"] == false);
	assert(data["choices"][0]["output_ball"]["definition_id"] == "player_vampire");
	const auto duplicateId = run.Deck().GetRewardTarget(0)->instanceId;
	assert(!RunEvents::Preview(map, node, run, 0, "blood_pact", 0, std::vector<std::uint64_t>{duplicateId, duplicateId}).available);
	std::vector<std::uint64_t> ids;
	for (int index = 0; index < 5; ++index) ids.push_back(run.Deck().GetRewardTarget(index)->instanceId);
	const auto partial = PreviewView(run, map, node, "blood_pact", 0, {ids[0]});
	const auto ready = PreviewView(run, map, node, "blood_pact", 0, ids);
	assert(std::string(RunEventMcpJson::Phase(partial)) == "selecting");
	assert(std::string(RunEventMcpJson::Phase(ready)) == "ready_to_confirm");
	const auto readyJson = PreviewJson(ready, run);
	assert(readyJson["selection"]["can_confirm"] == true && readyJson["selection"]["can_cancel"] == true);
	assert(readyJson["choices"][0]["comparison"]["materials"].size() == 5);
	assert(readyJson["choices"][0]["targets"][0]["ball"]["instance_id"] == ids[0]);
	assert(readyJson["choices"][0]["targets"][0]["selected"] == true);
	assert(std::string(RunEventMcpJson::ActionStatus(blood, partial, 0, 0)) == "target_selected");
	assert(std::string(RunEventMcpJson::ActionStatus(partial, blood, 0, 0)) == "target_deselected");
	assert(std::string(RunEventMcpJson::ActionStatus(ready, blood, 0, -2)) == "selection_cancelled");
	auto resultView = ready;
	resultView.result.pending = true;
	assert(std::string(RunEventMcpJson::ActionStatus(ready, resultView, 0, -1)) == "effect_applied");
	assert(std::string(RunEventMcpJson::Phase(resultView)) == "result");
	assert(!RunEventMcpJson::CanChoose(resultView));

	const auto locker = PreviewJson(PreviewView(run, map, node, "lost_ball_locker"), run);
	assert(locker["choices"][0]["ball_preview"].is_null()); // 旧項目の意味は変更しない。
	assert(locker["choices"][0]["output_ball"]["upgrade_level"] == 1);
	assert(locker["choices"][0]["comparison"]["preview_acquisition"]["hp_cost"] == 2);
	assert(locker["choices"][0]["comparison"]["output_target_dependent"] == false);
	{
		auto varied = run.CloneForEventPreview();
		assert(varied->UpgradeBall(1) && varied->UpgradeBall(1));
		const auto variedBefore = FreezeEventState(*varied);
		const auto altar = PreviewJson(PreviewView(*varied, map, node, "twin_altar"), *varied);
		const auto& duplicate = altar["choices"][0];
		assert(duplicate["effect_id"] == "duplicate" && duplicate["output_ball"].is_null());
		assert(duplicate["comparison"]["output_ball"].is_null());
		assert(duplicate["comparison"]["output_target_dependent"] == true);
		assert(duplicate["comparison"]["output_count"] == 1);
		assert(duplicate["comparison"]["resources"]["deck_count_after"] == 9);
		assert(duplicate["targets"][0]["ball"]["upgrade_level"] == 0);
		assert(duplicate["targets"][1]["ball"]["upgrade_level"] == 2);
		assert(altar["choices"][1]["comparison"]["output_target_dependent"] == true);
		assert(altar["choices"][1]["output_ball"].is_null());
		const auto spirit = PreviewJson(PreviewView(*varied, map, node, "kind_spirit"), *varied);
		const auto& fixedDuplicate = spirit["choices"][2];
		assert(fixedDuplicate["effect_id"] == "duplicate" && fixedDuplicate["targets"].size() == 1);
		assert(fixedDuplicate["comparison"]["output_target_dependent"] == false);
		assert(fixedDuplicate["output_ball"]["upgrade_level"] == 2);
		assert(fixedDuplicate["output_ball"]["definition_id"] == fixedDuplicate["targets"][0]["ball"]["definition_id"]);
		assert(fixedDuplicate["comparison"]["output_count"] == 1);
		assert(FreezeEventState(*varied) == variedBefore);
	}
	const auto safe = PreviewJson(PreviewView(run, map, node, "pendulum_safe"), run);
	assert(safe["choices"][1]["gamble"]["success_percent"] == 40);
	assert(safe["choices"][1]["gamble"]["money_on_success"] == 20);
	assert(safe["choices"][1]["comparison"]["resources"]["money_after"].is_null());
	assert(FreezeEventState(run) == before);
	const auto previewStarted = std::chrono::steady_clock::now();
	for (int repeat = 0; repeat < 100; ++repeat) (void)PreviewView(run, map, node, "blood_pact");
	std::cout << "MCP preview snapshot average: " <<
		std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - previewStarted).count() / 100.0 << "ms\n";

	for (int hp : {1, 2, 3})
	{
		run.Status().currentHp = hp;
		const auto spring = PreviewView(run, map, node, "life_spring");
		const auto& acquired = *spring.choices[1].preview;
		assert(acquired.available && acquired.acquisition.autoUpgradeTriggered == (hp == 3));
		assert(acquired.hpAfter == (hp == 3 ? 1 : hp));
		assert(acquired.outputBall->upgradeLevel == (hp == 3 ? 1 : 0));
	}
	Configure(run, 5);
	const auto blocked = PreviewView(run, map, node, "crumbling_bridge");
	const auto blockedJson = PreviewJson(blocked, run);
	assert(!RunEventMcpJson::CanChoose(blocked));
	assert(blockedJson["choices"][0]["comparison"]["preview_available"] == false);
	assert(blockedJson["choices"][0]["comparison"]["resources"].is_null());
	assert(!blockedJson["choices"][0]["disabled_reason"].get<std::string>().empty());
}

void CheckUnavailableBridge()
{
	RunMap map;
	map.Generate(812, 3, 12, 6);
	const auto node = *map.Node(0);
	RunController run;
	for (int count : {1, 4, 5})
	{
		Configure(run, count);
		const auto before = run.Deck().CaptureSnapshot();
		const auto beforeTargets = RunEvents::CaptureDeck(run.Deck());
		const auto beforeMap = map.Save();
		const auto blocked = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, "crumbling_bridge");
		assert(blocked.options.size() == 1);
		const auto& choice = blocked.options.front().choice;
		assert(!choice.enabled && choice.targets.empty());
		assert(choice.detail.find(PlayerBallText::Utf8(u8"6個以上")) != std::string::npos);
		assert(std::none_of(blocked.options.begin(), blocked.options.end(), [](const auto& option) {
			return option.effect == RunEvents::Effect::Leave || option.effect == RunEvents::Effect::Reroll;
		}));
		RunEventResult result;
		RunEvents::Application application;
		int actions = 0;
		for (int target : {-1, 0, 999})
			assert(!RunEvents::Apply(map, node, "crumbling_bridge", run, actions, result, 0, target, application));
		assert(!result.pending && actions == 0);
		assert(run.Status().currentHp == 40 && run.Status().maxHp == 40 && run.Status().money == 100);
		assert(run.Deck().GetRewardTargetCount() == count && map.Save() == beforeMap);
		const auto after = run.Deck().CaptureSnapshot();
		assert(after.nextInstanceId == before.nextInstanceId && after.randomEngine == before.randomEngine);
		for (int i = 0; i < count; ++i)
		{
			const auto* ball = run.Deck().GetRewardTarget(i);
			assert(ball->instanceId == beforeTargets[i].instanceId &&
				ball->definitionId == before.drawPile[i].definitionId &&
				ball->upgradeLevel == before.drawPile[i].upgradeLevel);
		}
		for (unsigned seed = 0; seed < 100; ++seed)
		{
			RunMap sample;
			sample.Generate(seed, 3, 12, 6);
			assert(RunEvents::SelectEventId(sample, *sample.Node(0), run.Status(), run.Deck()) != "crumbling_bridge");
		}
	}
	Configure(run, 6);
	const auto valid = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, "crumbling_bridge");
	assert(valid.options.size() == 2);
	assert(valid.options[0].effect == RunEvents::Effect::Remove && valid.options[0].choice.enabled &&
		valid.options[0].choice.targets.size() == 1);
	assert(valid.options[1].effect == RunEvents::Effect::Reroll && valid.options[1].choice.enabled &&
		valid.options[1].hpCost == 3);
}

void CheckFixedEventTargets()
{
	for (const char* eventId : {"trade_workshop", "kind_spirit", "crumbling_bridge"})
	{
		RunController run;
		Configure(run, 8);
		run.Status().maxHp = run.Status().currentHp = 1000;
		RunProgressState progress;
		progress.map.Generate(771, 3, 12, 5);
		assert(progress.map.SetDebugEventEntry() && progress.map.Choose(0));
		progress.areaProgress = 3;
		run.Progress().Restore(std::move(progress));
		const auto node = *run.Progress().GetMap().Node(0);
		int actions = 0;
		RunEvents::PrepareTargets(run, node, actions, eventId);
		const auto originalTargets = run.Progress().GetMap().EventDraw().targets;
		assert(originalTargets.size() == (std::string_view(eventId) == "kind_spirit" ? 3 : 1));
		auto deck = run.Deck().CaptureSnapshot();
		std::reverse(deck.drawPile.begin(), deck.drawPile.end());
		assert(run.Deck().RestoreSnapshot(std::move(deck)));
		auto reload = run.Progress().Capture();
		reload.map = RunMap::Restore(reload.map.Save());
		run.Progress().Restore(std::move(reload));
		RunEvents::PrepareTargets(run, node, actions, eventId);
		assert(run.Progress().GetMap().EventDraw().targets == originalTargets);
		const auto offer = RunEvents::Build(run.Progress().GetMap(), node, run.Status(), run.Deck(), actions, eventId);
		std::vector<std::uint64_t> actual;
		for (const auto& option : offer.options)
			if (!option.choice.targets.empty() && (std::string_view(eventId) != "trade_workshop" || option.effect == RunEvents::Effect::Sell))
				actual.push_back(option.choice.targets.front().instanceId);
		assert(actual == originalTargets);
		if (std::string_view(eventId) != "crumbling_bridge") continue;
		std::vector<std::uint64_t> seen;
		for (int step = 0; step <= 9; ++step)
		{
			const auto& map = run.Progress().GetMap();
			const auto current = RunEvents::Build(map, node, run.Status(), run.Deck(), actions, eventId);
			const auto id = current.options[0].choice.targets.front().instanceId;
			if (step < 8) assert(std::find(seen.begin(), seen.end(), id) == seen.end());
			if (!seen.empty()) assert(seen.back() != id);
			seen.push_back(id);
			RunEventResult result;
			RunEvents::Application application;
			assert(RunEvents::Apply(map, node, eventId, run, actions, result, 1, -1, application));
			auto saved = run.Progress().Capture();
			saved.map = RunMap::Restore(saved.map.Save());
			run.Progress().Restore(std::move(saved));
			assert(run.Progress().GetMap().EventDraw().history.size() == static_cast<std::size_t>(actions + 1));
		}
	}
	// 追加項目がない旧マップも生成結果と経路を維持して新しいイベントを抽選できる。
	bool expanded = false;
	RunController run;
	Configure(run, 8);
	for (unsigned seed = 0; seed < 100; ++seed)
	{
		RunMap map;
		map.Generate(seed, 3, 12, 5);
		const auto snapshot = map.Snapshot().at("nodes");
		const auto id = RunEvents::SelectEventId(map, *map.Node(0), run.Status(), run.Deck());
		expanded |= FindRunEventDefinition(id)->oncePerRun || id == "forest_rest";
		assert(map.Snapshot().at("nodes") == snapshot && map.Version() == 5);
	}
	assert(expanded);
	// デバッグで鍛造炉を直接指定した場合も、利用不能の理由を提示する。
	Configure(run, 5);
	run.Deck().SetEventDefinitions({Ball("player_ultimate_standard"), Ball("player_ultimate_guard")});
	RunMap forgeMap;
	forgeMap.Generate(912, 3, 12, 5);
	auto forgeNode = *forgeMap.Node(0);
	const auto blockedForge = RunEvents::Build(forgeMap, forgeNode, run.Status(), run.Deck(), 0, "ultimate_forge");
	assert(blockedForge.options.size() == 3);
	assert(blockedForge.options[0].choice.targets.size() >= 2 && !blockedForge.options[0].choice.enabled);
	assert(blockedForge.options[0].choice.detail.find(PlayerBallText::Utf8(u8"最低5個")) != std::string::npos);
	assert(!blockedForge.options[1].choice.enabled &&
		blockedForge.options[1].choice.detail.find(PlayerBallText::Utf8(u8"素材球が2個")) != std::string::npos);
	RunEventResult blockedResult;
	RunEvents::Application blockedApplication;
	int blockedActions = 0;
	const auto& material = blockedForge.options[0].choice.targets;
	const std::array materialIds{material[0].instanceId, material[1].instanceId};
	assert(!RunEvents::Apply(forgeMap, forgeNode, "ultimate_forge", run, blockedActions,
		blockedResult, 0, -1, blockedApplication, materialIds));
	assert(run.Deck().GetRewardTargetCount() == 5 && run.Status().currentHp == 40 && run.Status().money == 100);
	Configure(run, 6);
	forgeNode.floor = 1;
	const auto earlyForge = RunEvents::Build(forgeMap, forgeNode, run.Status(), run.Deck(), 0, "ultimate_forge");
	assert(!earlyForge.options[0].choice.enabled &&
		earlyForge.options[0].choice.detail.find(PlayerBallText::Utf8(u8"エリア3以降")) != std::string::npos);
	// 精霊は用途ごとに強化段階を優先し、治癒球を複製しない。
	Configure(run, 8);
	auto spiritDeck = run.Deck().CaptureSnapshot();
	spiritDeck.drawPile[0].upgradeLevel = 2;
	spiritDeck.drawPile[1].upgradeLevel = 1;
	spiritDeck.drawPile[7].definitionId = "player_healing";
	spiritDeck.drawPile[7].upgradeLevel = 2;
	assert(run.Deck().RestoreSnapshot(std::move(spiritDeck)));
	RunMap spiritMap;
	spiritMap.Generate(333, 3, 12, 5);
	const auto spirit = RunEvents::Build(spiritMap, *spiritMap.Node(0), run.Status(), run.Deck(), 0, "kind_spirit");
	assert(run.Deck().GetRewardTarget(spirit.options[0].choice.targets.front().index)->upgradeLevel == 0);
	assert(run.Deck().GetRewardTarget(spirit.options[1].choice.targets.front().index)->upgradeLevel == 1);
	const auto* duplicate = run.Deck().GetRewardTarget(spirit.options[2].choice.targets.front().index);
	assert(duplicate->upgradeLevel == 2 && duplicate->definitionId != "player_healing");
}

constexpr int ShopBallCost = 20;

void ConfigureShop(RunController& run)
{
	Configure(run);
	run.Deck().SetCatalog({
		Ball("player_standard"), Ball("player_heavy"), Ball("player_pierce"),
		Ball("player_bounce"), Ball("player_anchor")
	});
	run.ShopBallOffers() = {0, 1, 2};
}

void CheckRejectedShopPurchase(RunController& run, int offerIndex, int expectedCatalogIndex = -1)
{
	const auto offers = run.ShopBallOffers();
	const auto rng = run.Deck().RandomEngine();
	const int money = run.Status().money;
	const int deckCount = run.Deck().GetRewardTargetCount();
	assert(!run.BuyShopBallOffer(offerIndex, ShopBallCost, expectedCatalogIndex));
	assert(run.ShopBallOffers() == offers && run.Deck().RandomEngine() == rng);
	assert(run.Status().money == money && run.Deck().GetRewardTargetCount() == deckCount);
}

void CheckShopStock()
{
	RunController shop;
	ConfigureShop(shop);
	CheckRejectedShopPurchase(shop, -1);
	CheckRejectedShopPurchase(shop, 3);
	CheckRejectedShopPurchase(shop, 1, 2);
	shop.ShopBallOffers()[0] = shop.Deck().GetCatalogCount();
	CheckRejectedShopPurchase(shop, 0);
	shop.ShopBallOffers()[0] = 0;
	shop.Status().money = ShopBallCost - 1;
	CheckRejectedShopPurchase(shop, 1, 1);
	shop.Status().money = ShopBallCost * 3;
	const auto startingRng = shop.Deck().RandomEngine();
	assert(shop.BuyShopBallOffer(1, ShopBallCost, 1));
	assert((shop.ShopBallOffers() == std::vector<int>{0, -1, 2}));
	assert(shop.Deck().RandomEngine() == startingRng);
	assert(shop.Status().money == ShopBallCost * 2 && shop.Deck().GetRewardTargetCount() == 6);
	assert(shop.Deck().GetRewardTarget(5)->definitionId == "player_heavy");
	CheckRejectedShopPurchase(shop, 1);
	assert(shop.BuyShopBallOffer(2, ShopBallCost));
	assert((shop.ShopBallOffers() == std::vector<int>{0, -1, -1}));
	assert(shop.Deck().GetRewardTarget(6)->definitionId == "player_pierce");

	const auto checkMerchant = []
	{
		RunController merchant;
		ConfigureShop(merchant);
		assert(merchant.GrantRelic(static_cast<int>(RelicType::BallMerchant)));
		merchant.Status().money = ShopBallCost * 2;
		assert(merchant.BuyShopBallOffer(1, ShopBallCost, 1));
		const int replacement = merchant.ShopBallOffers()[1];
		assert(replacement == 3 || replacement == 4);
		assert((merchant.ShopBallOffers() == std::vector<int>{0, replacement, 2}));
		assert(merchant.Status().money == ShopBallCost &&
			merchant.Deck().GetRewardTargetCount() == 6);
		CheckRejectedShopPurchase(merchant, 1, 1);
		assert(merchant.BuyShopBallOffer(1, ShopBallCost, replacement));
		const int secondReplacement = merchant.ShopBallOffers()[1];
		assert(secondReplacement >= 0 && secondReplacement < merchant.Deck().GetCatalogCount());
		assert(secondReplacement != 0 && secondReplacement != 2 && secondReplacement != replacement);
		assert((merchant.ShopBallOffers() == std::vector<int>{0, secondReplacement, 2}));
		assert(merchant.Status().money == 0 && merchant.Deck().GetRewardTargetCount() == 7);
		assert(merchant.Deck().GetRewardTarget(6)->definitionId ==
			merchant.Deck().GetCatalogBall(replacement)->definitionId);
		CheckRejectedShopPurchase(merchant, 1, secondReplacement);
		return std::pair{replacement, secondReplacement};
	};
	const auto merchantOffers = checkMerchant();
	assert(checkMerchant() == merchantOffers);

	RunController fullStock;
	ConfigureShop(fullStock);
	assert(fullStock.GrantRelic(static_cast<int>(RelicType::BallMerchant)));
	fullStock.ShopBallOffers() = {0, 1, 2, 3, 4};
	assert(fullStock.BuyShopBallOffer(1, ShopBallCost, 1));
	assert((fullStock.ShopBallOffers() == std::vector<int>{0, -1, 2, 3, 4}));
	assert(fullStock.Status().money == 100 - ShopBallCost &&
		fullStock.Deck().GetRewardTargetCount() == 6);
}
}

int main()
{
	CheckExpandedEvents();
	CheckImmediateRemovalContract();
	CheckMcpEventPreviews();
	CheckUnavailableBridge();
	CheckFixedEventTargets();
	if (!VerifyRestHealRounding()) return 1;
	RunMap map;
	map.Generate(1125);
	assert(map.SetDebugEventEntry());
	const auto& node = *map.Node(0);
	RunController run;
	Configure(run);
	// 報酬は永続化の上限でも保存でき、呼び出し側が大きな非負の
	// 報酬値を指定しても、オーバーフローしてはならない.
	run.Status().money = PlayerRunStatus::MaximumMoney;
	run.AddMoney(20);
	assert(run.Status().money == PlayerRunStatus::MaximumMoney);
	run.Status().money = 100;
	run.AddMoney((std::numeric_limits<int>::max)());
	assert(run.Status().money == PlayerRunStatus::MaximumMoney);
	run.AddMoney(-10);
	assert(run.Status().money == PlayerRunStatus::MaximumMoney);
	run.Status().money = 100;
	run.AddMoney(25);
	assert(run.Status().money == 125);
	run.Status().money = 100;
	RunEventResult result;
	RunEvents::Application applied;
	int actions = 0;

	// 結果は永続的な確認の境界となる。再試行では支払いやデッキの変更を.
	// 行わず、次の研磨には増加後のHPコストを使用する.
	assert(RunEvents::Apply(map, node, "polishing_table", run, actions, result, 0, 0, applied));
	assert(actions == 1 && run.Status().currentHp == 35 && result.pending && result.repeatable);
	assert(run.Deck().GetRewardTarget(0)->upgradeLevel == 1);
	assert(result.hpBefore == 40 && result.hpAfter == 35 && result.moneyAfter == 100);
	assert(!RunEvents::Apply(map, node, "polishing_table", run, actions, result, 0, 0, applied));
	assert(run.Status().currentHp == 35 && actions == 1);
	result = {};
	assert(RunEvents::Apply(map, node, "polishing_table", run, actions, result, 0, 0, applied));
	assert(actions == 2 && run.Status().currentHp == 27 && run.Deck().GetRewardTarget(0)->upgradeLevel == 2);
	result = {};
	assert(!RunEvents::Apply(map, node, "polishing_table", run, actions, result, 0, 0, applied));
	assert(run.Status().currentHp == 27 && actions == 2 && !result.pending);

	// 資源不足や古い対象は、支払い前に拒否する.
	Configure(run);
	actions = 0;
	run.Status().currentHp = 5;
	assert(!RunEvents::Apply(map, node, "polishing_table", run, actions, result, 0, 0, applied));
	assert(run.Status().currentHp == 5 && run.Deck().GetRewardTarget(0)->upgradeLevel == 0);
	run.Status().currentHp = 20;
	run.Status().money = 7;
	assert(!RunEvents::Apply(map, node, "water_station", run, actions, result, 0, -1, applied));
	assert(run.Status().currentHp == 20 && run.Status().money == 7);
	run.Status().money = 8;
	assert(!RunEvents::Apply(map, node, "water_station", run, actions, result, 0, 999, applied));
	assert(run.Status().currentHp == 20 && run.Status().money == 8);
	assert(RunEvents::Apply(map, node, "water_station", run, actions, result, 0, -1, applied));
	assert(run.Status().currentHp == 30 && run.Status().money == 0 && !result.repeatable);
	result = {};
	assert(!RunEvents::Apply(map, node, "ball_recycler", run, actions, result, 0, 0, applied));
	assert(run.Deck().GetRewardTargetCount() == 5);

	// 同じ基本球同士の交換は除外する。有意義な置き換えには、.
	// 比較と、以前の強化を失う警告を含める.
	Configure(run);
	auto trade = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, "trade_workshop");
	RunMap tradeMap;
	int standardOffer = 0, pierceOffer = 0;
	unsigned tradeSeed = 0;
	do {
		tradeMap.Generate(tradeSeed++);
		trade = RunEvents::Build(tradeMap, node, run.Status(), run.Deck(), 0, "trade_workshop");
	} while (trade.options[0].choice.catalogIndex != 0);
	assert(!trade.options[standardOffer].choice.enabled && trade.options[standardOffer].choice.targets.empty());
	assert(trade.options[pierceOffer].choice.requiresConfirmation);
	assert(!RunEvents::Apply(tradeMap, node, "trade_workshop", run, actions, result, standardOffer, 0, applied));
	assert(run.Status().money == 100);
	assert(run.UpgradeBall(0));
	trade = RunEvents::Build(tradeMap, node, run.Status(), run.Deck(), 0, "trade_workshop");
	assert(trade.options[standardOffer].choice.targets.size() == 1);
	assert(trade.options[standardOffer].choice.targets[0].detail.find(PlayerBallText::Utf8(u8"強化は引き継がれません")) != std::string::npos);
	do {
		tradeMap.Generate(tradeSeed++);
		trade = RunEvents::Build(tradeMap, node, run.Status(), run.Deck(), 0, "trade_workshop");
	} while (trade.options[0].choice.catalogIndex != 1);
	assert(trade.options[pierceOffer].choice.requiresConfirmation);
	assert(RunEvents::Apply(tradeMap, node, "trade_workshop", run, actions, result, pierceOffer, 0, applied));
	assert(run.Deck().GetRewardTargetCount() == 5 && run.Status().money == 95);
	assert(run.Deck().GetRewardTarget(0)->definitionId == "player_pierce" && run.Deck().GetRewardTarget(0)->upgradeLevel == 0);
	assert(result.detail.find("+1") != std::string::npos && result.detail.find("+0") != std::string::npos);
	result = {};

	Configure(run, 6);
	assert(RunEvents::Apply(map, node, "ball_recycler", run, actions, result, 0, 0, applied));
	assert(run.Deck().GetRewardTargetCount() == 5 && run.Status().money == 90);
	result = {};
	const auto locker = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, "lost_ball_locker");
	assert(RunEvents::Apply(map, node, "lost_ball_locker", run, actions, result, 0, -1, applied));
	assert(run.Deck().GetRewardTargetCount() == 6 && run.Status().money == 78 && !applied.acquiredBallId.empty());
	result = {};

	// 決定的な受け入れ判定で利用不能な通常イベントを飛ばし、通常の6種類が
	// 全て利用不能な場合だけ、一度限りの回復を提供する.
	Configure(run);
	run.Status().currentHp = 5;
	run.Status().money = 0;
	const auto selected = RunEvents::SelectEventId(map, node, run.Status(), run.Deck());
	assert(selected == "water_station");
	assert(RunEvents::SelectEventId(map, node, run.Status(), run.Deck()) == selected);
	const auto emergency = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, selected);
	const int heal = FindEffect(emergency, "heal");
	assert(heal >= 0 && emergency.options[heal].choice.moneyCost == 0);
	assert(RunEvents::Apply(map, node, selected, run, actions, result, heal, -1, applied));
	assert(run.Status().currentHp == 8 && result.pending && !result.repeatable);
	assert(!RunEvents::Apply(map, node, selected, run, actions, result, heal, -1, applied));
	result = {};
	Configure(run);
	run.Status().maxHp = run.Status().currentHp = 3;
	run.Status().money = 0;
	const auto fullEmergencyId = RunEvents::SelectEventId(map, node, run.Status(), run.Deck());
	const auto fullEmergency = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, fullEmergencyId);
	const int help = FindEffect(fullEmergency, "money");
	assert(help >= 0 && fullEmergency.options[help].choice.hpCost == 0 && fullEmergency.options[help].choice.amount == 3);
	assert(RunEvents::Apply(map, node, fullEmergencyId, run, actions, result, help, -1, applied));
	assert(run.Status().currentHp == 3 && run.Status().money == 3 && !result.repeatable);
	result = {};
	Configure(run);
	run.Status().currentHp = run.Status().maxHp;
	run.Status().money = 0;
	const auto usableId = RunEvents::SelectEventId(map, node, run.Status(), run.Deck());
	const auto usable = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, usableId);
	assert(std::any_of(usable.options.begin(), usable.options.end(), [](const auto& o)
		{ return o.choice.enabled && o.effect != RunEvents::Effect::Leave; }));

	// どちらのランダム結果も明示し、再構築後に同じseedを繰り返しても、.
	// 支払い済みの賭けを別の抽選に変えられない.
	bool sawWin = false, sawLoss = false;
	for (unsigned seed = 1; seed <= 50; ++seed)
	{
		RunMap sample;
		sample.Generate(seed);
		Configure(run);
		result = {};
		assert(RunEvents::Apply(sample, node, "pendulum_safe", run, actions, result, 1, -1, applied));
		const int award = applied.moneyAward;
		sawWin |= award == 20;
		sawLoss |= award == 0;
		assert(result.moneyBefore == 100 && result.moneyAfter == 95 + award && !result.title.empty());
		Configure(run);
		result = {};
		assert(RunEvents::Apply(sample, node, "pendulum_safe", run, actions, result, 1, -1, applied));
		assert(applied.moneyAward == award);
	}
	assert(sawWin && sawLoss);
	result = {};
	const auto safe = RunEvents::Build(map, node, run.Status(), run.Deck(), 0, "pendulum_safe");
	assert(RunEvents::Apply(map, node, "pendulum_safe", run, actions, result,
		static_cast<int>(safe.options.size()) - 1, -1, applied));
	assert(result.pending && !result.repeatable && result.hpBefore == result.hpAfter && result.moneyBefore == result.moneyAfter);
	CheckShopStock();
	std::cout << "PASS: run events and shop stock, including seeded Ball Merchant replacements\n";
}
