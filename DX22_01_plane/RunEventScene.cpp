#pragma execution_character_set("utf-8")
#include "RunEventScene.h"

#include "BallCardPresentation.h"
#include "GameSceneCommands.h"
#include "GameView.h"
#include "GoldUi.h"
#include "IllustratedUi.h"
#include "PlayerBallText.h"
#include "RunEventView.h"
#include "RelicSymbolPresentation.h"
#include "input.h"

#include <algorithm>
#include <cfloat>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using IllustratedUi::Canvas;
    using IllustratedUi::Cream;
    using IllustratedUi::Gold;

    constexpr float ListX = 304.0f;
    constexpr float ListY = 270.0f;
    constexpr float ListWidth = 1064.0f;
    constexpr float ListHeight = 466.0f;
    constexpr float OfferListWidth = 394.0f;
    constexpr float OfferPreviewGap = 12.0f;
    constexpr float RowInset = 10.0f;
    constexpr float DetailSize = 22.0f;

    const RunEventChoice* ActiveChoice(const RunEventViewSnapshot& view, int index)
    {
        if (index < 0 || index >= static_cast<int>(view.choices.size())) return nullptr;
        const auto& choice = view.choices[index];
        return choice.enabled && !choice.targets.empty() ? &choice : nullptr;
    }

    const RunEventChoice* RemovalChoice(const RunEventViewSnapshot& view, int index)
    {
        const auto* choice = ActiveChoice(view, index);
        return choice != nullptr && choice->effectId == "remove" ? choice : nullptr;
    }

    const RunEventChoice* MaterialChoice(const RunEventViewSnapshot& view, int index)
    {
        const auto* choice = ActiveChoice(view, index);
        return choice != nullptr && choice->requiredTargets > 0 ? choice : nullptr;
    }

    bool ConfirmHeld()
    {
        return Input::GetKeyPress(VK_RETURN) || Input::GetKeyPress(VK_SPACE) ||
            Input::GetKeyPress(VK_LBUTTON) || Input::GetButtonPress(XINPUT_A);
    }

    bool BackTriggered()
    {
        return Input::GetKeyTrigger(VK_BACK) || Input::GetButtonTrigger(XINPUT_B);
    }

    float TextHeight(const Canvas& ui, const std::string& text, float width, float size)
    {
        if (text.empty()) return 0.0f;
        const auto bounds = ImGui::GetFont()->CalcTextSizeA(
            size * ui.scale, FLT_MAX, width * ui.scale, text.c_str());
        return bounds.y / ui.scale;
    }

    struct ChoiceInteraction
    {
        bool clicked;
        bool hovered;
    };

    ChoiceInteraction DrawChoice(const Canvas& ui, int index, float& offset,
        const std::string& label, const std::string& detail,
        bool enabled, bool focused, bool scrollToFocus, float listWidth = ListWidth)
    {
        const float x = ListX + RowInset;
        const float y = ListY + RowInset + offset - ImGui::GetScrollY() / ui.scale;
        const float width = listWidth - 3.0f * RowInset;
        const bool compact = listWidth < ListWidth;
        const float minimumSize = compact ? 14.0f / ui.scale : 0.0f;
        const float labelSize = (std::max)(27.0f, minimumSize);
        const float detailSize = (std::max)(DetailSize, minimumSize);
        const float textWidth = width - 48.0f;
        const float labelHeight = compact ? (std::max)(34.0f, TextHeight(ui, label, textWidth, labelSize)) : 34.0f;
        const float detailHeight = TextHeight(ui, detail, textWidth, detailSize);
        const float detailTop = 17.0f + labelHeight;
        const float height = (std::max)(76.0f, detailTop + 11.0f + detailHeight);
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(ui.At(x, y), ui.At(x + width, y + height),
            IM_COL32(54, 39, 33, 255), 10 * ui.scale);
        draw->AddRect(ui.At(x, y), ui.At(x + width, y + height),
            IM_COL32(158, 121, 71, 255), 10 * ui.scale, 0, 1.5f * ui.scale);

        ImGui::PushID(index);
        ImGui::BeginDisabled(!enabled);
        const bool clicked = ui.Hit("choice", x, y, width, height);
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        if (focused && scrollToFocus) ImGui::SetScrollHereY(0.5f);
        ImGui::EndDisabled();
        ImGui::PopID();

        ui.Highlight(x, y, width, height, focused, hovered, enabled);
        const ImU32 labelColor = enabled ? Cream : IM_COL32(185, 178, 160, 255);
        ui.Text(label.c_str(), x + 24, y + 12, textWidth, labelHeight, labelSize, labelColor, false);
        if (!detail.empty())
        {
            ui.Text(detail.c_str(), x + 24, y + detailTop, textWidth, detailHeight + 2,
                detailSize, enabled ? Gold : IM_COL32(175, 166, 150, 255), false);
        }
        offset += height + 12.0f;
        return { clicked, hovered };
    }

    std::string OfferCost(const RunEventChoice& choice, int money)
    {
        std::string text = std::to_string(choice.moneyCost) + " Money";
        if (choice.effectId == "trade") text += " ＋ 所持球1個";
        if (choice.moneyCost > money) text += "\n所持Money不足";
        if (choice.effectId == "trade" && choice.targets.empty()) text += "\n対象の球がない";
        return text;
    }

    void DrawOfferPreview(const Canvas& ui, const RunEventChoice& choice, int money)
    {
        const auto* ball = choice.ballPreview ? &*choice.ballPreview : GameView::RunEventBallOffer(choice.catalogIndex);
        if (ball == nullptr) return;

        constexpr float x = ListX + OfferListWidth + OfferPreviewGap;
        constexpr float width = ListWidth - OfferListWidth - OfferPreviewGap;
        const float padding = (std::max)(7.0f, 15.0f * ui.scale);
        ImGui::SetCursorScreenPos(ui.At(x, ListY));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, padding));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(42, 32, 29, 245));
        if (ImGui::BeginChild("event_offer_preview", ui.Size(width, ListHeight), ImGuiChildFlags_Borders))
        {
            const float availableWidth = ImGui::GetContentRegionAvail().x;
            const float cardWidth = (std::min)(234.0f * ui.scale, availableWidth * 0.37f);
            const ImVec2 cardSize(cardWidth, cardWidth * (4.0f / 3.0f));
            const float gap = (std::max)(7.0f, 14.0f * ui.scale);
            ImGui::PushFont(nullptr, (std::max)(16.0f, 22.0f * ui.scale));
            BallCardPresentation::DrawBallCardArtwork(*ball, ball->status.attack,
                ImGui::GetCursorScreenPos(), cardSize);
            ImGui::Dummy(cardSize);
            ImGui::SameLine(0.0f, gap);
            ImGui::BeginGroup();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + availableWidth - cardWidth - gap);
            ImGui::PushStyleColor(ImGuiCol_Text, Gold);
            ImGui::TextWrapped("%s", PlayerBallText::GetDisplayName(*ball).c_str());
            const auto cost = choice.ballPreview ? choice.detail : OfferCost(choice, money);
            ImGui::TextWrapped("%s", cost.c_str());
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::TextUnformatted(PlayerBallText::GetRoles(ball->definitionId));
            const auto stats = PlayerBallText::GetStats(*ball, ball->status);
            ImGui::TextWrapped("%s", stats.c_str());
            ImGui::Spacing();
            ImGui::TextWrapped("%s", PlayerBallText::GetDescription(ball->definitionId));
            if (ball->CanUpgrade())
            {
                ImGui::Spacing();
                const auto nextStats = PlayerBallText::GetStats(*ball, ball->upgradeTable[ball->upgradeLevel]);
                ImGui::TextWrapped("強化 +%d　%s", ball->upgradeLevel + 1, nextStats.c_str());
            }
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            ImGui::PopFont();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    bool DrawButton(const Canvas& ui, const char* id, const char* label,
        float x, float width, bool focused, bool enabled = true)
    {
        constexpr float y = 770.0f;
        constexpr float height = 58.0f;
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(ui.At(x, y), ui.At(x + width, y + height),
            IM_COL32(69, 48, 34, 255), 10 * ui.scale);
        draw->AddRect(ui.At(x, y), ui.At(x + width, y + height), Gold, 10 * ui.scale);
        ImGui::BeginDisabled(!enabled);
        const bool clicked = ui.Hit(id, x, y, width, height);
        const bool hovered = ImGui::IsItemHovered();
        ImGui::EndDisabled();
        ui.Highlight(x, y, width, height, focused, hovered, enabled);
        ui.Text(label, x + 12, y + 8, width - 24, height - 16, 26, Cream);
        return clicked;
    }

    void DrawTextPanel(const Canvas& ui, const char* id, const std::string& text,
        float y, float height)
    {
        ImGui::SetCursorScreenPos(ui.At(ListX + 10, y));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui.Size(18, 16));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(42, 32, 29, 245));
        if (ImGui::BeginChild(id, ui.Size(ListWidth - 20, height), ImGuiChildFlags_Borders))
        {
            ImGui::PushFont(nullptr, 25 * ui.scale);
            ImGui::PushStyleColor(ImGuiCol_Text, Cream);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::PopFont();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    void DrawTransformationPreview(const Canvas& ui, const RunEventViewSnapshot& view,
        const RunEventChoice& choice)
    {
        const auto count = std::to_string(view.selectedInstances.size()) + " / " +
            std::to_string(choice.requiredTargets);
        std::string summary = "選択済み " + count + "球　／　必要数 " +
            std::to_string(choice.requiredTargets) + "球";
        if (choice.effectId == "blood_pact")
        {
            const int maxHp = (std::max)(1, view.maxHp / 2);
            summary += "　最大HP " + std::to_string(view.maxHp) + " → " + std::to_string(maxHp) +
                "　HP " + std::to_string(view.hp) + " → " + std::to_string((std::min)(view.hp, maxHp));
        }
        ui.Text(summary.c_str(), 320, 278, 1024, 38, 24, Cream, false);
        ui.Text("選んだ素材球（強化段階は引き継がれません）", 320, 324, 610, 32, 23, Gold, false);
        ui.Text(choice.effectId == "blood_pact" ? "変換後：各素材を吸血球 +0 に" : "生成後：1球 +0",
            962, 324, 382, 32, 23, Gold, false);

        ImGui::SetCursorScreenPos(ui.At(320, 366));
        if (ImGui::BeginChild("event_conversion_materials", ui.Size(610, 370)))
        {
            int column = 0;
            for (const auto& target : choice.targets)
            {
                if (std::find(view.selectedInstances.begin(), view.selectedInstances.end(), target.instanceId) ==
                    view.selectedInstances.end()) continue;
                const auto* ball = GameView::DeckBall(target.index);
                if (!ball || ball->instanceId != target.instanceId) continue;
                if (column % 2 != 0) ImGui::SameLine(0, 16 * ui.scale);
                ImGui::BeginGroup();
                const auto cardSize = ui.Size(234, 312);
                BallCardPresentation::DrawBallCardArtwork(*ball, ball->status.attack,
                    ImGui::GetCursorScreenPos(), cardSize, true);
                ImGui::Dummy(cardSize);
                ImGui::PushFont(nullptr, 20 * ui.scale);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardSize.x);
                ImGui::TextWrapped("%s", PlayerBallText::GetDisplayName(*ball).c_str());
                ImGui::Text("強化 +%d", ball->upgradeLevel);
                ImGui::TextWrapped("%s", PlayerBallText::GetStats(*ball, ball->status).c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopFont();
                ImGui::EndGroup();
                ++column;
            }
        }
        ImGui::EndChild();

        ImGui::SetCursorScreenPos(ui.At(962, 366));
        if (ImGui::BeginChild("event_conversion_output", ui.Size(382, 370)))
        {
            const auto& ball = *choice.ballPreview;
            const auto cardSize = ui.Size(234, 312);
            BallCardPresentation::DrawBallCardArtwork(ball, ball.status.attack,
                ImGui::GetCursorScreenPos(), cardSize);
            ImGui::Dummy(cardSize);
            ImGui::PushFont(nullptr, 21 * ui.scale);
            ImGui::TextWrapped("%s　強化 +0", PlayerBallText::GetName(ball.definitionId));
            ImGui::TextWrapped("%s", PlayerBallText::GetStats(ball, ball.status).c_str());
            ImGui::TextWrapped("%s", PlayerBallText::GetDescription(ball.definitionId));
            ImGui::PopFont();
        }
        ImGui::EndChild();
    }
}

