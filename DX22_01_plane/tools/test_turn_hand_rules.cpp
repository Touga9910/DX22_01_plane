#include "../PlayerDeck.h"
#include "../GameBallSelectionState.h"
#include "../BattleFlowRules.h"
#include "../ShotCombatRules.h"
#include "../BallStatusJson.h"
#include "../PlayerBallText.h"
#include "../PlayerBallSaveData.h"
#include <algorithm>
#include <cassert>
#include <crtdbg.h>
#include <fstream>
#include <iostream>
#include <set>

namespace
{
int CatalogIndex(const std::vector<PlayerBallData>& catalog, const std::string& id)
{
    for (int i = 0; i < static_cast<int>(catalog.size()); ++i)
        if (catalog[i].definitionId == id) return i;
    return -1;
}

PlayerDeck FreshDeck(const std::vector<PlayerBallData>& catalog,
    const std::vector<PlayerBallData>& starter, unsigned seed)
{
    PlayerDeck deck;
    deck.SetDefaultDeck(starter); deck.SetCatalog(catalog); deck.Seed(seed);
    deck.ResetToDefault();
    return deck;
}

bool Contains(const PlayerDeck& deck, const BuildContinuationOfferRoll& roll,
    const std::string& id)
{
    for (int index : roll.catalogIndices)
        if (deck.GetCatalogBall(index)->definitionId == id) return true;
    return false;
}

void CheckContinuationOffers(const std::vector<PlayerBallData>& catalog,
    const std::vector<PlayerBallData>& starter)
{
    const auto add = [&](PlayerDeck& deck, const std::string& id)
    { assert(deck.AddCatalogBall(CatalogIndex(catalog, id))); };
    for (bool distinct : {false, true})
    {
        for (unsigned seed = 1; seed <= 80; ++seed)
        {
            // 未変更の初期デッキでも、1つだけある重量球へプレイヤーを誘導しない.
            auto before = FreshDeck(catalog, starter, seed), after = before;
            const auto original = distinct ? before.RollDistinctCatalogOfferIndices(3)
                : before.RollCatalogOfferIndices(3);
            const auto untouched = after.RollBuildContinuationOffers(3, distinct);
            assert(untouched.catalogIndices == original && untouched.continuationOfferIndex == -1);
            assert(before.RandomEngine() == after.RandomEngine());

            for (const auto& pair : std::vector<std::pair<std::string, std::string>>{
                {"player_heavy", "player_chain_impact"},
                {"player_pierce_finisher", "player_minion_finisher"},
                {"player_cushion_charge", "player_ricochet_finisher"},
                {"player_reflection_setup", "player_ricochet_finisher"},
                {"player_origin_anchor", "player_anchor_finisher"}})
            {
                auto chosen = FreshDeck(catalog, starter, seed);
                add(chosen, pair.first);
                auto control = chosen;
                const auto random = distinct ? control.RollDistinctCatalogOfferIndices(3)
                    : control.RollCatalogOfferIndices(3);
                const auto offered = chosen.RollBuildContinuationOffers(3, distinct);
                assert(offered.catalogIndices.size() == 3 && Contains(chosen, offered, pair.second));
                assert(offered.missingRole == "resource_finisher");
                assert(offered.catalogIndices[0] == random[0] && offered.catalogIndices[1] == random[1]);
                const bool alreadyPresent = std::find(random.begin(), random.end(),
                    CatalogIndex(catalog, pair.second)) != random.end();
                if (alreadyPresent)
                {
                    assert(offered.catalogIndices == random);
                    assert(chosen.RandomEngine() == control.RandomEngine());
                }
                if (distinct)
                    assert(std::set<int>(offered.catalogIndices.begin(), offered.catalogIndices.end()).size() == 3);

                // 独立した準備役とフィニッシャーがそろったら、保険を終了する.
                add(chosen, pair.second); control = chosen;
                const auto completedRandom = distinct ? control.RollDistinctCatalogOfferIndices(3)
                    : control.RollCatalogOfferIndices(3);
                assert(chosen.RollBuildContinuationOffers(3, distinct).catalogIndices == completedRandom);
                assert(chosen.RandomEngine() == control.RandomEngine());
            }
        }
    }
    // 既存の初期カードを強化することも、意図的なビルド選択である.
    auto upgraded = FreshDeck(catalog, starter, 42);
    for (int i = 0; i < upgraded.GetRewardTargetCount(); ++i)
        if (auto* ball = upgraded.GetRewardTarget(i); ball->definitionId == "player_heavy")
            ball->upgradeLevel = 1;
    assert(Contains(upgraded, upgraded.RollBuildContinuationOffers(), "player_chain_impact"));

    auto compressed = FreshDeck(catalog, starter, 44);
    add(compressed, "player_heavy");
    for (int i = 0; i < compressed.GetRewardTargetCount(); ++i)
        if (const auto* ball = compressed.GetRewardTarget(i);
            ball->definitionId == "player_heavy" && ball->instanceId <= starter.size())
        { assert(compressed.RemoveRewardTarget(i)); break; }
    auto compressedRestored = FreshDeck(catalog, starter, 999);
    assert(compressedRestored.RestoreSnapshot(compressed.CaptureSnapshot()));
    const auto compressedOffer = compressed.RollBuildContinuationOffers();
    const auto compressedReplay = compressedRestored.RollBuildContinuationOffers();
    assert(Contains(compressed, compressedOffer, "player_chain_impact"));
    assert(compressedOffer.catalogIndices == compressedReplay.catalogIndices &&
        compressed.RandomEngine() == compressedRestored.RandomEngine());

    // 別の重量軸カードを選んだ後も、初期の重量球は準備役として数える.
    auto heavyFinisher = FreshDeck(catalog, starter, 43);
    add(heavyFinisher, "player_chain_impact");
    auto heavyControl = heavyFinisher;
    assert(heavyFinisher.RollBuildContinuationOffers().catalogIndices == heavyControl.RollCatalogOfferIndices());
    // その準備役を除くと、逆方向のつながりが候補になる.
    for (int i = 0; i < heavyFinisher.GetRewardTargetCount(); ++i)
        if (heavyFinisher.GetRewardTarget(i)->definitionId == "player_heavy")
        { assert(heavyFinisher.RemoveRewardTarget(i)); break; }
    const auto heavySetup = heavyFinisher.RollBuildContinuationOffers();
    assert(heavySetup.axisId == "heavy" && heavySetup.missingRole == "setup_generator");
    assert(Contains(heavyFinisher, heavySetup, "player_heavy") || Contains(heavyFinisher, heavySetup, "player_lightweight"));

    for (const auto& finisher : {"player_minion_finisher", "player_ricochet_finisher", "player_anchor_finisher"})
    {
        auto deck = FreshDeck(catalog, starter, 810);
        add(deck, finisher);
        const auto offered = deck.RollBuildContinuationOffers();
        assert(offered.continuationOfferIndex >= 0 && offered.missingRole == "setup_generator");
        const auto id = deck.GetCatalogBall(offered.catalogIndices[offered.continuationOfferIndex])->definitionId;
        if (std::string(finisher) == "player_minion_finisher")
            assert(id == "player_pierce" || id == "player_pierce_finisher" || id == "player_refractive_pierce");
        else if (std::string(finisher) == "player_ricochet_finisher")
            assert(id == "player_cushion_charge" || id == "player_reflection_setup");
        else assert(id == "player_anchor" || id == "player_origin_anchor");
    }
    auto limited = catalog;
    std::erase_if(limited, [](const auto& ball) { return ball.definitionId == "player_minion_finisher"; });
    auto locked = FreshDeck(limited, starter, 901);
    assert(locked.AddCatalogBall(CatalogIndex(limited, "player_pierce_finisher")));
    auto control = locked;
    assert(locked.RollBuildContinuationOffers().catalogIndices == control.RollCatalogOfferIndices());
    assert(locked.RandomEngine() == control.RandomEngine());

    auto saved = FreshDeck(catalog, starter, 1256);
    add(saved, "player_minion_finisher"); add(saved, "player_cushion_charge");
    auto restored = FreshDeck(catalog, starter, 999);
    assert(restored.RestoreSnapshot(saved.CaptureSnapshot()));
    for (int draw = 0; draw < 20; ++draw)
    {
        const auto left = saved.RollBuildContinuationOffers(3, true);
        const auto right = restored.RollBuildContinuationOffers(3, true);
        assert(left.catalogIndices == right.catalogIndices && left.axisId == right.axisId &&
            left.missingRole == right.missingRole && left.continuationOfferIndex == right.continuationOfferIndex);
        assert(saved.RandomEngine() == restored.RandomEngine());
    }
    auto empty = FreshDeck({}, starter, 0);
    assert(empty.RollBuildContinuationOffers(3).catalogIndices.empty());
    assert(saved.RollBuildContinuationOffers(0).catalogIndices.empty());
    std::cout << "Continuation offers: starter RNG, missing setup/finisher, unlocked stock, unique shops and save replay passed\n";
}
}

