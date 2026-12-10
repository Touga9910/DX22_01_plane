#include "../BalanceLogger.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace
{
    json artifacts = { { "fixture_schema_version", 1 },
        { "cases", json::array() }, { "checks", json::array() } };

    /// <summary>
    /// 条件の成立を確認し、成功した検査の説明を成果データに加える。
    /// </summary>
    void Check(bool condition, const std::string& description)
    {
        if (!condition) throw std::runtime_error(description);
        artifacts["checks"].push_back(description);
    }

    /// <summary>
    /// 必要な親ディレクトリを作成し、テスト用のテキストを指定ファイルに保存する。
    /// </summary>
    void WriteText(const fs::path& path, const std::string& value)
    {
        if (!path.parent_path().empty()) fs::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << value;
        if (!file) throw std::runtime_error("Cannot write fixture file: " + path.string());
    }

    /// <summary>
    /// JSONを整形し、テスト用ファイルに書き込む。
    /// </summary>
    void WriteJson(const fs::path& path, const json& value)
    {
        WriteText(path, value.dump(2) + '\n');
    }

    /// <summary>
    /// 指定されたテスト用ファイルの内容を文字列として読み込む。
    /// </summary>
    std::string ReadText(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file) throw std::runtime_error("Cannot read fixture file: " + path.string());
        return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    }

    /// <summary>
    /// 保存されたログファイルを読み込み、JSONに変換する。
    /// </summary>
    json ReadLog(const fs::path& path) { return json::parse(ReadText(path)); }

    /// <summary>
    /// 最後のショットの物理連鎖、貫通、反射、戦闘結果をJSONにまとめる。
    /// </summary>
    json Latest(const BalanceLogger& logger)
    {
        return {
            { "physics_chain", logger.GetLatestShotPhysicsTelemetry() },
            { "pierce_attack", logger.GetLatestShotPierceAttackTelemetry() },
            { "bounce_axis", logger.GetLatestShotBounceTelemetry() },
            { "combat_result", logger.GetLatestShotCombatResult() },
        };
    }

    /// <summary>
    /// 最後のショットに関する全項目が初期化されていることを検査する。
    /// </summary>
    void CheckLatestCleared(const BalanceLogger& logger)
    {
        const json latest = Latest(logger);
        for (const auto& entry : latest.items())
            Check(entry.value().is_null(), "Latest reset: " + entry.key());
    }

    /// <summary>
    /// 最後のショットの測定項目が保存済みログと一致することを検査する。
    /// </summary>
    json CheckLatestMatchesShot(const BalanceLogger& logger, const json& shot)
    {
        const json latest = Latest(logger);
        for (const char* key : { "physics_chain", "pierce_attack", "bounce_axis" })
            Check(latest.at(key) == shot.at(key), std::string("Latest equals saved shot: ") + key);
        const json& combat = latest.at("combat_result");
        Check(combat.at("measurement_scope") == "all_recorded_enemy_hp_damage", "Combat measurement scope");
        Check(combat.at("measurement_schema_version") == BalanceLogger::EnemyDamageMeasurementSchemaVersion,
            "Combat measurement schema distinguishes legacy damage totals");
        for (const char* key : { "shot_no", "ball_id", "upgrade_level", "total_enemy_damage",
                 "player_enemy_damage", "enemy_enemy_damage", "player_enemy_hit_count",
                 "enemy_enemy_hit_count", "enemies_defeated", "enemies_alive_after",
                 "player_hp_after", "decision_log", "other_enemy_damage",
                 "unattributed_enemy_damage", "non_collision_enemy_damage", "measurement_schema_version" })
            Check(combat.at(key) == shot.at(key), std::string("Combat summary equals saved shot: ") + key);
        return latest;
    }

    /// <summary>
    /// テスト名、保存ログ、ショットの測定値、確認時点の結果を成果データに追加する。
    /// </summary>
    void SaveCase(const std::string& name, const fs::path& path,
        const json& latestShots = json::array(), const json& checkpoints = json::object())
    {
        artifacts["cases"].push_back({ { "name", name }, { "run", ReadLog(path) },
            { "latest_shots", latestShots }, { "checkpoints", checkpoints } });
    }

    /// <summary>
    /// バランスバージョンと管理対象ファイルのテスト用設定を書き込む。
    /// </summary>
    void WriteRegistry(const std::string& version = "fixture-1")
    {
        WriteJson("assets/data/balance_version.json", {
            { "current_version", version }, { "current_config_hash", "fixture-config" },
            { "registered_git_commit", "fixture-commit" },
            { "managed_files", { "assets/data/fixture.bin", "assets/data/missing.bin", 17 } },
        });
    }

    /// <summary>
    /// テスト条件を指定してランの記録を開始し、初期状態を検査してログのパスを返す。
    /// </summary>
    fs::path BeginRun(BalanceLogger& logger, const json& additions = json::object())
    {
        // ロガーの時計を変更せず、ミリ秒ベースのランIDを区別する.
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        json context = { { "controller_profile", "fixture-controller" },
            { "build_profile", "standard" }, { "build_profile_settings_hash", "fixture-build" },
            { "randomness", { { "run_seed", 1234 } } },
            { "validation", { { "enabled", false } } } };
        context.update(additions);
        BalanceBallSnapshot ball;
        ball.id = "player_standard";
        ball.instanceId = 7;
        ball.attack = 3;
        logger.BeginRun(50, 48, { ball }, "fixture", context);
        Check(logger.IsRunActive() && !logger.IsStageActive() && !logger.IsShotActive(), "BeginRun flags");
        CheckLatestCleared(logger);
        return logger.GetLogPath();
    }

    /// <summary>
    /// テスト用の敵を指定してステージの記録を開始し、記録状態を検査する。
    /// </summary>
    void BeginStage(BalanceLogger& logger, const std::string& id = "fixture-stage")
    {
        BalanceEnemySnapshot enemy;
        enemy.id = "enemy_fixture";
        enemy.maxHp = 10;
        enemy.attack = 2;
        logger.BeginStage(id, "normal", 1, 48, 50, { enemy, enemy });
        Check(logger.IsStageActive() && !logger.IsShotActive(), "BeginStage flags");
        CheckLatestCleared(logger);
    }

    /// <summary>
    /// 自球と敵のテスト用測定値を設定し、ショットの記録を開始する。
    /// </summary>
    void BeginShot(BalanceLogger& logger, const json& context = json::object())
    {
        const std::vector<BalanceShotEnemySnapshot> enemies = {
            { 101, 2, "enemy_a", 10, 10, -2.0f, 4.0f },
            { 202, 7, "enemy_b", 10, 10, 2.0f, 4.0f },
        };
        logger.BeginShot("player_reflection_setup", 1, 4.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 48, 2, 0, enemies, context);
        Check(logger.IsShotActive(), "BeginShot flags");
    }

    /// <summary>
    /// ランのスキーマ、バランス設定、管理対象ファイルの情報が記録されていることを検査する。
    /// </summary>
    void CheckManagedConfiguration(const json& run)
    {
        Check(run.at("schema_version") == 4 && run.at("data_schema_version") == 4, "Run schema remains version 4");
        Check(run.at("measurement_schema_version") == 2 && run.at("measurement").at("schema_version") == 2,
            "Damage measurement schema 2 is explicit while outer schema stays compatible");
        Check(run.at("balance_version") == "fixture-1", "Registry balance version");
        Check(run.at("balance_config_hash") == "fixture-config", "Registry configuration hash");
        Check(run.at("build").at("git_commit") == "fixture-commit", "Registry commit");
        Check(run.at("controller").at("build_profile_settings_hash") == "fixture-build", "Build condition preserved");
        const json& files = run.at("configuration").at("files");
        Check(files.size() == 2, "Managed files ignore non-string entries");
        Check(files[0].at("path") == "assets/data/fixture.bin", "Managed file order");
        Check(files[0].at("exists") == true && files[0].at("size_bytes") == 5, "Managed binary size");
        Check(files[0].at("fnv1a64") == "a430d84680aabd0b", "Known hello FNV-1a64");
        Check(files[1] == json({ { "path", "assets/data/missing.bin" }, { "exists", false } }), "Missing file has no invented fingerprint");
    }

    /// <summary>
    /// ログのスキーマとイベントのまとめ書き、ラン終了後に記録されないことを検証する。
    /// </summary>
    void TestSchemaAndBatchedWrites(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        CheckManagedConfiguration(ReadLog(path));
        BeginStage(logger);
        const std::string beforeEvents = ReadText(path);
        logger.RecordEvent("queued_progression", { { "value", 7 } });
        logger.RecordPlayerDamage("fixture-trap", 2);
        Check(ReadText(path) == beforeEvents, "RecordEvent and player damage are dirty-only");
        BeginShot(logger);
        const json checkpoint = ReadLog(path);
        Check(checkpoint.at("events").size() == 1, "BeginShot flushes pending root event");
        Check(checkpoint.at("stages")[0].at("damage_events").size() == 1, "BeginShot flushes pending player damage");
        Check(checkpoint.at("stages")[0].at("shots").empty(), "Pending shot is absent until EndShot");
        logger.EndShot(46, 2, 0);
        const json shot = ReadLog(path).at("stages")[0].at("shots")[0];
        Check(shot.at("player_enemy_damage") == 0 && shot.at("enemy_enemy_damage") == 0, "No contacts mean known zero damage");
        const json latest = CheckLatestMatchesShot(logger, shot);
        const std::string afterShot = ReadText(path);
        logger.EndShot(1, 0, 99);
        Check(ReadText(path) == afterShot, "Duplicate EndShot does not write or append");
        logger.EndStage("clear", 46, 50, 0);
        const json result = ReadLog(path).at("stages")[0].at("stage_result");
        Check(result.at("turn_count") == 1 && result.at("player_damage_taken") == 2, "Stage summarizes flushed damage and one shot");
        const std::string afterStage = ReadText(path);
        logger.EndStage("ignored", 0, 50, 99);
        Check(ReadText(path) == afterStage, "Duplicate EndStage is ignored");
        logger.EndRun("completed", 46, 50, 1);
        const std::string afterRun = ReadText(path);
        logger.EndRun("ignored", 0, 50, 0);
        logger.RecordEvent("ignored_after_run");
        Check(ReadText(path) == afterRun, "Duplicate EndRun and post-run event are ignored");
        SaveCase("schema_and_batching", path, json::array({ latest }), checkpoint);
    }

    /// <summary>
    /// 次の戦闘を待たない保存、保存失敗後の再試行と計測状態の維持を検証する。
    /// </summary>
    void TestCheckpointFlush(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        const std::string beforeEvent = ReadText(path);
        json transformed = json::array();
        for (int id = 1; id <= 5; ++id)
            transformed.push_back({ { "instance_id", id }, { "definition_id", "player_standard" },
                { "upgrade_level", id % 3 }, { "result_instance_id", id + 8 } });
        const json contract = {
            { "event", "blood_pact" }, { "effect", "blood_pact" },
            { "hp_before", 45 }, { "hp_after", 30 }, { "max_hp_before", 60 }, { "max_hp_after", 30 },
            { "money_before", 100 }, { "money_after", 100 },
            { "acquired_ball_id", "player_vampire" }, { "transformed_instances", transformed },
        };
        const json grindstone = { { "source", "lost_ball_locker" }, { "hp_cost", 2 },
            { "ball_acquisition", { { "instance_id", 14 }, { "ball_id", "player_heavy" },
                { "auto_upgrade_triggered", true }, { "upgrade_level_after", 1 } } } };
        logger.RecordEvent("run_event_choice", contract);
        logger.RecordEvent("portable_grindstone", grindstone);
        Check(ReadText(path) == beforeEvent, "Event details remain batched before explicit checkpoint flush");
        logger.Flush();
        const json checkpoint = ReadLog(path);
        Check(checkpoint.at("events").size() == 2, "Flush persists event choice and grindstone before another stage");
        Check(checkpoint.at("events")[0].at("details") == contract,
            "Flush preserves HP/maxHP/Money, all five source/result IDs and destination ball type");
        Check(checkpoint.at("events")[1].at("details") == grindstone, "Flush preserves structured acquisition details");
        Check(logger.IsRunActive() && !logger.IsStageActive() && !logger.IsShotActive() &&
            checkpoint.at("stages").empty() && !checkpoint.contains("run_result"),
            "Flush does not close or create a run, stage or shot");

        const std::string afterFlush = ReadText(path);
        fs::last_write_time(path, fs::last_write_time(path) - std::chrono::hours(1));
        const auto timestamp = fs::last_write_time(path);
        logger.Flush();
        Check(ReadText(path) == afterFlush && fs::last_write_time(path) == timestamp,
            "Clean flush performs no file replacement and does not duplicate events");

        fs::path blockedTemporary = path;
        blockedTemporary += ".tmp";
        Check(fs::create_directory(blockedTemporary), "Prepare an isolated temporary-output failure");
        logger.RecordEvent("run_event_choice", { { "event", "crumbling_bridge" }, { "effect", "reroll" },
            { "hp_before", 45 }, { "hp_after", 42 }, { "target_instance_id", 6 } });
        logger.Flush();
        Check(ReadText(path) == afterFlush && logger.IsRunActive(),
            "Failed flush preserves the previous log and active run");
        Check(fs::remove(blockedTemporary), "Release the isolated temporary-output failure");
        logger.Flush();
        const json retried = ReadLog(path);
        Check(retried.at("events").size() == 3 &&
            retried.at("events")[2].at("details").at("effect") == "reroll",
            "Failed flush retains pending data for a later successful retry");
        logger.Flush();
        Check(ReadLog(path).at("events") == retried.at("events"), "Retry and repeated flush append the event only once");

        BeginStage(logger);
        BeginShot(logger);
        logger.RecordEvent("flush_during_active_shot", { { "value", 7 } });
        logger.Flush();
        const json duringShot = ReadLog(path);
        Check(logger.IsRunActive() && logger.IsStageActive() && logger.IsShotActive(),
            "Explicit flush preserves all active lifecycle flags");
        Check(duringShot.at("stages")[0].at("shots").empty() &&
            !duringShot.at("stages")[0].contains("stage_result") && !duringShot.contains("run_result"),
            "Flush does not finalize a pending shot or stage result");
        logger.EndShot(48, 2, 0);
        const json shot = ReadLog(path).at("stages")[0].at("shots")[0];
        Check(shot.at("shot_events").size() == 1 &&
            shot.at("shot_events")[0].at("event_type") == "flush_during_active_shot",
            "EndShot still retains the pending shot event exactly once after a flush");
        const json latest = CheckLatestMatchesShot(logger, shot);
        logger.EndStage("clear", 48, 50, 0);
        logger.EndRun("completed", 48, 50, 1);
        const std::string ended = ReadText(path);
        logger.Flush();
        Check(ReadText(path) == ended && !logger.IsRunActive(), "Flush after run completion is a no-op");
        SaveCase("checkpoint_flush", path, json::array({ latest }), checkpoint);
    }

    /// <summary>
    /// ポケットによる敵へのダメージが、ショットとステージの記録に一度だけ加算されることを検証する。
    /// </summary>
    void TestPocketDamageAttribution(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        BeginStage(logger);
        BeginShot(logger);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 1, 0);
        logger.RecordNonCollisionEnemyDamage("boss_pocket", "enemy_boss_core", 15);
        logger.EndShot(50, 1, 0);
        const json shot = ReadLog(path).at("stages")[0].at("shots")[0];
        Check(shot.at("player_enemy_damage") == 1, "Pocket damage is not direct contact damage");
        Check(shot.at("non_collision_enemy_damage") == 15 && shot.at("total_enemy_damage") == 16,
            "Shot total includes pocket damage once");
        Check(shot.at("other_enemy_damage") == 15 && shot.at("decision_log").at("actual_damage") == 16,
            "Explicit pocket damage is an other subtotal and decision uses the same total");
        Check(shot.at("enemy_damage_events").back().at("source") == "boss_pocket", "Pocket source is recorded");
        logger.EndStage("clear", 50, 50, 0);
        const json result = ReadLog(path).at("stages")[0].at("stage_result");
        Check(result.at("total_enemy_damage") == 16 && result.at("non_collision_enemy_damage") == 15,
            "Stage total includes pocket damage once");
        logger.EndRun("completed", 50, 50, 1);
        SaveCase("pocket_damage_attribution", path);
    }

    // 実際の記録順を検証する。適用済みHP減少をEnemyBallが一度報告し、.
    // その後、同じ命中を攻撃固有の計測情報で説明する.
    void TestUnclassifiedHpDamage(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        BeginStage(logger);
        json latestShots = json::array();
        BeginShot(logger);
        logger.RecordPierceMinionSpawn(501, 3, 0, 0, 1, 0, 4);
        logger.RecordEnemyDamage("minion_target", 1);
        logger.RecordPierceAttack(PierceAttackSource::Minion, 501, 101, 3, 1, true);
        logger.EndShot(48, 1, 1);
        json shot = ReadLog(path).at("stages")[0].at("shots")[0];
        Check(shot.at("player_enemy_hit_count") == 0 && shot.at("enemy_enemy_hit_count") == 0,
            "A minion-only hit does not invent a player/enemy collision");
        Check(shot.at("unattributed_enemy_damage") == 1 && shot.at("other_enemy_damage") == 1 &&
            shot.at("total_enemy_damage") == 1 && shot.at("decision_log").at("actual_damage") == 1,
            "Minion HP loss before any classified contact reaches all generic totals once");
        Check(shot.at("pierce_attack").at("sources").at("minion").at("applied_hp_damage") == 1 &&
            shot.at("bounce_axis").at("attack_timeline")[0].at("source") == "ability_or_unclassified_damage",
            "Dedicated minion/timeline measurements agree without being added a second time");
        latestShots.push_back(CheckLatestMatchesShot(logger, shot));

        BeginShot(logger);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy);
        logger.RecordEnemyDamage("minion_with_existing_context", 2);
        logger.RecordPierceAttack(PierceAttackSource::Minion, 501, 101, 2, 2, true);
        logger.EndShot(48, 1, 1);
        shot = ReadLog(path).at("stages")[0].at("shots")[1];
        Check(shot.at("player_enemy_damage") == 2 && shot.at("unattributed_enemy_damage") == 0 &&
            shot.at("other_enemy_damage") == 0 && shot.at("total_enemy_damage") == 2,
            "An existing contact context retains its legacy attribution without duplicating minion HP loss");
        latestShots.push_back(CheckLatestMatchesShot(logger, shot));

        BeginShot(logger);
        logger.RecordEnemyDamage("area_target_before_contact", 3);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy);
        logger.RecordEnemyDamage("direct_target", 2);
        logger.RecordDamageCollision(BalanceCollisionType::EnemyEnemy);
        logger.RecordEnemyDamage("first_enemy", 1);
        logger.RecordEnemyDamage("second_enemy", 4);
        logger.RecordNonCollisionEnemyDamage("boss_pocket", "boss", 5);
        logger.EndShot(48, 0, 2);
        shot = ReadLog(path).at("stages")[0].at("shots")[2];
        int ledgerDamage = 0;
        for (const json& damage : shot.at("enemy_damage_events"))
            ledgerDamage += damage.at("damage").get<int>();
        Check(shot.at("player_enemy_damage") == 2 && shot.at("enemy_enemy_damage") == 5 &&
            shot.at("unattributed_enemy_damage") == 3 && shot.at("non_collision_enemy_damage") == 5 &&
            shot.at("other_enemy_damage") == 8 && shot.at("total_enemy_damage") == 15 && ledgerDamage == 15 &&
            shot.at("decision_log").at("actual_damage") == 15,
            "Area, both enemy-contact sides, and explicit noncollision damage form three exclusive total buckets");
        latestShots.push_back(CheckLatestMatchesShot(logger, shot));
        logger.RecordEnemyDamage("after_shot_ignored", 99);
        Check(logger.GetLatestShotCombatResult().at("total_enemy_damage") == 15,
            "Post-shot HP reports cannot mutate the completed measurement");
        logger.EndStage("clear", 48, 50, 2);
        const json result = ReadLog(path).at("stages")[0].at("stage_result");
        Check(result.at("player_enemy_damage") == 4 && result.at("enemy_enemy_damage") == 5 &&
            result.at("other_enemy_damage") == 9 && result.at("total_enemy_damage") == 18 &&
            result.at("unattributed_enemy_damage") == 4 && result.at("non_collision_enemy_damage") == 5,
            "Stage aggregates the same exclusive damage buckets as its three shots");

        BeginStage(logger, "unknown_contact_with_known_ability");
        BeginShot(logger);
        logger.RecordEnemyDamage("known_area", 3);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy);
        logger.EndShot(48, 1, 0);
        shot = ReadLog(path).at("stages")[1].at("shots")[0];
        Check(shot.at("other_enemy_damage") == 3 && shot.at("total_enemy_damage").is_null() &&
            shot.at("decision_log").at("actual_damage").is_null(),
            "A known ability amount does not replace an unobserved collision with zero");
        latestShots.push_back(CheckLatestMatchesShot(logger, shot));
        logger.EndStage("clear", 48, 50, 0);
        Check(ReadLog(path).at("stages")[1].at("stage_result").at("total_enemy_damage").is_null(),
            "Stage preserves an unknown collision total despite known other damage");
        logger.EndRun("completed", 48, 50, 2);
        SaveCase("unclassified_hp_damage", path, latestShots);
    }

    /// <summary>
    /// ダメージが不明な場合とゼロの場合が、ログ上で区別されることを検証する。
    /// </summary>
    void TestUnknownAndZeroDamage(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        BeginStage(logger);
        json latest = json::array();
        BeginShot(logger);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy);
        logger.EndShot(48, 2, 0);
        json shot = ReadLog(path).at("stages")[0].at("shots")[0];
        Check(shot.at("player_enemy_damage").is_null() && shot.at("total_enemy_damage").is_null(), "Unobserved contact damage remains null");
        Check(shot.at("enemy_enemy_damage") == 0, "Untouched collision channel remains zero");
        Check(shot.at("collision_effect") == 1 && shot.at("shot_score") == 39.35, "One player contact has the established score");
        latest.push_back(CheckLatestMatchesShot(logger, shot));
        BeginShot(logger);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 0, 0);
        logger.EndShot(48, 2, 0);
        shot = ReadLog(path).at("stages")[0].at("shots")[1];
        Check(shot.at("player_enemy_damage").is_number_integer() && shot.at("total_enemy_damage") == 0, "Observed zero remains numeric zero");
        latest.push_back(CheckLatestMatchesShot(logger, shot));
        BeginShot(logger);
        logger.RecordEnemyEnemyCollision(101, "corpse_a", 202, "corpse_b", 0, 0, 2);
        logger.RecordEnemyDamage("corpse_a", 0);
        logger.RecordEnemyDamage("corpse_b", 0);
        logger.EndShot(48, 2, 0);
        shot = ReadLog(path).at("stages")[0].at("shots")[2];
        Check(shot.at("enemy_enemy_damage") == 0 && shot.at("total_enemy_damage") == 0,
            "Observed defeated-body contact remains known zero damage");
        Check(shot.at("enemy_enemy_hit_count") == 1 && shot.at("enemy_damage_events").size() == 2,
            "Zero damage observations do not add physical contacts");
        latest.push_back(CheckLatestMatchesShot(logger, shot));
        BeginShot(logger);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy);
        logger.RecordEnemyDamage("live_enemy", 6);
        logger.RecordEnemyEnemyCollision(101, "corpse_a", 202, "corpse_b", 0, 0, 2);
        logger.RecordEnemyDamage("corpse_a", 0);
        logger.RecordEnemyDamage("corpse_b", 0);
        logger.EndShot(48, 2, 0);
        shot = ReadLog(path).at("stages")[0].at("shots")[3];
        Check(shot.at("player_enemy_damage") == 6 && shot.at("enemy_enemy_damage") == 0 &&
            shot.at("total_enemy_damage") == 6 && shot.at("decision_log").at("actual_damage") == 6,
            "Known zero corpse contact preserves other observed positive damage");
        Check(shot.at("player_enemy_hit_count") == 1 && shot.at("enemy_enemy_hit_count") == 1,
            "Positive and zero observations retain one count per physical contact");
        latest.push_back(CheckLatestMatchesShot(logger, shot));
        BeginShot(logger);
        logger.RecordEnemyEnemyCollision(101, "legacy_a", 202, "legacy_b", 0, 0, 2);
        logger.EndShot(48, 2, 0);
        shot = ReadLog(path).at("stages")[0].at("shots")[4];
        Check(shot.at("enemy_enemy_damage").is_null() && shot.at("total_enemy_damage").is_null(),
            "Legacy enemy contact without an HP-loss observation remains unknown");
        latest.push_back(CheckLatestMatchesShot(logger, shot));
        logger.EndStage("game_over", 0, 50, 0);
        const json result = ReadLog(path).at("stages")[0].at("stage_result");
        Check(result.at("player_enemy_damage").is_null() && result.at("enemy_enemy_damage").is_null() && result.at("total_enemy_damage").is_null(), "An unknown shot keeps the stage damage aggregate unknown");
        logger.EndRun("game_over", 0, 50, 0);
        SaveCase("unknown_and_zero_damage", path, latest);
    }

    /// <summary>
    /// ショット中の時系列イベントと戦術指標の集計が、保存ログと一致することを検証する。
    /// </summary>
    void TestTimelineAndTacticalAggregation(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        BeginStage(logger);
        BeginShot(logger, {
            { "heavy_stacks_before", 2 }, { "heavy_stacks_consumed_on_start", 1 },
            { "heavy_stack_gain_limit_per_turn", 4 }, { "heavy_stack_distance_per_stack", 40.0 },
            { "pierce_stacks_before", 14 }, { "pierce_stacks_consumed_on_start", 2 },
            { "reflection_stacks_before", 3 },
            { "mcp_telemetry", { { "build_evaluation", {
                { "target_id", "enemy:7" }, { "metrics", { { "damage", 9.0 } } },
                { "tactical_outcomes", { { "charge_interruptions", json::array({ "enemy:7" }) } } },
            } } } },
        });
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 3);
        logger.RecordPierceAttack(PierceAttackSource::PlayerDirect, 0, 101, 4, 3, true);
        logger.RecordWallReflection(0, "table", "player", 4, 8, 5, 0, -4, 0, -4.4f, 0);
        logger.RecordEvent("cushion_empowered_hit", { { "target_id", std::uint64_t(202) }, { "damage_bonus", 2 } });
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 5);
        logger.RecordPierceAttack(PierceAttackSource::PlayerPierce, 0, 202, 7, 5, true);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 1);
        logger.RecordPierceAttack(PierceAttackSource::PlayerDirect, 0, 202, 2, 1, true);
        logger.RecordBounceSpecialDamage(2, 1, 1);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 0);
        logger.RecordPierceAttack(PierceAttackSource::PlayerDirect, 0, 202, 1, 0, false);
        logger.RecordEnemyEnemyCollision(101, "enemy_a", 202, "enemy_b", 2, 0, 4);
        logger.RecordEnemyDamage("enemy_a", 1);
        logger.RecordEnemyMovement(101, "enemy_a", 2.5f);
        logger.RecordPhysicsStep(10);
        logger.RecordPhysicsStep(-5);
        logger.RecordEvent("heavy_distance_stacks_generated", { { "uncapped_amount", 5 }, { "granted_amount", 3 }, { "limited_amount", 2 } });
        logger.RecordEvent("heavy_micro_stack_generated");
        logger.RecordEvent("heavy_collision_boost_armed", { { "consumed", 1 } });
        logger.RecordEvent("pierce_trace_generated", { { "requested_amount", 5 }, { "granted_amount", 5 } });
        logger.RecordEvent("cushion_reflection_resolved", { { "valid_reflections_this_shot", 1 }, { "uncapped_generated", 2 }, { "generated", 2 }, { "consumed", 1 } });
        logger.RecordEvent("pinball_activation_attempted", { { "activated", false } });
        logger.RecordEvent("pinball_activation_attempted", { { "activated", true }, { "consumed", 2 } });
        logger.RecordEvent("enemy_charge_interrupted", { { "target_id", "a" }, { "planned_action", "charge_attack" }, { "prevented_attack_damage", 3 } });
        logger.RecordEvent("enemy_charge_interrupted", { { "target_id", "a" }, { "planned_action", "charge_attack" }, { "prevented_attack_damage", 5 } });
        logger.RecordEvent("enemy_defeated", { { "target_id", "a" }, { "prevented_next_turn_damage_before_defense", 4 }, { "prevented_future_charge_damage_before_defense", 2 } });
        logger.RecordEvent("enemy_charge_interrupted", { { "target_id", "b" }, { "planned_action", "charge" }, { "prevented_attack_damage", 6 } });
        logger.RecordEvent("enemy_board_ability_state_changed", { { "target_id", "a" }, { "ability_id", "swarm_amplifier" }, { "previous_attack", 7 }, { "current_attack", 1 }, { "affects_next_turn", true } });
        logger.RecordEvent("enemy_board_ability_state_changed", { { "target_id", "b" }, { "ability_id", "impact_brittle" }, { "previous_attack", 4 }, { "current_attack", 2 }, { "affects_next_turn", true } });
        logger.RecordEvent("enemy_board_ability_state_changed", { { "ability_id", "protection_resonance" }, { "reason", "protection_removed" } });
        logger.EndShot(48, 1, 1);
        const json shot = ReadLog(path).at("stages")[0].at("shots")[0];
        const json& bounce = shot.at("bounce_axis");
        const json& timeline = bounce.at("attack_timeline");
        Check(timeline.size() == 4, "One timeline entry per tracked contact attack");
        Check(timeline[0].at("timeline_event_index") == 0 && timeline[1].at("timeline_event_index") == 2 && timeline[3].at("timeline_event_index") == 4, "Wall and attack share chronological indices");
        Check(timeline[0].at("target_index") == 0 && timeline[1].at("target_index") == 1 && timeline[3].at("target_index") == 1, "Timeline target indices remain stable");
        Check(timeline[0].at("timing_phase") == "before_first_reflection" && timeline[1].at("timing_phase") == "after_first_reflection", "First accepted reflection separates timing phases");
        Check(timeline[1].at("reflection_derivation") == "cushion_empowered_hit" && timeline[1].at("reflection_bonus_calculated_damage") == 2, "Empowered bonus attaches to its next target attack");
        Check(timeline[2].at("reflection_derivation") == "pinball_damage_stage" && timeline[2].at("reflection_bonus_applied_hp_damage") == 1, "Special damage decorates the immediately preceding attack");
        Check(timeline[3].at("reflection_derived") == false, "Empowered bonus is consumed once");
        Check(bounce.at("attack_timing").at("before_first_reflection").at("applied_hp_damage") == 3 && bounce.at("attack_timing").at("after_first_reflection").at("applied_hp_damage") == 6, "Timing damage totals are exclusive");
        Check(bounce.at("attack_timing").at("after_first_reflection").at("effective_attack_count") == 2, "Zero HP damage is not an effective attack");
        Check(shot.at("total_enemy_damage") == 10 && shot.at("pierce_attack").at("total").at("applied_hp_damage") == 9, "Generic combat and tracked attack scopes remain distinct");
        Check(shot.at("physics_chain").at("enemy_distances")[0].at("enemy_index") == 2 && shot.at("physics_chain").at("enemy_distances")[1].at("enemy_index") == 7, "Physics indices preserve caller descriptors");
        Check(shot.at("physics_chain").at("physics_processing_microseconds") == 10 && shot.at("physics_chain").at("physics_step_count") == 2, "Negative processing time clamps while steps remain counted");
        Check(shot.at("heavy_stacks_generated") == 4 && shot.at("heavy_stacks_uncapped_gain") == 6 && shot.at("heavy_stacks_after") == 4, "Heavy current and legacy event forms aggregate together");
        Check(shot.at("pierce_stacks_after") == 15 && shot.at("pierce_stack_max_reached") == true, "Pierce stack storage is clamped");
        Check(shot.at("reflection_stacks_after") == 2 && shot.at("reflection_stack_max").is_null(), "Reflection consumption has no invented maximum");
        const json& decision = shot.at("decision_log");
        Check(decision.at("actual_next_turn_prevention_before_defense") == 8 && decision.at("actual_future_charge_prevention") == 8 && decision.at("actual_attack_prevention") == 16, "Prevention credits the maximum per target and separate horizon");
        Check(decision.at("actual_next_turn_prevention_by_target").at("a").at("reason") == "swarm_stage_reduction", "Stronger prevention replaces weaker credit");
        Check(decision.at("charge_interruption_candidates_generated") == 0 && decision.at("charge_interruption_candidate_adopted") == true, "Decision fields retain supplied and default values");
        const json latest = CheckLatestMatchesShot(logger, shot);
        logger.EndStage("clear", 48, 50, 1);
        logger.EndRun("completed", 48, 50, 1);
        SaveCase("timeline_and_tactical", path, json::array({ latest }));
    }

    /// <summary>
    /// 支援資源を一度ずつ集計し、発射前と次球準備のイベント帰属を検証する。
    /// </summary>
    void TestCrossAxisSupportGeneration(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger);
        BeginStage(logger);
        BeginShot(logger, { { "heavy_stacks_before", 2 }, { "heavy_stacks_consumed_on_start", 1 } });
        for (int index = 0; index < 2; ++index)
            logger.RecordEvent("support_cross_axis_generated", { { "target_axis", "heavy" }, { "amount", 1 } });
        logger.RecordEvent("heavy_micro_stack_generated");
        logger.RecordEvent("heavy_finisher_triggered", { { "consumed_collision_count", 1 } });
        for (int amount : { 0, -1 })
            logger.RecordEvent("support_cross_axis_generated", { { "target_axis", "heavy" }, { "amount", amount } });
        logger.RecordEvent("support_cross_axis_generated", { { "target_axis", "heavy" } });
        logger.RecordEvent("support_cross_axis_generated", { { "amount", 9 } });
        logger.RecordEvent("support_cross_axis_generated", { { "target_axis", "unknown" }, { "amount", 9 } });
        logger.EndShot(48, 2, 0);
        const json first = ReadLog(path).at("stages")[0].at("shots")[0];
        Check(first.at("heavy_stacks_generated") == 3 && first.at("heavy_stacks_uncapped_gain") == 3
            && first.at("heavy_stacks_consumed") == 2 && first.at("heavy_stacks_after") == 3,
            "Heavy support grants combine with normal generation and costs once");
        Check(first.at("pierce_stacks_generated") == 0, "First shot has no later preparation grant");
        json latestShots = json::array({ CheckLatestMatchesShot(logger, first) });

        // この付与は次の準備段階に属する。全体記録のみの対象であり、.
        // 次のショットの生成量ではなく、開始前の値へすでに含まれている.
        logger.RecordEvent("support_cross_axis_generated", { { "source", "player_origin_anchor" },
            { "target_axis", "pierce" }, { "amount", 1 } });
        BeginShot(logger, { { "pierce_stacks_before", 1 } });
        logger.RecordEvent("support_cross_axis_generated", { { "target_axis", "pierce" }, { "amount", 1 } });
        logger.RecordEvent("pierce_trace_generated", { { "requested_amount", 2 }, { "granted_amount", 2 } });
        logger.EndShot(48, 2, 0);
        const json second = ReadLog(path).at("stages")[0].at("shots")[1];
        Check(second.at("pierce_stacks_before") == 1 && second.at("pierce_stacks_generated") == 3
            && second.at("pierce_stacks_uncapped_gain") == 3 && second.at("pierce_stacks_after") == 4,
            "Preparation is represented by before while in-shot Pierce support is generated");
        Check(second.at("shot_events").size() == 2, "Preparation grant is absent from next shot events");
        latestShots.push_back(CheckLatestMatchesShot(logger, second));

        // CollisionBoostの成功時の開始付与はBeginShotより前だが、.
        // その量はコンテキストへ明示的に一度だけ引き継がれる.
        logger.RecordEvent("support_cross_axis_generated", { { "source", "player_collision_boost" },
            { "target_axis", "reflection" }, { "amount", 1 } });
        BeginShot(logger, { { "reflection_stacks_before", 0 }, { "reflection_stacks_generated_on_start", 1 } });
        logger.RecordEvent("support_cross_axis_generated", { { "target_axis", "reflection" }, { "amount", 1 } });
        logger.RecordEvent("cushion_reflection_resolved", { { "valid_reflections_this_shot", 1 },
            { "uncapped_generated", 1 }, { "generated", 1 }, { "consumed", 1 } });
        logger.EndShot(48, 2, 0);
        const json run = ReadLog(path);
        const json third = run.at("stages")[0].at("shots")[2];
        Check(third.at("reflection_stacks_generated") == 3 && third.at("reflection_stacks_uncapped_gain") == 3
            && third.at("reflection_stacks_consumed") == 1 && third.at("reflection_stacks_after") == 2,
            "Reflection start grant and in-shot grants are counted exactly once");
        Check(third.at("bounce_axis").at("stack_generating_reflection_count") == 1,
            "Support generation does not invent a wall reflection");
        Check(third.at("shot_events").size() == 2, "Start grant is absent from shot events");
        Check(run.at("stages")[0].at("shots")[0] == first && run.at("stages")[0].at("shots")[1] == second,
            "Later global preparation and start grants do not change previous shots");
        for (const json& shot : run.at("stages")[0].at("shots"))
        {
            Check(shot.at("resource_stacks_after_measured") == false
                && shot.at("resource_stacks_after_source") == "shot_context_start_grants_and_shot_events",
                "Resource endpoints explicitly identify their derivation");
            Check(shot.at("pierce_attack").at("resource_stacks_after_measured") == false,
                "Pierce telemetry also identifies derived endpoints");
        }
        latestShots.push_back(CheckLatestMatchesShot(logger, third));
        logger.EndStage("clear", 48, 50, 0);
        logger.EndRun("completed", 48, 50, 1);
        SaveCase("cross_axis_support_boundaries", path, latestShots);
    }

    /// <summary>
    /// デバッグログの分離と、ショットの自動終了や空のステージの記録を検証する。
    /// </summary>
    void TestAutomaticShotEndAndEmptyStage(BalanceLogger& logger)
    {
        const fs::path path = BeginRun(logger, { { "debug_sandbox", true } });
        Check(path.parent_path() == fs::path("logs/debug_battle"), "Debug logs are isolated from balance logs");
        BeginStage(logger, "automatic-shot-end");
        BeginShot(logger);
        logger.RecordDamageCollision(BalanceCollisionType::PlayerEnemy, 0);
        logger.EndStage("clear", 48, 50, 0);
        Check(!logger.IsStageActive() && !logger.IsShotActive(), "EndStage ends an active shot first");
        json run = ReadLog(path);
        Check(run.at("stages")[0].at("shots").size() == 1, "Automatic EndShot appends exactly once");
        const json latest = CheckLatestMatchesShot(logger, run.at("stages")[0].at("shots")[0]);
        BeginStage(logger, "empty-stage");
        logger.EndStage("clear", 48, 50, 0);
        run = ReadLog(path);
        const json& result = run.at("stages")[1].at("stage_result");
        Check(result.at("total_shots") == 0 && result.at("no_hit_shot_rate") == 0.0 && result.at("average_shot_score") == 0.0, "An empty stage has finite zero summaries");
        Check(run.at("stages")[0].at("stage_index") == 1 && run.at("stages")[1].at("stage_index") == 2, "Stage indices are one based");
        logger.EndRun("application_exit", 48, 50, 2);
        SaveCase("automatic_shot_end_and_empty_stage", path, json::array({ latest }));
    }

    /// <summary>
    /// ランの再開始と途中で置き換えたステージが、既存の記録と混ざらないことを検証する。
    /// </summary>
    void TestRestartAndAbandon(BalanceLogger& logger)
    {
        const fs::path previousPath = BeginRun(logger);
        BeginStage(logger, "abandoned-stage");
        BeginShot(logger);
        BeginStage(logger, "replacement-stage");
        json previous = ReadLog(previousPath);
        Check(previous.at("stages")[0].at("stage_result").at("result") == "abandoned", "BeginStage closes the previous stage as abandoned");
        Check(previous.at("stages")[0].at("shots").size() == 1, "Stage replacement finalizes the pending shot");
        BeginShot(logger);
        const fs::path currentPath = BeginRun(logger);
        Check(currentPath != previousPath, "Restart writes a distinct run file");
        previous = ReadLog(previousPath);
        Check(previous.at("run_result").at("result") == "restarted", "BeginRun finalizes an active run as restarted");
        Check(previous.at("stages")[1].at("stage_result").at("result") == "abandoned", "Restart abandons its active stage");
        Check(previous.at("stages")[1].at("shots").size() == 1, "Restart finalizes its pending shot");
        SaveCase("restart_previous", previousPath);
        logger.EndRun("completed", 48, 50, 0);
        Check(ReadLog(currentPath).at("stages").empty(), "Restart begins with an empty run");
        SaveCase("restart_current", currentPath);
    }

    /// <summary>
    /// 設定ファイルが不正な場合に、既定のメタデータと管理対象一覧を使うことを検査する。
    /// </summary>
    void CheckFallbackConfiguration(const json& run)
    {
        const json expected = {
            "assets/data/stage_01.json", "assets/data/enemy_data.json",
            "assets/data/player_status.json", "assets/data/player_deck.json",
            "assets/data/dynamic_balance.json", "assets/data/difficulty_profiles.json",
            "assets/data/encounter_balance.json", "assets/data/pocket_rules.json",
        };
        const json& files = run.at("configuration").at("files");
        Check(files.size() == expected.size(), "Fallback configuration contains eight files");
        for (std::size_t index = 0; index < expected.size(); ++index)
            Check(files[index] == json({ { "path", expected[index] }, { "exists", false } }), "Fallback file order and missing status " + std::to_string(index));
        Check(run.at("balance_version") == "Legacy/Unknown" && run.at("balance_config_hash") == "", "Invalid registry retains legacy metadata defaults");
    }

    /// <summary>
    /// 設定の不備に対する既定処理と、ラン開始時の設定再読み込みを検証する。
    /// </summary>
    void TestConfigurationFallbackAndReload(BalanceLogger& logger)
    {
        WriteText("assets/data/balance_version.json", "{");
        fs::path path = BeginRun(logger);
        CheckFallbackConfiguration(ReadLog(path));
        logger.EndRun("completed", 48, 50, 0);
        SaveCase("malformed_configuration_fallback", path);
        fs::remove("assets/data/balance_version.json");
        path = BeginRun(logger);
        CheckFallbackConfiguration(ReadLog(path));
        logger.EndRun("completed", 48, 50, 0);
        SaveCase("missing_configuration_fallback", path);
        WriteRegistry("fixture-2");
        path = BeginRun(logger);
        Check(ReadLog(path).at("balance_version") == "fixture-2", "BeginRun reloads metadata rather than using the singleton constructor cache");
        logger.EndRun("completed", 48, 50, 0);
        SaveCase("configuration_reloaded", path);
    }
}

