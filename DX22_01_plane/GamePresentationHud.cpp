#include "GamePresentation.h"
#include "GamePresentationPrimitives.h"
#include "Game.h"
#include "BattleController.h"
#include "BattleViewportLayout.h"
#include "BattleReadyPanel.h"
#include "Camera.h"
#include "GameRuntime.h"
#include "GameWorld.h"
#include "PlayerBall.h"
#include "EnemyBall.h"
#include "EnemyText.h"
#include "PlayerBallData.h"
#include "PlayerBallText.h"
#include "GameUi.h"
#include "GoldUi.h"
#include "BattleHudIcons.h"
#include "imgui/imgui.h"

#pragma execution_character_set("utf-8")

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace GamePresentationPrimitives;

namespace
{
/// <summary>
/// 山札や捨て札の枚数を示すボタンを描画し、クリックされたかを返す。
/// </summary>
bool DrawPileButton(
	const char* id,
	const char* label,
	int count,
	ImU32 accent,
	const ImVec2& size)
{
	const ImVec2 position = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton(id, size);
	const bool hovered = ImGui::IsItemHovered();
	const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
	if (hovered)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}

	ImDrawList* drawList = ImGui::GetWindowDrawList();
	if (hovered)
	{
		drawList->AddRectFilled(position,
			ImVec2(position.x + size.x, position.y + size.y),
			IM_COL32(26, 37, 51, 120), 6.0f);
	}

	const float scale = size.y / 54.0f;
	for (int layer = 2; layer >= 0; --layer)
	{
		const float offset = static_cast<float>(layer) * 2.5f * scale;
		const ImVec2 cardMin(position.x + 7.0f * scale + offset,
			position.y + 8.0f * scale - offset);
		const ImVec2 cardMax(position.x + 35.0f * scale + offset,
			position.y + 47.0f * scale - offset);
		drawList->AddRectFilled(
			cardMin, cardMax,
			layer == 0 ? IM_COL32(25, 34, 46, 255) : IM_COL32(48, 59, 73, 255),
			4.0f);
		drawList->AddRect(
			cardMin, cardMax,
			layer == 0 ? accent : IM_COL32(96, 108, 126, 220),
			4.0f, 0, hovered && layer == 0 ? 2.0f : 1.0f);
	}

	char countText[24]{};
	sprintf_s(countText, "%d", count);
	const float countFontSize = (std::min)(ImGui::GetFontSize(), 20.0f) * scale;
	const ImVec2 countTextSize = ImGui::GetFont()->CalcTextSizeA(
		countFontSize, size.x, 0.0f, countText);
	const float badgeWidth = (std::max)(22.0f * scale, countTextSize.x + 8.0f * scale);
	const float badgeHeight = (std::max)(22.0f * scale, countTextSize.y + 4.0f * scale);
	const ImVec2 badgeMax(position.x + size.x - 1.0f, position.y + size.y - 1.0f);
	const ImVec2 badgeMin(badgeMax.x - badgeWidth, badgeMax.y - badgeHeight);
	drawList->AddRectFilled(badgeMin, badgeMax, IM_COL32(9, 15, 23, 250), badgeHeight * 0.5f);
	drawList->AddRect(badgeMin, badgeMax, accent, badgeHeight * 0.5f);
	drawList->AddText(
		ImGui::GetFont(),
		countFontSize,
		ImVec2(badgeMin.x + (badgeWidth - countTextSize.x) * 0.5f,
			badgeMin.y + (badgeHeight - countTextSize.y) * 0.5f),
		IM_COL32(255, 255, 255, 255),
		countText);
	if (hovered)
	{
		ImGui::SetTooltip(PresentationUtf8(u8"%s: %d枚\nクリックで一覧を見る"), label, count);
	}
	return clicked;
}
}

