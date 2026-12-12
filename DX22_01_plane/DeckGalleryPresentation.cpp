#include "DeckGalleryPresentation.h"

#include "BallCardPresentation.h"
#include "BallUpgradePresentationData.h"
#include "GoldUi.h"
#include "IllustratedUi.h"
#include "PlayerBallText.h"

#include <algorithm>
#include <string>

#pragma execution_character_set("utf-8")

namespace
{
    using DeckGalleryPresentation::Entry;
    using DeckGalleryPresentation::Mode;
    using DeckGalleryPresentation::State;
    using DeckGalleryPresentation::Intent;
    using DeckGalleryPresentation::Filters;
    using DeckGalleryPresentation::SortOrder;
    using IllustratedUi::Cream;
    using IllustratedUi::Gold;

    constexpr ImU32 Muted = IM_COL32(179, 194, 182, 255);
    constexpr ImU32 PanelFill = IM_COL32(16, 28, 35, 255);
    constexpr ImU32 FrameGold = IM_COL32(172, 125, 59, 255);
    const ImGuiContext* backShortcutContext = nullptr;
    int backShortcutFrame = -2;

    ImVec2 Offset(ImVec2 position, float x, float y)
    {
        return ImVec2(position.x + x, position.y + y);
    }

    void Text(ImDrawList* draw, ImVec2 position, float size, const char* value, ImU32 color = Cream)
    {
        draw->AddText(ImGui::GetFont(), size, position, color, value);
    }

