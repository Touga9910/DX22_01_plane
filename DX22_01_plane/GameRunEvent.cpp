#include "Game.h"
#include "GameRuntimeState.h"

#pragma execution_character_set("utf-8")
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "RunController.h"
#include "RunEventRuntime.h"
#include "RunProgressController.h"
#include "BallAcquisitionResultJson.h"
#include "json/json.hpp"

#include <utility>

namespace
{
const RunMapNode* ActiveEvent(const RunMap& map)
{
    const auto* node = map.Node(map.Active());
    return node && (node->type == StageRouteType::Event || node->type == StageRouteType::Treasure) ? node : nullptr;
}
}

void Game::PrepareRunEvent()
{
    const auto& map = GetRunMap();
    const auto* node = ActiveEvent(map);
    if (!node) return;
    if (!m_RunEventId.empty())
    {
        if (node->type == StageRouteType::Event && !m_RunEventResult.pending)
            RunEvents::PrepareTargets(*m_RunController, *node, m_RunEventActions, m_RunEventId);
        return;
    }
    if (node->type == StageRouteType::Treasure)
    {
        std::vector<int> eligible;
        for (int index = 0; index < GetRelicCount(); ++index)
        {
            const auto* relic = GetRelic(index);
            if (relic && !relic->eventExclusive && !HasRelic(relic->type)) eligible.push_back(index);
        }
        std::seed_seq seed{map.Seed(), static_cast<unsigned>(node->id), 1909u};
        std::mt19937 rng(seed);
        const int index = eligible.empty() ? NoTreasureRelic : eligible[rng() % eligible.size()];
        m_RunEventId = "treasure/" + std::to_string(index);
        RecordBalanceEvent("treasure_enter", {{"node_id", node->id}, {"relic_index", index}});
        return;
    }
    m_RunEventId = IsDebugRunMode() && FindRunEventDefinition(m_DebugRunEventId)
        ? m_DebugRunEventId
        : RunEvents::SelectEventId(map, *node, m_RunController->Status(), m_RunController->Deck(),
            HasRelic(RelicType::PortableGrindstone));
    m_RunController->Progress().RecordEvent(m_RunEventId);
    RunEvents::PrepareTargets(*m_RunController, *node, m_RunEventActions, m_RunEventId);
    RecordBalanceEvent("run_event_enter", {
        { "event", m_RunEventId }, { "node_id", node->id },
        { "hp", m_RunController->Status().currentHp }, { "max_hp", m_RunController->Status().maxHp },
        { "money", m_RunController->Status().money },
    });
}

RunEventViewSnapshot Game::CaptureRunEvent(bool includePreviews) const
{
    if (GetCurrentSceneType() != SceneType::Event || GetRunPhase() != RunPhase::NormalRoute) return {};
    const auto& map = GetRunMap();
    const auto* node = ActiveEvent(map);
    if (!node) return {};
    const auto& status = m_RunController->Status();
    if (node->type == StageRouteType::Treasure)
    {
        RunEventViewSnapshot view{"宝箱", status.currentHp, status.maxHp, status.money, {}, "treasure"};
        view.result = m_RunEventResult;
        view.treasureRelicIndex = ParseTreasureRelic(m_RunEventId, GetRelicCount());
        if (!view.result.pending && view.treasureRelicIndex != InvalidTreasureRelic)
        {
            const auto* relic = view.treasureRelicIndex >= 0 ? GetRelic(view.treasureRelicIndex) : nullptr;
            view.choices.push_back({relic ? relic->name : "先へ進む",
                relic ? relic->description : "獲得できるレリックはありません。", true,
                {}, false, relic ? "claim_treasure" : "leave"});
        }
        return view;
    }
    auto offer = RunEvents::Build(map, *node, status, m_RunController->Deck(), m_RunEventActions, m_RunEventId, HasRelic(RelicType::PortableGrindstone));
    RunEventViewSnapshot snapshot{ offer.title, status.currentHp, status.maxHp, status.money, {}, offer.id };
    snapshot.result = m_RunEventResult;
    snapshot.selectionChoice = map.EventSelectionChoice();
    snapshot.selectedInstances = map.EventSelectedInstances();
    snapshot.deck = RunEvents::CaptureDeck(m_RunController->Deck());
    if (!snapshot.result.pending)
        for (int index = 0; index < static_cast<int>(offer.options.size()); ++index)
        {
            auto& choice = offer.options[index].choice;
            if (includePreviews)
                choice.preview = RunEvents::Preview(map, *node, *m_RunController, m_RunEventActions,
                    m_RunEventId, index, snapshot.selectionChoice == index
                        ? std::span<const std::uint64_t>(snapshot.selectedInstances) : std::span<const std::uint64_t>{});
            snapshot.choices.push_back(std::move(choice));
        }
    return snapshot;
}

