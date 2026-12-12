#include "../BallUpgradePresentationData.h"
#include "../PlayerBallDataLoader.h"
#include "../PlayerBallText.h"

#include <algorithm>
#include <cassert>
#include <crtdbg.h>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace
{
	/// <summary>
	/// 球の定義一覧から指定IDのデータを探し、見つからなければテストを失敗させる。
	/// </summary>
	const PlayerBallData& FindBall(
		const std::vector<PlayerBallData>& definitions,
		std::string_view definitionId)
	{
		const auto found = std::find_if(
			definitions.begin(),
			definitions.end(),
			[definitionId](const PlayerBallData& ball)
			{
				return ball.definitionId == definitionId;
			});
		assert(found != definitions.end());
		return *found;
	}

	/// <summary>
	/// 球の定義をコピーし、指定の強化段階に対応する状態を設定する。
	/// </summary>
	PlayerBallData AtLevel(const PlayerBallData& definition, int level)
	{
		PlayerBallData ball = definition;
		ball.upgradeLevel = level;
		ball.status = level == 0
			? definition.status
			: definition.upgradeTable[static_cast<std::size_t>(level - 1)];
		return ball;
	}

	/// <summary>
	/// 指定球と強化段階の短い説明に、期待するUTF-8文字列が含まれることを確認する。
	/// </summary>
	void ExpectContains(
		const std::vector<PlayerBallData>& definitions,
		const char* definitionId,
		int level,
		const char8_t* expected)
	{
		const std::string description = PlayerBallText::GetShortDescription(
			AtLevel(FindBall(definitions, definitionId), level));
		assert(description.find(PlayerBallText::Utf8(expected)) != std::string::npos);
	}

	/// <summary>
	/// 説明文の各文末が句点で終わり、次の文が改行で区切られることを確認する。
	/// </summary>
	void ExpectSentenceBreaks(const std::string& description)
	{
		const std::string period = PlayerBallText::Utf8(u8"。");
		assert(!description.empty());
		assert(description.ends_with(period));
		std::size_t offset = 0;
		while (true)
		{
			const std::size_t periodOffset = description.find(period, offset);
			if (periodOffset == std::string::npos) break;
			const std::size_t next = periodOffset + period.size();
			assert(next == description.size() || description[next] == '\n');
			offset = next;
		}
	}

	void ExpectUpgradeChange(const PlayerBallData& ball, const char8_t* label,
		const char* before, const char* after)
	{
		const auto changes = BallUpgradePresentationData::GetChanges(ball);
		const auto found = std::find_if(changes.begin(), changes.end(), [label](const auto& change)
		{
			return std::string_view(change.label) == PlayerBallText::Utf8(label);
		});
		assert(found != changes.end());
		assert(found->before == before);
		assert(found->after == after);
	}
}