/// <summary>
/// 隔離された作業場所でロガーのテストを実行し、成功した検査や失敗内容を保存する。
/// </summary>
int main()
{
    bool fixturePrepared = false;
    try
    {
        // 呼び出し側で隔離した作業ディレクトリを選ぶ。プロジェクトの素材を置き換えない.
        if (fs::exists("assets") || fs::exists("logs") || fs::exists("fixture_cases.json"))
            throw std::runtime_error("Use a fresh isolated working directory for each fixture run.");
        fixturePrepared = true;
        WriteText("assets/data/fixture.bin", "hello");
        WriteRegistry();
        BalanceLogger& logger = BalanceLogger::GetInstance();
        Check(!logger.IsRunActive() && !logger.IsStageActive() && !logger.IsShotActive(), "Singleton starts inactive");
        logger.RecordEvent("ignored_before_run");
        logger.Flush();
        Check(!fs::exists("logs"), "Inactive flush creates no log directory");
        TestSchemaAndBatchedWrites(logger);
        TestCheckpointFlush(logger);
        TestPocketDamageAttribution(logger);
        TestUnclassifiedHpDamage(logger);
        TestUnknownAndZeroDamage(logger);
        TestTimelineAndTacticalAggregation(logger);
        TestCrossAxisSupportGeneration(logger);
        TestAutomaticShotEndAndEmptyStage(logger);
        TestRestartAndAbandon(logger);
        TestConfigurationFallbackAndReload(logger);
        artifacts["all_passed"] = true;
        WriteJson("fixture_cases.json", artifacts);
        std::cout << "BalanceLogger fixture passed: " << artifacts["checks"].size()
                  << " checks, " << artifacts["cases"].size() << " run artifacts\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        artifacts["all_passed"] = false;
        artifacts["failure"] = error.what();
        // 隔離の検査が失敗した場合、既存のプロジェクトツリーへ書き込まない.
        if (fixturePrepared)
        {
            try { WriteJson("fixture_failure.json", artifacts); } catch (...) {}
        }
        std::cerr << "BalanceLogger fixture failed: " << error.what() << '\n';
        return 1;
    }
}