std::unique_ptr<Scene> RunEventScene::Create()
{
    return std::make_unique<RunEventScene>();
}

void RunEventScene::SelectChoice(int choiceIndex, int targetIndex, bool requiresConfirmation)
{
    m_SelectionRejected = false;
    if (requiresConfirmation)
    {
        m_ConfirmChoice = choiceIndex;
        m_ConfirmTarget = targetIndex;
        m_Confirmation = {};
        m_Confirmation.SetIndex(1, 2);
        m_ConfirmationInputReady = false;
        return;
    }
    m_ActiveChoice = -1;
    if (!GameSceneCommands::ChooseRunEvent(choiceIndex, targetIndex)) m_SelectionRejected = true;
}

void RunEventScene::DrawRemovalGallery(const RunEventViewSnapshot& view, const RunEventChoice& choice)
{
    const std::string hpCost = choice.hpCost > 0
        ? "費用　HP −" + std::to_string(choice.hpCost) + "（" + std::to_string(view.hp) + " → " +
            std::to_string(view.hp - choice.hpCost) + "）"
        : std::string{};
    std::vector<DeckGalleryPresentation::Entry> entries;
    entries.reserve(choice.targets.size());
    for (const auto& target : choice.targets)
    {
        entries.push_back({ GameView::DeckBall(target.index), true,
            choice.moneyCost > 0 ? choice.moneyCost : -1 });
    }

    const auto intent = DeckGalleryPresentation::Draw("event_remove_ball", DeckGalleryPresentation::Mode::Remove,
        entries, m_DeckGallery, view.money, {}, hpCost.empty() ? nullptr : hpCost.c_str());
    if (!intent.closed) return;
    const int selected = intent.confirmedIndex;
    if (selected >= 0 && selected < static_cast<int>(entries.size()) && entries[selected].ball != nullptr)
    {
        m_ConfirmedRemoval = RemovalTarget{ choice.targets[selected].index, entries[selected].ball->instanceId };
    }
    else
    {
        m_RemovalChoice = -1;
    }
}

