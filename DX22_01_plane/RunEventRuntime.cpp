#include "RunEventRuntime.h"
#include "PlayerBallText.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "RunController.h"
#include "RunMap.h"
#include "RunProgressController.h"

#include <algorithm>
#include <array>
#include <random>
#include <utility>

namespace RunEvents
{
namespace
{
using PlayerBallText::Utf8;
constexpr int GambleWinPercent = 40;
constexpr int GambleReward = 20;

std::mt19937 Random(const RunMap& map, const RunMapNode& node, unsigned purpose)
{
	std::seed_seq seed{ map.Seed(), static_cast<unsigned>(node.id), purpose };
	return std::mt19937(seed);
}

const char* EffectId(Effect effect)
{
	switch (effect)
	{
	case Effect::Upgrade: return "upgrade";
	case Effect::Heal: return "heal";
	case Effect::Acquire: return "acquire";
	case Effect::Remove: return "remove";
	case Effect::Trade: return "trade";
	case Effect::Money: return "money";
	case Effect::Gamble: return "gamble";
	case Effect::Duplicate: return "duplicate";
	case Effect::Sell: return "sell";
	case Effect::Reroll: return "reroll";
	case Effect::MaxHp: return "max_hp";
	case Effect::AcquireDefinition: return "acquire";
	case Effect::GrantGrindstone: return "grant_relic";
	case Effect::ForestBattle: return "forest_battle";
	case Effect::BloodPact: return "blood_pact";
	case Effect::Forge: return "forge";
	default: return "leave";
	}
}

std::string BallLabel(const PlayerBallData& ball)
{
	auto label = PlayerBallText::GetDisplayName(ball);
	if (ball.upgradeLevel == 0) label += " +0";
	return label;
}

std::string BallDetail(const PlayerBallData& ball)
{
	return PlayerBallText::GetStats(ball, ball.status) + "\n" + PlayerBallText::GetShortDescription(ball);
}

void Disable(Option& option, const std::string& reason)
{
	option.choice.enabled = false;
	option.choice.detail += "\n" + reason;
	if (!option.choice.disabledReason.empty()) option.choice.disabledReason += "\n";
	option.choice.disabledReason += reason;
}

Option MakeOption(const PlayerRunStatus& status, Effect effect,
	std::string label, std::string detail, int hpCost = 0, int moneyCost = 0, int amount = 0)
{
	if (hpCost > 0)
	{
		std::string payment = "HP -" + std::to_string(hpCost);
		if (status.currentHp > hpCost)
			payment += Utf8(u8"（") + std::to_string(status.currentHp) + Utf8(u8" → ") +
				std::to_string(status.currentHp - hpCost) + Utf8(u8"）");
		detail = payment + " / " + detail;
	}
	if (moneyCost > 0) detail = "Money -" + std::to_string(moneyCost) + " / " + detail;
	Option option{ { std::move(label), std::move(detail), true, {} }, effect, hpCost, moneyCost, amount };
	option.choice.requiresConfirmation = effect == Effect::Trade || effect == Effect::Sell;
	option.choice.effectId = EffectId(effect);
	option.choice.hpCost = hpCost;
	option.choice.moneyCost = moneyCost;
	option.choice.amount = amount;
	if (effect == Effect::Acquire || effect == Effect::Trade) option.choice.catalogIndex = amount;
	if (hpCost > 0 && status.currentHp <= hpCost) Disable(option, Utf8(u8"HP不足"));
	if (moneyCost > status.money) Disable(option, Utf8(u8"所持Money不足"));
	return option;
}

void ApplyCosts(RunController& run, const Option& option)
{
	run.Status().currentHp -= option.hpCost;
	if (option.moneyCost > 0) run.SpendMoney(option.moneyCost);
}

void AddDeckTargets(Option& option, const PlayerDeck& deck)
{
	const int count = deck.GetRewardTargetCount();
	if (option.effect == Effect::Remove && count <= PlayerDeck::MinimumDeckSize)
	{
		Disable(option, Utf8(u8"デッキには最低") + std::to_string(PlayerDeck::MinimumDeckSize) + Utf8(u8"個の球が必要"));
		return;
	}
	const auto* replacement = option.effect == Effect::Trade ? deck.GetCatalogBall(option.amount) : nullptr;
	for (int index = 0; index < count; ++index)
	{
		const auto* ball = deck.GetRewardTarget(index);
		if (ball == nullptr || (option.effect == Effect::Upgrade && !ball->CanUpgrade()) ||
			(option.effect == Effect::Duplicate && ball->definitionId == "player_healing")) continue;
		// 同一の未強化球に対価を払っても、デッキは改善されない。
		if (replacement && ball->upgradeLevel == 0 && ball->definitionId == replacement->definitionId) continue;
		std::string label = BallLabel(*ball);
		std::string detail = option.effect == Effect::Upgrade
			? PlayerBallText::GetUpgradePreview(*ball) + "\n" + PlayerBallText::GetShortDescription(*ball)
			: BallDetail(*ball);
		if (replacement)
		{
			label += Utf8(u8" → ") + BallLabel(*replacement);
			detail = Utf8(u8"交換元：") + BallDetail(*ball) + "\n" +
				Utf8(u8"交換後：") + BallDetail(*replacement) + "\n" +
				Utf8(u8"交換元の強化は引き継がれません。");
		}
		option.choice.targets.push_back({ index, std::move(label), std::move(detail), ball->instanceId });
	}
	if (option.choice.targets.empty())
		Disable(option, option.effect == Effect::Upgrade ? Utf8(u8"強化できる球がない") : Utf8(u8"対象の球がない"));
}

void AddCatalogOptions(Offer& offer, const PlayerRunStatus& status,
	const PlayerDeck& deck, std::mt19937& random, bool trade, int maxOffers = 2)
{
	const auto effect = trade ? Effect::Trade : Effect::Acquire;
	const int count = deck.GetCatalogCount();
	if (count == 0)
	{
		auto option = MakeOption(status, effect, Utf8(u8"球を選ぶ"), Utf8(u8"候補なし"), 0, trade ? 5 : 12);
		option.choice.enabled = false;
		option.choice.disabledReason = Utf8(u8"候補なし");
		offer.options.push_back(std::move(option));
		return;
	}
	const int first = static_cast<int>(random() % count);
	for (int slot = 0; slot < (std::min)(maxOffers, count); ++slot)
	{
		int index = first;
		if (slot == 1)
		{
			index = static_cast<int>(random() % (count - 1));
			if (index >= first) ++index;
		}
		const auto& ball = *deck.GetCatalogBall(index);
		auto label = BallLabel(ball) + (trade ? Utf8(u8"に交換する") : Utf8(u8"を買う"));
		auto option = MakeOption(status, effect, std::move(label), BallDetail(ball), 0, trade ? 5 : 12, index);
		if (trade) AddDeckTargets(option, deck);
		offer.options.push_back(std::move(option));
	}
}

void RestrictTarget(Option& option, int index, const PlayerBallData& ball)
{
	option.choice.targets = {{index, BallLabel(ball), BallDetail(ball), ball.instanceId}};
}

int FixedTarget(const RunMap& map, const PlayerDeck& deck, std::string_view eventId, int slot, int fallback)
{
	const auto& draw = map.EventDraw();
	if (draw.eventId != eventId || slot >= static_cast<int>(draw.targets.size())) return fallback;
	for (int i = 0; i < deck.GetRewardTargetCount(); ++i)
		if (deck.GetRewardTarget(i)->instanceId == draw.targets[slot]) return i;
	return -1;
}

int BridgeTarget(const PlayerDeck& deck, std::mt19937& random, int rerolls)
{
	const int count = deck.GetRewardTargetCount();
	std::vector<int> order(count);
	int last = -1;
	for (int round = 0; round <= rerolls / count; ++round)
	{
		for (int i = 0; i < count; ++i) order[i] = i;
		for (int i = count - 1; i > 0; --i) std::swap(order[i], order[random() % (i + 1)]);
		if (order.front() == last) std::swap(order.front(), order[1 + random() % (count - 1)]);
		last = order.back();
	}
	return order[rerolls % count];
}

void AddDefinitionOffer(Offer& offer, const PlayerRunStatus& status, const PlayerDeck& deck,
	std::string_view id, std::string label)
{
	const auto* ball = deck.FindDefinition(id);
	if (!ball) return;
	auto option = MakeOption(status, Effect::AcquireDefinition, std::move(label), BallDetail(*ball));
	option.definitionId = id;
	option.choice.ballPreview = *ball;
	offer.options.push_back(std::move(option));
}

Offer BuildRaw(const RunMap& map, const RunMapNode& node, const PlayerRunStatus& status,
	const PlayerDeck& deck, int polishActions, std::string_view eventId, bool hasGrindstone)
{
	const auto* definition = FindRunEventDefinition(eventId);
	if (!definition) return {};
	Offer offer{ definition->id, definition->title, {} };
	auto random = Random(map, node, 17);
	(void)random(); // 前回のイベント抽選に対して、カタログの提示内容を安定させる。
	if (eventId == "polishing_table")
	{
		offer.options.push_back(MakeOption(status, Effect::Upgrade, Utf8(u8"球を磨く"),
			Utf8(u8"選んだ球を1段階強化。次回は消費HPが3増える"), 5 + 3 * polishActions));
		AddDeckTargets(offer.options.back(), deck);
		{
			auto carry = MakeOption(status, Effect::GrantGrindstone, Utf8(u8"研磨台を持ち帰る"),
				RelicCatalog[static_cast<int>(RelicType::PortableGrindstone)].description);
			if (hasGrindstone || polishActions > 0)
				Disable(carry, hasGrindstone ? Utf8(u8"すでに所持しています") : Utf8(u8"今回は研磨を選びました"));
			offer.options.push_back(std::move(carry));
		}
	}
	else if (eventId == "water_station")
	{
		const int heal = (std::max)(0, (std::min)(10, status.maxHp - status.currentHp));
		offer.options.push_back(MakeOption(status, Effect::Heal, Utf8(u8"水を飲む"), "HP +" + std::to_string(heal), 0, 8, heal));
		if (heal == 0) Disable(offer.options.back(), Utf8(u8"HPが満タン"));
	}
	else if (eventId == "lost_ball_locker") AddCatalogOptions(offer, status, deck, random, false);
	else if (eventId == "ball_recycler")
	{
		offer.options.push_back(MakeOption(status, Effect::Remove, Utf8(u8"Moneyで回収を頼む"), Utf8(u8"選んだ球を1個削除"), 0, 10));
		offer.options.push_back(MakeOption(status, Effect::Remove, Utf8(u8"HPを使って回収する"), Utf8(u8"選んだ球を1個削除"), 7));
		for (auto& option : offer.options) AddDeckTargets(option, deck);
	}
	else if (eventId == "trade_workshop")
	{
		AddCatalogOptions(offer, status, deck, random, true, 1);
		const int count = deck.GetRewardTargetCount();
		if (count > 0)
		{
			const int index = FixedTarget(map, deck, eventId, 0, static_cast<int>(random() % count));
			if (index < 0) return offer;
			const auto& ball = *deck.GetRewardTarget(index);
			const int price = 10 + ball.upgradeLevel * 3;
			auto sale = MakeOption(status, Effect::Sell, BallLabel(ball) + Utf8(u8"を売りに出す"),
				"Money +" + std::to_string(price) + "\n" + BallDetail(ball), 0, 0, price);
			RestrictTarget(sale, index, ball);
			if (count <= PlayerDeck::MinimumDeckSize) Disable(sale, Utf8(u8"デッキが5個以下"));
			offer.options.push_back(std::move(sale));
		}
	}
	else if (eventId == "pendulum_safe")
	{
		offer.options.push_back(MakeOption(status, Effect::Money, Utf8(u8"振り子を押さえる"), "Money +12", 6, 0, 12));
		offer.options.push_back(MakeOption(status, Effect::Gamble, Utf8(u8"金庫を開ける"),
			std::to_string(GambleWinPercent) + Utf8(u8"%でMoney +") + std::to_string(GambleReward) + Utf8(u8"、外れると0"), 0, 5));
		offer.options.back().choice.gambleSuccessPercent = GambleWinPercent;
		offer.options.back().choice.gambleSuccessMoney = GambleReward;
	}
	else if (eventId == "twin_altar")
	{
		offer.options.push_back(MakeOption(status, Effect::Duplicate, Utf8(u8"球を複製する"), Utf8(u8"強化段階を引き継いで1個複製")));
		offer.options.push_back(MakeOption(status, Effect::Upgrade, Utf8(u8"球を強化する"), Utf8(u8"選んだ球を1段階強化")));
		for (auto& option : offer.options) AddDeckTargets(option, deck);
	}
	else if (eventId == "crumbling_bridge" && deck.GetRewardTargetCount() > PlayerDeck::MinimumDeckSize)
	{
		const int index = FixedTarget(map, deck, eventId, 0, BridgeTarget(deck, random, polishActions));
		if (index < 0) return offer;
		const auto& ball = *deck.GetRewardTarget(index);
		auto remove = MakeOption(status, Effect::Remove, BallLabel(ball) + Utf8(u8"を手放して渡る"), BallDetail(ball));
		RestrictTarget(remove, index, ball);
		offer.options.push_back(std::move(remove));
		offer.options.push_back(MakeOption(status, Effect::Reroll, Utf8(u8"しがみつく"), Utf8(u8"手放す球を再抽選"), 3 + polishActions));
	}
	else if (eventId == "kind_spirit")
	{
		for (const auto effect : {Effect::Remove, Effect::Upgrade, Effect::Duplicate})
		{
			const auto label = effect == Effect::Remove ? u8"を取り除いてもらう" :
				effect == Effect::Upgrade ? u8"を強化してもらう" : u8"を複製してもらう";
			auto option = MakeOption(status, effect, Utf8(label), {});
			AddDeckTargets(option, deck);
			if (!option.choice.targets.empty())
			{
				int best = effect == Effect::Remove ? 3 : -1;
				std::vector<int> tied;
				for (const auto& target : option.choice.targets)
				{
					const int level = deck.GetRewardTarget(target.index)->upgradeLevel;
					if ((effect == Effect::Remove && level < best) || (effect != Effect::Remove && level > best))
					{
						best = level;
						tied.clear();
					}
					if (level == best) tied.push_back(target.index);
				}
				const int slot = effect == Effect::Remove ? 0 : effect == Effect::Upgrade ? 1 : 2;
				const int index = FixedTarget(map, deck, eventId, slot, tied[random() % tied.size()]);
				if (index < 0 || std::none_of(option.choice.targets.begin(), option.choice.targets.end(),
					[index](const auto& target) { return target.index == index; }))
				{
					option.choice.targets.clear();
					Disable(option, Utf8(u8"対象の球がありません"));
					offer.options.push_back(std::move(option));
					continue;
				}
				const auto& ball = *deck.GetRewardTarget(index);
				RestrictTarget(option, index, ball);
				option.choice.label = BallLabel(ball) + Utf8(label);
				option.choice.detail = option.choice.targets.front().detail;
			}
			offer.options.push_back(std::move(option));
		}
	}
	else if (eventId == "life_spring")
	{
		offer.options.push_back(MakeOption(status, Effect::MaxHp, Utf8(u8"泉の力を取り込む"),
			Utf8(u8"最大HP +5、現在HP +5"), 0, 0, 5));
		AddDefinitionOffer(offer, status, deck, "player_healing", Utf8(u8"泉の結晶を持ち帰る"));
		if (offer.options.size() > 1)
			for (int i = 0; i < deck.GetRewardTargetCount(); ++i)
				if (deck.GetRewardTarget(i)->definitionId == "player_healing")
				{
					Disable(offer.options.back(), Utf8(u8"治癒球を所持済み"));
					break;
				}
	}
	else if (eventId == "forest_rest")
		offer.options.push_back(MakeOption(status, Effect::ForestBattle, Utf8(u8"休息する"), Utf8(u8"HPを15回復した後、通常戦闘"), 0, 0, 15));
	else if (eventId == "blood_pact" && deck.FindDefinition("player_vampire"))
	{
		const int maxHp = (std::max)(1, status.maxHp / 2);
		auto option = MakeOption(status, Effect::BloodPact, Utf8(u8"契約を受け入れる"),
			Utf8(u8"最大HP ") + std::to_string(status.maxHp) + Utf8(u8" → ") + std::to_string(maxHp) +
			Utf8(u8"。選んだ球5個を吸血球+0に変換します。"));
		option.definitionId = "player_vampire";
		option.choice.ballPreview = *deck.FindDefinition(option.definitionId);
		option.choice.requiredTargets = 5;
		AddDeckTargets(option, deck);
		if (option.choice.targets.size() < 5) Disable(option, Utf8(u8"球が5個必要です"));
		offer.options.push_back(std::move(option));
	}
	else if (eventId == "ultimate_forge")
	{
		for (bool attack : {true, false})
		{
			const char* material = attack ? "player_standard" : "player_guard";
			const char* output = attack ? "player_ultimate_standard" : "player_ultimate_guard";
			const auto* forged = deck.FindDefinition(output);
			if (!forged) continue;
			auto option = MakeOption(status, Effect::Forge,
				Utf8(attack ? u8"攻撃の極致を求める" : u8"防御の極致を求める"),
				Utf8(u8"素材2個を消費。強化段階は引き継ぎません。\n") + BallLabel(*forged) + "\n" + BallDetail(*forged));
			option.definitionId = output;
			option.choice.ballPreview = *forged;
			option.choice.requiredTargets = 2;
			for (int i = 0; i < deck.GetRewardTargetCount(); ++i)
			{
				const auto& ball = *deck.GetRewardTarget(i);
				if (ball.definitionId == material)
					option.choice.targets.push_back({i, BallLabel(ball), BallDetail(ball), ball.instanceId});
			}
			if (option.choice.targets.size() < 2) Disable(option, Utf8(u8"同じ種類の素材球が2個必要です"));
			if (node.floor < 2) Disable(option, Utf8(u8"エリア3以降で利用できます"));
			if (deck.GetRewardTargetCount() <= PlayerDeck::MinimumDeckSize)
				Disable(option, Utf8(u8"素材の変換後もデッキに最低5個の球が必要です"));
			offer.options.push_back(std::move(option));
		}
	}
	else if (eventId == "four_crests")
	{
		AddDefinitionOffer(offer, status, deck, "player_heavy", Utf8(u8"重量の紋章"));
		AddDefinitionOffer(offer, status, deck, "player_cushion_charge", Utf8(u8"反射の紋章"));
		AddDefinitionOffer(offer, status, deck, "player_pierce", Utf8(u8"貫通の紋章"));
		AddDefinitionOffer(offer, status, deck, "player_anchor", Utf8(u8"錨の紋章"));
	}
	return offer;
}

bool HasAction(const Offer& offer)
{
	return std::any_of(offer.options.begin(), offer.options.end(), [](const auto& option)
		{ return option.effect != Effect::Leave && option.choice.enabled; });
}

bool EligibleEvent(const RunMap& map, const RunMapNode& node, const RunEventDefinition& definition)
{
	if (node.floor < 1) return false;
	return !definition.oncePerRun ||
		std::find(map.EventHistory().begin(), map.EventHistory().end(), definition.id) == map.EventHistory().end();
}

bool AnyAction(const RunMap& map, const RunMapNode& node, const PlayerRunStatus& status,
	const PlayerDeck& deck, int polishActions, bool hasGrindstone)
{
	for (const auto& definition : RunEventDefinitions())
		if (EligibleEvent(map, node, definition) &&
			HasAction(BuildRaw(map, node, status, deck, polishActions, definition.id, hasGrindstone))) return true;
	return false;
}
}

void PrepareTargets(RunController& run, const RunMapNode& node, int actions, std::string_view eventId)
{
	const auto& map = run.Progress().GetMap();
	const bool bridge = eventId == "crumbling_bridge";
	if (!bridge && eventId != "trade_workshop" && eventId != "kind_spirit") return;
	if (actions < 0 || (bridge && actions > 4095)) return;
	auto draw = map.EventDraw();
	if (draw.eventId == eventId && (!bridge || draw.actions == actions)) return;
	const auto& deck = run.Deck();
	if (draw.eventId != eventId)
	{
		draw = {};
		draw.eventId = eventId;
		draw.actions = actions;
		const auto offer = BuildRaw(map, node, run.Status(), deck, actions, eventId,
			run.HasRelic(RelicType::PortableGrindstone));
		if (eventId == "kind_spirit")
		{
			for (const auto& option : offer.options)
				draw.targets.push_back(option.choice.targets.empty() ? 0 : option.choice.targets.front().instanceId);
		}
		else
		{
			const auto effect = bridge ? Effect::Remove : Effect::Sell;
			for (const auto& option : offer.options)
				if (option.effect == effect && !option.choice.targets.empty())
					draw.targets.push_back(option.choice.targets.front().instanceId);
		}
		if (bridge && !draw.targets.empty())
		{
			// 追加項目のない旧セーブも、その時点の候補と既出候補を一度だけ補完する。
			const int count = deck.GetRewardTargetCount();
			for (int i = 0; i <= actions; ++i)
			{
				auto random = Random(map, node, 17);
				(void)random();
				const auto id = deck.GetRewardTarget(BridgeTarget(deck, random, i))->instanceId;
				draw.history.push_back(id);
				if (i % count == 0) draw.cycle.clear();
				draw.cycle.push_back(id);
			}
		}
	}
	else if (bridge)
	{
		for (int step = draw.actions; step < actions; ++step)
		{
			std::vector<std::uint64_t> candidates;
			for (int i = 0; i < deck.GetRewardTargetCount(); ++i)
			{
				const auto id = deck.GetRewardTarget(i)->instanceId;
				if (std::find(draw.cycle.begin(), draw.cycle.end(), id) == draw.cycle.end()) candidates.push_back(id);
			}
			if (candidates.empty())
			{
				draw.cycle.clear();
				for (int i = 0; i < deck.GetRewardTargetCount(); ++i)
					if (deck.GetRewardTarget(i)->instanceId != draw.targets.front()) candidates.push_back(deck.GetRewardTarget(i)->instanceId);
			}
			if (candidates.empty()) return;
			std::sort(candidates.begin(), candidates.end());
			auto random = Random(map, node, 917u + static_cast<unsigned>(step));
			const auto id = candidates[random() % candidates.size()];
			draw.targets = {id};
			draw.history.push_back(id);
			draw.cycle.push_back(id);
		}
		draw.actions = actions;
	}
	if (!draw.targets.empty()) run.Progress().SetEventDraw(std::move(draw));
}

std::string SelectEventId(const RunMap& map, const RunMapNode& node,
	const PlayerRunStatus& status, const PlayerDeck& deck, bool hasGrindstone)
{
	auto random = Random(map, node, 17);
	std::vector<const char*> eligible;
	for (const auto& definition : RunEventDefinitions())
	{
		if (!EligibleEvent(map, node, definition)) continue;
		if (HasAction(BuildRaw(map, node, status, deck, 0, definition.id, hasGrindstone)))
			eligible.push_back(definition.id);
	}
	return eligible.empty() ? "water_station" : eligible[random() % eligible.size()];
}

Offer Build(const RunMap& map, const RunMapNode& node, const PlayerRunStatus& status,
	const PlayerDeck& deck, int polishActions, std::string_view eventId, bool hasGrindstone)
{
	auto offer = BuildRaw(map, node, status, deck, polishActions, eventId, hasGrindstone);
	if (offer.id.empty()) return offer;
	// 通常抽選では候補外だが、デバッグの直接指定時には利用できない理由を示す。
	if (eventId == "crumbling_bridge" && deck.GetRewardTargetCount() <= PlayerDeck::MinimumDeckSize)
	{
		auto blocked = MakeOption(status, Effect::Remove, Utf8(u8"球を手放して渡る"), {});
		Disable(blocked, Utf8(u8"デッキには6個以上の球が必要です"));
		offer.options.push_back(std::move(blocked));
	}
	// 通常の6イベントがすべて利用できない場合に限り、ささやかな一度きりの代替を表示する。
	// 研磨や結果画面の再表示によって繰り返し利用することはできない。
	if (eventId == "water_station" && !HasAction(offer) && !AnyAction(map, node, status, deck, polishActions, hasGrindstone))
	{
		const int heal = (std::max)(0, (std::min)(3, status.maxHp - status.currentHp));
		if (heal > 0)
			offer.options.push_back(MakeOption(status, Effect::Heal, Utf8(u8"応急手当を受ける"),
				Utf8(u8"利用できる取引がないため、一度だけ無料で手当てを受ける。HP +") + std::to_string(heal), 0, 0, heal));
		else
			offer.options.push_back(MakeOption(status, Effect::Money, Utf8(u8"片付けを手伝う"),
				Utf8(u8"利用できる取引がないため、一度だけ手伝いの謝礼を受け取る。Money +3"), 0, 0, 3));
	}
	if (eventId != "life_spring" && eventId != "crumbling_bridge")
		offer.options.push_back(MakeOption(status, Effect::Leave, Utf8(u8"立ち去る"), {}));
	return offer;
}

std::vector<RunEventTarget> CaptureDeck(const PlayerDeck& deck)
{
	std::vector<RunEventTarget> result;
	for (int index = 0; index < deck.GetRewardTargetCount(); ++index)
		if (const auto* ball = deck.GetRewardTarget(index))
			result.push_back({ index, BallLabel(*ball), BallDetail(*ball), ball->instanceId });
	return result;
}

RunEventPreview Preview(const RunMap& map, const RunMapNode& node,
	const RunController& run, int polishActions, std::string_view eventId,
	int choiceIndex, std::span<const std::uint64_t> selected)
{
	RunEventPreview preview;
	const auto& status = run.Status();
	preview.hpBefore = preview.hpAfter = status.currentHp;
	preview.maxHpBefore = preview.maxHpAfter = status.maxHp;
	preview.moneyBefore = status.money;
	preview.moneyAfter = preview.moneyAfterMin = preview.moneyAfterMax = status.money;
	preview.deckCountBefore = preview.deckCountAfter = run.Deck().GetRewardTargetCount();
	const auto offer = Build(map, node, status, run.Deck(), polishActions, eventId,
		run.HasRelic(RelicType::PortableGrindstone));
	if (choiceIndex < 0 || choiceIndex >= static_cast<int>(offer.options.size())) return preview;
	const auto& option = offer.options[choiceIndex];
	if (!option.choice.enabled) return preview;

	auto simulated = run.CloneForEventPreview();
	// 未来の抽選結果・橋の次の対象は評価のために覗かない。公開済みの費用と
	// 金庫の成功報酬だけから、実際と同じ支払い/加算処理で範囲を計算する。
	if (option.effect == Effect::Gamble || option.effect == Effect::Reroll)
	{
		ApplyCosts(*simulated, option);
		preview.hpAfter = simulated->Status().currentHp;
		preview.moneyAfter = preview.moneyAfterMin = preview.moneyAfterMax = simulated->Status().money;
		if (option.effect == Effect::Gamble)
		{
			auto success = simulated->CloneForEventPreview();
			success->AddMoney(option.choice.gambleSuccessMoney);
			preview.moneyAfter.reset();
			preview.moneyAfterMin = (std::min)(simulated->Status().money, success->Status().money);
			preview.moneyAfterMax = (std::max)(simulated->Status().money, success->Status().money);
			preview.uncertain = true;
		}
		preview.available = true;
		return preview;
	}

	std::vector<std::uint64_t> materials(selected.begin(), selected.end());
	const auto& targets = option.choice.targets;
	int targetIndex = targets.empty() ? -1 : targets.front().index;
	if (option.choice.requiredTargets > 0)
	{
		if (materials.size() > static_cast<std::size_t>(option.choice.requiredTargets)) return preview;
		for (std::size_t index = 0; index < materials.size(); ++index)
			if (std::count(materials.begin(), materials.end(), materials[index]) != 1 ||
				std::none_of(targets.begin(), targets.end(), [&](const auto& target) { return target.instanceId == materials[index]; }))
				return preview;
		// 素材の種類/個数は同じ効果を持つため、未選択でも資源見込みは比較できる。
		// 実際の確定可否と、選択した素材の一覧は別途返す。
		for (const auto& target : targets)
			if (materials.size() < static_cast<std::size_t>(option.choice.requiredTargets) &&
				std::find(materials.begin(), materials.end(), target.instanceId) == materials.end())
				materials.push_back(target.instanceId);
		targetIndex = -1;
	}
	RunEventResult result;
	Application application;
	int actions = polishActions;
	if (!Apply(map, node, eventId, *simulated, actions, result, choiceIndex, targetIndex, application, materials))
		return preview;
	preview.available = true;
	preview.hpAfter = result.hpAfter;
	preview.maxHpAfter = result.maxHpAfter;
	preview.moneyAfter = preview.moneyAfterMin = preview.moneyAfterMax = result.moneyAfter;
	preview.deckCountAfter = simulated->Deck().GetRewardTargetCount();
	preview.acquisition = result.acquisition;
	preview.acquisition.instanceId = 0; // まだ実在しない獲得個体IDを公開しない。
	const auto original = CaptureDeck(run.Deck());
	for (int index = 0; index < simulated->Deck().GetRewardTargetCount(); ++index)
	{
		const auto& ball = *simulated->Deck().GetRewardTarget(index);
		if (std::none_of(original.begin(), original.end(), [&](const auto& target) { return target.instanceId == ball.instanceId; }))
		{
			++preview.outputCount;
			preview.outputBall = ball;
			preview.outputBall->instanceId = 0;
		}
	}
	if (option.effect == Effect::Upgrade)
	{
		preview.outputCount = 1;
		// 複数の候補がある段階では、任意の1個を選んだように見せない。
		// 各候補のnext_upgradeはtargets[].ballから比較できる。
		if (targets.size() == 1) preview.outputBall = *simulated->Deck().GetRewardTarget(targetIndex);
	}
	if (option.effect == Effect::Duplicate && targets.size() > 1)
	{
		// 複製元が未指定なら、先頭候補の球種/強化段階を共通の出力として公開しない。
		// 複製される性能は各targets[].ballそのもので、枚数と費用だけが共通する。
		preview.outputBall.reset();
	}
	return preview;
}

bool Apply(const RunMap& map, const RunMapNode& node, std::string_view eventId,
	RunController& run, int& polishActions, RunEventResult& result,
	int choiceIndex, int targetIndex, Application& application, std::span<const std::uint64_t> selected)
{
	if (result.pending || choiceIndex < 0 || polishActions < 0) return false;
	auto& status = run.Status();
	auto& deck = run.Deck();
	const auto offer = Build(map, node, status, deck, polishActions, eventId, run.HasRelic(RelicType::PortableGrindstone));
	if (static_cast<std::size_t>(choiceIndex) >= offer.options.size()) return false;
	const auto& option = offer.options[choiceIndex];
	const auto& targets = option.choice.targets;
	if (!option.choice.enabled) return false;
	std::vector<int> selectedIndices;
	if (option.choice.requiredTargets > 0)
	{
		if (targetIndex != -1 || selected.size() != static_cast<std::size_t>(option.choice.requiredTargets)) return false;
		for (auto id : selected)
		{
			const auto it = std::find_if(targets.begin(), targets.end(),
				[id](const auto& target) { return target.instanceId == id; });
			if (it == targets.end() || std::find(selectedIndices.begin(), selectedIndices.end(), it->index) != selectedIndices.end())
				return false;
			selectedIndices.push_back(it->index);
		}
	}
	else if (!selected.empty() || (targets.empty() && targetIndex != -1) ||
		(!targets.empty() && std::none_of(targets.begin(), targets.end(), [targetIndex](const auto& target)
			{ return target.index == targetIndex; }))) return false;
	// UIのスナップショットを信用せず、現在の状態を基に検証する。
	if (status.currentHp <= option.hpCost || status.money < option.moneyCost) return false;

	RunEventResult applied;
	applied.pending = true;
	applied.repeatable = option.effect == Effect::Upgrade && eventId == "polishing_table";
	applied.eventId = offer.id;
	applied.hpBefore = status.currentHp;
	applied.maxHpBefore = status.maxHp;
	applied.moneyBefore = status.money;
	application = {};
	application.effectId = option.choice.effectId;
	const auto* target = deck.GetRewardTarget(targetIndex);
	const auto previousLabel = target ? BallLabel(*target) : std::string{};
	const auto previousStats = target ? PlayerBallText::GetStats(*target, target->status) : std::string{};
	application.targetInstanceId = target ? target->instanceId : 0;
	const PlayerBallData* acquired = nullptr;
	switch (option.effect)
	{
	case Effect::Leave:
		applied.title = Utf8(u8"イベントを終えました");
		applied.detail = Utf8(u8"何もせず、その場を離れます。");
		break;
	case Effect::Upgrade:
		if (!run.UpgradeBall(targetIndex)) return false;
		if (applied.repeatable) ++polishActions;
		target = deck.GetRewardTarget(targetIndex);
		applied.title = Utf8(u8"球を強化しました");
		applied.detail = previousLabel + Utf8(u8" → ") + BallLabel(*target) + "\n" +
			Utf8(u8"強化前：") + previousStats + "\n" +
			Utf8(u8"強化後：") + PlayerBallText::GetStats(*target, target->status);
		if (applied.repeatable) applied.detail +=
			Utf8(u8"\n次に磨く場合の消費HP：") + std::to_string(5 + 3 * polishActions);
		break;
	case Effect::Heal:
		status.currentHp = (std::min)(status.maxHp, status.currentHp + option.amount);
		applied.title = Utf8(u8"HPを回復しました");
		applied.detail = Utf8(u8"HPが") + std::to_string(status.currentHp - applied.hpBefore) + Utf8(u8"回復しました。");
		break;
	case Effect::Acquire:
	case Effect::AcquireDefinition:
	{
		const auto* definition = option.effect == Effect::Acquire
			? deck.GetCatalogBall(option.amount) : deck.FindDefinition(option.definitionId);
		if (!definition || !run.AcquireBall(*definition)) return false;
		acquired = deck.LastAcquiredBall();
		applied.acquisition = run.LastBallAcquisition();
		application.autoUpgradeHpCost = applied.hpBefore - status.currentHp;
		applied.title = Utf8(u8"球を獲得しました");
		applied.detail = BallLabel(*acquired) + Utf8(u8"をデッキに追加しました。\n") + BallDetail(*acquired);
		if (application.autoUpgradeHpCost > 0) applied.detail += Utf8(u8"\n携帯研磨台で強化（HP -2）");
		break;
	}
	case Effect::Duplicate:
		if (!target || !deck.AddBall(*target)) return false;
		applied.title = Utf8(u8"球を複製しました");
		applied.detail = previousLabel;
		break;
	case Effect::Sell:
		if (!deck.RemoveRewardTarget(targetIndex)) return false;
		application.moneyAward = option.amount;
		applied.title = Utf8(u8"球を売却しました");
		applied.detail = previousLabel + " / Money +" + std::to_string(option.amount);
		break;
	case Effect::Reroll:
		++polishActions;
		PrepareTargets(run, node, polishActions, eventId);
		applied.pending = false;
		break;
	case Effect::MaxHp:
		status.maxHp += option.amount;
		status.currentHp += option.amount;
		applied.title = Utf8(u8"最大HPが増えました");
		applied.detail = Utf8(u8"最大HP ") + std::to_string(status.maxHp - option.amount) +
			Utf8(u8" → ") + std::to_string(status.maxHp);
		break;
	case Effect::GrantGrindstone:
		if (!run.GrantRelic(static_cast<int>(RelicType::PortableGrindstone))) return false;
		applied.title = Utf8(u8"携帯研磨台を獲得しました");
		applied.detail = option.choice.detail;
		break;
	case Effect::BloodPact:
	case Effect::Forge:
	{
		const auto* definition = deck.FindDefinition(option.definitionId);
		if (!definition) return false;
		// コストと全対象を検証してから、デッキへの変更を一度に反映する。
		PlayerDeck updated = deck;
		if (option.effect == Effect::BloodPact)
		{
			for (int index : selectedIndices)
			{
				if (!updated.ReplaceRewardTarget(index, *definition)) return false;
				application.transformedInstances.push_back({deck.GetRewardTarget(index)->instanceId, definition->definitionId, 0,
					updated.GetRewardTarget(index)->instanceId});
			}
			const int maxHp = (std::max)(1, status.maxHp / 2);
			applied.detail = Utf8(u8"最大HP ") + std::to_string(status.maxHp) +
				Utf8(u8" → ") + std::to_string(maxHp) + "\n";
			status.maxHp = maxHp;
			status.currentHp = (std::min)(status.currentHp, maxHp);
		}
		else
		{
			for (int index : selectedIndices)
				application.transformedInstances.push_back({deck.GetRewardTarget(index)->instanceId, definition->definitionId, 0});
			std::sort(selectedIndices.rbegin(), selectedIndices.rend());
			if (!updated.ReplaceRewardTarget(selectedIndices[0], *definition) ||
				!updated.RemoveRewardTarget(selectedIndices[1])) return false;
			const auto outputId = updated.GetRewardTarget(selectedIndices[0] - 1)->instanceId;
			for (auto& transformed : application.transformedInstances) transformed.resultInstanceId = outputId;
		}
		applied.title = Utf8(u8"球を変換しました");
		applied.detail += BallLabel(*definition) + "\n" + BallDetail(*definition);
		deck = std::move(updated);
		break;
	}
	case Effect::ForestBattle:
		applied.startsBattle = true;
		status.currentHp = (std::min)(status.maxHp, status.currentHp + option.amount);
		applied.title = Utf8(u8"戦闘へ進みます");
		applied.detail = Utf8(u8"HPが") + std::to_string(status.currentHp - applied.hpBefore) + Utf8(u8"回復しました。");
		break;
	case Effect::Remove:
		if (!deck.RemoveRewardTarget(targetIndex)) return false;
		applied.title = Utf8(u8"球を回収しました");
		applied.detail = previousLabel + Utf8(u8"をデッキから取り除きました。\n残りの球：") + std::to_string(deck.GetRewardTargetCount());
		break;
	case Effect::Trade:
		if (!deck.ReplaceRewardTarget(targetIndex, option.amount)) return false;
		acquired = deck.GetCatalogBall(option.amount);
		applied.title = Utf8(u8"球を交換しました");
		applied.detail = previousLabel + Utf8(u8" → ") + BallLabel(*acquired) + "\n" + BallDetail(*acquired);
		break;
	case Effect::Money:
		application.moneyAward = option.amount;
		applied.title = Utf8(u8"Moneyを受け取りました");
		applied.detail = option.choice.label + Utf8(u8"。\nMoney +") + std::to_string(option.amount);
		break;
	case Effect::Gamble:
	{
		auto random = Random(map, node, 29);
		const bool won = random() % 100 < GambleWinPercent;
		if (won) application.moneyAward = GambleReward;
		applied.title = won ? Utf8(u8"金庫を開けることに成功！") : Utf8(u8"金庫は開きませんでした");
		applied.detail = won ? Utf8(u8"金庫からMoney 20を獲得しました。挑戦料はMoney 5です。")
			: Utf8(u8"報酬はありません。挑戦料としてMoney 5を支払いました。");
		break;
	}
	}
	// 球への操作が成功してから代金を徴収する。検証済みの提示内容には、
	// 上記の変更で使うものと同じ、現在の資源と対象が含まれる。
	ApplyCosts(run, option);
	if (application.moneyAward > 0) run.AddMoney(application.moneyAward);
	if (acquired) application.acquiredBallId = acquired->definitionId;
	applied.hpAfter = status.currentHp;
	applied.maxHpAfter = status.maxHp;
	applied.moneyAfter = status.money;
	result = std::move(applied);
	return true;
}
}
