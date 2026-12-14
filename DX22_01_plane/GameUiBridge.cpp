#include "Game.h"
#include "GamePresentation.h"
#include "GamePresentationPrimitives.h"
#include "TableConfig.h"
#include "TableVisualPlacement.h"
#include "imgui/imgui.h"
#include <array>
#include "GameSettingsRuntime.h"
#include "GameRuntimeState.h"
#include "GameRewardState.h"
#include "GameBallSelectionState.h"
#include "GamePauseState.h"
#include "RunController.h"
#include "PlayerRunStatus.h"
#include "GameDebugController.h"
#include "GameRuntime.h"
#include "GameWorld.h"
#include "EnemyBall.h"
#include "BallAbilityReadiness.h"
#include "input.h"

#pragma execution_character_set("utf-8")

/// <summary>
/// 現在の設定と一時停止の状態を表示モデルにまとめ、一時停止画面の描画を依頼する。
/// </summary>
void Game::DrawPauseUI()
{
	if (m_GamePresentation == nullptr)
	{
		return;
	}

	PausePresentationModel model{};
	model.settings = m_SettingsRuntime->Current();
	model.debugMode = IsDebugMode();
#if !defined(_DEBUG)
	model.stagePractice = IsStagePracticeMode();
#endif
	model.confirmReturnToTitle =
		m_PauseState->IsReturnToTitleConfirmationActive();
	model.battleScene = GetCurrentSceneType() == SceneType::Battle;
    model.titleScene = GetCurrentSceneType() == SceneType::Title;
	model.clearRewardActive = IsClearRewardActive();
	const PausePresentationIntent intent = m_GamePresentation->DrawPause(model);

	if (intent.settingsChanged)
	{
		if (m_SettingsRuntime->Replace(intent.settings))
		{
			Input::SetVibration(0, 0.0f);
		}
	}
	if (intent.previewSceneTransition)
	{
		m_RuntimeState->Transition().RequestPreview(intent.settings.sceneTransition);
	}
	if (intent.applyDisplay)
	{
		m_PauseState->RequestDisplayApply();
		m_SettingsRuntime->SaveIfDirty();
	}
	if (intent.resume)
	{
		m_SettingsRuntime->SaveIfDirty();
		m_PauseState->ResumeAndDismissConfirmation();
	}
	if (intent.requestDebugExit)
	{
		m_DebugController->RequestExit();
	}
	if (intent.requestReturnConfirmation)
	{
		m_PauseState->RequestReturnToTitleConfirmation();
	}
	if (intent.saveAndReturnToTitle)
	{
		SaveAndReturnToTitle();
	}
	if (intent.cancelReturnToTitle)
	{
		m_PauseState->CancelReturnToTitleConfirmation();
	}
}

/// <summary>
/// 選択中の球や候補の情報を表示モデルにまとめ、球の選択画面の描画を依頼する。
/// </summary>
void Game::DrawBallSelectionUI()
{
	if (m_GamePresentation == nullptr)
	{
		return;
	}

	BallSelectionPresentationModel model{};
	model.selectedOfferIndex = GetSelectedBallOfferIndex();
	model.selectedHoldIndex = GetHeldBallOfferIndex();
	model.handHiddenRatio = m_BallSelectionState->HandHiddenRatio();
	model.selectionVisible = m_BallSelectionState->IsSelectionVisible();
	model.selectionInteractive =
		m_BallSelectionState->IsSelectionInteractive() &&
		!m_GamePresentation->IsBattleInteractionBlocked() &&
		!IsPaused() && !IsDebugEditorOpen();
	const int offerCount = GetBallOfferCount();
	model.offers.reserve(static_cast<std::size_t>(offerCount));
	model.effectiveAttacks.reserve(static_cast<std::size_t>(offerCount));
	BallAbilityReadiness::Context readiness;
	readiness.heavyStacks = GetHeavyCollisionCount();
	readiness.pierce = &GetPierceTraceState();
	readiness.reflectionStacks = CushionChargeRules::TotalStacks(GetCushionCharges());
	readiness.playerAnchorStacks = GetPlayerAnchorStacks();
	for (const auto* enemy : GameRuntime::World().GetComponents<EnemyBall>())
		if (enemy && enemy->CanParticipateInCombat())
			readiness.livingEnemyMarks.push_back(enemy->GetAnchorStacks());
	for (int index = 0; index < offerCount; ++index)
	{
		const PlayerBallData* ball = GetBallOffer(index);
		model.offers.push_back(ball);
		model.effectiveAttacks.push_back(GetEffectivePlayerBallAttack(ball));
		const auto ability = ball ? BallAbilityReadiness::Evaluate(*ball, readiness) : BallAbilityReadiness::Result{};
		model.abilityHints.push_back(ability.hint);
		model.abilityReady.push_back(ability.ready);
		model.abilityOvercharged.push_back(ability.overcharged);
	}

	const BallSelectionPresentationIntent intent =
		m_GamePresentation->DrawBallSelection(model);
	m_BallSelectionState->ApplyPresentationSelection(
		intent.selectedOfferIndex,
		intent.selectedHoldIndex,
		offerCount);
	if (intent.selectionChanged)
	{
		ApplySelectedBallPreview();
	}
	if (intent.confirmSelection)
	{
		m_BallSelectionState->ConfirmSelection(offerCount);
	}
}