namespace
{
/// <summary>
/// 装甲ボスと取り巻きの状態、予告ダメージやシールドをパネルに描画する。
/// </summary>
void DrawBossEncounterPanel(Game& game, const ImGuiViewport* viewport, float hudHeight)
{
    EnemyBall* boss = nullptr;
    int minionDamage = 0, living = 0;
    for (auto* enemy : GameRuntime::World().GetComponents<EnemyBall>())
    {
        if (enemy->IsArmorBoss() && enemy->CanParticipateInCombat()) boss = enemy;
        if (enemy->IsBossMinion() && enemy->CanParticipateInCombat())
        {
            ++living;
            if (enemy->GetPlannedAction()==EnemyActionType::NormalAttack && !enemy->IsStunned()) ++minionDamage;
        }
    }
    if (!boss) return;
    const char* intent = PresentationUtf8(u8"通常攻撃");
    switch (boss->BossTurn().intent)
    {
    case BossEncounterRules::Intent::Prepare: intent=PresentationUtf8(u8"構え → 次は強攻撃4"); break;
    case BossEncounterRules::Intent::Strong: intent=PresentationUtf8(u8"強攻撃！ Breakで中断"); break;
    case BossEncounterRules::Intent::Summon: intent=PresentationUtf8(u8"召集：取り巻きを2体補充"); break;
    default: break;
    }
    const auto& armor = boss->GetBossState();
    const int damage = BossEncounterRules::BossDamage(boss->BossTurn(),armor);
    const int shield = game.GetPlayerShield();
    char header[256]{};
    std::snprintf(header,sizeof(header),PresentationUtf8(u8"%s  HP %d/%d   装甲 %d/2   BREAK %d"),
        EnemyLabel(boss->GetEnemyId()),boss->GetHP(),boss->GetMaxHP(),armor.armor,armor.shotsRemaining);
    const float panelWidth=(std::min)(
        (std::max)(450.0f,std::ceil(ImGui::CalcTextSize(header).x+ImGui::GetStyle().WindowPadding.x*2+2)),
        (std::max)(1.0f,viewport->WorkSize.x-40.0f));
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x+viewport->WorkSize.x-panelWidth-20,
        viewport->WorkPos.y+hudHeight+6),ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.88f);
    ImGui::SetNextWindowSize(ImVec2(panelWidth,0),ImGuiCond_Always);
    if (ImGui::Begin("##boss_encounter_intent",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(1,0.65f,0.2f,1));
        ImGui::TextWrapped("%s",header);
        ImGui::PopStyleColor();
        ImGui::TextWrapped(PresentationUtf8(u8"予告：%s   本体%d + 取り巻き%d"),armor.IsBroken() ? PresentationUtf8(u8"BREAK中：本体攻撃なし") : intent,damage,minionDamage);
        if (armor.IsBroken())
            ImGui::TextWrapped("%s",PresentationUtf8(u8"BREAK復帰後：次のショットに強攻撃4（再BREAKで中断）"));
        if (armor.shotsRemaining==1 && boss->BossTurn().advanceSummonConsumed)
            ImGui::TextWrapped("%s",PresentationUtf8(u8"前借り補充済み：取り巻きを残して次の中断を準備"));
        ImGui::Text(PresentationUtf8(u8"合計%d / 現在シールド%d / 取り巻き%d体"),damage+minionDamage,shield,living);
        ImGui::TextWrapped("%s",PresentationUtf8(u8"黄色の敵・残骸を本体へ：Armor-1 / 固定4ダメージ"));
    }
    ImGui::End();
}
}

