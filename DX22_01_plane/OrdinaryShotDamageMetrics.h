#pragma once

#include "BallShotPrediction.h"
#include "json/json.hpp"

#include <algorithm>
#include <string>
#include <utility>

// 通常MCPで比較するHPダメージと、通常ポケットで消える残HPを区別する。
// C++AI・ボス評価が用いるResult.damageと実ログの集計定義には触れない。
namespace OrdinaryShotDamageMetrics
{
inline nlohmann::json Write(const BallShotPrediction::Result& prediction, int totalHpReduction,
    bool currentEnemiesCleared = false)
{
    const int damage = (std::max)(0, prediction.damage - prediction.normalPocketRemovedHp);
    return {
        {"damage", damage}, {"direct_damage", prediction.playerEnemyHpDamage},
        {"player_enemy_damage", prediction.playerEnemyHpDamage},
        {"enemy_enemy_damage", prediction.enemyEnemyHpDamage},
        {"other_enemy_damage", prediction.otherEnemyHpDamage},
        {"pocket_removed_hp", prediction.normalPocketRemovedHp},
        {"total_hp_reduction", totalHpReduction},
        {"damage_measurement_schema_version", 3},
        {"damage_measurement_scope", "enemy_hp_damage_excluding_normal_pocket_removal"},
        {"source_attribution_scope", "per_effect_source_not_actual_log_last_contact_context"},
        {"direct_damage_scope", "player_enemy_contact_hp_damage"},
        {"phase_cleared", currentEnemiesCleared},
        {"encounter_cleared", currentEnemiesCleared && !prediction.bossPendingPhases},
        {"pending_phases", prediction.bossPendingPhases},
        {"completion_scope", "current_board_enemy_clear_with_remaining_phase_guard"},
        {"clear_score_scope", "current_board_enemy_clear"},
    };
}

// BalanceLoggerの既存decision_logが読む正規の入力名へ対応付ける。
// ボスの既存telemetryと実戦ログの集計処理は変更しない。
inline void AppendDecisionTelemetry(nlohmann::json& telemetry, const nlohmann::json& choice)
{
    using nlohmann::json;
    if (telemetry.value("model", std::string()) != "ordinary_shared_ccd_v1") return;
    const auto metrics = choice.value("metrics", json::object());
    auto evaluation = choice;
    evaluation["predicted_kill_count"] = metrics.value("enemy_kills", 0);
    evaluation["predicted_chain_count"] = metrics.value("enemy_chain_contacts", 0);
    evaluation["decision_reasons"] = json::array({"shared_ccd_damage_healing_and_safety"});
    evaluation["shot_path"] = {
        {"candidate_id", choice.value("candidate_id", std::string())},
        {"shot_type", choice.value("contact_kind", std::string())},
        {"direction", choice.value("direction", json::object())},
        {"velocity", choice.value("velocity", json::object())},
        {"power", choice.value("power", 0.0)},
    };
    telemetry["build_evaluation"] = std::move(evaluation);
    telemetry["candidate_comparison"] = {
        {"candidate_id", choice.value("candidate_id", std::string())},
        {"model", telemetry["model"]}, {"score", choice.value("score", 0.0)},
    };
}
}
