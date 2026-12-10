#include "../GameSaveManager.h"
#include "../GameRunSaveState.h"
#include "../GamePersistenceRuntime.h"
#include "../PlayerBallSaveData.h"
#include "../json/json.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <iostream>
#include <sstream>
#include <string_view>
#include <vector>
#include "test_checks.h"

namespace fs = std::filesystem;
using nlohmann::json;
const fs::path path = "saves/run_save.json";

/// <summary>
/// テスト用のセーブファイルをバイナリで読み込み、その内容を返す。
/// </summary>
std::string Read()
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
/// <summary>
/// テスト用のセーブファイルを指定されたバイト列で上書きする。
/// </summary>
void Write(const std::string& bytes)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << bytes;
    assert(file.good());
}

void WriteWithChecksum(json document)
{
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : document["payload"].dump())
    {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::ostringstream checksum;
    checksum << std::hex << std::setw(16) << std::setfill('0') << hash;
    document["checksum"] = checksum.str();
    Write(document.dump());
}

/// <summary>
/// 隔離された作業場所で、セーブの保存と復元、不正データの拒否、失敗時の保護を検証する。
/// </summary>
int main(int argc, char** argv)
{
    // このテストを、ユーザーの既存セーブに対して実行しない.
    assert(!fs::exists("saves"));
    GameRunSaveSnapshot snapshot;
    snapshot.status.maxHp = 40;
    snapshot.status.currentHp = 31;
    snapshot.status.money = 27;
    snapshot.status.progress = 1;
    snapshot.progress.map.Generate(20261120);
    snapshot.runSeed = 20261120;
    snapshot.routeSelectionSeed = 20261120;
    snapshot.stageSelectionSeed = 1024;
    snapshot.deck.randomEngine.seed(12345);
    snapshot.pocketRandomEngine.seed(54321);
    snapshot.relicRandomEngine.seed(91723);
    for (int i = 0; i < 5; ++i)
    {
        PlayerBallData ball;
        ball.definitionId = "player_standard";
        ball.instanceId = i + 1;
        snapshot.deck.drawPile.push_back(ball);
    }
    snapshot.deck.nextInstanceId = 6;
    GameRunLoadRules rules{false, 15, static_cast<int>(RelicType::Count), 18};
    GameRunRestoreRequest restored;
    std::string message;
    assert(!GameSaveManager::Inspect().exists);
    assert(!GameSaveManager::Load(rules, restored, message));
    assert(GameSaveManager::Save(snapshot, SceneType::Select, false, false, message));
    const std::string original = Read();
    const auto info = GameSaveManager::Inspect();
    assert(info.exists && info.valid && info.currentHp == 31 && info.money == 27);
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.resumeScene == SceneType::Select);
    assert(restored.snapshot.status.currentHp == 31 && restored.snapshot.status.maxHp == 40);
    assert(restored.snapshot.status.money == 27);
    assert(restored.snapshot.deck.drawPile.size() == 5);
    assert(restored.snapshot.deck.nextInstanceId == 6);
    assert(restored.snapshot.deck.randomEngine == snapshot.deck.randomEngine);
    assert(restored.snapshot.pocketRandomEngine == snapshot.pocketRandomEngine);
    assert(restored.snapshot.relicRandomEngine == snapshot.relicRandomEngine);
    assert(restored.snapshot.progress.map.Save() == snapshot.progress.map.Save());
    assert(!GameSaveManager::Save(snapshot, SceneType::Title, false, false, message));
    assert(!GameSaveManager::Save(snapshot, SceneType::Select, true, false, message));
    assert(Read() == original);

    // 一時ファイルの書き込みが失敗しても、既存の有効なチェックポイントを保持する.
    fs::create_directory(path.string() + ".tmp");
    assert(!GameSaveManager::Save(snapshot, SceneType::Select, false, false, message));
    assert(Read() == original);
    fs::remove(path.string() + ".tmp");
    Write("{truncated");
    assert(!GameSaveManager::Inspect().valid);
    assert(!GameSaveManager::Load(rules, restored, message));
    auto document = json::parse(original);
    document["payload"]["run"]["money"] = 999;
    Write(document.dump());
    assert(!GameSaveManager::Load(rules, restored, message));
    document = json::parse(original);
    document["schema_version"] = 999;
    Write(document.dump());
    assert(!GameSaveManager::Load(rules, restored, message));
    Write(original);
    assert(GameSaveManager::Load(rules, restored, message));

    // 生成v1の実ユーザー保存には1球のデッキがある。補充や削除をせず、
    // 明示されたv1の非空デッキだけを保存し直しても同じ内容で再開できる。
    for (int version = 1; version <= 6; ++version)
    {
        for (int count = 1; count < PlayerDeck::MinimumDeckSize; ++count)
        {
            auto smallDeck = snapshot;
            smallDeck.progress.map.Generate(20261120, 0, 15, version);
            smallDeck.deck.drawPile.resize(count);
            const std::string previous = Read();
            const bool saved = GameSaveManager::Save(smallDeck, SceneType::Select, false, false, message);
            assert(saved == (version == 1));
            if (saved)
            {
                const auto firstSave = json::parse(Read());
                assert(GameSaveManager::Load(rules, restored, message));
                assert(restored.snapshot.deck.drawPile.size() == count);
                assert(restored.snapshot.progress.map.Version() == 1);
                assert(restored.snapshot.progress.map.Save() == smallDeck.progress.map.Save());
                assert(restored.snapshot.deck.randomEngine == smallDeck.deck.randomEngine);
                assert(restored.snapshot.pocketRandomEngine == smallDeck.pocketRandomEngine);
                assert(restored.snapshot.relicRandomEngine == smallDeck.relicRandomEngine);
                assert(restored.snapshot.status.currentHp == smallDeck.status.currentHp);
                assert(restored.snapshot.status.maxHp == smallDeck.status.maxHp);
                assert(restored.snapshot.status.money == smallDeck.status.money);
                PlayerDeck legacyLiveDeck;
                assert(legacyLiveDeck.RestoreSnapshot(restored.snapshot.deck));
                assert(!legacyLiveDeck.RemoveRewardTarget(0));
                assert(legacyLiveDeck.GetRewardTargetCount() == count);
                assert(GameSaveManager::Save(restored.snapshot, restored.resumeScene, false, false, message));
                assert(json::parse(Read())["payload"]["deck"] == firstSave["payload"]["deck"]);
                assert(GameSaveManager::Load(rules, restored, message));
                assert(restored.snapshot.deck.drawPile.size() == count);
                assert(restored.snapshot.progress.map.Version() == 1);
            }
            else assert(Read() == previous);

            // チェックサムが正しい小デッキでもv2以降は受け付けない。
            auto smallDocument = json::parse(original);
            smallDocument["payload"]["run_map"] = smallDeck.progress.map.Save();
            smallDocument["payload"]["deck"]["draw_pile"].erase(
                smallDocument["payload"]["deck"]["draw_pile"].begin() + count,
                smallDocument["payload"]["deck"]["draw_pile"].end());
            WriteWithChecksum(smallDocument);
            assert(GameSaveManager::Load(rules, restored, message) == (version == 1));
        }
    }

    auto legacySmall = snapshot;
    legacySmall.progress.map.Generate(20261120, 0, 15, 1);
    legacySmall.deck.drawPile.resize(1);
    assert(GameSaveManager::Save(legacySmall, SceneType::Select, false, false, message));
    const auto legacySmallDocument = json::parse(Read());
    // 未登録の旧球は現カタログで置き換えず、実効性能を保つ。
    // assetsが無い隔離テストのfallback定義とも一致しないIDを使用する。
    // 保存形式の版やstopShieldAmountの旧名は現形式へ正規化してよい。
    auto oldBallDocument = legacySmallDocument;
    auto& oldBall = oldBallDocument["payload"]["deck"]["draw_pile"][0];
    oldBall["definition_id"] = "player_legacy_unlisted_fixture";
    oldBall["upgrade_model_version"] = 4;
    oldBall["upgrade_level"] = 1;
    oldBall["status"]["attack"] = 17;
    oldBall["upgrade_table"][0]["attack"] = 23;
    oldBall["upgrade_table"][1]["attack"] = 29;
    for (json* status : {&oldBall["status"], &oldBall["upgrade_table"][0], &oldBall["upgrade_table"][1]})
    {
        status->erase("impactAttack"); status->erase("shotShield"); status->erase("enemyCollisionShield");
        status->erase("stopShieldPerStack"); (*status)["stopShieldAmount"] = 3;
        (*status)["pierceStackConsumeLimit"] = 0;
    }
    WriteWithChecksum(oldBallDocument);
    assert(GameSaveManager::Load(rules, restored, message));
    const auto canonicalLegacyBall = PlayerBallSaveData::BallToJson(restored.snapshot.deck.drawPile[0]);
    assert(canonicalLegacyBall["definition_id"] == "player_legacy_unlisted_fixture");
    assert(canonicalLegacyBall["instance_id"] == 1 && canonicalLegacyBall["upgrade_level"] == 1);
    assert(canonicalLegacyBall["status"]["attack"] == 17 && canonicalLegacyBall["status"]["stopShieldPerStack"] == 3);
    assert(canonicalLegacyBall["upgrade_table"][0]["attack"] == 23 && canonicalLegacyBall["upgrade_table"][1]["attack"] == 29);
    assert(GameSaveManager::Save(restored.snapshot, restored.resumeScene, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(PlayerBallSaveData::BallToJson(restored.snapshot.deck.drawPile[0]) == canonicalLegacyBall);
    assert(restored.snapshot.deck.nextInstanceId == legacySmall.deck.nextInstanceId);
    assert(restored.snapshot.deck.randomEngine == legacySmall.deck.randomEngine);

    // 版が無い保存のマップ移行や、0/不正な型の正規化では互換例外に入れない。
    for (const json version : {json(0), json(1.0), json("1"), json(nullptr)})
    {
        auto invalid = legacySmallDocument;
        invalid["payload"]["run_map"]["version"] = version;
        WriteWithChecksum(invalid);
        assert(!GameSaveManager::Load(rules, restored, message));
    }
    auto noVersion = legacySmallDocument;
    noVersion["payload"]["run_map"].erase("version");
    WriteWithChecksum(noVersion);
    assert(!GameSaveManager::Load(rules, restored, message));
    auto noMap = legacySmallDocument;
    noMap["payload"].erase("run_map");
    WriteWithChecksum(noMap);
    assert(!GameSaveManager::Load(rules, restored, message));

    // v1でも空、個体ID0/重複、nextID不正を保存/読込の両方で拒否する。
    for (int invalidCase = 0; invalidCase < 4; ++invalidCase)
    {
        auto invalid = legacySmall;
        auto invalidDocument = legacySmallDocument;
        auto& deckJson = invalidDocument["payload"]["deck"];
        if (invalidCase == 0) { invalid.deck.drawPile.clear(); deckJson["draw_pile"] = json::array(); }
        if (invalidCase == 1) { invalid.deck.drawPile[0].instanceId = 0; deckJson["draw_pile"][0]["instance_id"] = 0; }
        if (invalidCase == 2)
        {
            invalid.deck.discardPile.push_back(invalid.deck.drawPile.front());
            deckJson["discard_pile"].push_back(deckJson["draw_pile"][0]);
        }
        if (invalidCase == 3) { invalid.deck.nextInstanceId = 1; deckJson["next_instance_id"] = 1; }
        Write(original);
        assert(!GameSaveManager::Save(invalid, SceneType::Select, false, false, message));
        assert(Read() == original);
        WriteWithChecksum(invalidDocument);
        assert(!GameSaveManager::Load(rules, restored, message));
    }
    Write(original);
    assert(GameSaveManager::Load(rules, restored, message));

    // 戦闘を中断すると、HP、ショット統計、球の順序、乱数状態を含め、.
    // 遭遇全体を開始時のチェックポイントからやり直す必要がある.
    // 敵の盤面も再構築されるため、現在のプレイヤー状態を保存すると、.
    // ダメージを維持したまま敵全員を復活させ、戦闘を二重計上してしまう.
    auto battleEntry = snapshot;
    assert(battleEntry.progress.map.Choose(battleEntry.progress.map.Available().front()));
    battleEntry.status.SetSelectedStageId("normal_checkpoint_fixture");
    GamePersistenceRuntime persistence;
    assert(persistence.SaveCheckpoint(battleEntry, SceneType::Battle, false, false, message));
    PlayerDeck liveDeck;
    assert(liveDeck.RestoreSnapshot(battleEntry.deck));
    liveDeck.Reset();
    assert(liveDeck.PrepareOffer(3));
    std::vector<std::uint64_t> firstOffers;
    for (int index = 0; index < 3; ++index) firstOffers.push_back(liveDeck.GetOffer(index)->instanceId);
    assert(liveDeck.SelectOffer(0));
    RunStatisticsTracker battleStatistics;
    battleStatistics.Restore(battleEntry.statistics);
    battleStatistics.BeginBattle(false, false, battleEntry.status.GetSelectedStageId());
    battleStatistics.BeginShot("player_standard");
    battleStatistics.RecordPlayerDamage(7);
    auto interruptedBattle = battleEntry;
    interruptedBattle.status.currentHp -= 7;
    interruptedBattle.statistics = battleStatistics.GetState();
    interruptedBattle.deck = liveDeck.CaptureSnapshot();
    interruptedBattle.pocketRandomEngine();
    assert(persistence.SaveCheckpoint(interruptedBattle, SceneType::Battle, true, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.status.currentHp == battleEntry.status.currentHp);
    assert(restored.snapshot.statistics.totalBattles == 0 && restored.snapshot.statistics.totalShots == 0);
    assert(restored.snapshot.statistics.damageTaken == 0);
    assert(restored.snapshot.deck.randomEngine == battleEntry.deck.randomEngine);
    assert(restored.snapshot.pocketRandomEngine == battleEntry.pocketRandomEngine);
    PlayerDeck restartedDeck;
    assert(restartedDeck.RestoreSnapshot(restored.snapshot.deck));
    restartedDeck.Reset();
    assert(restartedDeck.PrepareOffer(3));
    for (int index = 0; index < 3; ++index) assert(restartedDeck.GetOffer(index)->instanceId == firstOffers[index]);
    battleStatistics.Restore(restored.snapshot.statistics);
    battleStatistics.BeginBattle(false, false, battleEntry.status.GetSelectedStageId());
    assert(battleStatistics.GetState().totalBattles == 1);

    // 読み込み後の再中断では、読み込んだ開始時チェックポイントを使用する.
    // ランのクリア時や読み込み失敗後の中止時には、古い状態を拒否する必要がある.
    persistence.ClearBattleCheckpoint();
    const std::string battleCheckpointBytes = Read();
    assert(!persistence.SaveCheckpoint(interruptedBattle, SceneType::Battle, true, false, message));
    assert(Read() == battleCheckpointBytes);
    persistence.RestoreBattleCheckpoint(restored.snapshot);
    assert(persistence.SaveCheckpoint(interruptedBattle, SceneType::Battle, true, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.statistics.totalBattles == 0 && restored.snapshot.status.currentHp == 31);

    // フェーズ付きの遭遇は、内部の戦闘フェーズ後に中断しても、.
    // 元のマップ、ステージ、遭遇番号で再開する.
    auto phaseEntry = battleEntry;
    phaseEntry.runCombatMode = RunCombatMode::PhaseTest;
    phaseEntry.phaseProgressionMode = PhaseRunProgressionMode::RouteProgress;
    phaseEntry.progress.phaseNormalBattleEncounters = 3;
    phaseEntry.status.SetSelectedStageId("phase_checkpoint_fixture");
    assert(persistence.SaveCheckpoint(phaseEntry, SceneType::Battle, false, false, message));
    auto interruptedPhase = phaseEntry;
    interruptedPhase.status.currentHp = 1;
    interruptedPhase.statistics.totalBattles = 1;
    assert(persistence.SaveCheckpoint(interruptedPhase, SceneType::Battle, true, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.runCombatMode == RunCombatMode::PhaseTest);
    assert(restored.snapshot.phaseProgressionMode == PhaseRunProgressionMode::RouteProgress);
    assert(restored.snapshot.progress.map.Save() == phaseEntry.progress.map.Save());
    assert(restored.snapshot.status.GetSelectedStageId() == phaseEntry.status.GetSelectedStageId());
    assert(restored.snapshot.progress.phaseNormalBattleEncounters == 3);
    assert(restored.snapshot.status.currentHp == phaseEntry.status.currentHp);
    assert(restored.snapshot.statistics.totalBattles == 0);

    assert(persistence.SaveCheckpoint(snapshot, SceneType::Select, true, false, message));
    const std::string routeCheckpointBytes = Read();
    assert(!persistence.SaveCheckpoint(interruptedPhase, SceneType::Battle, true, false, message));
    assert(Read() == routeCheckpointBytes);

    // 最後の通常戦闘は、報酬UIを閉じる前にマップをボス前の準備へ進める.
    // したがってボーナス選択後に一時停止した場合、ルート選択画面ではなく.
    // 準備の休憩地点から再開する必要がある.
    RunProgressController endpointProgress;
    endpointProgress.Reset(snapshot.routeSelectionSeed);
    for (int area = 0; area < 15; ++area)
    {
        assert(endpointProgress.ChooseNode(endpointProgress.GetMap().Available().front()));
        const auto completion = endpointProgress.CompleteNormalArea(false, 15, 0);
        assert(completion == (area == 14 ? AreaCompletionResult::BossPreparationEntered : AreaCompletionResult::Advanced));
    }
    auto endpointReward = snapshot;
    endpointReward.progress = endpointProgress.Capture();
    endpointReward.status.progress = 15;
    endpointReward.statistics.areaProgress = 15;
    assert(GameSaveManager::Save(endpointReward, SceneType::Select, false, false, message));
    assert(!GameSaveManager::Load(rules, restored, message));
    assert(persistence.SaveCheckpoint(endpointReward, SceneType::RestSite, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.resumeScene == SceneType::RestSite && !restored.restActionUsed);
    assert(restored.snapshot.progress.phase == RunPhase::BossPreparation);
    assert(restored.snapshot.progress.map.Save() == endpointReward.progress.map.Save());

    // 戦闘を始めずにイベントでルートを止め、蓄積した強化回数を.
    // 再読み込みして、同じマップ上で続行する.
    auto eventRun = snapshot;
    auto& map = eventRun.progress.map;
    int eventNode = -1;
    while (map.CompletedAreas() < map.AreaCount())
    {
        const auto available = map.Available();
        assert(!available.empty());
        for (int id : available)
        {
            if (map.Node(id)->type == StageRouteType::Event)
            {
                eventNode = id;
                break;
            }
        }
        assert(map.Choose(eventNode >= 0 ? eventNode : available.front()));
        if (eventNode >= 0) break;
        assert(map.CompleteActive());
    }
    assert(eventNode >= 0);
    eventRun.progress.areaProgress = map.CompletedAreas();
    eventRun.runEventActions = 2;
    eventRun.runEventId = "polishing_table";
    eventRun.status.currentHp = 18;
    eventRun.deck.drawPile.front().upgradeLevel = 2;
    eventRun.runEventResult = {true, true, "polishing_table", "球を強化しました", "スタンダード球 +1 → +2", 26, 18, 27, 27};
    assert(GameSaveManager::Save(eventRun, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.resumeScene == SceneType::Event);
    assert(restored.snapshot.runEventActions == 2);
    assert(restored.snapshot.runEventId == "polishing_table");
    assert(restored.snapshot.runEventResult.pending && restored.snapshot.runEventResult.repeatable);
    assert(restored.snapshot.runEventResult.detail == eventRun.runEventResult.detail);
    assert(restored.snapshot.runEventResult.hpBefore == 26 && restored.snapshot.runEventResult.hpAfter == 18);
    auto oldEvent = json::parse(Read());
    oldEvent["payload"]["run_map"].erase("event_draw");
    auto& oldResult = oldEvent["payload"]["scene_state"]["run_event_result"];
    oldResult.erase("max_hp_before");
    oldResult.erase("max_hp_after");
    oldResult.erase("acquisition");
    WriteWithChecksum(oldEvent);
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.runEventId == "polishing_table" && restored.snapshot.runEventActions == 2);
    assert(restored.snapshot.runEventResult.pending && restored.snapshot.status.currentHp == 18);
    assert(restored.snapshot.deck.drawPile.front().upgradeLevel == 2);
    assert(restored.snapshot.progress.map.Version() == 5 && restored.snapshot.progress.map.Path() == map.Path());
    // 適用済みの保存状態を表していない結果は拒否する.
    auto inconsistentEvent = eventRun;
    inconsistentEvent.runEventResult.hpAfter = 19;
    assert(GameSaveManager::Save(inconsistentEvent, SceneType::Event, false, false, message));
    assert(!GameSaveManager::Load(rules, restored, message));
    assert(GameSaveManager::Save(eventRun, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.status.currentHp == 18);
    auto legacyPolish = eventRun;
    legacyPolish.runEventId.clear();
    legacyPolish.runEventResult = {};
    assert(GameSaveManager::Save(legacyPolish, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.runEventId == "polishing_table" && restored.snapshot.runEventActions == 2);
    assert(GameSaveManager::Save(eventRun, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.deck.drawPile.front().upgradeLevel == 2);
    assert(restored.snapshot.progress.map.Save() == map.Save());
    // このテスト後に実際のUIを操作するための、任意の隔離チェックポイント.
    if (argc == 2 && std::string_view(argv[1]) == "--write-event-fixtures")
    {
        fs::copy_file(path, "event_result_fixture.json", fs::copy_options::overwrite_existing);
        auto choiceFixture = eventRun;
        choiceFixture.runEventId = "pendulum_safe";
        choiceFixture.runEventActions = 0;
        choiceFixture.runEventResult = {};
        assert(GameSaveManager::Save(choiceFixture, SceneType::Event, false, false, message));
        fs::copy_file(path, "event_choice_fixture.json", fs::copy_options::overwrite_existing);
    }
    assert(map.CompleteActive());
    eventRun.progress.areaProgress = map.CompletedAreas();
    assert(GameSaveManager::Save(eventRun, SceneType::Select, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.resumeScene == SceneType::Select);
    assert(restored.snapshot.runEventActions == 0);
    assert(restored.snapshot.runEventId.empty() && !restored.snapshot.runEventResult.pending);

    auto treasureRun = snapshot;
    auto& treasureMap = treasureRun.progress.map;
    treasureMap.Generate(8, 0, 15, 6);
    while (treasureMap.CompletedAreas() < 8)
    {
        assert(treasureMap.Choose(treasureMap.Available().front()));
        assert(treasureMap.CompleteActive());
    }
    treasureRun.progress.areaProgress = 8;
    treasureRun.status.progress = 9;
    assert(treasureMap.Choose(treasureMap.Available().front()));
    assert(treasureMap.Node(treasureMap.Active())->type == StageRouteType::Treasure);
    treasureRun.runEventId = "treasure/0";
    assert(GameSaveManager::Save(treasureRun, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.runEventId == "treasure/0" && !restored.snapshot.runEventResult.pending);
    treasureRun.relics[0] = true;
    treasureRun.runEventResult = {true, false, "treasure/0", "攻撃コア", "獲得済み", 31, 31, 27, 27};
    assert(GameSaveManager::Save(treasureRun, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.relics[0] && restored.snapshot.runEventResult.pending);

    auto selecting = snapshot;
    auto& selectingMap = selecting.progress.map;
    selectingMap.Generate(12, 0, 15, 6);
    assert(selectingMap.SetDebugEventEntry() && selectingMap.Choose(0));
    selecting.runEventId = "blood_pact";
    selectingMap.RecordEvent(selecting.runEventId);
    assert(selectingMap.ToggleEventTarget(0, 2, 5));
    selecting.deck.drawPile.front().definitionId = "player_healing";
    selecting.deck.healingBallUsed = true;
    assert(GameSaveManager::Save(selecting, SceneType::Event, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    const auto& restoredSelection = restored.snapshot.progress.map;
    assert(restoredSelection.EventSelectionChoice() == 0);
    assert((restoredSelection.EventSelectedInstances() == std::vector<std::uint64_t>{2}));
    assert(restoredSelection.EventHistory().front() == "blood_pact");
    assert(restored.snapshot.deck.healingBallUsed);
    assert(restored.snapshot.deck.drawPile.front().definitionId == "player_healing");
    if (argc == 2 && std::string_view(argv[1]) == "--write-event-fixtures")
    {
        fs::copy_file(path, "blood_pact_selection_fixture.json", fs::copy_options::overwrite_existing);
        selectingMap.ClearEventSelection();
        for (std::uint64_t id = 1; id <= 5; ++id) assert(selectingMap.ToggleEventTarget(0, id, 5));
        assert(GameSaveManager::Save(selecting, SceneType::Event, false, false, message));
        fs::copy_file(path, "blood_pact_confirmation_fixture.json", fs::copy_options::overwrite_existing);
    }

    for (const char* eventId : {"trade_workshop", "kind_spirit", "crumbling_bridge"})
    {
        auto fixed = snapshot;
        fixed.progress.map.Generate(912, 3, 12, 5);
        assert(fixed.progress.map.SetDebugEventEntry() && fixed.progress.map.Choose(0));
        fixed.progress.areaProgress = 3;
        fixed.runEventId = eventId;
        RunEventDrawState draw;
        draw.eventId = eventId;
        draw.targets = std::string_view(eventId) == "kind_spirit" ? std::vector<std::uint64_t>{2, 3, 4} : std::vector<std::uint64_t>{3};
        if (std::string_view(eventId) == "crumbling_bridge")
        {
            fixed.runEventActions = draw.actions = 2;
            draw.history = draw.cycle = {1, 4, 3};
        }
        fixed.progress.map.SetEventDraw(draw);
        assert(GameSaveManager::Save(fixed, SceneType::Event, false, false, message));
        assert(GameSaveManager::Load(rules, restored, message));
        const auto& savedDraw = restored.snapshot.progress.map.EventDraw();
        assert(savedDraw.targets == draw.targets && savedDraw.history == draw.history && savedDraw.cycle == draw.cycle);
        auto noDraw = json::parse(Read());
        noDraw["payload"]["run_map"].erase("event_draw");
        WriteWithChecksum(noDraw);
        assert(GameSaveManager::Load(rules, restored, message));
        assert(restored.snapshot.progress.map.EventDraw().eventId.empty());
        assert(restored.snapshot.runEventId == eventId && restored.snapshot.runEventActions == fixed.runEventActions);
    }
    auto forest = snapshot;
    forest.progress.map.Generate(912, 3, 12, 5);
    assert(forest.progress.map.SetDebugEventEntry() && forest.progress.map.Choose(0));
    forest.progress.areaProgress = 3;
    if (argc == 2 && std::string_view(argv[1]) == "--write-event-fixtures")
    {
        auto forestChoice = forest;
        forestChoice.runEventId = "forest_rest";
        assert(GameSaveManager::Save(forestChoice, SceneType::Event, false, false, message));
        fs::copy_file(path, "forest_rest_choice_fixture.json", fs::copy_options::overwrite_existing);
        forestChoice.status.currentHp = (std::min)(forestChoice.status.maxHp, forestChoice.status.currentHp + 15);
        forestChoice.runEventResult = {true, false, "forest_rest", "戦闘へ進みます", "HPを回復しました。",
            forest.status.currentHp, forestChoice.status.currentHp, forest.status.money, forest.status.money, true};
        assert(GameSaveManager::Save(forestChoice, SceneType::Event, false, false, message));
        fs::copy_file(path, "forest_rest_result_fixture.json", fs::copy_options::overwrite_existing);
    }
    forest.progress.map.BeginForestBattle();
    forest.status.SetSelectedStageId("normal_forest_fixture");
    assert(GameSaveManager::Save(forest, SceneType::Battle, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.progress.map.Version() == 5 && restored.snapshot.progress.map.ActiveForestBattle());
    assert(restored.snapshot.status.currentHp == forest.status.currentHp);
    if (argc == 2 && std::string_view(argv[1]) == "--write-event-fixtures")
        fs::copy_file(path, "forest_rest_battle_fixture.json", fs::copy_options::overwrite_existing);

    // 売り切れ枠は位置を維持し、所有データは、廃止された防御レリックを.
    // 含む旧配置と区別できるようにする.
    constexpr auto merchant = static_cast<int>(RelicType::BallMerchant);
    constexpr auto collision = static_cast<int>(RelicType::CollisionAttackUp);
    constexpr auto expanded = static_cast<int>(RelicType::ExpandedBallOffer);
    auto shopEntry = snapshot;
    shopEntry.progress.map.MigrateEntry(StageRouteType::Shop);
    shopEntry.relics[merchant] = true;
    shopEntry.relics[collision] = true;
    shopEntry.shopBallOffers = {3, -1, 7};
    shopEntry.shopRelicOffers = {0, expanded};
    assert(GameSaveManager::Save(shopEntry, SceneType::Shop, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.resumeScene == SceneType::Shop);
    assert(restored.snapshot.shopBallOffers == shopEntry.shopBallOffers);
    assert(restored.snapshot.shopRelicOffers == shopEntry.shopRelicOffers);
    assert(restored.snapshot.relics == shopEntry.relics);
    assert(restored.snapshot.deck.randomEngine == shopEntry.deck.randomEngine);

    auto merchantOffer = shopEntry;
    merchantOffer.relics[merchant] = false;
    merchantOffer.shopRelicOffers = {0, merchant};
    assert(GameSaveManager::Save(merchantOffer, SceneType::Shop, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.shopRelicOffers == merchantOffer.shopRelicOffers);

    shopEntry.shopBallOffers = {-1, -1, -1};
    assert(GameSaveManager::Save(shopEntry, SceneType::Shop, false, false, message));
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.shopBallOffers == shopEntry.shopBallOffers);
    const auto merchantSave = json::parse(Read());

    auto invalidOffer = merchantSave;
    invalidOffer["payload"]["scene_state"]["shop_ball_offers"][1] = -2;
    WriteWithChecksum(invalidOffer);
    assert(!GameSaveManager::Load(rules, restored, message));

    auto previousShop = merchantSave;
    previousShop["payload"]["relic_catalog_version"] = 2;
    previousShop["payload"]["run"]["owned_relics"].erase(static_cast<int>(RelicType::PortableGrindstone));
    WriteWithChecksum(previousShop);
    assert(GameSaveManager::Load(rules, restored, message));
    assert(restored.snapshot.relics[merchant]);
    assert(!restored.snapshot.relics[static_cast<int>(RelicType::PortableGrindstone)]);

    auto legacyShop = previousShop;
    auto& legacyPayload = legacyShop["payload"];
    legacyPayload.erase("relic_catalog_version");
    auto& legacyOwned = legacyPayload["run"]["owned_relics"];
    legacyOwned.erase(merchant);
    legacyOwned[expanded] = true;
    legacyPayload["scene_state"]["shop_ball_offers"] = {3, 7, 2};
    legacyPayload["scene_state"]["shop_relic_offers"] = {0};
    WriteWithChecksum(legacyShop);
    assert(GameSaveManager::Load(rules, restored, message));
    assert(!restored.snapshot.relics[merchant]);
    assert(restored.snapshot.relics[collision] && restored.snapshot.relics[expanded]);
    assert((restored.snapshot.shopBallOffers == std::vector<int>{3, 7, 2}));
    assert((restored.snapshot.shopRelicOffers == std::vector<int>{0}));

    legacyOwned.insert(legacyOwned.begin() + 1, true);
    legacyPayload["scene_state"]["shop_relic_offers"] = {1, expanded};
    WriteWithChecksum(legacyShop);
    assert(GameSaveManager::Load(rules, restored, message));
    assert(!restored.snapshot.relics[merchant]);
    assert(restored.snapshot.relics[collision] && restored.snapshot.relics[expanded]);
    assert((restored.snapshot.shopRelicOffers == std::vector<int>{expanded - 1}));

    // 以前のショップは、ルートマップ上でも提示候補の配列を保持している.
    // この専用テストデータを読み込んで最初のノードへ入り、次のショップが
    // ShopScene::Init後に新しい候補と乱数状態を自動保存することを確認する.
    if (argc == 2 && std::string_view(argv[1]) == "--write-shop-fixtures")
    {
        auto shopFixture = snapshot;
        shopFixture.progress.map.MigrateEntry(StageRouteType::Shop);
        shopFixture.progress.map.CancelActive();
        shopFixture.shopBallOffers = {0, 1, 2};
        shopFixture.shopRelicOffers = {0, 1, 2};
        assert(GameSaveManager::Save(shopFixture, SceneType::Select, false, false, message));
        assert(GameSaveManager::Load(rules, restored, message));
        assert(restored.snapshot.progress.map.Available().front() == 0);
        assert(restored.snapshot.progress.map.Node(0)->type == StageRouteType::Shop);
        fs::copy_file(path, "shop_entry_fixture.json", fs::copy_options::overwrite_existing);
    }

    assert(GameSaveManager::Remove());
    assert(!GameSaveManager::Inspect().exists);
    std::cout << "PASS: save/load, explicit-v1 small decks and legacy ball roundtrip, battle/phase restart, deck IDs, map, RNG, event progress, shop slots and relic migration, invalid/debug saves, atomic failure and recovery\n";
}