/// <summary>
/// クリア報酬と盤面上の表示位置をまとめ、報酬画面の描画を依頼する。
/// </summary>
void Game::DrawClearRewardUI()
{
	if (m_GamePresentation == nullptr)
	{
		return;
	}

	ClearRewardPresentationModel model{};
    model.midBossRelicSelectionActive = m_RewardState->IsMidBossRelicSelectionActive();
    // ポケットの切欠きより内側のクロスを投影し、影・枠込みの報酬パネルを収める。
    std::array<RewardFieldLayout::Point,4> cloth{};
    const float x=TableConfig::GetFieldWidth()*0.5f-RewardFieldLayout::ClothInset;
    const float z=TableConfig::GetFieldDepth()*0.5f-RewardFieldLayout::ClothInset;
    const DirectX::SimpleMath::Vector3 corners[]={{-x,TableVisualPlacement::FeltHeight,z},
        {x,TableVisualPlacement::FeltHeight,z},{x,TableVisualPlacement::FeltHeight,-z},
        {-x,TableVisualPlacement::FeltHeight,-z}};
    bool projected=true;
    for(int i=0;i<4;++i)
    {
        ImVec2 point;
        if (!GamePresentationPrimitives::TryProjectToScreen(corners[i],point)) { projected=false; break; }
        cloth[i]={point.x,point.y};
    }
    if(projected) model.fieldBounds=RewardFieldLayout::Fit(cloth,RewardFieldLayout::CanvasWidth,
        model.midBossRelicSelectionActive ? RewardFieldLayout::RelicCanvasHeight : RewardFieldLayout::CanvasHeight);

	model.stageRewardMoney = m_RunController->GetCurrentStageRewardMoney();
	model.playerMoney = m_RunController->Status().money;
	model.playerCurrentHp = m_RunController->Status().currentHp;
	model.playerMaxHp = m_RunController->Status().maxHp;
	model.clearRewardChosen = m_RewardState->IsChosen();
	model.rewardBallAcquired = IsClearRewardBallAcquired();
	model.rewardBallCost = GetClearRewardBallCost();
	model.selectedRelicOfferIndex = m_RewardState->SelectedRelicOfferIndex();
	model.selectedRewardIndex = m_RewardState->SelectedRewardIndex();
	model.selectedRewardBallIndex = m_RewardState->SelectedRewardBallIndex();
	model.extraMoneyAmount = kClearRewardExtraMoney;
	model.rewardMessage = m_RewardState->Message();
    if (model.rewardBallAcquired) model.acquisition = GetLastBallAcquisition();
	for (int index = 0; index < GetMidBossRelicOfferCount(); ++index)
	{
		model.relicOffers.push_back(GetMidBossRelicOffer(index));
	}
	for (int index = 0; index < GetClearRewardBallOfferCount(); ++index)
	{
		model.newBallOffers.push_back(GetClearRewardBallOffer(index));
	}
	const int targetCount = GetDeckBallCount();
	model.upgradeTargets.reserve(static_cast<std::size_t>(targetCount));
	for (int index = 0; index < targetCount; ++index)
	{
		model.upgradeTargets.push_back({
			GetDeckBall(index),
			GetClearRewardUpgradeCost(index),
			});
	}

	const ClearRewardPresentationIntent intent =
		m_GamePresentation->DrawClearReward(model);
	m_RewardState->ApplyPresentationSelection(
		intent.selectedRelicOfferIndex,
		intent.selectedRewardIndex,
		intent.selectedRewardBallIndex);
	if (intent.confirm)
	{
		m_RewardState->RequestConfirmation();
	}
	if (intent.skip) m_RewardState->RequestSkip();
	m_RewardState->SetModalOpen(intent.modalOpen);
}
