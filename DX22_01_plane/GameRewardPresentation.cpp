#include "ClearRewardPresentation.h"
#include "GameTypes.h"
#include "RelicSymbolPresentation.h"
#include "BallCardPresentation.h"
#include "GoldUi.h"
#include "IllustratedUi.h"
#include "PlayerBallData.h"
#include "PlayerBallText.h"
#include "UiText.h"
#include "imgui/imgui.h"

#pragma execution_character_set("utf-8")

#include <algorithm>
#include <string>

namespace
{
    constexpr const char* PurchasePopup = "ボールの購入###reward_purchase_confirm";
    constexpr const char* DetailPopup = "ボール詳細###reward_ball_details";

    bool PlateButton(const IllustratedUi::Canvas& ui, const char* id,
        float x, float y, float width, float height, const char* label,
        bool enabled = true, bool selected = false)
    {
        const bool clicked = ui.Hit(id, x, y, width, height);
        const bool hovered = ImGui::IsItemHovered();
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(ui.At(x, y), ui.At(x + width, y + height),
            enabled ? IM_COL32(65, 42, 33, 255) : IM_COL32(35, 39, 37, 255), 9 * ui.scale);
        draw->AddRect(ui.At(x, y), ui.At(x + width, y + height),
            enabled ? IllustratedUi::Gold : IM_COL32(100, 108, 101, 255), 9 * ui.scale, 0, 1.5f * ui.scale);
        ui.Highlight(x, y, width, height, selected && enabled, hovered && enabled);
        ui.Text(label, x + 16, y + 10, width - 32, height - 20, 28,
            enabled ? IllustratedUi::Cream : IM_COL32(159, 169, 160, 255));
        if (hovered && enabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return clicked && enabled;
    }

    // 報酬画像のボタン部分を引き伸ばさず、アイコンと文字の領域を別々に確保する。
    bool RewardRow(const IllustratedUi::Canvas& ui, int index, const char* id,
        const char* title, const char* description, bool enabled, bool selected)
    {
        using namespace IllustratedUi;
        const float x = RewardFieldLayout::MenuLeft;
        const float y = RewardFieldLayout::MenuTop + index *
            (RewardFieldLayout::MenuRowHeight + RewardFieldLayout::MenuRowGap);
        const float width = RewardFieldLayout::MenuWidth;
        const float height = RewardFieldLayout::MenuRowHeight;
        const bool clicked = ui.Hit(id, x, y, width, height);
        const bool hovered = ImGui::IsItemHovered();
        auto* draw = ImGui::GetWindowDrawList();
        const ImU32 ink = enabled ? Cream : IM_COL32(159, 169, 160, 255);
        draw->AddRectFilled(ui.At(x + 4, y + 5), ui.At(x + width + 4, y + height + 5), IM_COL32(0, 0, 0, 85), 12 * ui.scale);
        draw->AddRectFilled(ui.At(x, y), ui.At(x + width, y + height),
            enabled ? IM_COL32(35, 49, 42, 255) : IM_COL32(28, 35, 31, 255), 12 * ui.scale);
        draw->AddRect(ui.At(x, y), ui.At(x + width, y + height),
            enabled ? IM_COL32(161, 133, 77, 255) : IM_COL32(79, 91, 80, 255), 12 * ui.scale, 0, 1.5f * ui.scale);
        ui.Highlight(x, y, width, height, selected && enabled, hovered && enabled);
        const ImU32 icon = enabled ? Gold : IM_COL32(139, 147, 136, 255);
        if (index == 0)
        {
            draw->AddRect(ui.At(x + 31, y + 24), ui.At(x + 80, y + 88), icon, 5 * ui.scale, 0, 2 * ui.scale);
            draw->AddRectFilled(ui.At(x + 40, y + 16), ui.At(x + 89, y + 80), IM_COL32(16, 32, 28, 255), 5 * ui.scale);
            draw->AddRect(ui.At(x + 40, y + 16), ui.At(x + 89, y + 80), icon, 5 * ui.scale, 0, 2 * ui.scale);
            draw->AddCircle(ui.At(x + 64.5f, y + 46), 14 * ui.scale, icon, 24, 2 * ui.scale);
        }
        else if (index == 2)
        {
            draw->AddRectFilled(ui.At(x + 35, y + 48), ui.At(x + 92, y + 70), icon);
            draw->AddEllipseFilled(ui.At(x + 63.5f, y + 70), ui.Size(28.5f, 12), icon, 0, 24);
            draw->AddEllipseFilled(ui.At(x + 63.5f, y + 48), ui.Size(28.5f, 12), icon, 0, 24);
            draw->AddEllipse(ui.At(x + 63.5f, y + 48), ui.Size(22, 8), IM_COL32(87, 68, 30, 255), 0, 24, 2 * ui.scale);
        }
        else
        {
            const ImVec2 top[] = {ui.At(x + 25, y + 43), ui.At(x + 100, y + 43),
                ui.At(x + 81, y + 61), ui.At(x + 43, y + 61)};
            const ImVec2 base[] = {ui.At(x + 55, y + 76), ui.At(x + 70, y + 76),
                ui.At(x + 88, y + 88), ui.At(x + 38, y + 88)};
            draw->AddConvexPolyFilled(top, IM_ARRAYSIZE(top), icon);
            draw->AddRectFilled(ui.At(x + 55, y + 58), ui.At(x + 70, y + 78), icon);
            draw->AddConvexPolyFilled(base, IM_ARRAYSIZE(base), icon);
            draw->AddLine(ui.At(x + 64, y + 34), ui.At(x + 64, y + 14), icon, 3 * ui.scale);
            draw->AddLine(ui.At(x + 64, y + 14), ui.At(x + 54, y + 24), icon, 3 * ui.scale);
            draw->AddLine(ui.At(x + 64, y + 14), ui.At(x + 74, y + 24), icon, 3 * ui.scale);
        }
        ui.Text(title, x + 128, y + 14, width - 154, 40, 31, ink, false);
        ui.Text(description, x + 128, y + 63, width - 154, 32, 22, ink, false);
        if (hovered && enabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return clicked && enabled;
    }
}

/// <summary>
/// クリア報酬の候補と確認画面を描画し、選択や購入などの操作結果を返す。
/// </summary>
ClearRewardPresentationIntent ClearRewardUi::Draw(
    const ClearRewardPresentationModel& model, int& pendingPurchaseOfferIndex, DeckState& deck)
{
    using namespace IllustratedUi;
    using DeckGalleryPresentation::Mode;
    ClearRewardPresentationIntent intent{
        model.selectedRelicOfferIndex, model.selectedRewardIndex,
        model.selectedRewardBallIndex, false,
    };
    const bool relics = model.midBossRelicSelectionActive;
    const bool chosen = model.clearRewardChosen;
    const bool purchased = model.rewardBallAcquired && !relics;
    if (relics || purchased) deck.cardOffersOpen = false;
    if (deck.cardOffersOpen && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        (ImGui::IsKeyPressed(ImGuiKey_Backspace, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))
        deck.cardOffersOpen = false;
    const auto canUpgrade = [&](const ClearRewardBallView& target)
    {
        return target.ball && target.upgradeCost >= 0 && target.upgradeCost <= model.playerMoney;
    };
    const auto drawGallery = [&]()
    {
        const bool upgrading = deck.mode == Mode::Upgrade;
        std::vector<DeckGalleryPresentation::Entry> entries;
        entries.reserve(model.upgradeTargets.size());
        for (const auto& target : model.upgradeTargets)
        {
            entries.push_back({target.ball, !upgrading || canUpgrade(target),
                upgrading ? target.upgradeCost : -1});
        }
        const auto gallery = DeckGalleryPresentation::Draw(
            "##reward_deck_gallery", deck.mode, entries, deck.gallery, model.playerMoney);
        const int index = gallery.confirmedIndex;
        if (upgrading && index >= 0 && index < static_cast<int>(model.upgradeTargets.size()) &&
            canUpgrade(model.upgradeTargets[index]))
        {
            intent.selectedRewardIndex = 1;
            intent.selectedRewardBallIndex = index;
            intent.confirm = true;
        }
        intent.modalOpen = deck.gallery.open;
    };
    if (deck.gallery.open)
    {
        // 報酬はフレーム間に UI 以外の呼び出し元から完了される場合もある。
        if (deck.mode != Mode::Upgrade || (!chosen && !relics))
        {
            drawGallery();
            return intent;
        }
        deck.gallery = {};
    }

    const float canvasHeight = relics ? RewardFieldLayout::RelicCanvasHeight : RewardFieldLayout::CanvasHeight;
    Canvas ui("clear_reward_art", RewardFieldLayout::CanvasWidth, canvasHeight, IM_COL32(0, 0, 0, 72));
    // 通常報酬は画面全体の余白を使う。3Dのクロスの投影内だけに収めると、
    // 斜めカメラや720pでカードと文字が半分程度に縮んでしまう。
    if (relics && model.fieldBounds.valid)
    {
        ui.origin = ImVec2(model.fieldBounds.left, model.fieldBounds.top);
        ui.scale = (std::min)(model.fieldBounds.width / RewardFieldLayout::CanvasWidth, model.fieldBounds.height / canvasHeight);
    }
    // 収めたクロス内に、影も含めて落ち着いたラウンジパネルを描く。
    auto* panel = ImGui::GetWindowDrawList();
    panel->AddRectFilled(ui.At(100, 60), ui.At(1354, canvasHeight-4), IM_COL32(0, 0, 0, 100), 18 * ui.scale);
    panel->AddRectFilled(ui.At(94, 52), ui.At(1348, canvasHeight-12), IM_COL32(48, 31, 24, 248), 18 * ui.scale);
    panel->AddRect(ui.At(94, 52), ui.At(1348, canvasHeight-12), IM_COL32(155, 124, 76, 255), 18 * ui.scale, 0, 2 * ui.scale);
    panel->AddRectFilled(ui.At(106, 64), ui.At(1336, canvasHeight-24), IM_COL32(12, 32, 27, 250), 12 * ui.scale);
    panel->AddRect(ui.At(106, 64), ui.At(1336, canvasHeight-24), IM_COL32(88, 100, 72, 255), 12 * ui.scale);
    panel->AddLine(ui.At(220, relics ? 223 : 184), ui.At(1228, relics ? 223 : 184), IM_COL32(155, 124, 76, 110), ui.scale);
    ui.Text(deck.cardOffersOpen ? "獲得するカードを選ぶ" : "バトル報酬",
        190, relics ? 91 : 70, 1050, relics ? 58 : 44, 40);
    const float deckTop = relics ? 98.0f : 74.0f;
    const bool deckClicked = ui.Hit("reward_deck", 1061, deckTop, 214, 44);
    panel->AddRectFilled(ui.At(1061, deckTop), ui.At(1275, deckTop + 44), IM_COL32(32, 35, 31, 240), 7 * ui.scale);
    ui.Highlight(1061, deckTop, 214, 44, false, ImGui::IsItemHovered());
    ui.Text("デッキ詳細", 1061, deckTop, 214, 44, 23);
    if (deckClicked)
    {
        deck.mode = Mode::Inspect;
        deck.gallery = {true};
        deck.gallery.showCardHoverPreview = true;
        drawGallery();
        return intent;
    }
    const bool keyboardConfirm = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false));
    const std::string status = purchased && model.acquisition.acquired
        ? BallAcquisitionMessage(model.acquisition) : relics ? "レリックを1つ選んでください。" : chosen && !purchased
        ? "追加報酬は受取済みです。カード獲得も選べます。" : purchased
        ? "カード獲得済みです。ゴールドかボール強化を選べます。"
        : "カード獲得と、ゴールドかボール強化の一方を受け取れます。";
    ui.Text(status.c_str(), 220, relics ? 169 : 120, 1008, relics ? 30 : 28, 22);
    ui.Text("所持金", 555, relics ? 201 : 152, 100, relics ? 30 : 26, 21, Gold);
    GoldUi::Draw(ImGui::GetWindowDrawList(), ui.At(660, relics ? 199 : 150), model.playerMoney,
        32 * ui.scale, 23 * ui.scale);

    if (!relics && !deck.cardOffersOpen)
    {
        // キーボードの上下は既存Game側が選択値を更新する。パッドはUI側で同じ値へ反映する。
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp, false))
            intent.selectedRewardIndex = (intent.selectedRewardIndex + 2) % 3;
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown, false))
            intent.selectedRewardIndex = (intent.selectedRewardIndex + 1) % 3;
        const bool upgradeAvailable = std::any_of(model.upgradeTargets.begin(), model.upgradeTargets.end(), canUpgrade);
        const std::string cardNote = purchased ? "獲得済み" :
            "3枚から1枚を選択 / " + std::to_string(model.rewardBallCost) + " ゴールド";
        if (RewardRow(ui, 0, "open_card_reward", "カードを獲得", cardNote.c_str(), !purchased,
            intent.selectedRewardIndex == 0) || (keyboardConfirm && intent.selectedRewardIndex == 0 && !purchased))
        {
            deck.cardOffersOpen = true;
            intent.selectedRewardIndex = 0;
            intent.modalOpen = true;
        }
        const std::string moneyTitle = "ゴールド +" + std::to_string(model.extraMoneyAmount);
        if (RewardRow(ui, 2, "money_reward", moneyTitle.c_str(), chosen ? "追加報酬は受取済み" : "追加報酬 / ボール強化との選択",
            !chosen, intent.selectedRewardIndex == 2) || (keyboardConfirm && intent.selectedRewardIndex == 2 && !chosen))
        { intent.selectedRewardIndex = 2; intent.confirm = true; }
        if (RewardRow(ui, 1, "upgrade_reward", "ボールを強化", chosen ? "追加報酬は受取済み" :
            upgradeAvailable ? "追加報酬 / +0 → +1：15 G　+1 → +2：30 G" : "強化できるボール、またはゴールドがありません",
            !chosen && upgradeAvailable, intent.selectedRewardIndex == 1) ||
            (keyboardConfirm && intent.selectedRewardIndex == 1 && !chosen && upgradeAvailable))
        {
            intent.selectedRewardIndex = 1;
            deck.mode = Mode::Upgrade;
            deck.gallery = {true};
            deck.gallery.showCardHoverPreview = true;
            drawGallery();
            return intent;
        }
        ui.Text("報酬ボタンを選択してください。カード・強化は候補を確認してから確定します。",
            220, RewardFieldLayout::NormalHintTop, 1008, 30, 22);
        if (PlateButton(ui, "skip_reward", 500, RewardFieldLayout::NormalSkipTop, 448,
            RewardFieldLayout::NormalSkipHeight, chosen || purchased ? "受け取りを終える" : "スキップ") ||
            (keyboardConfirm && chosen && purchased))
            intent.skip = true;
        return intent;
    }

    if (!relics)
    {
        const int count = static_cast<int>(model.newBallOffers.size());
        if (count > 0 && (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) ||
            ImGui::IsKeyPressed(ImGuiKey_A, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, false)))
            intent.selectedRewardBallIndex = (intent.selectedRewardBallIndex + count - 1) % count;
        if (count > 0 && (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ||
            ImGui::IsKeyPressed(ImGuiKey_D, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false)))
            intent.selectedRewardBallIndex = (intent.selectedRewardBallIndex + 1) % count;
    }

    // 注目先はこのフレームのポインターか開いている詳細・購入確認だけから決める。
    // 初期のキーボード選択値や前画面の選択値で、先頭のカードを強調しない。
    int focusedOfferIndex = -1;
    if (!relics && !purchased)
    {
        if (ImGui::IsPopupOpen(DetailPopup) || ImGui::IsPopupOpen(PurchasePopup))
            focusedOfferIndex = pendingPurchaseOfferIndex;
        else if (ImGui::IsWindowHovered())
        {
            for (int index = 0; index < static_cast<int>(model.newBallOffers.size()) && index < 3; ++index)
            {
                const float x = 177 + index * 380.0f + (330 - RewardFieldLayout::NormalCardWidth) * 0.5f;
                if (model.newBallOffers[index] && ImGui::IsMouseHoveringRect(ui.At(x, RewardFieldLayout::NormalCardTop),
                    ui.At(x + RewardFieldLayout::NormalCardWidth,
                        RewardFieldLayout::NormalCardTop + RewardFieldLayout::NormalCardHeight)))
                {
                    focusedOfferIndex = index;
                    break;
                }
            }
        }
    }

    for (int index = 0; index < 3; ++index)
    {
        const float x = 177 + index * 380.0f;
        const float cardTop = relics ? 235.0f : RewardFieldLayout::NormalCardTop;
        const auto* ball = index < static_cast<int>(model.newBallOffers.size()) ? model.newBallOffers[index] : nullptr;
        const auto* relic = index < static_cast<int>(model.relicOffers.size()) ? model.relicOffers[index] : nullptr;
        const bool exists = relics ? relic != nullptr : ball != nullptr;
        const bool selected = relics ? index == intent.selectedRelicOfferIndex :
            intent.selectedRewardIndex == 0 && index == intent.selectedRewardBallIndex;
        ImGui::PushID(index);
        const float cardLeft = relics ? x : x + (330 - RewardFieldLayout::NormalCardWidth) * 0.5f;
        const float hitWidth = relics ? 330 : RewardFieldLayout::NormalCardWidth;
        const float hitHeight = relics ? 287 : RewardFieldLayout::NormalCardHeight;
        const bool clicked = ui.Hit("reward_card", cardLeft, cardTop, hitWidth, hitHeight);
        const bool hovered = ImGui::IsItemHovered();
        const bool showDetails = !relics && ball && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        if ((!relics || !chosen) && exists && !purchased &&
            (clicked || (!relics && keyboardConfirm && selected)))
        {
            if (relics) intent.selectedRelicOfferIndex = index;
            else
            {
                intent.selectedRewardIndex = 0;
                intent.selectedRewardBallIndex = index;
                pendingPurchaseOfferIndex = index;
                // 下記のカードごとの ID スコープの外で開く。
            }
        }
        ImGui::PopID();
        if (showDetails)
        {
            pendingPurchaseOfferIndex = index;
            ImGui::OpenPopup(DetailPopup);
        }
        if (!relics && !purchased && exists &&
            (clicked || (keyboardConfirm && selected))) ImGui::OpenPopup(PurchasePopup);
        // レリックの台紙は維持し、球の候補は戦闘と同じカードへ描く。
        if (relics)
        {
            // 無料レリックに値札は不要だが、共通の球の画像には値札が描き込まれている。
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(ui.At(x + 4, cardTop + 6), ui.At(x + 334, cardTop + 293),
                IM_COL32(0, 0, 0, 90), 12 * ui.scale);
            draw->AddRectFilled(ui.At(x, cardTop), ui.At(x + 330, cardTop + 287),
                IM_COL32(235, 222, 187, 255), 12 * ui.scale);
            draw->AddRect(ui.At(x, cardTop), ui.At(x + 330, cardTop + 287),
                IM_COL32(161, 134, 82, 255), 12 * ui.scale, 0, 2 * ui.scale);
        }
        if (relics && !purchased) ui.Highlight(x, cardTop, 330, 287, selected, hovered, exists);
        if (relics && relic)
        {
            RelicSymbolPresentation::Draw(ImGui::GetWindowDrawList(),relic->type,
                ui.At(x+105,247),ui.Size(120,100));
            ui.Text(relic->name, x + 18, 354, 294, 48, 26, Ink);
            ui.Text(relic->description, x + 8, 405, 314, 112, 22.25f, Ink, false);
        }
        else if (ball)
        {
            const ImVec2 cardPosition = ui.At(cardLeft, cardTop);
            const ImVec2 cardSize = ui.Size(RewardFieldLayout::NormalCardWidth, RewardFieldLayout::NormalCardHeight);
            const ImVec2 cardEnd(cardPosition.x + cardSize.x, cardPosition.y + cardSize.y);
            const bool cardHovered = hovered && ImGui::IsMouseHoveringRect(cardPosition, cardEnd);
            const float readableScale = (std::max)(.78f, cardSize.x / 252.0f);
            ImGui::PushFont(nullptr, 20.0f * ui.scale / readableScale);
            BallCardPresentation::DrawBallCardArtwork(*ball, ball->status.attack,
                cardPosition, cardSize, focusedOfferIndex == index,
                focusedOfferIndex >= 0 && focusedOfferIndex != index);
            ImGui::PopFont();
            auto* draw = ImGui::GetWindowDrawList();
            if (purchased) draw->AddRectFilled(cardPosition, cardEnd, IM_COL32(32, 36, 36, 142), 9 * ui.scale);
            const float width = GoldUi::Width(model.rewardBallCost, 24 * ui.scale, 21 * ui.scale);
            const ImVec2 price = ui.At(x + 165 - width / (2 * ui.scale),
                cardTop + RewardFieldLayout::NormalCardHeight + 6);
            draw->AddRectFilled(ImVec2(price.x - 12 * ui.scale, price.y - 2 * ui.scale),
                ImVec2(price.x + width + 12 * ui.scale, price.y + 26 * ui.scale),
                IM_COL32(35, 29, 24, 242), 7 * ui.scale);
            GoldUi::Draw(draw, price, model.rewardBallCost, 24 * ui.scale, 21 * ui.scale,
                purchased ? IM_COL32(194, 194, 194, 255) : Cream, purchased);
            if (cardHovered && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
                DrawBallCardHoverPreview(*ball, ball->status.attack, cardPosition, cardSize);
        }
        else
        {
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(ui.At(cardLeft, cardTop), ui.At(cardLeft + hitWidth, cardTop + hitHeight),
                IM_COL32(20, 31, 32, 230), 9 * ui.scale);
            ui.Text("候補がありません", x + 85, cardTop + 108, 160, 48, 23, Cream);
        }
    }

    if (!relics)
    {
        ui.Text("右クリック：詳細 ／ 左クリック：獲得確認 ／ 戻るとほかの報酬を選べます。",
            220, 596, 1008, 30, 22);
        if (PlateButton(ui, "back_to_reward_menu", 290, 666, 370, 64, "報酬一覧に戻る"))
        {
            deck.cardOffersOpen = false;
            pendingPurchaseOfferIndex = -1;
        }
        if (PlateButton(ui, "skip_reward", 788, 666, 370, 64, "受け取りを終える"))
            intent.skip = true;
    }
    else if (PlateButton(ui, "skip_reward", 500, 550, 448, 112, "受け取る"))
        intent.confirm = true;

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.12f, 0.065f, 0.17f, 1));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(Gold));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.34f, 0.16f, 0.43f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.48f, 0.26f, 0.57f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.57f, 0.34f, 0.65f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2);
    // 戦闘の手札と同じ、位置が固定された操作可能な詳細パネル。閉じる
    // ボタンは、共通描画器が残した最終カーソル位置を使う。
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2((std::min)(920.0f, viewport->WorkSize.x - 32.0f),
        (std::min)(552.0f, viewport->WorkSize.y - 32.0f)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ui.At(724, 530), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(DetailPopup, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        const int index = pendingPurchaseOfferIndex;
        const auto* ball = index >= 0 && index < static_cast<int>(model.newBallOffers.size()) ? model.newBallOffers[index] : nullptr;
        if (ball) BallCardPresentation::DrawBallDetailPopup(*ball, ball->status.attack);
        if (ImGui::Button("閉じる", ImVec2(-1.0f, 38.0f))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(ui.At(724, 530), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2((std::min)(520.0f, ImGui::GetMainViewport()->WorkSize.x - 24), 0), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal(PurchasePopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        const int index = pendingPurchaseOfferIndex;
        const auto* ball = index >= 0 && index < static_cast<int>(model.newBallOffers.size()) ? model.newBallOffers[index] : nullptr;
        const bool canBuy = ball && !purchased && model.playerMoney >= model.rewardBallCost;
        ImGui::TextUnformatted(ball ? PlayerBallText::GetDisplayName(*ball).c_str() : "候補がありません");
        ImGui::TextUnformatted("このボールを購入しますか？");
        GoldUi::Draw(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), model.rewardBallCost, 32, 24);
        ImGui::Dummy(ImVec2(150, 42));
        ImGui::Text("所持金：%d", model.playerMoney);
        if (!canBuy) ImGui::TextUnformatted("購入済み、または所持金が不足しています。");
        ImGui::BeginDisabled(!canBuy);
        if (ImGui::Button("Yes（購入）", ImVec2(200, 42)))
        {
            intent.selectedRewardIndex = 0;
            intent.selectedRewardBallIndex = index;
            intent.confirm = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("No（戻る）", ImVec2(200, 42))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    intent.modalOpen = deck.cardOffersOpen || ImGui::IsPopupOpen(PurchasePopup) || ImGui::IsPopupOpen(DetailPopup);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    return intent;
}