/// <summary>
/// 戦闘中のHUDを描画し、デッキやレリックの一覧表示を操作できるようにする。
/// </summary>
void GamePresentation::DrawBattleHud(Game& game)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 workPosition = viewport->WorkPos;
	const ImVec2 workSize = viewport->WorkSize;
	const ImGuiWindowFlags fixedFlags =
		ImGuiWindowFlags_NoDecoration |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoDocking |
		ImGuiWindowFlags_NoNavFocus |
		ImGuiWindowFlags_NoScrollbar |
		ImGuiWindowFlags_NoScrollWithMouse |
		ImGuiWindowFlags_NoBackground;
	const float hudHeight = BattleViewportLayout::Calculate(
		workSize.x, workSize.y).hudHeight;
	const ImVec2 hudPosition(workPosition.x, workPosition.y);
    DrawBossEncounterPanel(game,viewport,hudHeight);
	const ImU32 panelBackground = IM_COL32(7, 24, 25, 240);
	const ImU32 panelBorder = IM_COL32(137, 115, 72, 220);

	const auto players = GameRuntime::World().GetComponents<PlayerBall>();
	const int currentHp = players.empty() || players[0] == nullptr
		? game.GetPlayerCurrentHp()
		: players[0]->GetHP();
	const int maxHp = (std::max)(1, game.GetPlayerMaxHp());
	const float hpRatio = std::clamp(
		static_cast<float>(currentHp) / static_cast<float>(maxHp),
		0.0f,
		1.0f);

	const bool compact = workSize.x < 1440.0f;
	const int areaGoal = (std::max)(1, game.GetNormalRouteAreaGoal());
	const int area = std::clamp(game.GetAreaProgress(), 0, areaGoal);
	const BattleController* controller = game.GetBattleControllerDiagnostics();
	char progressText[192]{};
	if (controller != nullptr && controller->IsPhasePrototype())
	{
		const bool finalPhase = controller->GetTotalPhases() > 0 &&
			controller->GetCurrentPhase() >= controller->GetTotalPhases();
		if (finalPhase)
		{
			sprintf_s(progressText,
				compact
				? PresentationUtf8(u8"進行 %d/%d  F%d/%d  最終波")
				: PresentationUtf8(u8"進行 %d / %d    PHASE %d / %d    最終波"),
				area, areaGoal, controller->GetCurrentPhase(), controller->GetTotalPhases());
		}
		else
		{
			sprintf_s(progressText,
				compact
				? PresentationUtf8(u8"進行 %d/%d  F%d/%d  次%dT")
				: PresentationUtf8(u8"進行 %d / %d    PHASE %d / %d    次まで %dターン"),
				area, areaGoal, controller->GetCurrentPhase(),
				controller->GetTotalPhases(), controller->GetTurnsUntilNextPhase());
		}
	}
	else
	{
		sprintf_s(progressText,
			compact ? "PROGRESS %d/%d  LEGACY" : "PROGRESS %d / %d    LEGACY BATTLE",
			area, areaGoal);
	}

	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(hudPosition);
	ImGui::SetNextWindowSize(ImVec2(workSize.x, hudHeight));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 7.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(compact ? 4.0f : 7.0f, 4.0f));
	if (ImGui::Begin("##battle_top_bar", nullptr, fixedFlags))
	{
		ImDrawList* draw = ImGui::GetWindowDrawList();
		draw->AddRectFilled(hudPosition,
			ImVec2(hudPosition.x + workSize.x, hudPosition.y + hudHeight),
			panelBackground);
		draw->AddLine(
			ImVec2(hudPosition.x, hudPosition.y + hudHeight - 1.0f),
			ImVec2(hudPosition.x + workSize.x, hudPosition.y + hudHeight - 1.0f),
			panelBorder, 1.0f);

		using BattleHudIcons::Kind;
		constexpr float controlHeight = 32.0f;
		const float rowY = (hudHeight - controlHeight) * 0.5f;
		const float textY = rowY + (controlHeight - ImGui::GetTextLineHeight()) * 0.5f;
		ImGui::SetCursorPosY(rowY + 2.0f);
		BattleHudIcons::Status(Kind::Heart, IM_COL32(245, 112, 111, 255),
			PresentationUtf8(u8"HP：現在の体力 / 最大体力"));
		ImGui::SameLine();
		ImGui::SetCursorPosY(textY);
		ImGui::TextColored(ImVec4(1.0f, 0.46f, 0.42f, 1.0f),
			"%d / %d", currentHp, maxHp);
		ImGui::SameLine();
		const float hpBarHeight = 9.0f;
		ImGui::SetCursorPosY(rowY + (controlHeight - hpBarHeight) * 0.5f);
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram,
			ImVec4(0.92f, 0.25f, 0.22f, 1.0f));
		ImGui::ProgressBar(hpRatio,
			ImVec2(compact ? 68.0f : 104.0f, hpBarHeight), "");
		ImGui::PopStyleColor();
		ImGui::SameLine();
		ImGui::SetCursorPosY(rowY + 2.0f);
		BattleHudIcons::Status(Kind::Shield, IM_COL32(117, 208, 241, 255),
			PresentationUtf8(u8"シールド：このターン中、HPの代わりにダメージを受けます"));
		ImGui::SameLine();
		ImGui::SetCursorPosY(textY);
		ImGui::TextColored(ImVec4(0.45f, 0.82f, 1.0f, 1.0f),
			"%d", game.GetPlayerShield());

		const float relicWidth = (std::max)(62.0f, 46.0f +
			ImGui::CalcTextSize(std::to_string(game.GetOwnedRelicCount()).c_str()).x);
		constexpr float deckWidth = 40.0f;
		constexpr float guideWidth = 40.0f;
		constexpr float cameraWidth = 40.0f;
		constexpr float settingsWidth = 40.0f;