/// <summary>
/// ターン中の勝利と衝突判定、ガード強化、デッキ上限と球選択を検証する。
/// </summary>
int main()
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    // クリア済みの空ワールドは、ステージ読み込み中の空ワールドと異なる.
    assert(!BattleFlowRules::IsLegacyVictory(false, 0));
    assert(!BattleFlowRules::IsLegacyVictory(true, 1));
    assert(BattleFlowRules::IsLegacyVictory(true, 0));
    assert(!BattleFlowRules::IsPhaseVictory(true, 1, 2, 0));
    assert(BattleFlowRules::IsPhaseVictory(true, 2, 2, 0));
    assert(ShotCombatRules::EnemyCollisionDamage(3, 0) == 3);
    assert(ShotCombatRules::EnemyCollisionDamage(0, 0) == 0);
    assert(ShotCombatRules::EnemyCollisionDamage(3, 2) == 5);

    // 実際の定義とJSON入出力で、衝撃ゼロと両方のシールド効果を保持する.
    nlohmann::json data;
    std::ifstream("assets/data/player_status.json") >> data;
    bool guardFound = false;
    for (const auto& def : data.at("balls"))
    {
        if (def.at("id") != "player_guard") continue;
        guardFound = true;
        auto status = ReadPlayerBallStatus(def.at("status"),
            ReadPlayerBallStatus(data.at("status")));
        assert(status.attack == 1 && status.impactAttack == 0 && status.shotShield == 3);
        assert(status.enemyCollisionShield == 0);
        status = ReadPlayerBallStatus(def.at("upgrades").at(0), status);
        assert(status.attack == 1 && status.impactAttack == 1 && status.shotShield == 4);
        status = ReadPlayerBallStatus(def.at("upgrades").at(1), status);
        assert(status.attack == 1 && status.impactAttack == 1 && status.shotShield == 5);
        assert(status.enemyCollisionShield == 1);
        assert(IsValidPlayerBallStatus(status));
        assert(WritePlayerBallStatus(ReadPlayerBallStatus(WritePlayerBallStatus(status))) ==
            WritePlayerBallStatus(status));
        auto invalid = status;
        invalid.impactAttack = -1;
        assert(!IsValidPlayerBallStatus(invalid));
        PlayerBallData guard;
        guard.definitionId = "player_guard"; guard.status = status;
        assert(std::string(PlayerBallText::GetName(guard.definitionId)) != "player_guard");
        assert(!PlayerBallText::GetShortDescription(guard).empty());
    }
    assert(guardFound);
    const auto loaded = PlayerBallDataLoader::Load("assets/data/player_status.json", {}, {});
    // イベント専用4球も定義ファイルへ追加済み。全定義が読み込まれることを確認する。
    assert(loaded.ballDefinitions.size() == data.at("balls").size());
    for (auto definition : loaded.ballDefinitions)
    {
        if (definition.definitionId != "player_guard")
        {
            const int expectedImpact = definition.definitionId == "player_ultimate_standard" ? 2 : 1;
            assert(definition.status.impactAttack == expectedImpact);
            const bool gainsImpact = definition.definitionId == "player_healing" ||
                definition.definitionId == "player_vampire";
            for (std::size_t level = 0; level < definition.upgradeTable.size(); ++level)
                assert(definition.upgradeTable[level].impactAttack ==
                    (gainsImpact && level == 1 ? 2 : expectedImpact));
            continue;
        }
        assert(definition.status.impactAttack == 0 && definition.status.shotShield == 3);
        assert(definition.upgradeTable[0].impactAttack == 1 && definition.upgradeTable[0].shotShield == 4);
        definition.instanceId = 42;
        definition.upgradeLevel = 2;
        definition.status = definition.upgradeTable[1];
        auto saved = PlayerBallSaveData::BallToJson(definition);
        auto roundtrip = PlayerBallSaveData::BallFromJson(saved);
        assert(PlayerBallSaveData::BallToJson(roundtrip) == saved);
        saved["upgrade_model_version"] = 6;
        saved["status"].erase("impactAttack");
        auto migrated = PlayerBallSaveData::BallFromJson(saved);
        assert(migrated.instanceId == 42 && migrated.upgradeLevel == 2);
        assert(migrated.status.impactAttack == 1 && migrated.status.shotShield == 5);
        assert(migrated.status.enemyCollisionShield == 1);
        saved["upgrade_model_version"] = 7;
        bool rejected = false;
        try { (void)PlayerBallSaveData::BallFromJson(saved); }
        catch (const std::runtime_error&) { rejected = true; }
        assert(rejected);
    }
    const auto starterCards = PlayerBallDataLoader::LoadDeck(
        "assets/data/player_deck.json", loaded.ballDefinitions);
    assert(starterCards.size() == 13);
    CheckContinuationOffers(loaded.ballDefinitions, starterCards);

    nlohmann::json starter;
    std::ifstream("assets/data/player_deck.json") >> starter;
    assert(starter.at("deck").size() == 13);
    int standardCount = 0, heavyCount = 0, guardCount = 0;
    for (const auto& id : starter.at("deck"))
    { standardCount += id == "player_standard"; heavyCount += id == "player_heavy";
      guardCount += id == "player_guard"; }
    assert(standardCount == 6 && heavyCount == 1 && guardCount == 6);

    for (const int handSize : {5, 7})
    {
        PlayerDeck deck;
        deck.SetDefaultDeck(starterCards); deck.Seed(123); deck.ResetToDefault();
        for (int turn = 0; turn < 30; ++turn)
        {
            assert(deck.PrepareOffer(handSize));
            assert(deck.GetOfferCount() == handSize);
            auto before = deck.CaptureSnapshot();
            assert(!deck.SelectOffer(-1, -1));
            assert(deck.GetOfferCount() == handSize);
            // 旧形式の正の保持要求でも、未使用カードを保持できない.
            assert(deck.SelectOffer(handSize - 1, 0));
            assert(!deck.HasHeldBall() && deck.GetOfferCount() == 0);
            assert(deck.GetDiscardPileCount() ==
                static_cast<int>(before.discardPile.size()) + handSize - 1);
            deck.MarkCurrentUsed(); assert(deck.DiscardCurrentIfUsed());
            assert(deck.GetRewardTargetCount() == 13);
            std::set<std::uint64_t> ids;
            for (int i = 0; i < deck.GetRewardTargetCount(); ++i)
                assert(ids.insert(deck.GetRewardTarget(i)->instanceId).second);
            assert(ids.size() == 13);
        }
        // 古いセーブの保持カードは、失われずに捨て札へ移動する.
        auto old = deck.CaptureSnapshot();
        old.heldBall = old.discardPile.back(); old.discardPile.pop_back();
        assert(deck.RestoreSnapshot(old));
        assert(!deck.HasHeldBall() && deck.GetRewardTargetCount() == 13);
    }
    GameBallSelectionState selection;
    selection.Begin(7, 3);
    assert(selection.HeldOfferIndex() == -1);
    assert(selection.SelectedOfferIndex() == 0 && !selection.IsSelectionVisible());
    assert(selection.ApplyPresentationSelection(0, -1, 7) && !selection.IsSelectionVisible());
    assert(!selection.SelectOffer(7, 7) && !selection.IsSelectionVisible());
    assert(selection.SelectOffer(6, 7));
    assert(selection.IsSelectionVisible());
    assert(selection.ConfirmSelection(7));
    selection.Update(0.25f); assert(selection.IsShotReady());
    assert(selection.CancelShotPreparation());
    selection.Update(0.25f); assert(selection.IsSelectionInteractive());
    assert(selection.SelectedOfferIndex() == 6);
    selection.Begin(7, -1);
    assert(selection.SelectedOfferIndex() == 0 && !selection.IsSelectionVisible());
    assert(selection.ConfirmSelection(7) && selection.IsSelectionVisible()); // 先頭も明示確定時だけ強調。
    std::cout << "Turn/hand rules: victory, impact, guard upgrades, 5/7-card ownership, legacy save and selection passed\n";
}
