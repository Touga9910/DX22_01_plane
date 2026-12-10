#include "BallAcquisitionResultJson.h"
#include "PlayerDeck.h"
#include "PlayerRunStatus.h"
#include "RunController.h"
#include "RunEventRuntime.h"
#include "RunMap.h"
#include "ProgressionProfile.h"

#include <cassert>
#include <iostream>
#include <cstdlib>

#undef assert
#define assert(condition) do { if (!(condition)) { std::cerr << "Assertion failed: " #condition << " line " << __LINE__ << '\n'; std::exit(1); } } while (false)

namespace
{
PlayerBallData Ball(const char* id)
{
    PlayerBallData ball;
    ball.definitionId = id;
    ball.status.attack = 1;
    ball.upgradeTable[0].attack = 2;
    ball.upgradeTable[1].attack = 3;
    return ball;
}

void Configure(RunController& run, bool relic = true)
{
    const auto basic = Ball("player_standard");
    run.Deck().SetDefaultDeck(std::vector<PlayerBallData>(8, basic));
    run.Deck().SetCatalog({basic, Ball("player_pierce")});
    run.Deck().SetEventDefinitions({Ball("player_healing"), Ball("player_vampire"),
        Ball("player_ultimate_standard"), Ball("player_ultimate_guard")});
    run.Deck().ResetToDefault();
    run.Status().maxHp = run.Status().currentHp = 40;
    run.Status().money = 100;
    run.Relics().fill(false);
    if (relic) assert(run.GrantRelic(static_cast<int>(RelicType::PortableGrindstone)));
}

void CheckResult(const RunController& run, bool triggered, int before, int after)
{
    const auto& result = run.LastBallAcquisition();
    assert(result.acquired && result.instanceId != 0 && !result.ballId.empty());
    assert(result.autoUpgradeTriggered == triggered && result.hpCost == (triggered ? 2 : 0));
    assert(result.upgradeLevelBefore == before && result.upgradeLevelAfter == after);
    BallAcquisitionResult restored;
    assert(ReadBallAcquisitionResult(WriteBallAcquisitionResult(result), restored));
    assert(restored.instanceId == result.instanceId && restored.ballId == result.ballId &&
        restored.autoUpgradeTriggered == triggered && restored.upgradeLevelAfter == after);
    assert(!BallAcquisitionMessage(restored).empty());
    if (triggered) assert(BallAcquisitionMessage(restored).find("HP -2") != std::string::npos);
}
}