void RunEventScene::OpenMaterialGallery()
{
    m_DeckGallery = {};
    m_DeckGallery.open = true;
}

void RunEventScene::DrawMaterialGallery(const RunEventViewSnapshot& view, const RunEventChoice& choice)
{
    std::vector<DeckGalleryPresentation::Entry> entries;
    entries.reserve(view.deck.size());
    for (const auto& item : view.deck)
    {
        const auto* ball = GameView::DeckBall(item.index);
        if (!ball || ball->instanceId != item.instanceId) continue;
        const bool eligible = std::any_of(choice.targets.begin(), choice.targets.end(),
            [&item](const auto& target) { return target.instanceId == item.instanceId; });
        const bool selected = view.selectionChoice == m_ActiveChoice &&
            std::find(view.selectedInstances.begin(), view.selectedInstances.end(), item.instanceId) !=
                view.selectedInstances.end();
        entries.push_back({ball, eligible, -1, false, selected, !eligible});
    }
    if (choice.effectId == "forge")
        std::stable_sort(entries.begin(), entries.end(),
            [](const auto& left, const auto& right) { return left.available > right.available; });

    std::string detail = choice.effectId == "blood_pact"
        ? "選んだ5球を吸血球 +0 に変換。最大HP " + std::to_string(view.maxHp) + " → " +
            std::to_string((std::max)(1, view.maxHp / 2))
        : "同じ種類の素材を2球選びます。対象外の球は選択できません。";
    if (m_SelectionRejected) detail = "その球は現在選択できません。 " + detail;
    const DeckGalleryPresentation::SelectionOptions options{
        choice.effectId == "blood_pact" ? "血の契約の素材を選ぶ" : "極致の鍛造炉の素材を選ぶ",
        detail.c_str(), choice.requiredTargets};
    const auto intent = DeckGalleryPresentation::DrawSelection("event_materials", entries, m_DeckGallery, options);
    if (intent.toggledIndex >= 0 && intent.toggledIndex < static_cast<int>(entries.size()))
    {
        const auto* ball = entries[intent.toggledIndex].ball;
        const auto target = std::find_if(choice.targets.begin(), choice.targets.end(),
            [ball](const auto& item) { return item.instanceId == ball->instanceId; });
        if (target != choice.targets.end()) m_ToggledMaterial = RemovalTarget{target->index, target->instanceId};
    }
    if (intent.confirmSelection) m_MaterialConfirmRequested = true;
    else if (intent.closed) m_MaterialCancelRequested = true;
}

