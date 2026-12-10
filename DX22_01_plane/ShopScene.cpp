#pragma execution_character_set("utf-8")
#include "ShopScene.h"

#include "GameRuntime.h"
#include "GameSceneCommands.h"
#include "GameView.h"
#include "GameTypes.h"
#include "Input.h"
#include "PlayerBallData.h"
#include "UiText.h"
#include "imgui/imgui.h"

#include <algorithm>
#include <utility>

namespace
{
	int NextStockedBall(int index, int count, int movement)
	{
		if (count <= 0) return -1;
		if (movement == 0 && index >= 0 && index < count && GameView::ShopBallOffer(index))
			return index;
		const int step = movement < 0 ? -1 : 1;
		if (index < 0 || index >= count) index = step < 0 ? 0 : count - 1;
		for (int offset = 0; offset < count; ++offset)
		{
			index = (index + count + step) % count;
			if (GameView::ShopBallOffer(index)) return index;
		}
		return -1;
	}
}

/// <summary>
/// ショップシーンを生成し、商品の初期化を呼び出す。
/// </summary>
ShopScene::ShopScene()
{
	Init();
}

/// <summary>
/// ショップシーンの終了処理を呼び出す。
/// </summary>
ShopScene::~ShopScene()
{
	Uninit();
}

std::unique_ptr<Scene> ShopScene::Create()
{
	return std::make_unique<ShopScene>();
}

/// <summary>
/// ショップに並べる球とレリックの候補を抽選する。
/// </summary>
void ShopScene::Init()
{
	GameSceneCommands::RollShopBallOffers();
	GameSceneCommands::RollShopRelicOffers();

}

/// <summary>
/// ショップの入力を処理し、商品の購入や球の除去に関する選択を進める。
/// </summary>
void ShopScene::Update()
{
	if (m_UiState.modalOpen || (m_UiState.gallery.open && !m_ConfirmedByUi)) return;
	const bool confirmedByUi = std::exchange(m_ConfirmedByUi, false);
	const bool confirmed = confirmedByUi || m_Menu.UpdateVertical(LoungeServiceUi::ShopMenuCount);
	const ShopViewSnapshot view = GameView::CaptureShop();

	const bool moveLeft = !confirmedByUi && (Input::GetKeyTrigger(VK_LEFT) ||
		Input::GetKeyTrigger(VK_A) || Input::GetButtonTrigger(XINPUT_LEFT));
	const bool moveRight = !confirmedByUi && (Input::GetKeyTrigger(VK_RIGHT) ||
		Input::GetKeyTrigger(VK_D) || Input::GetButtonTrigger(XINPUT_RIGHT));
	if (m_Menu.GetIndex() == 0 && !confirmedByUi)
	{
		m_SelectedBuyBall = NextStockedBall(m_SelectedBuyBall, view.shopBallOfferCount,
			static_cast<int>(moveRight) - static_cast<int>(moveLeft));
	}
	else if (m_Menu.GetIndex() == 1 && view.deckBallCount > 0)
	{
		const int count = view.deckBallCount;
		if (moveLeft) m_SelectedRemoveBall = (m_SelectedRemoveBall + count - 1) % count;
		if (moveRight) m_SelectedRemoveBall = (m_SelectedRemoveBall + 1) % count;
	}
	else if (m_Menu.GetIndex() == 2 && view.shopRelicOfferCount > 0)
	{
		const int count = view.shopRelicOfferCount;
		if (moveLeft) m_SelectedRelic = (m_SelectedRelic + count - 1) % count;
		if (moveRight) m_SelectedRelic = (m_SelectedRelic + 1) % count;
	}

	if (!confirmed)
	{
		return;
	}

	if (m_Menu.GetIndex() == 3)
	{
		GameSceneCommands::LeaveShop();
		return;
	}
	if (!confirmedByUi)
	{
		if (m_Menu.GetIndex() == 0 && m_SelectedBuyBall < 0) return;
		// 購入や削除を適用する前に、補助画面を開く。
		m_UiState.requestedAction = m_Menu.GetIndex();
		m_UiState.requestedIndex = m_Menu.GetIndex() == 0 ? m_SelectedBuyBall
			: m_Menu.GetIndex() == 1 ? m_SelectedRemoveBall
			: m_Menu.GetIndex() == 2 ? m_SelectedRelic : -1;
		return;
	}
	if (m_Menu.GetIndex() == 2)
	{
		const RelicDefinition* relic =
			GameView::ShopRelicOffer(m_SelectedRelic);
		if (GameSceneCommands::BuyShopRelicOffer(m_SelectedRelic))
		{
			m_Message = std::string(relic != nullptr ? relic->name : "Relic") +
				UiText::RelicPurchasedSuffix;
		}
		else if (relic != nullptr &&
			GameView::IsShopRelicOfferOwned(m_SelectedRelic))
		{
			m_Message = UiText::RelicAlreadyOwned;
		}
		else
		{
			m_Message = UiText::PurchaseFailed;
		}
		return;
	}

	if (m_Menu.GetIndex() == 0)
	{
		const int catalogIndex = std::exchange(m_PendingBallCatalogIndex, -1);
		if (catalogIndex >= 0 && GameSceneCommands::BuyShopBallOffer(m_SelectedBuyBall, kBallPrice, catalogIndex))
		{
			m_Message = BallAcquisitionMessage(GameView::CaptureShop().acquisition);
		}
		else
		{
			m_Message = UiText::PurchaseFailed;
		}
	}
	else if (m_Menu.GetIndex() == 1)
	{
		const auto instanceId = std::exchange(m_PendingRemovalInstanceId, 0);
		int removeIndex = -1;
		for (int index = 0; instanceId != 0 && index < view.deckBallCount; ++index)
		{
			const auto* ball = GameView::DeckBall(index);
			if (ball && ball->instanceId == instanceId)
			{
				removeIndex = index;
				break;
			}
		}
		if (removeIndex >= 0 && GameSceneCommands::RemoveShopBall(removeIndex, kRemovePrice))
		{
			m_Message = UiText::BallRemoved;
			const int count = GameView::CaptureShop().deckBallCount;
			if (count > 0)
			{
				m_SelectedRemoveBall = (std::min)(removeIndex, count - 1);
				m_UiState.gallery.focusedIndex = m_SelectedRemoveBall;
			}
		}
		else
		{
			m_Message = UiText::RemovalFailed;
		}
	}
}

