#include "GamePresentation.h"
#include "BallCardPresentation.h"
#include "BattleHandLayout.h"
#include "BallAbilityReadiness.h"
#include "PlayerBallData.h"
#include "imgui/imgui.h"

#pragma execution_character_set("utf-8")

#include <algorithm>
#include <optional>

using namespace BallCardPresentation;

/// <summary>
/// 球候補の手札を描画し、プレイヤーが選んだ候補や確定操作を返す。
/// </summary>
BallSelectionPresentationIntent GamePresentation::DrawBallSelection(
	const BallSelectionPresentationModel& model)
{
	BallSelectionPresentationIntent intent{
		model.selectedOfferIndex,
		model.selectedHoldIndex,
		false,
	};
	const int offerCount = static_cast<int>(model.offers.size());
	if (offerCount <= 0)
	{
		return intent;
	}

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float hiddenRatio = std::clamp(model.handHiddenRatio, 0.0f, 1.0f);
	if (hiddenRatio >= 1.0f)
	{
		return intent;
	}
	const auto hand = BattleHandLayout::Calculate(viewport->WorkSize.x,
		viewport->WorkSize.y, offerCount, hiddenRatio);
	constexpr float gap = BattleHandLayout::Gap;
	const float cardBottom = viewport->WorkPos.y + hand.cardBottom;
	const ImVec2 fixedCardSize(hand.cardWidth, hand.cardHeight);
	const float cardsStartX = viewport->WorkPos.x + hand.cardsStartX;
	constexpr float hoverScale = BattleHandLayout::HoverScale;
	constexpr float hoverLift = BattleHandLayout::HoverLift;
	// カーソルを重ねたカードは上へ拡大する。そのはみ出し分を ImGui の
	// ウィンドウ内に確保し、イラストや枠が上端で切れないようにする。
	const float panelHeight = hand.panelHeight;
	const ImVec2 panelPosition(viewport->WorkPos.x, viewport->WorkPos.y + hand.panelTop);

	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(panelPosition, ImGuiCond_Always);
	ImGui::SetNextWindowSize(
		ImVec2(viewport->WorkSize.x, panelHeight),
		ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	const ImGuiWindowFlags flags =
		ImGuiWindowFlags_NoDecoration |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoBackground |
		ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoFocusOnAppearing |
		ImGuiWindowFlags_NoNavFocus |
		ImGuiWindowFlags_NoScrollbar |
		ImGuiWindowFlags_NoScrollWithMouse;
	ImGui::Begin("##ball_card_hud", nullptr, flags);
	ImGui::BeginDisabled(!model.selectionInteractive);

	ImDrawList* drawList = ImGui::GetWindowDrawList();
	drawList->AddRectFilledMultiColor(
		ImVec2(panelPosition.x, cardBottom - fixedCardSize.y - 16.0f),
		ImVec2(panelPosition.x + viewport->WorkSize.x, cardBottom + 12.0f),
		IM_COL32(5, 9, 15, 0),
		IM_COL32(5, 9, 15, 0),
		IM_COL32(5, 9, 15, 218),
		IM_COL32(5, 9, 15, 218));
	int hoveredIndex = -1;
	auto* hoverStorage = ImGui::GetStateStorage();
	const ImGuiID hoverIndexKey = ImGui::GetID("##previous_hovered_card");
	const ImGuiID hoverFrameKey = ImGui::GetID("##previous_hovered_frame");
	const int previousHover = hoverStorage->GetInt(hoverFrameKey, -2) == ImGui::GetFrameCount() - 1
		? hoverStorage->GetInt(hoverIndexKey, -1) : -1;
	if (model.selectionInteractive)
	{
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		for (int index = 0; index < offerCount; ++index)
		{
			const float slotLeft = cardsStartX +
				static_cast<float>(index) * (fixedCardSize.x + gap);
			if (mouse.x >= slotLeft && mouse.x <= slotLeft + fixedCardSize.x &&
				mouse.y >= cardBottom - fixedCardSize.y && mouse.y <= cardBottom)
			{
				hoveredIndex = index;
				break;
			}
		}
		// 前フレームに実際に拡大した1枚だけ、その見えている上端・左右を維持する。
		// 未ホバーのカードの外側から、新たなホバーやクリックを発生させない。
		if (hoveredIndex < 0 && previousHover >= 0 && previousHover < offerCount)
		{
			const float slotLeft = cardsStartX + previousHover * (fixedCardSize.x + gap);
			const float left = slotLeft - fixedCardSize.x * (hoverScale - 1.0f) * 0.5f;
			const float top = cardBottom - fixedCardSize.y * hoverScale - hoverLift;
			if (mouse.x >= left && mouse.x <= left + fixedCardSize.x * hoverScale &&
				mouse.y >= top && mouse.y <= cardBottom - hoverLift)
			{
				hoveredIndex = previousHover;
			}
		}
	}
	hoverStorage->SetInt(hoverIndexKey, hoveredIndex);
	hoverStorage->SetInt(hoverFrameKey, ImGui::GetFrameCount());

	const int guideIndex = hoveredIndex >= 0 ? hoveredIndex : model.selectedOfferIndex;
	std::optional<ImVec2> guideAnchor;
	const auto drawCard = [&](int index)
	{
		const PlayerBallData* ball = model.offers[static_cast<std::size_t>(index)];
		if (ball == nullptr)
		{
			return;
		}

		const bool selected = model.selectionVisible && intent.selectedOfferIndex == index;
		const bool held = intent.selectedHoldIndex == index;
		const float slotLeft = cardsStartX +
			static_cast<float>(index) * (fixedCardSize.x + gap);
		const bool hovered = hoveredIndex == index;
		const float cardScale = hovered ? hoverScale : 1.0f;
		const ImVec2 cardSize(
			fixedCardSize.x * cardScale,
			fixedCardSize.y * cardScale);
		const ImVec2 cardPosition(
			slotLeft - (cardSize.x - fixedCardSize.x) * 0.5f,
			cardBottom - cardSize.y - (hovered ? hoverLift : 0.0f));
		if (index == guideIndex)
		{
			guideAnchor = ImVec2(cardPosition.x + cardSize.x * 0.5f, cardPosition.y);
		}
		const BallCardInteraction interaction = DrawBallSelectionCard(
			*ball,
			index,
			model.effectiveAttacks[static_cast<std::size_t>(index)],
			cardPosition,
			cardSize,
			selected,
			held);
		if (static_cast<std::size_t>(index) < model.abilityHints.size() && !model.abilityHints[index].empty())
		{
			const bool ready = static_cast<std::size_t>(index) < model.abilityReady.size() && model.abilityReady[index];
			const bool peak = static_cast<std::size_t>(index) < model.abilityOvercharged.size() && model.abilityOvercharged[index];
			const auto badge = BallAbilityReadiness::LayoutBadge(cardPosition, cardSize, model.abilityHints[index].c_str());
			const ImU32 accent = peak ? IM_COL32(255,210,84,245) : ready
				? IM_COL32(94,238,190,245) : IM_COL32(190,197,209,225);
			drawList->AddRectFilled(badge.minimum,badge.maximum,IM_COL32(6,15,24,235),4);
			drawList->AddRect(badge.minimum,badge.maximum,accent,4,0,peak?1.8f:1.0f);
			drawList->AddText(ImGui::GetFont(),badge.fontSize,
				{badge.minimum.x+4,badge.minimum.y+(badge.maximum.y-badge.minimum.y-badge.fontSize)*.5f},
				accent,model.abilityHints[index].c_str());
		}

		if (interaction.openDetails)
		{
			m_BallDetailOfferIndex = index;
			ImGui::OpenPopup("ボール詳細");
		}

		if (interaction.select)
		{
			if (intent.selectedOfferIndex != index)
			{
				intent.selectedOfferIndex = index;
				if (held)
				{
					intent.selectedHoldIndex = -1;
				}
				intent.selectionChanged = true;
			}
			intent.confirmSelection = true;
		}

	};

	for (int index = 0; index < offerCount; ++index)
	{
		if (index != hoveredIndex)
		{
			drawCard(index);
		}
	}
	if (hoveredIndex >= 0)
	{
		drawCard(hoveredIndex);
	}

	const ImGuiViewport* detailViewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(ImVec2(
		(std::min)(920.0f, detailViewport->WorkSize.x - 32.0f),
			(std::min)(552.0f, detailViewport->WorkSize.y - 32.0f)),
		ImGuiCond_Appearing);
	if (ImGui::BeginPopupModal("ボール詳細", nullptr, ImGuiWindowFlags_NoResize))
	{
		const PlayerBallData* detailBall =
			m_BallDetailOfferIndex >= 0 && m_BallDetailOfferIndex < offerCount
			? model.offers[static_cast<std::size_t>(m_BallDetailOfferIndex)]
			: nullptr;
		if (detailBall != nullptr)
		{
			DrawBallDetailPopup(
				*detailBall,
				model.effectiveAttacks[static_cast<std::size_t>(m_BallDetailOfferIndex)]);
		}
		if (ImGui::Button("閉じる", ImVec2(-1.0f, 38.0f)))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	if (model.selectionInteractive && !intent.confirmSelection && guideAnchor &&
		!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
	{
		DrawTutorialBallChoice(*guideAnchor);
	}

	ImGui::EndDisabled();
	ImGui::End();
	ImGui::PopStyleVar(2);
	return intent;
}