void RunEventScene::Update()
{
    const auto view = GameView::CaptureRunEvent();
    m_ScrollToFocus = false;
    if (m_ActiveChoice < 0 && m_ConfirmChoice < 0 && view.selectionChoice >= 0)
        m_ActiveChoice = view.selectionChoice;

    if (view.result.pending)
    {
        if (!m_ResultVisible)
        {
            m_ResultVisible = true;
            m_ResultInputReady = false;
            m_Result = {};
            m_ActiveChoice = -1;
            m_ConfirmChoice = -1;
            m_DeckGallery = {};
            m_ConfirmedRemoval.reset();
            m_ToggledMaterial.reset();
            m_MaterialConfirmRequested = m_MaterialCancelRequested = false;
            m_RemovalChoice = -1;
            m_HoveredOffer = -1;
            m_OfferPreviewByKeyboard = false;
            return;
        }
        // 操作の代金を支払ったクリックやEnter入力では、その結果画面を閉じられない。
        if (!m_ResultInputReady)
        {
            m_ResultInputReady = !ConfirmHeld();
            return;
        }
        if (m_Result.UpdateVertical(view.result.repeatable ? 2 : 1))
        {
            GameSceneCommands::ContinueRunEvent(m_Result.GetIndex() == 1);
            m_Result = {};
            m_ResultInputReady = false;
        }
        return;
    }
    if (m_ResultVisible)
    {
        m_ResultVisible = false;
        m_ResultInputReady = false;
        m_Choices = {};
        m_Targets = {};
        return;
    }

    if (const auto removal = std::exchange(m_ConfirmedRemoval, std::nullopt))
    {
        const int choiceIndex = std::exchange(m_RemovalChoice, -1);
        const auto* choice = RemovalChoice(view, choiceIndex);
        const auto* ball = GameView::DeckBall(removal->index);
        if (choice != nullptr && ball != nullptr && removal->instanceId != 0 &&
            ball->instanceId == removal->instanceId &&
            std::any_of(choice->targets.begin(), choice->targets.end(),
                [&removal](const auto& target) { return target.index == removal->index; }))
        {
            // 一覧で選ばれた個体を追加確認せず、一度だけ削除する。
            SelectChoice(choiceIndex, removal->index, false);
        }
        else
        {
            m_SelectionRejected = true;
        }
        return;
    }
    if (const auto material = std::exchange(m_ToggledMaterial, std::nullopt))
    {
        const auto* choice = MaterialChoice(view, m_ActiveChoice);
        const auto* ball = GameView::DeckBall(material->index);
        const bool valid = choice && ball && ball->instanceId == material->instanceId &&
            std::any_of(choice->targets.begin(), choice->targets.end(),
                [&material](const auto& target) {
                    return target.index == material->index && target.instanceId == material->instanceId;
                });
        m_SelectionRejected = !valid || !GameSceneCommands::ChooseRunEvent(m_ActiveChoice, material->index);
        return;
    }
    if (std::exchange(m_MaterialCancelRequested, false))
    {
        if (view.selectionChoice == m_ActiveChoice)
            m_SelectionRejected = !GameSceneCommands::ChooseRunEvent(m_ActiveChoice, -2);
        m_ActiveChoice = -1;
        m_DeckGallery = {};
        return;
    }
    if (std::exchange(m_MaterialConfirmRequested, false))
    {
        const auto* choice = MaterialChoice(view, m_ActiveChoice);
        if (choice && view.selectionChoice == m_ActiveChoice &&
            view.selectedInstances.size() == static_cast<std::size_t>(choice->requiredTargets))
            SelectChoice(m_ActiveChoice, -1, true);
        else
        {
            m_SelectionRejected = true;
            OpenMaterialGallery();
        }
        return;
    }
    if (m_DeckGallery.open)
    {
        if (m_RemovalChoice >= 0 && RemovalChoice(view, m_RemovalChoice) == nullptr)
        {
            m_DeckGallery = {};
            m_RemovalChoice = -1;
            m_SelectionRejected = true;
        }
        return;
    }

    if (m_ConfirmChoice >= 0)
    {
        if (m_ConfirmChoice >= static_cast<int>(view.choices.size()))
        {
            m_ConfirmChoice = -1;
            return;
        }
        if (!m_ConfirmationInputReady)
        {
            m_ConfirmationInputReady = !ConfirmHeld();
            return;
        }
        if (BackTriggered())
        {
            m_ConfirmChoice = -1;
            if (MaterialChoice(view, m_ActiveChoice)) OpenMaterialGallery();
            return;
        }
        if (!m_Confirmation.UpdateVertical(2)) return;
        const int choiceIndex = m_ConfirmChoice;
        m_ConfirmChoice = -1;
        if (m_Confirmation.GetIndex() == 0)
        {
            m_ActiveChoice = -1;
            m_SelectionRejected = !GameSceneCommands::ChooseRunEvent(choiceIndex, m_ConfirmTarget);
        }
        else if (MaterialChoice(view, m_ActiveChoice)) OpenMaterialGallery();
        return;
    }

    if (MaterialChoice(view, m_ActiveChoice))
    {
        OpenMaterialGallery();
        return;
    }

    if (const auto* choice = ActiveChoice(view, m_ActiveChoice))
    {
        const int targetCount = static_cast<int>(choice->targets.size());
        const bool multiple = choice->requiredTargets > 0;
        const int menuCount = targetCount + (multiple ? 3 : 2);
        const bool confirmed = m_Targets.UpdateVertical(menuCount);
        m_ScrollToFocus = m_Targets.WasMoved();
        if (BackTriggered())
        {
            if (multiple) GameSceneCommands::ChooseRunEvent(m_ActiveChoice, -2);
            m_ActiveChoice = -1;
            return;
        }
        if (!confirmed) return;
        const int target = m_Targets.GetIndex();
        if (target == targetCount)
        {
            if (multiple) GameSceneCommands::ChooseRunEvent(m_ActiveChoice, -2);
            m_ActiveChoice = -1;
        }
        else if (target == targetCount + 1)
        {
            m_DeckGallery = {};
            m_DeckGallery.open = true;
        }
        else if (multiple && target == targetCount + 2)
        {
            if (view.selectedInstances.size() == static_cast<std::size_t>(choice->requiredTargets))
                SelectChoice(m_ActiveChoice, -1, true);
        }
        else if (multiple)
        {
            m_SelectionRejected = !GameSceneCommands::ChooseRunEvent(m_ActiveChoice, choice->targets[target].index);
        }
        else
        {
            SelectChoice(m_ActiveChoice, choice->targets[target].index, choice->requiresConfirmation);
        }
        return;
    }

    m_ActiveChoice = -1;
    const int count = static_cast<int>(view.choices.size());
    if (count == 0) return;
    m_Choices.SetIndex(m_Choices.GetIndex(), count + 1);
    const bool confirmed = m_Choices.UpdateVertical(count + 1);
    m_ScrollToFocus = m_Choices.WasMoved();
    if (m_ScrollToFocus) m_OfferPreviewByKeyboard = true;
    if (!confirmed) return;
    const int index = m_Choices.GetIndex();
    if (index == count)
    {
        m_DeckGallery = {};
        m_DeckGallery.open = true;
        return;
    }
    const auto& choice = view.choices[index];
    m_SelectionRejected = false;
    if (!choice.enabled) return;
    if (!choice.targets.empty())
    {
        if (choice.effectId == "remove")
        {
            if (choice.targets.size() == 1)
            {
                SelectChoice(index, choice.targets.front().index, false);
                return;
            }
            m_RemovalChoice = index;
            m_DeckGallery = {};
            m_DeckGallery.open = true;
            m_DeckGallery.immediateSelection = true;
        }
        else
        {
            m_ActiveChoice = index;
            m_Targets = {};
            m_ScrollToFocus = true;
            if (choice.requiredTargets > 0) OpenMaterialGallery();
        }
        return;
    }
    SelectChoice(index, -1, choice.requiresConfirmation);
}