#if defined(_DEBUG)
		const char* debugLabel = compact
			? "DBG##battle_debug"
			: PresentationUtf8(u8"デバッグ##battle_debug");
		const char* debugVisibleLabel = compact
			? "DBG"
			: PresentationUtf8(u8"デバッグ");
		const float debugWidth = ImGui::GetFrameHeight() +
			ImGui::GetStyle().ItemInnerSpacing.x +
			ImGui::CalcTextSize(debugVisibleLabel).x;
		constexpr float rightItemGaps = 6.0f;
#else
		constexpr float debugWidth = 0.0f;
		constexpr float rightItemGaps = 5.0f;
#endif
		const float moneyWidth = GoldUi::Width(game.GetPlayerMoney(), 26.0f, ImGui::GetFontSize());
		const float rightWidth = moneyWidth +
			relicWidth + deckWidth + guideWidth + cameraWidth + settingsWidth + debugWidth +
			ImGui::GetStyle().ItemSpacing.x * rightItemGaps;
		const float itemSpacing = ImGui::GetStyle().ItemSpacing.x;
		const float progressMinimum = ImGui::GetItemRectMax().x - hudPosition.x + itemSpacing;
		const float controlsStart = (std::max)(progressMinimum, workSize.x - rightWidth - 10.0f);
		const float progressMaximum = controlsStart - itemSpacing;
		if (progressMaximum > progressMinimum)
		{
			const ImVec2 progressSize = ImGui::CalcTextSize(progressText);
			const float textWidth = (std::min)(progressSize.x, progressMaximum - progressMinimum);
			const float progressStart = std::clamp((workSize.x - progressSize.x) * 0.5f,
				progressMinimum, progressMaximum - textWidth);
			ImGui::SameLine(progressStart);
			ImGui::SetCursorPosY(textY);
			ImGui::PushClipRect(hudPosition,
				ImVec2(hudPosition.x + progressMaximum, hudPosition.y + hudHeight), true);
			ImGui::TextUnformatted(progressText);
			ImGui::PopClipRect();
		}

		ImGui::SameLine(controlsStart);
		ImGui::SetCursorPosY(rowY + 3.0f);
		GoldUi::Draw(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(),
			game.GetPlayerMoney(), 26.0f, ImGui::GetFontSize());
		ImGui::Dummy(ImVec2(moneyWidth, controlHeight - 3.0f));
		ImGui::SameLine();
		ImGui::SetCursorPosY(rowY);
		if (BattleHudIcons::Button("##relic_list", Kind::Relic, PresentationUtf8(u8"所持レリックの一覧"),
			ImVec2(relicWidth,controlHeight),m_RelicListOpen,game.GetOwnedRelicCount()))
		{
			m_RelicListOpen = !m_RelicListOpen;
		}
		ImGui::SameLine();
		if (BattleHudIcons::Button("##deck_list", Kind::Deck, PresentationUtf8(u8"デッキの一覧"),
			ImVec2(deckWidth,controlHeight),m_DeckListOpen))
		{
			m_DeckListView = DeckListView::All;
			m_DeckListOpen = true;
			m_BattleDeckGallery = {true};
		}
		ImGui::SameLine();
		const bool inhibitControls = game.IsPaused() || game.IsDebugEditorOpen() ||
			IsBattleInteractionBlocked() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) ||
			game.GetBattleState() == BattleState::AimingPower ||
			(!players.empty() && players.front() && players.front()->IsPowerDragging());
		ImGui::BeginDisabled(inhibitControls);
		const bool guideActive = m_TutorialActive;
		if (BattleHudIcons::Button("##battle_guide", Kind::Guide,
			guideActive ? PresentationUtf8(u8"ガイドを閉じる（F1）") : PresentationUtf8(u8"ガイドを表示（F1）"),
			ImVec2(guideWidth,controlHeight),guideActive))
			ToggleTutorial();
		ImGui::SameLine();
		Camera& camera = GameRuntime::MainCamera();
		const char* cameraLabel = camera.IsBattleViewOblique()
			? PresentationUtf8(u8"真上視点へ切り替え") : PresentationUtf8(u8"斜め視点へ切り替え");
		if (BattleHudIcons::Button("###battle_camera",Kind::Camera,cameraLabel,
			ImVec2(cameraWidth,controlHeight),false,-1,camera.IsBattleViewOblique()))
			camera.ToggleBattleView();
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (BattleHudIcons::Button("##settings",Kind::Settings,PresentationUtf8(u8"設定・一時停止"),
			ImVec2(settingsWidth,controlHeight)))
		{
			game.RequestPauseToggle();
		}