    void CenteredText(ImDrawList* draw, ImVec2 center, float size, const char* value, ImU32 color = Cream)
    {
        const float width = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, value).x;
        Text(draw, Offset(center, -width * 0.5f, -size * 0.5f), size, value, color);
    }

    bool Button(const char* id, const char* label, ImVec2 position, ImVec2 size, float scale, bool primary = false)
    {
        ImGui::SetCursorScreenPos(position);
        const bool clicked = ImGui::InvisibleButton(id, size);
        const bool hovered = ImGui::IsItemHovered();
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 maximum = Offset(position, size.x, size.y);
        const ImU32 fill = primary ? (hovered ? Gold : IM_COL32(206, 151, 62, 255))
            : (hovered ? IM_COL32(83, 56, 33, 255) : IM_COL32(46, 34, 28, 255));
        draw->AddRectFilled(position, maximum, fill, 6 * scale);
        draw->AddRect(position, maximum, hovered || primary ? Gold : FrameGold, 6 * scale);
        CenteredText(draw, Offset(position, size.x * 0.5f, size.y * 0.5f), 19 * scale, label,
            primary ? IM_COL32(38, 24, 15, 255) : Cream);
        return clicked;
    }

    void DrawTableBackdrop(const ImGuiViewport& viewport, float scale)
    {
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 position = viewport.WorkPos;
        const ImVec2 maximum = Offset(position, viewport.WorkSize.x, viewport.WorkSize.y);
        draw->AddRectFilled(position, maximum, IM_COL32(13, 17, 16, 255));
        const float rail = 15 * scale;
        draw->AddRectFilled(Offset(position, rail * 0.25f, rail * 0.25f),
            Offset(maximum, -rail * 0.25f, -rail * 0.25f), IM_COL32(73, 43, 29, 255), 15 * scale);
        const ImVec2 feltStart = Offset(position, rail, rail);
        const ImVec2 feltEnd = Offset(maximum, -rail, -rail);
        draw->AddRectFilledMultiColor(feltStart, feltEnd, IM_COL32(15, 56, 45, 255),
            IM_COL32(9, 48, 40, 255), IM_COL32(8, 36, 32, 255), IM_COL32(7, 41, 36, 255));
        draw->AddRect(feltStart, feltEnd, FrameGold, 3 * scale);
        const float pocketX[] = {feltStart.x, (feltStart.x + feltEnd.x) * 0.5f, feltEnd.x};
        const float pocketY[] = {feltStart.y, feltEnd.y};
        for (float x : pocketX)
            for (float y : pocketY)
            {
                draw->AddCircleFilled(ImVec2(x, y), 12 * scale, IM_COL32(10, 18, 17, 255));
                draw->AddCircle(ImVec2(x, y), 12 * scale, FrameGold);
            }
    }

    bool ActivationHeld()
    {
        return ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_KeypadEnter) ||
            ImGui::IsKeyDown(ImGuiKey_Space) || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) ||
            ImGui::IsKeyDown(ImGuiKey_Escape) || ImGui::IsKeyDown(ImGuiKey_Backspace) ||
            ImGui::IsKeyDown(ImGuiKey_GamepadFaceRight);
    }

    bool ActivatePressed()
    {
        return ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
            ImGui::IsKeyPressed(ImGuiKey_Space, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false);
    }

    bool BackPressed()
    {
        return ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
    }

    bool UpPressed()
    {
        return ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_W) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp);
    }

    bool DownPressed()
    {
        return ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_S) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown);
    }

    int MoveFocus(int columns)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_A) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft))
            return -1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_D) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight))
            return 1;
        if (UpPressed()) return -columns;
        if (DownPressed()) return columns;
        return 0;
    }

    void ClearSelection(State& state)
    {
        state.selectedIndex = -1;
        state.selectedInstanceId = 0;
    }

    // 呼び出し側のentriesを変更せず、元indexの対応を保った表示順を作る。
    // 同じソートキーの球は元の順を維持し、重複球の表示を安定させる。
    void SortVisible(std::vector<int>& visible, const std::vector<Entry>& entries, SortOrder order)
    {
        if (order == SortOrder::Original) return;
        std::stable_sort(visible.begin(), visible.end(), [&](int left, int right) {
            const auto& a = *entries[left].ball;
            const auto& b = *entries[right].ball;
            if (order == SortOrder::Category)
            {
                if (a.category != b.category) return a.category < b.category;
                return a.definitionId < b.definitionId;
            }
            if (order == SortOrder::Upgrade) return a.upgradeLevel > b.upgradeLevel;
            return a.status.attack > b.status.attack;
        });
    }

    bool CanConfirm(const Entry& entry, Mode mode, int money)
    {
        return entry.available && (money < 0 || entry.cost <= money) &&
            (mode != Mode::Upgrade || entry.ball->CanUpgrade());
    }

    void LabelCost(ImDrawList* draw, ImVec2 center, int cost, float scale)
    {
        const float width = GoldUi::Width(cost, 23 * scale, 17 * scale);
        GoldUi::Draw(draw, Offset(center, -width * 0.5f, -11.5f * scale), cost, 23 * scale, 17 * scale);
    }

    int DrawGrid(ImVec2 position, ImVec2 size, float scale, Mode mode,
        const std::vector<Entry>& entries, const std::vector<int>& visible, State& state,
        int money, bool inspector, bool covered, bool keyboard, bool enabled, bool resetScroll,
        bool selectionHasRoom)
    {
        ImGui::SetCursorScreenPos(position);
        if (resetScroll) ImGui::SetNextWindowScroll(ImVec2(0, 0));
        ImGui::BeginDisabled(covered || !enabled);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoNavInputs |
            (covered ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        const bool exists = ImGui::BeginChild("##deck_grid", size, ImGuiChildFlags_None, flags);
        ImGui::PopStyleColor();
        int clicked = -1;
        const PlayerBallData* hoverPreview = nullptr;
        ImVec2 previewPosition, previewSize;
        if (exists && visible.empty())
        {
            ImGui::SetCursorPos(ImVec2(8 * scale, 10 * scale));
            ImGui::TextUnformatted("ボールがありません");
        }
        if (exists && !visible.empty())
        {
            const float gap = 14 * scale;
            const float width = (std::max)(1.0f, size.x - ImGui::GetStyle().ScrollbarSize);
            const int columns = std::clamp(static_cast<int>((width + gap) / (216 * scale + gap)),
                1, inspector ? 4 : 5);
            const float cellWidth = (width + gap) / columns;
            const float cardWidth = (std::min)(cellWidth - gap, 252 * scale);
            const float cardHeight = cardWidth * 4 / 3;
            const bool materials = mode == Mode::SelectMaterials;
            const bool showPrices = mode != Mode::Inspect && !materials && money >= 0;
            const float rowHeight = cardHeight + (materials ? 26 * scale : showPrices ? 28 * scale : 0) + gap;
            const ImVec2 origin = ImGui::GetCursorScreenPos();

            const auto focused = std::find(visible.cbegin(), visible.cend(), state.focusedIndex);
            int slot = focused == visible.cend() ? 0 : static_cast<int>(focused - visible.cbegin());
            const int movement = keyboard && !covered ? MoveFocus(columns) : 0;
            if (movement != 0)
                slot = std::clamp(slot + movement, 0, static_cast<int>(visible.size()) - 1);
            state.focusedIndex = visible[slot];
            if (keyboard && !covered && ActivatePressed())
            {
                const auto& focusedEntry = entries[state.focusedIndex];
                if (!materials || (focusedEntry.available && (selectionHasRoom || focusedEntry.selected)))
                    clicked = state.focusedIndex;
            }

            for (int i = 0; i < static_cast<int>(visible.size()); ++i)
            {
                const int index = visible[i];
                const Entry& entry = entries[index];
                const float x = (i % columns) * cellWidth + (cellWidth - gap - cardWidth) * 0.5f;
                const float y = (i / columns) * rowHeight;
                const ImVec2 cardPosition = Offset(origin, x, y);
                const ImVec2 cardSize(cardWidth, cardHeight);
                ImGui::SetCursorScreenPos(cardPosition);
                ImGui::PushID(index);
                const bool selectable = !materials || (entry.available && (selectionHasRoom || entry.selected));
                ImGui::BeginDisabled(!selectable);
                if (ImGui::InvisibleButton("##ball", cardSize)) clicked = index;
                const bool hovered = ImGui::IsItemHovered(materials
                    ? ImGuiHoveredFlags_AllowWhenDisabled : ImGuiHoveredFlags_None);
                if (hovered && selectable) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::EndDisabled();
                if (state.showCardHoverPreview && !covered && hovered && ImGui::IsItemVisible())
                {
                    hoverPreview = entry.ball;
                    previewPosition = cardPosition;
                    previewSize = cardSize;
                }
                if (ImGui::IsItemVisible())
                {
                    const bool selected = entry.selected ||
                        (selectable && (hovered || index == state.focusedIndex || index == state.selectedIndex));
                    if (entry.grayscale)
                        BallCardPresentation::DrawBallCardArtwork(*entry.ball, entry.ball->status.attack,
                            cardPosition, cardSize, selected, true);
                    else
                        BallCardPresentation::DrawBallCardArtwork(*entry.ball, entry.ball->status.attack,
                            cardPosition, cardSize, selected);
                    if (materials && entry.selected)
                        ImGui::GetWindowDrawList()->AddRect(Offset(cardPosition, -2 * scale, -2 * scale),
                            Offset(cardPosition, cardWidth + 2 * scale, cardHeight + 2 * scale),
                            Gold, 8 * scale, 0, 4 * scale);
                    if (entry.usedThisBattle)
                    {
                        auto* draw = ImGui::GetWindowDrawList();
                        draw->AddRectFilled(cardPosition, Offset(cardPosition, cardWidth, cardHeight),
                            IM_COL32(8, 17, 18, 108), 7 * scale);
                        const ImVec2 label = Offset(cardPosition, 0, cardHeight * 0.44f);
                        draw->AddRectFilled(label, Offset(label, cardWidth, 30 * scale), IM_COL32(24, 30, 32, 240));
                        CenteredText(draw, Offset(label, cardWidth * 0.5f, 15 * scale), 17 * scale,
                            "使用済み（この戦闘）", Gold);
                    }
                    if ((materials && !selectable) || (mode != Mode::Inspect && !CanConfirm(entry, mode, money)))
                        ImGui::GetWindowDrawList()->AddRectFilled(cardPosition,
                            Offset(cardPosition, cardWidth, cardHeight),
                            entry.grayscale ? IM_COL32(12, 12, 12, 102) : IM_COL32(8, 17, 18, 102), 7 * scale);
                    if (showPrices && entry.cost >= 0)
                        LabelCost(ImGui::GetWindowDrawList(),
                            Offset(cardPosition, cardWidth * 0.5f, cardHeight + 14 * scale), entry.cost, scale);
                    if (materials)
                    {
                        const char* label = entry.selected ? "選択済み" : !entry.available ? "対象外" :
                            !selectable ? "選択数の上限" : "素材候補";
                        CenteredText(ImGui::GetWindowDrawList(),
                            Offset(cardPosition, cardWidth * 0.5f, cardHeight + 13 * scale), 18 * scale,
                            label, entry.selected ? Gold : entry.available ? Muted : IM_COL32(160, 160, 160, 255));
                    }
                }
                if (movement != 0 && i == slot && (cardPosition.y < position.y ||
                    cardPosition.y + rowHeight - gap > position.y + size.y))
                    ImGui::SetScrollHereY(0.5f);
                ImGui::PopID();
            }
            const int rows = (static_cast<int>(visible.size()) + columns - 1) / columns;
            ImGui::SetCursorScreenPos(Offset(origin, 0, rows * rowHeight - gap));
            ImGui::Dummy(ImVec2(1, 1));
        }
        ImGui::EndChild();
        ImGui::EndDisabled();
        if (hoverPreview && clicked < 0 && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
            IllustratedUi::DrawBallCardHoverPreview(*hoverPreview, hoverPreview->status.attack,
                previewPosition, previewSize);
        return clicked;
    }

    void DrawBallDetails(const PlayerBallData& ball, float availableWidth, float scale)
    {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float width = (std::max)(1.0f, availableWidth - ImGui::GetStyle().ScrollbarSize);
        const float cardWidth = std::clamp(width - 4 * scale, 1.0f, 240 * scale);
        const float cardHeight = cardWidth * 4 / 3;
        BallCardPresentation::DrawBallCardArtwork(ball, ball.status.attack,
            Offset(start, (width - cardWidth) * 0.5f, 0), ImVec2(cardWidth, cardHeight));
        ImGui::Dummy(ImVec2(1, cardHeight + 8 * scale));
        ImGui::TextWrapped("%s", PlayerBallText::GetStats(ball, ball.status).c_str());
        ImGui::Separator();
        ImGui::PushFont(nullptr, 22 * scale);
        ImGui::TextWrapped("%s", PlayerBallText::GetShortDescription(ball).c_str());
        ImGui::PopFont();
        ImGui::TextWrapped("%s", PlayerBallText::GetDescription(ball.definitionId));
    }

    bool DrawInspector(const PlayerBallData& ball, ImVec2 position, ImVec2 size, float scale, bool keyboard)
    {
        ImGui::SetCursorScreenPos(position);
        const bool visible = ImGui::BeginChild("##deck_details", size, ImGuiChildFlags_Borders,
            ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoScrollbar);
        bool closed = false;
        if (visible)
        {
            const float margin = 12 * scale;
            const ImVec2 contentPosition = Offset(position, margin, margin);
            const ImVec2 contentSize(size.x - 2 * margin, (std::max)(1.0f, size.y - 64 * scale));
            ImGui::SetCursorScreenPos(contentPosition);
            if (ImGui::BeginChild("##card_details", contentSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs))
            {
                ImGui::PushFont(nullptr, 18 * scale);
                DrawBallDetails(ball, contentSize.x, scale);
                if (keyboard)
                {
                    if (ImGui::IsKeyPressed(ImGuiKey_PageUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadRStickUp))
                        ImGui::SetScrollY(ImGui::GetScrollY() - 42 * scale);
                    if (ImGui::IsKeyPressed(ImGuiKey_PageDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadRStickDown))
                        ImGui::SetScrollY(ImGui::GetScrollY() + 42 * scale);
                }
                ImGui::PopFont();
            }
            ImGui::EndChild();
            closed = Button("##close_detail", "閉じる", Offset(position, margin, size.y - 46 * scale),
                ImVec2(size.x - 2 * margin, 34 * scale), scale);
        }
        ImGui::EndChild();
        return closed;
    }

    void DrawComparison(const PlayerBallData& before, float scale)
    {
        PlayerBallData after = before;
        after.status = NormalizeBallStatus(before.upgradeTable[before.upgradeLevel]);
        ++after.upgradeLevel;

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const float cardWidth = (std::min)(width * 0.40f, 240 * scale);
        const float cardHeight = cardWidth * 4 / 3;
        auto* draw = ImGui::GetWindowDrawList();
        CenteredText(draw, Offset(origin, width * 0.25f, 11 * scale), 19 * scale, "強化前");
        CenteredText(draw, Offset(origin, width * 0.75f, 11 * scale), 19 * scale, "強化後", Gold);
        BallCardPresentation::DrawBallCardArtwork(before, before.status.attack,
            Offset(origin, width * 0.25f - cardWidth * 0.5f, 26 * scale), ImVec2(cardWidth, cardHeight));
        BallCardPresentation::DrawBallCardArtwork(after, after.status.attack,
            Offset(origin, width * 0.75f - cardWidth * 0.5f, 26 * scale), ImVec2(cardWidth, cardHeight));
        CenteredText(draw, Offset(origin, width * 0.5f, 26 * scale + cardHeight * 0.5f), 34 * scale, "→", Gold);
        ImGui::Dummy(ImVec2(1, cardHeight + 34 * scale));

        const auto changes = BallUpgradePresentationData::GetChanges(before);
        const auto beforeEffect = PlayerBallText::GetShortDescription(before);
        const auto afterEffect = PlayerBallText::GetShortDescription(after);
        if (changes.empty() && beforeEffect == afterEffect)
        {
            ImGui::TextUnformatted("強化段階が上がります。");
            return;
        }

        if (ImGui::BeginTable("##stat_changes", 3,
            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupColumn("##change", ImGuiTableColumnFlags_WidthStretch, 1.25f);
            ImGui::TableSetupColumn("##current", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("##upgraded", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            const auto row = [](const char* label, const std::string& oldValue, const std::string& newValue)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", label);
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", oldValue.c_str());
                ImGui::TableNextColumn();
                ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(174, 233, 175, 255));
                ImGui::TextWrapped("%s", newValue.c_str());
                ImGui::PopStyleColor();
            };
            for (const auto& change : changes) row(change.label, change.before, change.after);
            if (beforeEffect != afterEffect) row("効果", beforeEffect, afterEffect);
            ImGui::EndTable();
        }
    }

    enum class ConfirmResult { None, Back, Confirm };

    ConfirmResult DrawConfirmation(const Entry& entry, Mode mode, int money, const char* costText,
        const ImGuiViewport& viewport, float scale, bool keyboard, bool opened)
    {
        ImGui::SetCursorScreenPos(viewport.WorkPos);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(6, 12, 12, 165));
        ImGui::BeginChild("##comparison_shade", viewport.WorkSize, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavInputs);
        ImGui::PopStyleColor();
        const bool removing = mode == Mode::Remove;
        const ImVec2 size((std::min)(viewport.WorkSize.x - 30 * scale, (removing ? 566 : 750) * scale),
            (std::min)(viewport.WorkSize.y - 38 * scale, 692 * scale));
        const ImVec2 position = Offset(viewport.WorkPos,
            (viewport.WorkSize.x - size.x) * 0.5f, (viewport.WorkSize.y - size.y) * 0.5f);
        const bool atUpgradeLimit = !removing && !entry.ball->CanUpgrade();
        const bool allowed = CanConfirm(entry, mode, money);
        const bool showCostText = removing && costText && costText[0] != '\0';
        const bool showGold = !showCostText && entry.cost >= 0 && (money >= 0 || (removing && entry.cost > 0));
        const bool showCost = showCostText || showGold;
        ImGui::SetCursorScreenPos(position);
        ImGui::BeginDisabled(opened);
        ConfirmResult result = ConfirmResult::None;
        if (ImGui::BeginChild(removing ? "##remove_confirm" : "##upgrade_confirm", size,
            ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNavInputs))
        {
            CenteredText(ImGui::GetWindowDrawList(), Offset(position, size.x * 0.5f, 27 * scale),
                30 * scale, removing ? "ボール削除" : "ボール強化");
            const float margin = 16 * scale;
            const bool separateCostRow = showCostText && !allowed;
            const float footer = (separateCostRow ? 122 : (showCost || !allowed ? 94 : 62)) * scale;
            ImGui::SetCursorScreenPos(Offset(position, margin, 53 * scale));
            if (opened) ImGui::SetNextWindowScroll(ImVec2(0, 0));
            if (ImGui::BeginChild("##comparison_contents", ImVec2(size.x - 2 * margin,
                (std::max)(1.0f, size.y - footer - 53 * scale)), ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs))
            {
                ImGui::PushFont(nullptr, 18 * scale);
                if (removing) DrawBallDetails(*entry.ball, size.x - 2 * margin, scale);
                else if (!atUpgradeLimit) DrawComparison(*entry.ball, scale);
                else
                {
                    ImGui::TextUnformatted(PlayerBallText::GetDisplayName(*entry.ball).c_str());
                    ImGui::TextWrapped("%s", PlayerBallText::GetStats(*entry.ball, entry.ball->status).c_str());
                    ImGui::TextWrapped("%s", PlayerBallText::GetShortDescription(*entry.ball).c_str());
                }
                if (keyboard && !opened)
                {
                    if (UpPressed()) ImGui::SetScrollY(ImGui::GetScrollY() - 42 * scale);
                    if (DownPressed()) ImGui::SetScrollY(ImGui::GetScrollY() + 42 * scale);
                }
                ImGui::PopFont();
            }
            ImGui::EndChild();

            auto* panel = ImGui::GetWindowDrawList();
            if (showCostText)
                Text(panel, Offset(position, margin, size.y - (separateCostRow ? 108 : 80) * scale),
                    17 * scale, costText, Gold);
            if (showGold)
            {
                Text(panel, Offset(position, margin, size.y - 80 * scale), 17 * scale, "費用");
                GoldUi::Draw(panel, Offset(position, margin + 48 * scale, size.y - 83 * scale),
                    entry.cost, 23 * scale, 17 * scale);
            }
            if (!allowed)
            {
                const char* reason = atUpgradeLimit ? "最大強化" :
                    money >= 0 && entry.cost > money ? "ゴールドが足りません" :
                    removing ? "この球は削除できません" : "このボールは選べません";
                Text(panel, Offset(position, margin + (showGold ? 150 * scale : 0), size.y - 80 * scale),
                    17 * scale, reason, Muted);
            }
            const float buttonY = size.y - 48 * scale;
            if (Button("##back", "戻る", Offset(position, margin, buttonY), ImVec2(125 * scale, 34 * scale), scale))
                result = ConfirmResult::Back;
            if (allowed && (Button(removing ? "##confirm_remove" : "##confirm_upgrade",
                removing ? "この球を削除" : "この球を強化",
                Offset(position, size.x - margin - 196 * scale, buttonY),
                ImVec2(196 * scale, 34 * scale), scale, true) || (keyboard && !opened && ActivatePressed())))
                result = ConfirmResult::Confirm;
        }
        ImGui::EndChild();
        ImGui::EndDisabled();
        ImGui::EndChild();
        return result;
    }
}

bool DeckGalleryPresentation::OwnsBackShortcut()
{
    const auto* context = ImGui::GetCurrentContext();
    if (!context || context != backShortcutContext) return false;
    const int frame = ImGui::GetFrameCount();
    return backShortcutFrame == frame || backShortcutFrame == frame - 1;
}

DeckGalleryPresentation::Intent DeckGalleryPresentation::Draw(const char* id, Mode mode,
    const std::vector<Entry>& entries, State& state, int money, Filters filters)
{
    return Draw(id, mode, entries, state, money, filters, nullptr);
}

static DeckGalleryPresentation::Intent DrawGallery(const char* id, DeckGalleryPresentation::Mode mode,
    const std::vector<DeckGalleryPresentation::Entry>& entries, DeckGalleryPresentation::State& state,
    int money, DeckGalleryPresentation::Filters filters, const char* costText,
    const DeckGalleryPresentation::SelectionOptions* selection)
{
    Intent intent;
    if (!state.open) return intent;
    const bool materials = mode == Mode::SelectMaterials;
    const bool immediateRemove = mode == Mode::Remove && state.immediateSelection;
    const bool inlineCost = immediateRemove && costText && *costText;
    const int selectedCount = static_cast<int>(std::count_if(entries.begin(), entries.end(),
        [](const auto& entry) { return entry.ball && entry.selected; }));
    const bool selectionComplete = selection && selection->requiredCount > 0 &&
        selectedCount == selection->requiredCount;

    const auto* viewport = ImGui::GetMainViewport();
    if (viewport->WorkSize.x < 64 || viewport->WorkSize.y < 64) return intent;
    const float scale = (std::min)({viewport->WorkSize.x / 1440, viewport->WorkSize.y / 900, 1.4f});
    const bool firstFrame = !state.started;
    const bool inputReady = state.inputReady;
    state.started = true;
    if (!ActivationHeld()) state.inputReady = true;

    std::vector<int> visible;
    visible.reserve(entries.size());
    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
        if (entries[i].ball) visible.push_back(i);
    if (state.selectedIndex < 0 || state.selectedIndex >= static_cast<int>(entries.size()) ||
        !entries[state.selectedIndex].ball || (state.selectedInstanceId != 0 &&
            state.selectedInstanceId != entries[state.selectedIndex].ball->instanceId))
        ClearSelection(state);

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
    if (firstFrame) ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 9 * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, PanelFill);
    ImGui::PushStyleColor(ImGuiCol_Border, FrameGold);
    ImGui::PushStyleColor(ImGuiCol_Text, Cream);
    const bool windowVisible = ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoNavInputs);
    bool focused = false;
    bool keyboardExit = false;
    if (windowVisible)
    {
        DrawTableBackdrop(*viewport, scale);
        auto* draw = ImGui::GetWindowDrawList();
        const float width = viewport->WorkSize.x;
        const float height = viewport->WorkSize.y;
        const float padding = 35 * scale;
        const ImVec2 origin = viewport->WorkPos;
        const char* title = selection ? selection->title : mode == Mode::Inspect ? "デッキ詳細" :
            mode == Mode::Remove ? "削除する球を選ぶ" : "強化する球を選ぶ";
        Text(draw, Offset(origin, padding, 30 * scale), 34 * scale, title);
        const auto count = materials ? "選択済み " + std::to_string(selectedCount) + " / " +
            std::to_string(selection->requiredCount) + "球　　デッキ " + std::to_string(visible.size()) + "球"
            : std::to_string(visible.size()) + "球";
        Text(draw, Offset(origin, padding, 72 * scale), 18 * scale, count.c_str(), materials ? Gold : Muted);
        if (materials && selection->detail && *selection->detail)
            draw->AddText(ImGui::GetFont(), 18 * scale, Offset(origin, padding, 99 * scale), Muted,
                selection->detail, nullptr, width - 2 * padding);
        if (inlineCost)
            Text(draw, Offset(origin, padding, 99 * scale), 18 * scale, costText, Gold);
        if (money >= 0)
        {
            const float goldWidth = GoldUi::Width(money, 27 * scale, 20 * scale);
            GoldUi::Draw(draw, Offset(origin, width - padding - 124 * scale - goldWidth, 31 * scale),
                money, 27 * scale, 20 * scale);
        }

        const bool covered = mode != Mode::Inspect && !materials && state.selectedIndex >= 0;
        ImGui::BeginDisabled(covered || firstFrame);
        const bool exit = Button("##exit_gallery", "戻る", Offset(origin, width - padding - 103 * scale, 30 * scale),
            ImVec2(103 * scale, 35 * scale), scale);
        ImGui::EndDisabled();
        // 呼び出し側の無効状態を検出するため、自分の無効化ブロックの外で項目を登録する。
        ImGui::SetCursorScreenPos(Offset(origin, padding, 20 * scale));
        ImGui::Dummy(ImVec2(1, 1));
        const bool enabled = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) == 0;
        focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        const bool keyboard = enabled && focused && inputReady && !firstFrame;
        if (enabled && focused)
        {
            backShortcutContext = ImGui::GetCurrentContext();
            backShortcutFrame = ImGui::GetFrameCount();
        }

        const bool hasFilters = filters.labels && filters.count > 0;
        if (hasFilters)
        {
            if (keyboard && !covered && (ImGui::IsKeyPressed(ImGuiKey_Tab, false) ||
                ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)))
                intent.filterIndex = (filters.current + 1) % filters.count;
            if (keyboard && !covered && ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false))
                intent.filterIndex = (filters.current + filters.count - 1) % filters.count;
            ImGui::BeginDisabled(!enabled || firstFrame || covered);
            for (int i = 0; i < filters.count; ++i)
            {
                ImGui::PushID(i);
                if (Button("##filter", filters.labels[i], Offset(origin, padding + (i + 1) * 112 * scale, 63 * scale),
                    ImVec2(103 * scale, 34 * scale), scale, i == filters.current) && i != filters.current)
                    intent.filterIndex = i;
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        }

        // フィルターと同じ行の右側に並び順を置く。確認中は対象を動かさない。
        bool sortChanged = false;
        constexpr const char* sortLabels[] = {"元の順", "球種", "強化順", "攻撃力順"};
        const float sortLeft = width - padding - 480 * scale;
        Text(draw, Offset(origin, sortLeft, 63 * scale), 18 * scale, "並び順", Muted);
        Text(draw, Offset(origin, sortLeft + 6 * scale, 84 * scale), 12 * scale, "Q / X", Muted);
        if (keyboard && !covered && (ImGui::IsKeyPressed(ImGuiKey_Q, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false)))
        {
            state.sortOrder = static_cast<SortOrder>((static_cast<int>(state.sortOrder) + 1) % 4);
            sortChanged = true;
        }
        ImGui::BeginDisabled(!enabled || firstFrame || covered);
        for (int sortIndex = 0; sortIndex < 4; ++sortIndex)
        {
            ImGui::PushID(sortIndex);
            const auto order = static_cast<SortOrder>(sortIndex);
            if (Button("##sort_deck", sortLabels[sortIndex],
                Offset(origin, sortLeft + (72 + sortIndex * 102) * scale, 63 * scale),
                ImVec2(96 * scale, 34 * scale), scale, state.sortOrder == order) && state.sortOrder != order)
            {
                state.sortOrder = order;
                sortChanged = true;
            }
            ImGui::PopID();
        }
        ImGui::EndDisabled();
        SortVisible(visible, entries, state.sortOrder);

        const bool back = keyboard && BackPressed();
        if (exit || back)
        {
            if (state.selectedIndex >= 0) ClearSelection(state);
            else
            {
                intent.closed = true;
                keyboardExit = back;
            }
        }

        bool review = false;
        if (materials)
        {
            ImGui::BeginDisabled(!enabled || firstFrame || !inputReady || !selectionComplete);
            review = Button("##confirm_selection", "選んだ球を確認 [C / Y]",
                Offset(origin, width - padding - 390 * scale, 30 * scale),
                ImVec2(270 * scale, 35 * scale), scale, selectionComplete);
            ImGui::EndDisabled();
            review |= keyboard && !back && selectionComplete &&
                (ImGui::IsKeyPressed(ImGuiKey_C, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false));
        }

        const float top = (materials || inlineCost ? 139 : hasFilters ? 113 : 105) * scale;
        const float contentWidth = width - 2 * padding;
        const float contentHeight = (std::max)(1.0f, height - top - padding -
            (materials || immediateRemove ? 38 * scale : 0));
        const bool inspector = mode == Mode::Inspect && state.selectedIndex >= 0;
        const float inspectorWidth = inspector ? (std::min)(contentWidth * 0.36f, 348 * scale) : 0;
        const float gridWidth = (std::max)(1.0f, contentWidth - inspectorWidth - (inspector ? 16 * scale : 0));
        const int clicked = DrawGrid(Offset(origin, padding, top), ImVec2(gridWidth, contentHeight), scale,
            mode, entries, visible, state, money, inspector, covered, keyboard && !back,
            enabled && !firstFrame && !exit && !review, firstFrame || sortChanged,
            !selection || selectedCount < selection->requiredCount);

        if (inspector)
        {
            ImGui::PushID(state.selectedIndex);
            const bool close = DrawInspector(*entries[state.selectedIndex].ball,
                Offset(origin, width - padding - inspectorWidth, top), ImVec2(inspectorWidth, contentHeight), scale, keyboard);
            ImGui::PopID();
            if (close) ClearSelection(state);
        }
        if (materials)
        {
            Text(draw, Offset(origin, padding, height - padding - 20 * scale), 17 * scale,
                "クリック・ENTER・SPACE・A：選択/解除    C・Y：比較して確認    戻る：選択を取消", Muted);
            if (clicked >= 0 && !intent.closed)
            {
                intent.toggledIndex = clicked;
                state.focusedIndex = clicked;
            }
            if (review && !intent.closed)
            {
                intent.confirmSelection = true;
                intent.closed = true;
                keyboardExit = keyboard;
            }
        }
        else if (clicked >= 0)
        {
            state.selectedIndex = clicked;
            state.focusedIndex = clicked;
            state.selectedInstanceId = entries[clicked].ball->instanceId;
        }
        if (immediateRemove)
        {
            Text(draw, Offset(origin, padding, height - padding - 20 * scale), 17 * scale,
                "球を選ぶと削除します。    戻る：取消", Muted);
            if (clicked >= 0 && !intent.closed)
            {
                if (CanConfirm(entries[clicked], mode, money))
                {
                    intent.confirmedIndex = clicked;
                    intent.closed = true;
                    keyboardExit = keyboard && ActivatePressed();
                }
                else ClearSelection(state);
            }
        }
        else if (!materials && mode != Mode::Inspect && state.selectedIndex >= 0)
        {
            const auto result = DrawConfirmation(entries[state.selectedIndex], mode, money, costText, *viewport,
                scale, keyboard && !back, clicked >= 0);
            if (result == ConfirmResult::Back) ClearSelection(state);
            if (result == ConfirmResult::Confirm)
            {
                intent.confirmedIndex = state.selectedIndex;
                if (mode == Mode::Remove && state.keepOpenAfterRemove)
                {
                    // 次のUpdateで削除が適用される。確定入力を次の球へ持ち越さない。
                    ClearSelection(state);
                    state.inputReady = false;
                }
                else
                {
                    intent.closed = true;
                    keyboardExit = keyboard && ActivatePressed();
                }
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(4);

    if (intent.closed)
    {
        state = {};
        backShortcutFrame = -2;
        if (focused)
        {
            ImGui::SetWindowFocus(nullptr);
            if (keyboardExit) ImGui::SetNavCursorVisible(true);
        }
    }
    return intent;
}

DeckGalleryPresentation::Intent DeckGalleryPresentation::Draw(const char* id, Mode mode,
    const std::vector<Entry>& entries, State& state, int money, Filters filters, const char* costText)
{
    return DrawGallery(id, mode, entries, state, money, filters, costText, nullptr);
}

DeckGalleryPresentation::Intent DeckGalleryPresentation::DrawSelection(const char* id,
    const std::vector<Entry>& entries, State& state, const SelectionOptions& selection)
{
    return DrawGallery(id, Mode::SelectMaterials, entries, state, -1, {}, nullptr, &selection);
}
