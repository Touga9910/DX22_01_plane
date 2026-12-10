#pragma once

#include "RunEventView.h"
#include "BallAcquisitionResultJson.h"
#include "json/json.hpp"

#include <algorithm>
#include <string>

// UIと同じイベントスナップショットをMCPへ公開する。比較の数値はruntimeの予測値を使う。
namespace RunEventMcpJson
{
inline bool SelectionComplete(const RunEventViewSnapshot& view, int choiceIndex)
{
    if (choiceIndex < 0 || choiceIndex >= static_cast<int>(view.choices.size())) return false;
    const auto& choice = view.choices[choiceIndex];
    if (!choice.enabled || choice.requiredTargets <= 0 || view.selectionChoice != choiceIndex ||
        view.selectedInstances.size() != static_cast<std::size_t>(choice.requiredTargets)) return false;
    for (const auto id : view.selectedInstances)
        if (std::count(view.selectedInstances.begin(), view.selectedInstances.end(), id) != 1 ||
            std::none_of(choice.targets.begin(), choice.targets.end(),
                [id](const auto& target) { return target.instanceId == id; })) return false;
    return true;
}

inline bool CanCancel(const RunEventViewSnapshot& view)
{
    return !view.result.pending && view.selectionChoice >= 0 &&
        view.selectionChoice < static_cast<int>(view.choices.size()) &&
        view.choices[view.selectionChoice].requiredTargets > 0;
}

inline bool CanChoose(const RunEventViewSnapshot& view)
{
    return !view.result.pending && (CanCancel(view) ||
        std::any_of(view.choices.begin(), view.choices.end(), [](const auto& choice) { return choice.enabled; }));
}

inline const char* Phase(const RunEventViewSnapshot& view)
{
    if (view.result.pending) return "result";
    if (CanCancel(view)) return SelectionComplete(view, view.selectionChoice) ? "ready_to_confirm" : "selecting";
    return "choices";
}

inline nlohmann::json Selection(const RunEventViewSnapshot& view)
{
    return {
        {"choice_index", view.selectionChoice}, {"selected_instance_ids", view.selectedInstances},
        {"selected_count", view.selectedInstances.size()},
        {"required_count", CanCancel(view) ? view.choices[view.selectionChoice].requiredTargets : 0},
        {"can_confirm", SelectionComplete(view, view.selectionChoice)}, {"can_cancel", CanCancel(view)},
        {"confirm_target_index", -1}, {"cancel_target_index", -2},
    };
}

inline const char* ActionStatus(const RunEventViewSnapshot& before,
    const RunEventViewSnapshot& after, int choiceIndex, int targetIndex)
{
    const auto& choice = before.choices[choiceIndex];
    if (choice.requiredTargets > 0 && targetIndex == -2) return "selection_cancelled";
    if (choice.requiredTargets > 0 && targetIndex >= 0)
    {
        const auto found = std::find_if(choice.targets.begin(), choice.targets.end(),
            [targetIndex](const auto& target) { return target.index == targetIndex; });
        if (found != choice.targets.end() && before.selectionChoice == choiceIndex &&
            std::find(before.selectedInstances.begin(), before.selectedInstances.end(), found->instanceId) !=
                before.selectedInstances.end()) return "target_deselected";
        return "target_selected";
    }
    return !after.result.pending && choice.effectId == "reroll" ? "target_rerolled" : "effect_applied";
}

inline nlohmann::json Result(const RunEventResult& result)
{
    return {
        {"pending", result.pending}, {"repeatable", result.repeatable}, {"starts_battle", result.startsBattle},
        {"title", result.title}, {"detail", result.detail},
        {"hp_before", result.hpBefore}, {"hp_after", result.hpAfter},
        {"max_hp_before", result.maxHpBefore}, {"max_hp_after", result.maxHpAfter},
        {"money_before", result.moneyBefore}, {"money_after", result.moneyAfter},
        {"ball_acquisition", WriteBallAcquisitionResult(result.acquisition)},
    };
}

template <class DeckBall, class CatalogBall, class BallJson>
nlohmann::json Write(const RunEventViewSnapshot& view,
    DeckBall deckBall, CatalogBall catalogBall, BallJson ballJson)
{
    using nlohmann::json;
    auto choices = json::array();
    for (int index = 0; index < static_cast<int>(view.choices.size()); ++index)
    {
        const auto& choice = view.choices[index];
        const bool activeSelection = view.selectionChoice == index;
        auto targets = json::array();
        auto materials = json::array();
        for (const auto& target : choice.targets)
        {
            const auto* ball = deckBall(target.index);
            const bool valid = ball && ball->instanceId == target.instanceId;
            const bool selected = activeSelection &&
                std::find(view.selectedInstances.begin(), view.selectedInstances.end(), target.instanceId) != view.selectedInstances.end();
            auto data = valid ? ballJson(*ball, target.index) : json(nullptr);
            targets.push_back({{"target_index", target.index}, {"instance_id", target.instanceId},
                {"label", target.label}, {"detail", target.detail}, {"ball", data}, {"selected", selected}});
            if (selected && valid) materials.push_back(std::move(data));
        }
        const auto* offered = choice.ballPreview ? &*choice.ballPreview : catalogBall(choice.catalogIndex);
        auto output = choice.preview && choice.preview->available && choice.preview->outputBall
            ? ballJson(*choice.preview->outputBall, -1)
            : offered ? ballJson(*offered, -1) : json(nullptr);
        const int required = choice.requiredTargets > 0 ? choice.requiredTargets : choice.targets.empty() ? 0 : 1;
        const bool outputTargetDependent = choice.targets.size() > 1 &&
            (choice.effectId == "upgrade" || choice.effectId == "duplicate");
        const bool complete = required == 0 || SelectionComplete(view, index);
        const auto status = !choice.enabled ? "disabled" : complete ? "ready_to_confirm"
            : choice.requiredTargets > 0 && activeSelection ? "selecting" : "target_required";
        json comparison = {
            {"status", status}, {"required_count", required}, {"selected_count", materials.size()},
            {"preview_available", choice.preview && choice.preview->available},
            {"output_target_dependent", outputTargetDependent},
            {"selection_complete", complete}, {"can_confirm", choice.enabled && complete},
            {"disabled_reason", choice.disabledReason.empty() && !choice.enabled ? choice.detail : choice.disabledReason},
            {"materials", std::move(materials)}, {"output_ball", output},
            {"output_count", choice.preview ? choice.preview->outputCount : 0},
            {"resources", nullptr}, {"preview_acquisition", WriteBallAcquisitionResult(
                choice.preview ? choice.preview->acquisition : BallAcquisitionResult{})},
        };
        if (choice.preview && choice.preview->available)
        {
            const auto& preview = *choice.preview;
            comparison["resources"] = {
                {"hp_before", preview.hpBefore}, {"hp_after", preview.hpAfter},
                {"max_hp_before", preview.maxHpBefore}, {"max_hp_after", preview.maxHpAfter},
                {"money_before", preview.moneyBefore},
                {"money_after", preview.moneyAfter ? json(*preview.moneyAfter) : json(nullptr)},
                {"money_after_min", preview.moneyAfterMin}, {"money_after_max", preview.moneyAfterMax},
                {"deck_count_before", preview.deckCountBefore}, {"deck_count_after", preview.deckCountAfter},
                {"outcome_uncertain", preview.uncertain},
            };
        }
        json value = {
            {"choice_index", index}, {"label", choice.label}, {"detail", choice.detail},
            {"enabled", choice.enabled}, {"requires_confirmation", choice.requiresConfirmation},
            {"effect_id", choice.effectId}, {"hp_cost", choice.hpCost}, {"money_cost", choice.moneyCost},
            {"amount", choice.amount}, {"catalog_index", choice.catalogIndex},
            {"required_targets", choice.requiredTargets},
            {"ball_preview", choice.ballPreview ? ballJson(*choice.ballPreview, -1) : json(nullptr)},
            {"output_ball", output}, {"targets", std::move(targets)}, {"comparison", std::move(comparison)},
            {"disabled_reason", choice.disabledReason.empty() && !choice.enabled ? choice.detail : choice.disabledReason},
        };
        if (choice.gambleSuccessPercent > 0)
            value["gamble"] = {{"success_percent", choice.gambleSuccessPercent},
                {"money_on_success", choice.gambleSuccessMoney}, {"money_on_failure", 0}};
        choices.push_back(std::move(value));
    }
    json result = {
        {"title", view.title}, {"event_id", view.eventId}, {"phase", Phase(view)},
        {"selection_choice", view.selectionChoice}, {"selected_instance_ids", view.selectedInstances},
        {"selection", Selection(view)}, {"result", Result(view.result)}, {"choices", std::move(choices)},
    };
    if (view.treasureRelicIndex != InvalidTreasureRelic) result["treasure_relic_index"] = view.treasureRelicIndex;
    return result;
}
}