#if defined(_DEBUG)
		ImGui::SameLine();
		ImGui::Checkbox(debugLabel, &GameUi::showDebugger);
#endif
	}
	ImGui::End();
	ImGui::PopStyleVar(2);

	const float pileHeight = BattleViewportLayout::CalculatePileHeight(workSize.y);
	const ImVec2 pileSize(pileHeight, pileHeight);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(ImVec2(
		workPosition.x + 16.0f,
		workPosition.y + workSize.y - pileSize.y - BattleViewportLayout::BottomHudMargin));
	ImGui::SetNextWindowSize(pileSize);
	if (ImGui::Begin("##draw_pile_hud", nullptr, fixedFlags | ImGuiWindowFlags_NoBackground))
	{
		if (DrawPileButton(
			"draw_pile_button",
			"山札",
			game.GetPlayerDeckCount(),
			IM_COL32(88, 169, 255, 255),
			pileSize))
		{
			m_DeckListView = DeckListView::DrawPile;
			m_DeckListOpen = true;
			m_BattleDeckGallery = {true};
		}
	}
	ImGui::End();

	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(ImVec2(
		workPosition.x + workSize.x - pileSize.x - 16.0f,
		workPosition.y + workSize.y - pileSize.y - BattleViewportLayout::BottomHudMargin));
	ImGui::SetNextWindowSize(pileSize);
	if (ImGui::Begin("##discard_pile_hud", nullptr, fixedFlags | ImGuiWindowFlags_NoBackground))
	{
		if (DrawPileButton(
			"discard_pile_button",
			"捨て札",
			game.GetPlayerDiscardCount(),
			IM_COL32(205, 118, 255, 255),
			pileSize))
		{
			m_DeckListView = DeckListView::DiscardPile;
			m_DeckListOpen = true;
			m_BattleDeckGallery = {true};
		}
	}
	ImGui::End();
	ImGui::PopStyleVar();

	if (game.IsShotPreparationInputEnabled())
	{
		const PlayerBallData* selected = game.GetBallOffer(
			game.GetSelectedBallOfferIndex());
		if (selected != nullptr)
		{
			const auto ready = BattleReadyPanelLayout::Calculate(viewport, selected);
			ImGui::SetNextWindowViewport(viewport->ID);
			ImGui::SetNextWindowPos(ready.position);
			ImGui::SetNextWindowSize(ready.size);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, BattleReadyPanelLayout::Padding());
			if (ImGui::Begin("##selected_ball_compact", nullptr,
				fixedFlags | ImGuiWindowFlags_NoInputs))
			{
				ImDrawList* draw = ImGui::GetWindowDrawList();
				draw->AddRectFilled(ready.position,
					ImVec2(ready.position.x + ready.size.x, ready.position.y + ready.size.y),
					IM_COL32(7, 17, 27, 220), 8.0f);
				ImGui::TextUnformatted(ready.title);
				if (!ready.hintOnNewLine) ImGui::SameLine();
				ImGui::TextDisabled("%s", BattleReadyPanelLayout::Hint());
			}
			ImGui::End();
			ImGui::PopStyleVar();
		}
	}

	if (m_DeckListOpen)
	{
		DrawDeckList(game);
	}
	if (m_RelicListOpen && !m_DeckListOpen)
	{
		DrawRelicList(game);
	}
}