void RunEventScene::DrawUI()
{
    const auto view = GameView::CaptureRunEvent();
    if (m_DeckGallery.open && !view.result.pending)
    {
        if (const auto* choice = RemovalChoice(view, m_RemovalChoice))
        {
            DrawRemovalGallery(view, *choice);
            return;
        }
        if (const auto* choice = MaterialChoice(view, m_ActiveChoice))
        {
            DrawMaterialGallery(view, *choice);
            return;
        }
        if (m_RemovalChoice < 0)
        {
            std::vector<DeckGalleryPresentation::Entry> entries;
            entries.reserve(view.deck.size());
            for (const auto& ball : view.deck) entries.push_back({ GameView::DeckBall(ball.index) });
            DeckGalleryPresentation::Draw("event_deck", DeckGalleryPresentation::Mode::Inspect, entries, m_DeckGallery);
            return;
        }
    }

    const Canvas ui("run_event", 1672, 941, IM_COL32(20, 24, 22, 255));
    if (ui.scale <= 0.0f) return;

    ui.Art("assets/UI/Lounge/services_background.png", 0, 0, 1672, 941, IM_COL32_WHITE, false);
    ui.Art(view.treasureRelicIndex != InvalidTreasureRelic
        ? "assets/UI/Lounge/service_relic_0.png" : "assets/UI/Lounge/node_event.png", 310, 127, 74, 74);
    ui.Text(view.title.c_str(), 407, 141, 620, 66, 48, Cream, false);
    const auto hp = "HP " + std::to_string(view.hp) + " / " + std::to_string(view.maxHp);
    ui.Text(hp.c_str(), 1060, 151, 160, 32, 26, Cream, false);
    GoldUi::Draw(ImGui::GetWindowDrawList(), ui.At(1235, 147), view.money,
        37 * ui.scale, 26 * ui.scale);

    if (view.result.pending)
    {
        ui.Text(view.result.title.c_str(), 320, 222, 1024, 48, 34, Gold, false);
        auto changes = "HP  " + std::to_string(view.result.hpBefore) + " → " +
            std::to_string(view.result.hpAfter) + "    /    Money  " +
            std::to_string(view.result.moneyBefore) + " → " + std::to_string(view.result.moneyAfter);
        if (view.result.maxHpBefore != view.result.maxHpAfter)
            changes += "    /    最大HP " + std::to_string(view.result.maxHpBefore) + " → " +
                std::to_string(view.result.maxHpAfter);
        ui.Text(changes.c_str(), 336, 294, 990, 50, 30, Cream, false);
        DrawTextPanel(ui, "event_result_detail", view.result.detail, 364, 372);
        const int resultCount = view.result.repeatable ? 2 : 1;
        if (DrawButton(ui, "event_result_continue", "次へ進む", 1064, 280,
            m_Result.GetIndex() == 0, m_ResultVisible && m_ResultInputReady))
            m_Result.Confirm(0, resultCount);
        if (view.result.repeatable && DrawButton(ui, "event_result_polish_again", "もう一度磨く",
            320, 300, m_Result.GetIndex() == 1, m_ResultVisible && m_ResultInputReady))
            m_Result.Confirm(1, resultCount);
        ui.Text(view.result.repeatable ?
            "W/S・上下キー：選択    ENTER・SPACE・クリック：決定" :
            "結果を確認してから、ボタンまたは ENTER・SPACE で進めます。",
            320, 850, 1024, 32, 21, Cream, false);
        return;
    }

    if (m_ConfirmChoice >= 0 && m_ConfirmChoice < static_cast<int>(view.choices.size()))
    {
        const auto& choice = view.choices[m_ConfirmChoice];
        ui.Text("この内容で実行しますか？", 320, 222, 1024, 44, 32, Gold, false);
        std::string detail = choice.label + "\n" + choice.detail;
        for (const auto& target : choice.targets)
        {
            if (target.index == m_ConfirmTarget ||
                (choice.requiredTargets > 0 && std::find(view.selectedInstances.begin(),
                    view.selectedInstances.end(), target.instanceId) != view.selectedInstances.end()))
            {
                detail += "\n\n対象：" + target.label + "\n" + target.detail;
                if (choice.requiredTargets == 0) break;
            }
        }
        if (choice.requiredTargets > 0 && choice.ballPreview)
            DrawTransformationPreview(ui, view, choice);
        else
            DrawTextPanel(ui, "event_confirmation_detail", detail, 282, 454);
        if (DrawButton(ui, "event_confirm_execute", "実行する", 1004, 340,
            m_Confirmation.GetIndex() == 0, m_ConfirmationInputReady)) m_Confirmation.Confirm(0, 2);
        if (DrawButton(ui, "event_confirm_back", "戻る", 320, 220,
            m_Confirmation.GetIndex() == 1, m_ConfirmationInputReady)) m_Confirmation.Confirm(1, 2);
        ui.Text("W/S・上下キー：選択    ENTER・SPACE：決定    BACKSPACE：戻る",
            320, 850, 1024, 32, 21, Cream, false);
        return;
    }

    const auto* active = ActiveChoice(view, m_ActiveChoice);
    const bool hasBallOffers = active == nullptr && std::any_of(view.choices.begin(), view.choices.end(),
        [](const auto& choice) {
            return choice.ballPreview ||
                (choice.catalogIndex >= 0 && GameView::RunEventBallOffer(choice.catalogIndex) != nullptr);
        });
    const float listWidth = hasBallOffers ? OfferListWidth : ListWidth;
    if (view.treasureRelicIndex >= 0)
        RelicSymbolPresentation::Draw(ImGui::GetWindowDrawList(),
            static_cast<RelicType>(view.treasureRelicIndex), ui.At(1060, 380), ui.Size(180, 180));
    const auto mouseDelta = ImGui::GetIO().MouseDelta;
    if (!m_ScrollToFocus && (mouseDelta.x != 0.0f || mouseDelta.y != 0.0f ||
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)))
        m_OfferPreviewByKeyboard = false;
    const bool multiple = active && active->requiredTargets > 0;
    const std::string heading = multiple
        ? "対象のボールを選択 " + std::to_string(view.selectedInstances.size()) + "/" +
            std::to_string(active->requiredTargets)
        : active ? "対象のボールを選択" : "行動を選択";
    ui.Text(heading.c_str(), 320, 222, 1024, 38, 28, Gold, false);
    ImGui::SetCursorScreenPos(ui.At(ListX, ListY));
    if (ImGui::BeginChild(active == nullptr ? "event_choices" : "event_targets",
        ui.Size(listWidth, ListHeight)))
    {
        float offset = 0.0f;
        if (active == nullptr)
        {
            const int count = static_cast<int>(view.choices.size());
            for (int index = 0; index < count; ++index)
            {
                const auto& choice = view.choices[index];
                const auto detail = hasBallOffers && choice.catalogIndex >= 0
                    ? OfferCost(choice, view.money) : choice.detail;
                const auto interaction = DrawChoice(ui, index, offset, choice.label, detail,
                    choice.enabled, index == m_Choices.GetIndex(), m_ScrollToFocus, listWidth);
                if (interaction.hovered && !m_OfferPreviewByKeyboard) m_HoveredOffer = index;
                if (interaction.clicked)
                    m_Choices.Confirm(index, count + 1);
            }
        }
        else
        {
            const int count = static_cast<int>(active->targets.size());
            for (int index = 0; index < count; ++index)
            {
                const auto& target = active->targets[index];
                const bool chosen = multiple && std::find(view.selectedInstances.begin(),
                    view.selectedInstances.end(), target.instanceId) != view.selectedInstances.end();
                const auto label = chosen ? "選択済み  " + target.label : target.label;
                const auto interaction = DrawChoice(ui, index, offset, label, target.detail,
                    true, index == m_Targets.GetIndex(), m_ScrollToFocus);
                if (interaction.clicked)
                    m_Targets.Confirm(index, count + (multiple ? 3 : 2));
            }
        }
    }
    ImGui::EndChild();
    m_ScrollToFocus = false;

    if (hasBallOffers)
    {
        const int previewIndex = m_OfferPreviewByKeyboard || m_HoveredOffer < 0
            ? m_Choices.GetIndex() : m_HoveredOffer;
        if (previewIndex >= 0 && previewIndex < static_cast<int>(view.choices.size()))
            DrawOfferPreview(ui, view.choices[previewIndex], view.money);
    }

    if (active != nullptr)
    {
        const int count = static_cast<int>(active->targets.size());
        if (DrawButton(ui, "event_target_back", "戻る", 320, 220,
            count == m_Targets.GetIndex())) m_Targets.Confirm(count, count + (multiple ? 3 : 2));
        if (multiple && DrawButton(ui, "event_targets_confirm", "選んだ球を確認", 595, 340,
            count + 2 == m_Targets.GetIndex(),
            view.selectedInstances.size() == static_cast<std::size_t>(active->requiredTargets)))
            m_Targets.Confirm(count + 2, count + 3);
    }
    const auto deckLabel = "デッキを見る（" + std::to_string(view.deck.size()) + "球）";
    const int deckIndex = active != nullptr ? static_cast<int>(active->targets.size()) + 1
        : static_cast<int>(view.choices.size());
    const bool deckFocused = active != nullptr ? m_Targets.GetIndex() == deckIndex
        : m_Choices.GetIndex() == deckIndex;
    if (DrawButton(ui, "event_deck_open", deckLabel.c_str(), 1004, 340, deckFocused))
    {
        if (active != nullptr) m_Targets.Confirm(deckIndex, deckIndex + (multiple ? 2 : 1));
        else m_Choices.Confirm(deckIndex, deckIndex + 1);
    }
    ui.Text(m_SelectionRejected ? "その選択肢は現在利用できません。" :
        "W/S・上下キー：選択    ENTER・SPACE・クリック：決定    マウスホイール：スクロール",
        320, 850, 1024, 32, 21, m_SelectionRejected ? Gold : Cream, false);
}