/// <summary>
/// 定義データを読み込み、各球や強化段階の日本語説明を検証する。
/// </summary>
int main()
{
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	const PlayerBallDataLoadResult loaded = PlayerBallDataLoader::Load(
		"assets/data/player_status.json",
		{},
		{});
	assert(loaded.ballDefinitions.size() == 22);
	assert(PlayerBallText::GetCardRole("player_heavy") == PlayerBallText::Utf8(u8"生成"));
	assert(PlayerBallText::GetCardRole("player_bounce") == PlayerBallText::Utf8(u8"利用"));
	assert(PlayerBallText::GetCardRole("player_ricochet_finisher") == PlayerBallText::Utf8(u8"決着"));
	assert(PlayerBallText::GetCardRole("player_standard") == PlayerBallText::Utf8(u8"汎用"));

	for (const PlayerBallData& definition : loaded.ballDefinitions)
	{
		for (int level = 0; level <= PlayerBallData::MaxUpgradeLevel; ++level)
		{
			const PlayerBallData ball = AtLevel(definition, level);
			ExpectSentenceBreaks(PlayerBallText::GetShortDescription(ball));
			// イベント専用球を提示しても「特殊効果なし」の既定文へ落とさない。
			if (IsEventExclusiveBall(ball.definitionId))
				assert(PlayerBallText::GetOfferCondition(ball).find(PlayerBallText::Utf8(u8"特殊効果なし")) == std::string::npos);
			const auto rich = PlayerBallText::GetCardText(ball);
			assert(!rich.effect.empty());
			assert(PlayerBallText::GetCardDescription(ball) == PlayerBallText::GetShortDescription(ball));
			assert(PlayerBallText::GetDisplayName(ball) == std::string(PlayerBallText::GetName(ball.definitionId)) +
				(level > 0 ? " +" + std::to_string(level) : ""));
			for (const auto* spans : {&rich.effect, &rich.common})
				for (const auto& span : *spans)
					if (span.resource != PlayerBallText::CardResource::None)
					{
						assert(span.term == PlayerBallText::CardTerm::None);
						assert(*PlayerBallText::ResourceName(span.resource));
						assert(*PlayerBallText::ResourceHelp(span.resource));
						assert(span.text.find('\n') == std::string::npos);
					}
					else if (span.term != PlayerBallText::CardTerm::None)
					{
						assert(span.text == PlayerBallText::TermName(span.term));
						assert(!PlayerBallText::TermHelp(span.term, ball.status).empty());
					}
			if (ball.definitionId == "player_minion_finisher")
			{
				ExpectContains(loaded.ballDefinitions, ball.definitionId.c_str(), level, u8"貫通スタック1/4/7消費");
				ExpectContains(loaded.ballDefinitions, ball.definitionId.c_str(), level, u8"貫通スタック15消費＋痕3本で最大5体");
			}
			const auto changes = BallUpgradePresentationData::GetChanges(ball);
			assert(changes.empty() == !ball.CanUpgrade());
			for (const auto& change : changes)
				assert(change.before != change.after);
		}
	}

	const auto& balls = loaded.ballDefinitions;
	const auto& heavyUpgrade = FindBall(balls, "player_heavy");
	assert(BallUpgradePresentationData::GetChanges(heavyUpgrade).size() == 3);
	ExpectUpgradeChange(heavyUpgrade, u8"質量", "4", "5");
	ExpectUpgradeChange(heavyUpgrade, u8"距離で重量を生成できた時の追加数", "0", "1");
	ExpectUpgradeChange(FindBall(balls, "player_guard"), u8"追突力", "0", "1");
	ExpectUpgradeChange(AtLevel(FindBall(balls, "player_guard"), 1),
		u8"敵同士の有効衝突で得るシールド", "0", "1");
	ExpectUpgradeChange(FindBall(balls, "player_cushion_charge"),
		u8"反射スタックを生成できる回数", "3", "6");
	ExpectUpgradeChange(FindBall(balls, "player_lightweight"),
		u8"敵に当たった際の自球の減速軽減", "0%", "50%");
	ExpectUpgradeChange(AtLevel(FindBall(balls, "player_ricochet_finisher"), 1),
		u8"跳弾の速度維持率", "90%", "98%");
	ExpectUpgradeChange(FindBall(balls, "player_anchor"),
		u8"敵錨スタック付与を1個増やすのに必要な自錨スタック", "4", "3");
	ExpectUpgradeChange(AtLevel(FindBall(balls, "player_pierce_finisher"), 1),
		u8"2体目以降の貫通1体ごとの追加ダメージ", "1", "2");

	PlayerBallData unlock = FindBall(balls, "player_standard");
	unlock.upgradeTable[0] = unlock.status;
	unlock.upgradeTable[0].abilities.pierce = true;
	unlock.upgradeTable[0].pierceMaxUses = 99;
	unlock.upgradeTable[0].pierceSpeedRetention = 0.7525f;
	ExpectUpgradeChange(unlock, u8"敵を貫通", PlayerBallText::Utf8(u8"なし"), PlayerBallText::Utf8(u8"あり"));
	ExpectUpgradeChange(unlock, u8"1ショットで貫通できる基本回数", "0", "16");
	ExpectUpgradeChange(unlock, u8"貫通後の速度維持率", PlayerBallText::Utf8(u8"—"), "75.25%");

	ExpectContains(loaded.ballDefinitions, "player_collision_boost", 0, u8"×1.25");
	ExpectContains(loaded.ballDefinitions, "player_collision_boost", 1, u8"×1.50");
	ExpectContains(loaded.ballDefinitions, "player_collision_boost", 2, u8"×1.75");
	ExpectContains(loaded.ballDefinitions, "player_reflection_setup", 0, u8"反射スタック+1");
	ExpectContains(loaded.ballDefinitions, "player_reflection_setup", 1, u8"反射スタック+2");
	ExpectContains(loaded.ballDefinitions, "player_reflection_setup", 2, u8"反射スタック+3");
	ExpectContains(loaded.ballDefinitions, "player_stop_shield", 0, u8"1個につきシールド+1");
	ExpectContains(loaded.ballDefinitions, "player_stop_shield", 1, u8"1個につきシールド+2");
	ExpectContains(loaded.ballDefinitions, "player_stop_shield", 2, u8"1個につきシールド+3");
	ExpectContains(loaded.ballDefinitions, "player_ricochet_finisher", 0, u8"衝突3回");
	ExpectContains(loaded.ballDefinitions, "player_ricochet_finisher", 1, u8"衝突2回");
	ExpectContains(loaded.ballDefinitions, "player_ricochet_finisher", 2, u8"速度維持98%");
	ExpectContains(loaded.ballDefinitions, "player_pierce_finisher", 0, u8"+1/+2/+3");
	ExpectContains(loaded.ballDefinitions, "player_pierce_finisher", 1, u8"+2/+3/+4");
	ExpectContains(loaded.ballDefinitions, "player_pierce_finisher", 2, u8"+2/+4/+6");
	ExpectContains(loaded.ballDefinitions, "player_anchor_finisher", 0, u8"5以上消費");
	ExpectContains(loaded.ballDefinitions, "player_anchor_finisher", 1, u8"5以上消費");
	ExpectContains(loaded.ballDefinitions, "player_anchor_finisher", 2, u8"4以上消費");
	for (int level = 0; level <= PlayerBallData::MaxUpgradeLevel; ++level)
	{
		const PlayerBallData origin = AtLevel(
			FindBall(loaded.ballDefinitions, "player_origin_anchor"), level);
		const std::string originText = PlayerBallText::GetShortDescription(origin);
		assert(originText.find(std::string(PlayerBallText::Utf8(u8"最初の敵に敵錨スタック+")) +
			std::to_string(origin.status.anchorEnemyStackGenerate)) != std::string::npos);
		if (origin.status.nextAnchorGrantBonus > 0)
			assert(originText.find(std::string(PlayerBallText::Utf8(u8"次のアンカー軸の付与敵錨スタック+")) +
				std::to_string(origin.status.nextAnchorGrantBonus)) != std::string::npos);
		const PlayerBallData heavy = AtLevel(
			FindBall(loaded.ballDefinitions, "player_heavy"), level);
		if (heavy.status.eventStackGenerationBonus > 0)
			ExpectContains(loaded.ballDefinitions, "player_heavy", level, u8"生成成功時、さらに重量スタック+");
	}
	ExpectContains(loaded.ballDefinitions, "player_pierce_finisher", 0, u8"今回の敵も含む");

	using PlayerBallText::CardTerm;
	const auto ricochet = AtLevel(FindBall(balls, "player_ricochet_finisher"), 2);
	const auto ricochetText = PlayerBallText::GetCardText(ricochet);
	assert(std::any_of(ricochetText.effect.begin(), ricochetText.effect.end(),
		[](const auto& span) { return span.term == CardTerm::Pinball; }));
	const auto pinballHelp = PlayerBallText::TermHelp(CardTerm::Pinball, ricochet.status);
	for (const auto* expected : {u8"2回ごと", u8"最低98%", u8"壁反射ではHPダメージは発生しない"})
		assert(pinballHelp.find(PlayerBallText::Utf8(expected)) != std::string::npos);
	for (const auto* id : {"player_collision_boost", "player_lightweight", "player_stop_shield",
		"player_reflection_setup", "player_origin_anchor"})
		ExpectContains(balls, id, 0, u8"デッキに");

	ExpectContains(balls, "player_refractive_pierce", 0, u8"貫通時、敵の中心へ");
	ExpectContains(balls, "player_ricochet_finisher", 0, u8"衝突3回ごとに衝突時ダメージ+1");
	ExpectContains(balls, "player_ricochet_finisher", 1, u8"衝突2回ごとに衝突時ダメージ+1");
	ExpectContains(balls, "player_lightweight", 0, u8"デッキに貫通軸で貫通スタック+1");
	ExpectContains(balls, "player_anchor", 0, u8"自錨スタック4個ごとに敵錨スタック+1");
	std::cout << "player ball text tests passed\n";
	return 0;
}