/// <summary>
/// デッキに含まれる球の一覧をオーバーレイに描画する。
/// </summary>
void GamePresentation::DrawDeckList(Game& game)
{
	int count = 0;
	const auto ballAt = [&](int index) -> const PlayerBallData*
	{
		switch (m_DeckListView)
		{
		case DeckListView::DrawPile: return game.GetDrawPileBall(index);
		case DeckListView::DiscardPile: return game.GetDiscardPileBall(index);
		default: return game.GetDeckBall(index);
		}
	};
	switch (m_DeckListView)
	{
	case DeckListView::DrawPile: count = game.GetPlayerDeckCount(); break;
	case DeckListView::DiscardPile: count = game.GetPlayerDiscardCount(); break;
	default: count = game.GetDeckBallCount(); break;
	}
	std::vector<DeckGalleryPresentation::Entry> entries;
	entries.reserve(count);
	for (int index = 0; index < count; ++index)
	{
		const auto* ball = ballAt(index);
		const bool used = ball && ball->definitionId == "player_healing" && game.HealingBallUsed();
		entries.push_back({ball, true, -1, used});
	}
	const char* tabs[] = {"すべて", "残り札", "捨て札"};
	ImGui::BeginDisabled(game.IsPaused() || game.IsDebugEditorOpen());
	const auto intent = DeckGalleryPresentation::Draw(
		"##battle_deck_gallery", DeckGalleryPresentation::Mode::Inspect,
		entries, m_BattleDeckGallery, -1,
		{tabs, IM_ARRAYSIZE(tabs), static_cast<int>(m_DeckListView)});
	ImGui::EndDisabled();
	m_DeckListOpen = m_BattleDeckGallery.open;
	if (intent.filterIndex >= 0 && intent.filterIndex < IM_ARRAYSIZE(tabs))
	{
		m_DeckListView = static_cast<DeckListView>(intent.filterIndex);
		m_BattleDeckGallery.selectedIndex = -1;
		m_BattleDeckGallery.focusedIndex = -1;
	}
}

/// <summary>
/// 所持レリックの一覧と説明をオーバーレイに描画する。
/// </summary>
void GamePresentation::DrawRelicList(Game& game)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float overlayWidth = std::clamp(
		viewport->WorkSize.x - 32.0f, 280.0f, 362.0f);
	const float overlayHeight = std::clamp(
		viewport->WorkSize.y - 164.0f, 200.0f, 360.0f);
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(ImVec2(
		viewport->WorkPos.x + 16.0f,
		viewport->WorkPos.y + 138.0f));
	ImGui::SetNextWindowSize(ImVec2(overlayWidth, overlayHeight));
	ImGui::SetNextWindowBgAlpha(0.96f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(112, 190, 166, 255));
	const ImGuiWindowFlags flags =
		ImGuiWindowFlags_NoDecoration |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoDocking;
	if (ImGui::Begin("##relic_list_overlay", nullptr, flags))
	{
		ImGui::Text("レリック一覧  %d", game.GetOwnedRelicCount());
		ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 26.0f);
		if (ImGui::SmallButton("X##close_relic"))
		{
			m_RelicListOpen = false;
		}
		ImGui::Separator();
		ImGui::BeginChild("relic_list_rows", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
		bool found = false;
		for (int index = 0; index < game.GetRelicCount(); ++index)
		{
			const RelicDefinition* relic = game.GetRelic(index);
			if (relic == nullptr || !game.HasRelic(relic->type)) continue;
			found = true;
			ImGui::PushID(index);
			ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.80f, 1.0f), "%s", relic->name);
			ImGui::TextWrapped("%s", relic->description);
			ImGui::Separator();
			ImGui::PopID();
		}
		if (!found)
		{
			ImGui::TextDisabled("レリックはまだありません。");
		}
		ImGui::EndChild();
	}
	ImGui::End();
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
}