bool Game::ChooseRunEvent(int choiceIndex, int targetIndex)
{
    if (GetCurrentSceneType() != SceneType::Event || GetRunPhase() != RunPhase::NormalRoute) return false;
    const auto& map = GetRunMap();
    const auto* node = ActiveEvent(map);
    if (!node) return false;
    if (m_RuntimeState->Transition().Active()) return false;
    if (node->type == StageRouteType::Treasure)
    {
        if (choiceIndex != 0 || targetIndex != -1 || m_RunEventResult.pending) return false;
        const int index = ParseTreasureRelic(m_RunEventId, GetRelicCount());
        if (index == InvalidTreasureRelic || (index >= 0 && !GrantRelic(index, "treasure"))) return false;
        const auto* relic = index >= 0 ? GetRelic(index) : nullptr;
        const auto& status = m_RunController->Status();
        m_RunEventResult = {true, false, m_RunEventId, relic ? relic->name : "宝箱",
            relic ? relic->description : "獲得できるレリックはありません。",
            status.currentHp, status.currentHp, status.money, status.money};
        m_RunEventResult.maxHpBefore = m_RunEventResult.maxHpAfter = status.maxHp;
        SaveRunCheckpoint(SceneType::Event, false, false);
        return true;
    }
    const auto view = CaptureRunEvent();
    if (choiceIndex < 0 || static_cast<std::size_t>(choiceIndex) >= view.choices.size() ||
        !view.choices[choiceIndex].enabled) return false;
    const auto& choice = view.choices[choiceIndex];
    auto& progress = m_RunController->Progress();
    if (choice.requiredTargets > 0 && targetIndex >= 0)
    {
        const auto target = std::find_if(choice.targets.begin(), choice.targets.end(),
            [targetIndex](const auto& candidate) { return candidate.index == targetIndex; });
        if (target == choice.targets.end() ||
            !progress.ToggleEventTarget(choiceIndex, target->instanceId, choice.requiredTargets)) return false;
        SaveRunCheckpoint(SceneType::Event, false, false);
        return true;
    }
    if (choice.requiredTargets > 0 && targetIndex == -2)
    {
        progress.ClearEventSelection();
        SaveRunCheckpoint(SceneType::Event, false, false);
        return true;
    }
    if (choice.requiredTargets > 0 && view.selectionChoice != choiceIndex) return false;
    const std::span<const std::uint64_t> selected = choice.requiredTargets > 0
        ? std::span<const std::uint64_t>(view.selectedInstances) : std::span<const std::uint64_t>{};
    RunEvents::Application application;
    if (!RunEvents::Apply(map, *node, m_RunEventId, *m_RunController, m_RunEventActions,
        m_RunEventResult, choiceIndex, targetIndex, application, selected)) return false;
    progress.ClearEventSelection();

    if (application.effectId == "upgrade" || application.effectId == "sell" || application.effectId == "remove" || application.effectId == "trade")
        RemoveBalanceAutoPendingBall(application.targetInstanceId);
    if (!application.acquiredBallId.empty()) NotifyBallAcquired(application.acquiredBallId);
    if (application.autoUpgradeHpCost > 0)
        RecordBalanceEvent("portable_grindstone", {{"source", m_RunEventId},
            {"hp_cost", application.autoUpgradeHpCost},
            {"ball_acquisition", WriteBallAcquisitionResult(m_RunEventResult.acquisition)}});
    nlohmann::json transformed = nlohmann::json::array();
    for (const auto& ball : application.transformedInstances)
    {
        RemoveBalanceAutoPendingBall(ball.instanceId);
        transformed.push_back({{"instance_id", ball.instanceId}, {"definition_id", ball.definitionId},
            {"upgrade_level", ball.upgradeLevel}, {"result_instance_id", ball.resultInstanceId}});
    }
    RecordBalanceEvent("run_event_choice", {
        { "event", m_RunEventId }, { "node_id", node->id }, { "choice_index", choiceIndex },
        { "effect", application.effectId }, { "target_instance_id", application.targetInstanceId },
        { "acquired_ball_id", application.acquiredBallId },
        { "hp_before", m_RunEventResult.hpBefore }, { "hp_after", m_RunEventResult.hpAfter },
        { "max_hp_before", m_RunEventResult.maxHpBefore }, { "max_hp_after", m_RunEventResult.maxHpAfter },
        { "transformed_instances", std::move(transformed) },
        { "ball_acquisition", WriteBallAcquisitionResult(m_RunEventResult.acquisition) },
        { "money_before", m_RunEventResult.moneyBefore }, { "money_after", m_RunEventResult.moneyAfter },
        { "money_award", application.moneyAward }, { "grindstone_hp_cost", application.autoUpgradeHpCost }, { "polish_actions", m_RunEventActions },
    });
    SaveRunCheckpoint(SceneType::Event, false, false);
    return true;
}
