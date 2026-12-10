#include "Game.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "GamePersistenceRuntime.h"
#include "RunController.h"
#include "BallAcquisitionResultJson.h"
#include "json/json.hpp"

#include <algorithm>

const BallAcquisitionResult& Game::GetLastBallAcquisition() const
{
    return m_RunController->LastBallAcquisition();
}

/// <summary>
/// ショップで提示する球をカタログから重複なく抽選する。
/// </summary>
void Game::RollShopBallOffers()
{
    const auto roll = m_RunController->Deck().RollBuildContinuationOffers(
        kShopBallOfferSize, true);
    m_RunController->ShopBallOffers() = roll.catalogIndices;
    // 店を復元するときは、保存した在庫と乱数状態を戻す前に、一時的に初期化する。
    // その一時的な提示は表示されていないため、供給の診断に含めてはならない。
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

    const auto acquisition = WriteBallAcquisitionResult(GetLastBallAcquisition());
    if (GetLastBallAcquisition().autoUpgradeTriggered)
        RecordBalanceEvent("portable_grindstone", {{"source", "shop"},
            {"hp_cost", GetLastBallAcquisition().hpCost}, {"acquisition", acquisition}});
	PublishGameEvent(BallAcquiredEvent{ ballId });
	RecordBalanceEvent(
		"shop_ball_purchased",
		{
			{ "catalog_index", catalogIndex },
			{ "ball_id", ballId },
			{ "cost", cost },
			{ "money_before", moneyBefore },
			{ "money_after", m_RunController->Status().money },
            { "ball_acquisition", acquisition },
		});
	return true;
}

// ショップの球を取り除く。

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