int main()
{
    RunController run;
    Configure(run, false);
    assert(run.AcquireCatalogBall(0));
    assert(run.Status().currentHp == 40);
    CheckResult(run, false, 0, 0);
    assert(run.GrantRelic(static_cast<int>(RelicType::PortableGrindstone)));
    for (int i = 0; i < run.Deck().GetRewardTargetCount(); ++i)
        assert(run.Deck().GetRewardTarget(i)->upgradeLevel == 0); // 所持済み球への遡及なし。
    assert(run.AcquireCatalogBall(0)); // 戦闘報酬もこの共通入口を使う。
    assert(run.Status().currentHp == 38);
    CheckResult(run, true, 0, 1);
    const auto resultId = run.LastBallAcquisition().instanceId;
    const auto resultJson = WriteBallAcquisitionResult(run.LastBallAcquisition());
    auto savedDeck = run.Deck().CaptureSnapshot();
    assert(run.Deck().RestoreSnapshot(std::move(savedDeck)));
    assert(run.Status().currentHp == 38 && run.Deck().LastAcquiredBall()->upgradeLevel == 1);
    for (int i = 0; i < 3; ++i) // 表示・MCPの照会で二重適用しない。
    {
        assert(WriteBallAcquisitionResult(run.LastBallAcquisition()) == resultJson);
        assert(run.Status().currentHp == 38 && run.LastBallAcquisition().instanceId == resultId);
    }
    auto invalid = resultJson;
    invalid["hp_cost"] = 0;
    BallAcquisitionResult restored;
    assert(!ReadBallAcquisitionResult(invalid, restored));

    for (const int hp : {1, 2, 3})
    {
        run.Status().currentHp = hp;
        assert(run.AcquireCatalogBall(0));
        assert(run.Status().currentHp == (hp == 3 ? 1 : hp));
        CheckResult(run, hp == 3, 0, hp == 3 ? 1 : 0);
    }
    auto upgraded = Ball("player_standard");
    upgraded.upgradeLevel = 1;
    upgraded.status = upgraded.upgradeTable[0];
    run.Status().currentHp = 10;
    assert(run.AcquireBall(upgraded));
    CheckResult(run, true, 1, 2);
    assert(run.Status().currentHp == 8);
    upgraded.upgradeLevel = 2;
    upgraded.status = upgraded.upgradeTable[1];
    assert(run.AcquireBall(upgraded));
    CheckResult(run, false, 2, 2);
    assert(run.Status().currentHp == 8);

    run.ShopBallOffers() = {0};
    assert(run.BuyShopBallOffer(0, 20));
    CheckResult(run, true, 0, 1);
    const int purchaseHp = run.Status().currentHp;
    assert(!run.BuyShopBallOffer(0, 20));
    assert(run.Status().currentHp == purchaseHp);

    RunMap map;
    map.Generate(407, 0, 15, 6);
    RunMapNode node;
    node.floor = 3;
    for (const char* event : {"lost_ball_locker", "four_crests", "life_spring"})
    {
        RunController acquisitionRun;
        Configure(acquisitionRun);
        int eventActions = 0;
        RunEventResult acquiredResult;
        RunEvents::Application acquiredApplication;
        const auto offer = RunEvents::Build(map, node, acquisitionRun.Status(), acquisitionRun.Deck(), 0, event, true);
        int choice = -1;
        for (int i = 0; i < static_cast<int>(offer.options.size()); ++i)
            if (offer.options[i].effect == RunEvents::Effect::Acquire ||
                offer.options[i].effect == RunEvents::Effect::AcquireDefinition) { choice = i; break; }
        assert(choice >= 0);
        assert(RunEvents::Apply(map, node, event, acquisitionRun, eventActions, acquiredResult,
            choice, -1, acquiredApplication));
        assert(acquisitionRun.Status().currentHp == 38 && acquiredResult.acquisition.autoUpgradeTriggered);
        assert(acquiredResult.acquisition.hpCost == 2 && acquiredResult.acquisition.upgradeLevelAfter == 1);
    }
    {
        RunController relicRun;
        Configure(relicRun, false);
        const int relicIndex = static_cast<int>(RelicType::PortableGrindstone);
        assert(!relicRun.BuyRelic(relicIndex));
        ProgressionProfile profile;
        profile.achievements.fill(true);
        for (bool midBoss : {false, true})
        {
            const auto offers = relicRun.RollRelicOffers(static_cast<int>(RelicType::Count), midBoss, profile);
            assert(std::find(offers.begin(), offers.end(), relicIndex) == offers.end());
        }
        int polishActions = 0;
        RunEventResult polishResult;
        RunEvents::Application polishApplication;
        const auto polish = RunEvents::Build(map, node, relicRun.Status(), relicRun.Deck(), 0, "polishing_table", false);
        const int target = polish.options[0].choice.targets.front().index;
        assert(RunEvents::Apply(map, node, "polishing_table", relicRun, polishActions, polishResult,
            0, target, polishApplication));
        const auto after = RunEvents::Build(map, node, relicRun.Status(), relicRun.Deck(), polishActions, "polishing_table", false);
        for (const auto& option : after.options)
            if (option.effect == RunEvents::Effect::GrantGrindstone) assert(!option.choice.enabled);
    }
    Configure(run);
    int actions = 0;
    RunEventResult eventResult;
    RunEvents::Application application;
    assert(RunEvents::Apply(map, node, "four_crests", run, actions, eventResult, 0, -1, application));
    assert(eventResult.acquisition.autoUpgradeTriggered && eventResult.acquisition.hpCost == 2);
    assert(eventResult.acquisition.instanceId == run.Deck().LastAcquiredBall()->instanceId);
    const int eventHp = run.Status().currentHp;
    assert(!RunEvents::Apply(map, node, "four_crests", run, actions, eventResult, 0, -1, application));
    assert(run.Status().currentHp == eventHp);

    // 複製・交換・変換は新規取得の自動強化対象外。
    for (const char* event : {"twin_altar", "trade_workshop"})
    {
        eventResult = {};
        const auto offer = RunEvents::Build(map, node, run.Status(), run.Deck(), actions, event, true);
        int choice = -1, target = -1;
        for (int i = 0; i < static_cast<int>(offer.options.size()); ++i)
            if (offer.options[i].choice.enabled && !offer.options[i].choice.targets.empty() &&
                (offer.options[i].effect == RunEvents::Effect::Duplicate || offer.options[i].effect == RunEvents::Effect::Trade))
            { choice = i; target = offer.options[i].choice.targets.front().index; break; }
        assert(choice >= 0);
        assert(RunEvents::Apply(map, node, event, run, actions, eventResult, choice, target, application));
        assert(run.Status().currentHp == eventHp && !eventResult.acquisition.acquired);
    }
    for (const char* event : {"blood_pact", "ultimate_forge"})
    {
        eventResult = {};
        const auto offer = RunEvents::Build(map, node, run.Status(), run.Deck(), actions, event, true);
        const auto& choice = offer.options.front().choice;
        std::vector<std::uint64_t> selected;
        for (int i = 0; i < choice.requiredTargets; ++i) selected.push_back(choice.targets[i].instanceId);
        const int hpBefore = run.Status().currentHp;
        assert(RunEvents::Apply(map, node, event, run, actions, eventResult, 0, -1, application, selected));
        assert(!eventResult.acquisition.acquired && application.autoUpgradeHpCost == 0);
        assert(run.Status().currentHp == (std::min)(hpBefore, run.Status().maxHp));
    }
    std::cout << "Portable grindstone: acquisition results, shop/event, HP floor, max level, excluded effects and one-time application passed\n";
}
