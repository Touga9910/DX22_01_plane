#include "Game.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "GamePersistenceRuntime.h"
#include "RunController.h"
#include "json/json.hpp"

#include <algorithm>

/// <summary>
/// ショップで提示する球をカタログから重複なく抽選する。
/// </summary>
void Game::RollShopBallOffers()
{
    const auto roll = m_RunController->Deck().RollBuildContinuationOffers(
        kShopBallOfferSize, true);
    m_RunController->ShopBallOffers() = roll.catalogIndices;
    // Restoring a shop temporarily initializes it before restoring its saved stock/RNG.
    // Those temporary offers were never shown and must not enter supply diagnostics.
    if (m_PersistenceRuntime->IsRestoringRunSave()) return;
    RecordBalanceEvent("ball_offer_roll", {
        {"source", "shop"}, {"catalog_indices", roll.catalogIndices},
        {"continuation_offer_index", roll.continuationOfferIndex},
        {"axis", roll.axisId}, {"missing_role", roll.missingRole},
    });
}

bool Game::BuyShopBallOffer(int offerIndex, int cost)
{
	return BuyShopBallOffer(offerIndex, cost, -1);
}

/// <summary>
/// 陳列中の球を購入し、元の球の獲得イベントを記録する。
/// </summary>
bool Game::BuyShopBallOffer(int offerIndex, int cost, int expectedCatalogIndex)
{
	cost = (std::max)(0, cost);
	const int catalogIndex = GetShopBallOfferCatalogIndex(offerIndex);
	const PlayerBallData* catalogBall =
		m_RunController->Deck().GetCatalogBall(catalogIndex);
	if (catalogBall == nullptr)
	{
		return false;
	}

	const std::string ballId = catalogBall->definitionId;
	const int moneyBefore = m_RunController->Status().money;
	if (!m_RunController->BuyShopBallOffer(offerIndex, cost, expectedCatalogIndex))
	{
		return false;
	}

	PublishGameEvent(BallAcquiredEvent{ ballId });
	RecordBalanceEvent(
		"shop_ball_purchased",
		{
			{ "catalog_index", catalogIndex },
			{ "ball_id", ballId },
			{ "cost", cost },
			{ "money_before", moneyBefore },
			{ "money_after", m_RunController->Status().money },
		});
	return true;
}

// Shop Ballを取り除く。

/// <summary>
/// 所持金と除外条件を確認し、価格を支払って指定の球をデッキから除外する。
/// </summary>
bool Game::RemoveShopBall(int ballIndex, int cost)
{
	cost = (std::max)(0, cost);
	if (m_RunController->Status().money < cost ||
		m_RunController->Deck().GetRewardTargetCount() <=
			PlayerDeck::MinimumDeckSize)
	{
		return false;
	}

	const PlayerBallData* ball =
		m_RunController->Deck().GetRewardTarget(ballIndex);
	if (ball == nullptr)
	{
		return false;
	}
	const std::uint64_t instanceId = ball->instanceId;
	const std::string ballId = ball->definitionId;
	const int moneyBefore = m_RunController->Status().money;

	if (!m_RunController->RemoveShopBall(ballIndex, cost))
	{
		return false;
	}

	RemoveBalanceAutoPendingBall(instanceId);
	RecordBalanceEvent(
		"shop_ball_removed",
		{
			{ "instance_id", instanceId },
			{ "ball_id", ballId },
			{ "cost", cost },
			{ "money_before", moneyBefore },
			{ "money_after", m_RunController->Status().money },
			{ "deck_count_after", m_RunController->Deck().GetRewardTargetCount() },
		});
	return true;
}

