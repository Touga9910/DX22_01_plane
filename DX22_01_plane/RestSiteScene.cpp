#pragma execution_character_set("utf-8")
#include "RestSiteScene.h"

#include "GameRuntime.h"
#include "GameSceneCommands.h"
#include "GameView.h"
#include "Input.h"
#include "UiText.h"
#include "imgui/imgui.h"

/// <summary>
/// 休憩所シーンを生成し、初期化処理を呼び出す。
/// </summary>
RestSiteScene::RestSiteScene()
{
	Init();
}

/// <summary>
/// 休憩所シーンの終了処理を呼び出す。
/// </summary>
RestSiteScene::~RestSiteScene()
{
	Uninit();
}

std::unique_ptr<Scene> RestSiteScene::Create()
{
	return std::make_unique<RestSiteScene>();
}

bool RestSiteScene::HasUsedAction() const
{
	return m_ActionUsed;
}

void RestSiteScene::MarkActionUsed()
{
	m_ActionUsed = true;
	m_Message.clear();
}

/// <summary>
/// 休憩所シーンの初期化の呼び出し口を提供する。関数本体は空。
/// </summary>
void RestSiteScene::Init()
{

}

/// <summary>
/// 休憩所の選択入力を受け付け、回復や強化などの選択した行動を処理する。
/// </summary>
void RestSiteScene::Update()
{
	if (m_UiState.modalOpen || m_UiState.gallery.open) return;
	const bool confirmedByUi = m_ConfirmedByUi;
	m_ConfirmedByUi = false;
	const RestSiteViewSnapshot view = GameView::CaptureRestSite();
	if (m_ActionUsed && !view.bossPreparation)
	{
		const bool leave = confirmedByUi ? m_Menu.GetIndex() == 2 : m_Menu.UpdateVertical(1);
		if (leave) GameSceneCommands::LeaveRestSite();
		return;
	}

	const bool confirmed = confirmedByUi || m_Menu.UpdateVertical(3);
	const int ballCount = view.deckBallCount;
	if (!confirmedByUi && m_Menu.GetIndex() == 1 && ballCount > 0)
	{
		if (Input::GetKeyTrigger(VK_LEFT) || Input::GetKeyTrigger(VK_A) || Input::GetButtonTrigger(XINPUT_LEFT))
		{
			m_SelectedBall = (m_SelectedBall + ballCount - 1) % ballCount;
		}
		if (Input::GetKeyTrigger(VK_RIGHT) || Input::GetKeyTrigger(VK_D) || Input::GetButtonTrigger(XINPUT_RIGHT))
		{
			m_SelectedBall = (m_SelectedBall + 1) % ballCount;
		}
	}

	if (!confirmed)
	{
		return;
	}

	if (m_Menu.GetIndex() == 2)
	{
		if (!m_ActionUsed &&
			view.availableRestBenefit)
		{
			m_Message = UiText::MustChooseRest;
			return;
		}
		GameSceneCommands::LeaveRestSite();
		return;
	}

	if (m_ActionUsed)
	{
		m_Message = UiText::RestAlreadyUsed;
		return;
	}
	if (!confirmedByUi && (m_Menu.GetIndex() == 1 || view.bossPreparation))
	{
		m_UiState.requestedAction = m_Menu.GetIndex();
		m_UiState.requestedIndex = m_SelectedBall;
		return;
	}

	if (m_Menu.GetIndex() == 0)
	{
		if (GameSceneCommands::RestHeal())
		{
			m_ActionUsed = true;
			const int recovered = GameView::CaptureRestSite().playerCurrentHp - view.playerCurrentHp;
			m_Message = "HPを" + std::to_string(recovered) + "回復しました。";
		}
		else
		{
			m_Message = UiText::HpAlreadyFull;
		}
	}
	else if (GameSceneCommands::RestUpgradeBall(m_SelectedBall))
	{
		m_ActionUsed = true;
		m_Message = UiText::BallUpgraded;
	}
	else
	{
		m_Message = UiText::BallAlreadyMax;
	}
}

/// <summary>
/// 休憩所の状態から表示用データを組み立て、利用できるサービスと選択画面を描画する。
/// </summary>
void RestSiteScene::DrawUI()
{
    const auto view=GameView::CaptureRestSite();
    LoungeServiceUi::RestModel model;
    model.hp=view.playerCurrentHp; model.maxHp=view.playerMaxHp;
    model.money=GameView::CaptureShop().playerMoney;
    model.healAmount=view.restHealAmount; model.healPercent=view.restHealPercent;
    model.canHeal=view.canRestHeal; model.availableBenefit=view.availableRestBenefit;
    model.bossPreparation=view.bossPreparation; model.used=m_ActionUsed;
    model.selectedAction=m_Menu.GetIndex(); model.message=m_Message;
    for(int index=0;index<view.deckBallCount;++index) model.deck.push_back(GameView::DeckBall(index));
    const auto intent=LoungeServiceUi::DrawRest(model,m_UiState);
    if(intent.action<0) return;
    if(intent.action==1) m_SelectedBall=intent.index;
    m_Menu.SetIndex(intent.action,3);
    m_ConfirmedByUi=true;
}


/// <summary>
/// 休憩所シーンが登録したゲームオブジェクトを破棄し、管理一覧を空にする。
/// </summary>
void RestSiteScene::Uninit()
{
	for (GameObject* gameObject : m_SceneGameObjects)
	{
		GameRuntime::DestroyObject(gameObject);
	}
	m_SceneGameObjects.clear();
}