/// <summary>
/// ショップの状態から価格や候補の表示用データを作成し、選択画面を描画する。
/// </summary>
void ShopScene::DrawUI()
{
    const auto view=GameView::CaptureShop();
    LoungeServiceUi::ShopModel model;
    model.money=view.playerMoney; model.ballPrice=kBallPrice;
    model.removePrice=kRemovePrice; model.minimumDeck=view.minimumDeckSize;
    model.selectedAction=m_Menu.GetIndex(); model.selectedBall=m_SelectedBuyBall;
    model.selectedRelic=m_SelectedRelic; model.message=m_Message;
    std::vector<int> ballCatalogIndices;
    for(int index=0;index<view.shopBallOfferCount;++index)
    {
        model.balls.push_back(GameView::ShopBallOffer(index));
        ballCatalogIndices.push_back(GameView::ShopBallOfferCatalogIndex(index));
    }
    for(int index=0;index<view.deckBallCount;++index) model.deck.push_back(GameView::DeckBall(index));
    for(int index=0;index<view.shopRelicOfferCount;++index)
    {
        model.relics.push_back(GameView::ShopRelicOffer(index));
        model.relicOwned.push_back(GameView::IsShopRelicOfferOwned(index));
    }
    const auto intent=LoungeServiceUi::DrawShop(model,m_UiState,ballCatalogIndices,m_PendingBallCatalogIndex);
    if(intent.action<0) return;
    if(intent.action==0) m_SelectedBuyBall=intent.index;
    if(intent.action==1)
    {
        const auto* ball = intent.index >= 0 && intent.index < static_cast<int>(model.deck.size())
            ? model.deck[intent.index] : nullptr;
        if (!ball || ball->instanceId == 0) return;
        m_SelectedRemoveBall = intent.index;
        m_PendingRemovalInstanceId = ball->instanceId;
    }
    if(intent.action==2) m_SelectedRelic=intent.index;
    m_Menu.SetIndex(intent.action,LoungeServiceUi::ShopMenuCount);
    m_ConfirmedByUi=true;
}


/// <summary>
/// ショップが登録したゲームオブジェクトを破棄し、管理一覧を空にする。
/// </summary>
void ShopScene::Uninit()
{
	for (GameObject* gameObject : m_SceneGameObjects)
	{
		GameRuntime::DestroyObject(gameObject);
	}
	m_SceneGameObjects.clear();
}
