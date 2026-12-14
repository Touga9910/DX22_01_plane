#include "GamePresentation.h"
#include "GamePresentationPrimitives.h"
#include "CombatOverlayDrawing.h"
#include "PlayerBallText.h"
#include "Game.h"
#include "GameRuntime.h"
#include "GameWorld.h"
#include "PlayerBall.h"
#include "Input.h"
#include "EnemyBall.h"
#include "BallAbilityReadiness.h"
#include "BattleHudReservations.h"
#include "BattleReadyPanel.h"
#include "imgui/imgui.h"

#pragma execution_character_set("utf-8")

#include <algorithm>
#include <cfloat>
#include <cmath>

using DirectX::SimpleMath::Vector3;
using namespace GamePresentationPrimitives;
using namespace CombatOverlayDrawing;

/// <summary>
/// 能力軸のリソースや現在の効果を、自球側のバッジとツールチップに描画する。
/// </summary>
void GamePresentation::DrawPlayerResourceBadges(Game& game)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
		ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNavFocus |
		ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
		ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoInputs;
	const auto players = GameRuntime::World().GetComponents<PlayerBall>();
	const PlayerBall* player = players.empty() ? nullptr : players.front();
	if (player == nullptr || player->IsDefeated()) return;
	ImVec2 center;
	ImVec2 top;
	if (!TryProjectToScreen(player->GetPosition(), center) ||
		!TryProjectToScreen(player->GetPosition() + Vector3(
			0.0f, player->GetBall()->GetRadius(), 0.0f), top))
		return;
	const float projectedRadius = (std::max)(14.0f, std::abs(center.y - top.y));
	if (player->IsPowerDragging())
	{
		ImDrawList* gaugeDrawList = ImGui::GetBackgroundDrawList(
			ImGui::GetMainViewport());
		const float powerRatio = player->GetShotPowerRatio();
		const float gaugeRadius = projectedRadius + 8.0f;
		constexpr float gaugeStart = -3.92699082f;
		constexpr float gaugeSweep = 4.71238898f;
		DrawArc(
			gaugeDrawList,
			center,
			gaugeRadius,
			gaugeStart,
			gaugeStart + gaugeSweep,
			IM_COL32(4, 10, 18, 205),
			3.6f);
		const ImU32 powerColor = powerRatio >= 0.72f
			? IM_COL32(255, 119, 58, 245)
			: powerRatio >= 0.38f
			? IM_COL32(255, 215, 74, 245)
			: IM_COL32(76, 218, 255, 245);
		// 入力と威力計算で使うクライアント座標を、投影表示と同じImGui座標へ合わせる。
		const auto dragStart = player->GetPowerDragStartMousePosition();
		const auto dragCurrent = Input::GetMousePosition();
		const ImVec2 dragStartScreen(viewport->Pos.x + dragStart.x, viewport->Pos.y + dragStart.y);
		const ImVec2 dragCurrentScreen(viewport->Pos.x + dragCurrent.x, viewport->Pos.y + dragCurrent.y);
		const auto dragLayout = BattleViewportLayout::Calculate(viewport->Size.x, viewport->Size.y);
		gaugeDrawList->PushClipRect(
			ImVec2(viewport->Pos.x + dragLayout.stagePadding, viewport->Pos.y + dragLayout.stageTop),
			ImVec2(viewport->Pos.x + viewport->Size.x - dragLayout.stagePadding,
				viewport->Pos.y + dragLayout.stageBottom), true);
		// 背景レイヤーに描き、HUDやツールチップと画面外を覆わない。
		gaugeDrawList->AddLine(dragStartScreen, dragCurrentScreen, WithAlpha(powerColor, 0.42f), 1.5f);
		gaugeDrawList->AddCircleFilled(dragStartScreen, 3.0f, WithAlpha(powerColor, 0.65f));
		gaugeDrawList->AddCircle(dragStartScreen, 4.5f, WithAlpha(powerColor, 0.80f), 16, 1.0f);
		gaugeDrawList->PopClipRect();
		DrawArc(
			gaugeDrawList,
			center,
			gaugeRadius,
			gaugeStart,
			gaugeStart + gaugeSweep * powerRatio,
			powerColor,
			2.4f);
	}
	std::vector<ResourceBadge> resources;
	const int heavyStacks = game.GetHeavyCollisionCount();
	if (heavyStacks > 0)
		resources.push_back({ CombatIconKind::ResourceHeavy, PresentationUtf8(u8"重量スタック"),
							 PresentationUtf8(u8"重量軸の能力発動に使う蓄積値です。"), heavyStacks,
							 IM_COL32(255, 146, 61, 255) });
	const int pierceStacks = game.GetPierceTraceState().stackCount;
	const int traceCount = static_cast<int>(game.GetPierceTraceState().traces.size());
	if (pierceStacks > 0 || traceCount > 0)
		resources.push_back({ CombatIconKind::ResourcePierce, PresentationUtf8(u8"貫通"),
							 PresentationUtf8(u8"左が貫通痕数、右が貫通スタック数です。"), pierceStacks,
							 IM_COL32(184, 92, 255, 255) });
	const int cushionStacks = CushionChargeRules::TotalStacks(game.GetCushionCharges());
	if (cushionStacks > 0)
		resources.push_back({ CombatIconKind::ResourceReflect, PresentationUtf8(u8"反射スタック"),
							 PresentationUtf8(u8"壁反射で獲得し、反射軸の能力発動に使う蓄積値です。"), cushionStacks,
							 IM_COL32(255, 221, 58, 255) });
	if (game.GetPlayerAnchorStacks() > 0)
		resources.push_back({ CombatIconKind::ResourceAnchor, PlayerBallText::ResourceName(PlayerBallText::CardResource::PlayerAnchor),
							 PlayerBallText::ResourceHelp(PlayerBallText::CardResource::PlayerAnchor),
							 game.GetPlayerAnchorStacks(), IM_COL32(75, 225, 183, 255) });
	BallAbilityReadiness::Result ability;
	if (game.IsShotPreparationInputEnabled() &&
		(game.GetBattleState() == BattleState::AimingDirection || game.GetBattleState() == BattleState::AimingPower))
	{
		const auto* selected = game.GetBallOffer(game.GetSelectedBallOfferIndex());
		if (selected)
		{
			BallAbilityReadiness::Context context;
			context.heavyStacks = heavyStacks;
			context.pierce = &game.GetPierceTraceState();
			context.reflectionStacks = cushionStacks;
			context.playerAnchorStacks = game.GetPlayerAnchorStacks();
			for (const auto* enemy : GameRuntime::World().GetComponents<EnemyBall>())
				if (enemy && enemy->CanParticipateInCombat())
					context.livingEnemyMarks.push_back(enemy->GetAnchorStacks());
			ability = BallAbilityReadiness::Evaluate(*selected,context);
		}
	}
	if (resources.empty() && ability.hint.empty())
		return;

	constexpr float pierceSideWidth = 12.0f;
	constexpr float pierceGroupWidth = kCombatIconSize + pierceSideWidth * 2.0f;
	float rowWidth = resources.empty() ? 0.0f : (resources.size() - 1) * kCombatIconSpacing;
	for (const ResourceBadge& resource : resources)
	{
		rowWidth += resource.icon == CombatIconKind::ResourcePierce ? pierceGroupWidth : kResourceBadgeWidth;
	}
	const float hintTop = resources.empty() ? 0.0f : kResourceBadgeHeight + 3.0f;
	const float rowHeight = ability.hint.empty() ? kResourceBadgeHeight : hintTop + 20.0f;
	if (!ability.hint.empty())
		rowWidth = (std::max)(rowWidth, ImGui::GetFont()->CalcTextSizeA(13,FLT_MAX,0,ability.hint.c_str()).x+12);
	std::optional<ImVec4> readyRegion;
	if (game.IsShotPreparationInputEnabled())
	{
		const auto ready = BattleReadyPanelLayout::Calculate(viewport,
			game.GetBallOffer(game.GetSelectedBallOfferIndex()));
		readyRegion = ImVec4(ready.position.x, ready.position.y,
			ready.position.x + ready.size.x, ready.position.y + ready.size.y);
	}
	auto reserved = BattleHudReservations::Calculate(viewport->WorkPos, viewport->WorkSize,
		game.GetBallOfferCount(), game.GetBallHandHiddenRatio(), readyRegion);
	if (m_ShotSummaryVisible)
		reserved.emplace_back(m_ShotSummaryBounds[0], m_ShotSummaryBounds[1],
			m_ShotSummaryBounds[2], m_ShotSummaryBounds[3]);
	if (m_TutorialMessageFrame.visible)
	{
		const auto& box = m_TutorialMessageFrame.bounds;
		reserved.emplace_back(box[0], box[1], box[2], box[3]);
	}
	const auto battleLayout = BattleViewportLayout::Calculate(viewport->WorkSize.x, viewport->WorkSize.y);
	const auto placement = BattleHudReservations::PlacePlayerResources(viewport->WorkPos, viewport->WorkSize,
		viewport->WorkPos.y + battleLayout.stageTop, center, projectedRadius,
		ImVec2(rowWidth, rowHeight), reserved);
	if (placement.hidden) return;
	const ImVec2 rowPosition = placement.position;
	if (placement.moved)
	{
		ImGui::GetBackgroundDrawList(ImGui::GetMainViewport())->AddLine(placement.link.start, placement.link.end,
			IM_COL32(133, 203, 220, 110), 1.0f);
	}

	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(rowPosition);
	ImGui::SetNextWindowSize(ImVec2(rowWidth, rowHeight));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(kCombatIconSpacing, 0.0f));
	if (ImGui::Begin("##player_synergy_resources", nullptr, flags))
	{
		if (!ability.hint.empty())
		{
			const ImU32 color = ability.overcharged ? IM_COL32(255,210,84,245) : ability.ready
				? IM_COL32(94,238,190,245) : IM_COL32(190,197,209,230);
			const ImVec2 lo(rowPosition.x,rowPosition.y+hintTop);
			const ImVec2 hi(rowPosition.x+rowWidth,rowPosition.y+rowHeight);
			auto* draw = ImGui::GetWindowDrawList();
			draw->AddRectFilled(lo,hi,IM_COL32(6,15,24,225),4);
			draw->AddRect(lo,hi,color,4,0,ability.overcharged?1.8f:1.0f);
			draw->AddText(ImGui::GetFont(),13,{lo.x+6,lo.y+3},color,ability.hint.c_str());
		}
		for (std::size_t index = 0; index < resources.size(); ++index)
		{
			if (index > 0)
				ImGui::SameLine();
			const ResourceBadge& resource = resources[index];
			const ImVec2 iconMinimum = ImGui::GetCursorScreenPos();
			if (resource.icon == CombatIconKind::ResourcePierce)
			{
				const ImVec2 groupMaximum(iconMinimum.x + pierceGroupWidth, iconMinimum.y + kResourceBadgeHeight);
				const ImVec2 imageMinimum(iconMinimum.x + pierceSideWidth, iconMinimum.y);
				const ImVec2 imageMaximum(imageMinimum.x + kCombatIconSize, imageMinimum.y + kCombatIconSize);
				ImGui::Dummy(ImVec2(pierceGroupWidth, kResourceBadgeHeight));
				ImDrawList* resourceDrawList = ImGui::GetWindowDrawList();
				DrawCombatIcon(resourceDrawList, CombatIconKind::ResourcePierce,
					imageMinimum, imageMaximum);
				char traceText[12]{};
				char stackText[12]{};
				sprintf_s(traceText, "%d", traceCount);
				sprintf_s(stackText, "%d", pierceStacks);
				const float valueFontSize = ImGui::GetFontSize() * 0.67f;
				const ImVec2 traceSize = ImGui::GetFont()->CalcTextSizeA(valueFontSize, FLT_MAX, 0.0f, traceText);
				const ImVec2 stackSize = ImGui::GetFont()->CalcTextSizeA(valueFontSize, FLT_MAX, 0.0f, stackText);
				DrawOutlinedValue(resourceDrawList,
					ImVec2(iconMinimum.x + (pierceSideWidth - traceSize.x) * 0.5f,
						iconMinimum.y + (kCombatIconSize - traceSize.y) * 0.5f),
					traceText, IM_COL32(230, 204, 255, 255), 0.67f);
				DrawOutlinedValue(resourceDrawList,
					ImVec2(imageMaximum.x + (pierceSideWidth - stackSize.x) * 0.5f,
						iconMinimum.y + (kCombatIconSize - stackSize.y) * 0.5f),
					stackText, IM_COL32(230, 204, 255, 255), 0.67f);

				const ImVec2 mouse = ImGui::GetIO().MousePos;
				if (mouse.x >= iconMinimum.x && mouse.x < imageMinimum.x && mouse.y >= iconMinimum.y &&
					mouse.y < groupMaximum.y)
				{
					ImGui::BeginTooltip();
					ImGui::TextColored(ImVec4(0.78f, 0.46f, 1.0f, 1.0f), PresentationUtf8(u8"貫通痕: %d"), traceCount);
					ImGui::TextUnformatted(PresentationUtf8(u8"フィールド上に残っている貫通痕の数です。"));
					ImGui::EndTooltip();
				}
				else if (mouse.x >= imageMinimum.x && mouse.x < imageMaximum.x && mouse.y >= imageMinimum.y &&
					mouse.y < imageMaximum.y)
				{
					ImGui::BeginTooltip();
					ImGui::TextColored(ImVec4(0.78f, 0.46f, 1.0f, 1.0f), "%s", resource.title);
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
				ImGui::TextUnformatted(resource.description);
				ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				else if (mouse.x >= imageMaximum.x && mouse.x < groupMaximum.x && mouse.y >= iconMinimum.y &&
					mouse.y < groupMaximum.y)
				{
					ImGui::BeginTooltip();
					ImGui::TextColored(ImVec4(0.78f, 0.46f, 1.0f, 1.0f), PresentationUtf8(u8"貫通スタック: %d"),
						pierceStacks);
					ImGui::TextUnformatted(PresentationUtf8(u8"次の貫通能力に使う蓄積値です。"));
					ImGui::EndTooltip();
				}
				continue;
			}
			const ImVec2 iconMaximum(iconMinimum.x + kResourceBadgeWidth, iconMinimum.y + kResourceBadgeHeight);
			ImGui::Dummy(ImVec2(kResourceBadgeWidth, kResourceBadgeHeight));
			DrawResourceBadge(ImGui::GetWindowDrawList(), iconMinimum, resource);
			if (IsMouseInside(iconMinimum, iconMaximum))
			{
				ImGui::BeginTooltip();
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(resource.color), "%s: %d", resource.title,
					resource.value);
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
				ImGui::TextUnformatted(resource.description);
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
		}
	}
	ImGui::End();
	ImGui::PopStyleVar(2);
}
