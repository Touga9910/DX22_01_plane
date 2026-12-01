#if defined(NDEBUG) && !defined(_DEBUG)
#pragma execution_character_set("utf-8")

#include "GameDebugController.h"
#include "GameDebugHost.h"
#include "Game.h"
#include "GameUi.h"
#include "BattleViewportLayout.h"
#include "PlayerBallText.h"
#include "PlayerDeck.h"

#include <algorithm>
#include <cfloat>

namespace
{
    constexpr std::size_t MinimumDeckSize = PlayerDeck::MinimumDeckSize;

    std::string PracticeStageLabel(const StageData& stage)
    {
        const char* kind = "通常戦";
        if (stage.stageType == StageType::MidBoss) kind = "中ボス";
        if (stage.stageType == StageType::Boss) kind = "ボス";
        return std::string(kind) + "  " + stage.DisplayName();
    }

    void DrawDescriptionTooltip(const char* text)
    {
        if (!ImGui::BeginItemTooltip()) return;
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    void DrawPracticeDeck(
        std::vector<PlayerBallData>& deck,
        const std::vector<PlayerBallData>& defaultDeck,
        const std::vector<PlayerBallData>& catalog,
        std::size_t maximumDeckSize)
    {
        ImGui::Text("%zu球（%zu〜%zu球）", deck.size(), MinimumDeckSize, maximumDeckSize);
        ImGui::SameLine();
        ImGui::BeginDisabled(defaultDeck.empty());
        if (ImGui::Button("初期デッキに戻す")) deck = defaultDeck;
        ImGui::EndDisabled();

        ImGui::BeginDisabled(catalog.empty() || deck.size() >= maximumDeckSize);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##add_practice_ball", "球を追加", ImGuiComboFlags_HeightLarge))
        {
            for (const auto& ball : catalog)
            {
                ImGui::PushID(ball.definitionId.c_str());
                if (ImGui::Selectable(PlayerBallText::GetName(ball.definitionId)))
                    deck.push_back(ball);
                DrawDescriptionTooltip(PlayerBallText::GetDescription(ball.definitionId));
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();

        auto removeIndex = deck.size();
        const ImGuiTableFlags tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
            ImGuiTableFlags_ScrollY;
        if (ImGui::BeginTable("practice_deck", 3, tableFlags, ImVec2(0, -1)))
        {
            ImGui::TableSetupColumn("球", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("強化", ImGuiTableColumnFlags_WidthFixed, 86.0f);
            ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 68.0f);
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();

            constexpr const char* upgradeLabels[] = { "+0", "+1", "+2" };
            static_assert(IM_ARRAYSIZE(upgradeLabels) == PlayerBallData::MaxUpgradeLevel + 1);
            for (std::size_t i = 0; i < deck.size(); ++i)
            {
                auto& ball = deck[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const auto color = PlayerBallText::GetColor(ball);
                ImGui::TextColored(ImVec4(color[0], color[1], color[2], 1.0f),
                    "%s", PlayerBallText::GetName(ball.definitionId));
                DrawDescriptionTooltip(PlayerBallText::GetDescription(ball.definitionId));

                ImGui::TableNextColumn();
                int level = ball.upgradeLevel;
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::Combo("##upgrade", &level, upgradeLabels, IM_ARRAYSIZE(upgradeLabels)))
                {
                    const auto definition = std::find_if(catalog.begin(), catalog.end(),
                        [&ball](const PlayerBallData& entry) { return entry.definitionId == ball.definitionId; });
                    if (definition != catalog.end())
                    {
                        ball = *definition;
                        ball.upgradeLevel = level;
                        if (level > 0) ball.status = ball.upgradeTable[level - 1];
                    }
                }

                ImGui::TableNextColumn();
                ImGui::BeginDisabled(deck.size() <= MinimumDeckSize);
                if (ImGui::SmallButton("外す")) removeIndex = i;
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (removeIndex < deck.size()) deck.erase(deck.begin() + removeIndex);
    }
}

void GameDebugController::DrawPractice(Game& game)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (m_DebugMode && !m_DebugEditorOpen)
    {
        const float hudHeight = BattleViewportLayout::Calculate(viewport->WorkSize.x, viewport->WorkSize.y).hudHeight;
        ImGui::SetNextWindowPos(GameUi::MainPosition(12.0f, hudHeight + 8.0f), ImGuiCond_Always);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin("##stage_practice_controls", nullptr, flags) && ImGui::Button("練習メニュー"))
            OpenPractice(game);
        ImGui::End();
        return;
    }
    if (!m_DebugEditorOpen) return;

    const ImVec2 size(740.0f, 620.0f);
    const ImVec2 offset((viewport->WorkSize.x - size.x) * 0.5f, (viewport->WorkSize.y - size.y) * 0.5f);
    GameUi::PrepareWindow("stage_practice", offset, size);
    if (!ImGui::Begin("ステージ練習###stage_practice", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking))
    {
        ImGui::End();
        return;
    }

    const bool validStage = m_PracticeStageIndex < m_DebugStages.size();
    const std::string selectedStage = validStage ? PracticeStageLabel(m_DebugStages[m_PracticeStageIndex]) : "選択できるステージがありません";
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::BeginDisabled(m_DebugStages.empty());
    if (ImGui::BeginCombo("##practice_stage", selectedStage.c_str(), ImGuiComboFlags_HeightLarge))
    {
        for (std::size_t i = 0; i < m_DebugStages.size(); ++i)
        {
            const auto& stage = m_DebugStages[i];
            ImGui::PushID(stage.id.c_str());
            const bool selected = i == m_PracticeStageIndex;
            if (ImGui::Selectable(PracticeStageLabel(stage).c_str(), selected))
                m_PracticeStageIndex = i;
            if (selected) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();

    const auto deckSize = m_DebugSetup.deck.size();
    ImGui::BeginDisabled(m_PracticeStageIndex >= m_DebugStages.size() ||
        deckSize < MinimumDeckSize || deckSize > PracticeMaximumDeckSize);
    if (ImGui::Button(m_DebugMode ? "この条件で練習開始" : "練習開始")) RequestStart();
    ImGui::EndDisabled();
    if (m_DebugMode)
    {
        ImGui::SameLine();
        if (ImGui::Button("同じ条件で再戦")) RequestReplay();
        if (!m_DebugBattleFinished)
        {
            ImGui::SameLine();
            if (ImGui::Button("戦闘に戻る"))
            {
                m_DebugEditorOpen = false;
                GameDebugHost::SetPaused(game, false);
                Game::ResetFrameTiming();
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("タイトルへ戻る")) RequestExit();
    if (!m_DebugMessage.empty()) ImGui::TextWrapped("%s", m_DebugMessage.c_str());
    if (!ImGui::BeginTabBar("practice_loadout"))
    {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTabItem("デッキ"))
    {
        DrawPracticeDeck(m_DebugSetup.deck, m_PracticeDefaultDeck, m_DebugBallCatalog, PracticeMaximumDeckSize);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("レリック"))
    {
        for (const auto& relic : RelicCatalog)
        {
            ImGui::Checkbox(relic.name, &m_DebugSetup.relics[static_cast<std::size_t>(relic.type)]);
            DrawDescriptionTooltip(relic.description);
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    ImGui::End();
}
#endif
