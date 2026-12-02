from __future__ import annotations

import unittest
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def source(name: str) -> str:
    return (ROOT / name).read_text(encoding="utf-8-sig")


class DebugCombatForecastContractTests(unittest.TestCase):
    def test_forecast_recalculates_only_while_dirty(self) -> None:
        game = source("Game.cpp")
        draw = source("GameDebugDiagnostics.cpp")
        forecast = source("GameDebugForecast.cpp")

        self.assertIn("m_DebugCombatForecastDirty", draw)
        self.assertIn("RefreshCombatForecast(game);", draw)
        self.assertIn("if (!m_DebugCombatForecastDirty)", forecast)
        self.assertNotIn(
            'InvalidateDebugCombatForecast("シーン変更")',
            game[game.index("void Game::Update(") : game.index("void Game::Draw()")],
        )

    def test_damage_changes_invalidate_the_cached_forecast(self) -> None:
        progression = "\n".join(
            source(name)
            for name in (
                "GameRestActions.cpp",
                "GamePlayerBallLifecycle.cpp",
                "GameShotEnd.cpp",
                "GameCollisionSynergy.cpp",
                "GameDamageAndDefeat.cpp",
                "GameCombatEventBridge.cpp",
            )
        )
        battle = source("BattleDebugHotReload.cpp")
        battle_start = source("GameBattleStart.cpp")

        for reason in (
            "エネミー被ダメージ",
            "プレイヤー被ダメージ",
            "プレイヤーHP回復",
            "プレイヤー状態変更",
            "エネミーポケット",
        ):
            self.assertIn(reason, progression)
        self.assertIn("ApplyHotReloadData", battle)
        self.assertIn("m_Services.InvalidateCombatForecast(", battle)
        self.assertIn("戦闘開始", battle_start)

    def test_phase_and_damage_breakdown_are_visible(self) -> None:
        game = source("GameDebugDiagnostics.cpp")
        debug = source("GameDebugController.h")

        for label in (
            "このターンの敵攻撃前",
            "敵攻撃処理中",
            "このターンの敵攻撃は処理済み",
            "理論: %d  実HP減少: %d  超過: %d",
            "最低保証",
        ):
            self.assertIn(label, game)
        for field in (
            "theoreticalDamage",
            "overkillDamage",
            "damageBeforeMinimum",
            "minimumDamageApplied",
        ):
            self.assertIn(field, debug)

    def test_prediction_comparison_history_and_filters_exist(self) -> None:
        game = source("GameDebugDiagnostics.cpp")
        debug = source("GameDebugController.h")

        for label in (
            "直近敵攻撃",
            "直近の被ダメージ履歴",
            "攻撃予定のみ",
            "撃破済み",
            "ポケット中",
            "敵の並び順",
        ):
            self.assertIn(label, game)
        self.assertIn("ImGui::ProgressBar", game)
        self.assertIn("RecordDebugPlayerDamage", source("GameDebugForecast.cpp"))
        self.assertIn("m_DebugPlayerDamageHistory", debug)
        self.assertIn("m_DebugLastEnemyAttackPredictedDamage", debug)

    def test_real_and_preview_damage_share_the_same_formula(self) -> None:
        player_cpp = source("PlayerBall.cpp")
        player = source("PlayerBall.h")
        game = source("GameDebugForecast.cpp")

        self.assertIn("static int CalculateIncomingDamage(int damage)", player)
        self.assertIn(
            "const int finalDamage = CalculateIncomingDamage(damage);",
            player_cpp,
        )
        self.assertIn("attack->CalculateDamage(", game)
        self.assertIn("enemy->GetPlannedDamageMultiplier()", game)
        self.assertIn("PlayerBall::CalculateIncomingDamage(", game)

    def test_phase_forecast_uses_read_only_intent_before_actions_are_committed(self) -> None:
        forecast = source("GameDebugForecast.cpp")
        self.assertIn("EnemyPhaseActionRules::Preview(", forecast)
        self.assertIn("battleController->UsesPhaseAttackTiming()", forecast)
        self.assertIn("enemy->GetTurnsUntilAttack()", forecast)
        self.assertIn("enemy->IsStunned()", forecast)
        self.assertIn("enemy->CanUseCharge()", forecast)
        self.assertIn("enemy->IsCharging()", forecast)
        self.assertIn("attack->CalculateDamage(predictedDamageMultiplier)", forecast)
        self.assertIn("EnemyPlanDebugLabel(predictedAction)", forecast)
        for mutation in ("AdvanceAttackTimer(", "SetPlannedAction(", "PlanPhaseTurn("):
            self.assertNotIn(mutation, forecast)

    def test_committed_enemy_attack_wait_is_not_replaced_by_next_turn_intent(self) -> None:
        forecast = source("GameDebugForecast.cpp")
        self.assertIn("const bool previewUncommittedPhaseAction", forecast)
        start = forecast.index("const bool previewUncommittedPhaseAction")
        gate = forecast[start:forecast.index(";", start)]
        self.assertEqual(set(re.findall(r"BattleState::(\w+)", gate)),
                         {"AimingDirection", "AimingPower", "BallsMoving"})
        self.assertIn("const BattleState battleState = game.GetBattleState();", forecast)
        self.assertIn("enemy->GetPlannedAction(), previewUncommittedPhaseAction,", forecast)
        controller = source("BattleController.cpp")
        complete_shot = controller[controller.index("void BattleController::CompleteShot()"):
                                   controller.index("void BattleController::ProcessEnemyAttack()")]
        self.assertLess(complete_shot.index("PlanPhaseTurn();"),
                        complete_shot.index("SetState(BattleState::EnemyAttack"))
        # BeginEnemyAttackForecast is invoked by ProcessEnemyAttack after that transition.
        process_attack = controller[controller.index("void BattleController::ProcessEnemyAttack()"):
                                    controller.index("void BattleController::ProcessTurnEnd()")]
        self.assertIn("m_Hooks.beginEnemyAttackForecast()", process_attack)


if __name__ == "__main__":
    unittest.main()
