#include "Game.h"
#include "GameRuntime.h"
#include "GameRuntimeState.h"
#include "GameWorld.h"
#include "LocalPerformanceLogger.h"
#include "EnemyBall.h"
#include "RunController.h"
#include "PlayerRunStatus.h"
#include "Camera.h"

#pragma execution_character_set("utf-8")

#include <algorithm>

// ゲームの実行時リソースを初期化する。
bool GameRuntime::Initialize()
{
	return Game::Init();
}

// 経過秒数を渡してゲームの1フレームを更新する。
void GameRuntime::Update(double elapsedSeconds)
{
	Game::Update(elapsedSeconds);
}

// 固定物理時計の未消化時間を捨て、次の固定物理フレームを1回分の時間から再開させる。
void GameRuntime::ResetFrameTiming()
{
	Game::ResetFrameTiming();
}

// フレーム全体と更新、描画、画面提示の時間を現在のゲーム状態に関連付けて記録する。
void GameRuntime::RecordFrameTiming(
	double frameMilliseconds,
	double updateMilliseconds,
	double drawMilliseconds,
	double presentMilliseconds)
{
	Game& game = CurrentGame();
	const BattleState state = game.GetBattleState();
	game.m_RuntimeState->RecordAimingFrameTiming(
		frameMilliseconds,
		updateMilliseconds,
		state == BattleState::AimingDirection ||
		state == BattleState::AimingPower);
	if (game.IsFrameTimeMeasurementEnabled() &&
		LocalPerformanceLogger::IsAimingSequencePending(
			game.m_RuntimeState->CompletedAimingSequence()))
	{
		const AimingPerformanceSnapshot snapshot =
			game.m_RuntimeState->CaptureAimingPerformance();
		if (LocalPerformanceLogger::IsAimingSnapshotPending(snapshot))
		{
			const auto enemies =
				GameRuntime::World().GetComponents<EnemyBall>();
			const int livingEnemyCount = static_cast<int>(std::count_if(
				enemies.begin(), enemies.end(),
				[](const EnemyBall* enemy)
				{
					return enemy != nullptr && !enemy->IsDefeated();
				}));
			LocalPerformanceLogger::TryWriteAimingSnapshot(
				snapshot,
				livingEnemyCount,
				game.m_RunController->Status().GetSelectedStageId());
		}
	}
	if (!game.IsFrameTimeMeasurementEnabled() ||
		!game.m_RuntimeState->IsFrameTimingMeasurementActive())
	{
		return;
	}
	game.m_RuntimeState->RecordFrameTiming(
		frameMilliseconds,
		updateMilliseconds,
		drawMilliseconds,
		presentMilliseconds,
		game.m_RuntimeState->CapturePhysicsTiming().stepsLastFrame,
		game.GetBattleState() == BattleState::BallsMoving);
}

// 弾道プレビューで予測計算にかかった時間と計算内容を計測に加える。
void GameRuntime::RecordTrajectoryPreviewPrediction(
	double milliseconds,
	std::size_t copiedBalls)
{
	CurrentGame().m_RuntimeState->RecordTrajectoryPreviewPrediction(
		milliseconds,
		copiedBalls);
}

// 弾道プレビューの盤面キーの生成時間を計測に加える。
void GameRuntime::RecordTrajectoryPreviewWorldKey(double milliseconds)
{
	CurrentGame().m_RuntimeState->RecordTrajectoryPreviewWorldKey(
		milliseconds);
}

// 弾道プレビューでキャッシュを再利用したことを計測に記録する。
void GameRuntime::RecordTrajectoryPreviewCacheReuse()
{
	CurrentGame().m_RuntimeState->RecordTrajectoryPreviewCacheReuse();
}

// 弾道プレビューの更新が発生したことを計測に記録する。
void GameRuntime::RecordTrajectoryPreviewRefresh()
{
	CurrentGame().m_RuntimeState->RecordTrajectoryPreviewRefresh();
}

// 最大威力の弾道プレビューでキャッシュを再利用したことを計測に記録する。
void GameRuntime::RecordMaximumPowerPreviewCacheReuse()
{
	CurrentGame().m_RuntimeState->RecordMaximumPowerPreviewCacheReuse();
}

// フレーム時間の計測が有効で、実際に計測中かを返す。
bool GameRuntime::IsFrameTimingMeasurementActive()
{
	Game& game = CurrentGame();
	return game.IsFrameTimeMeasurementEnabled() &&
		game.m_RuntimeState->IsFrameTimingMeasurementActive();
}

// フレーム時間の計測が有効な場合、ショット予測に要した時間を記録する。
void GameRuntime::RecordShotPredictionTiming(double milliseconds)
{
	Game& game = CurrentGame();
	if (!game.IsFrameTimeMeasurementEnabled() ||
		!game.m_RuntimeState->IsFrameTimingMeasurementActive())
	{
		return;
	}
	game.m_RuntimeState->RecordShotPredictionTiming(milliseconds);
}

// ゲームの現在のフレームを描画する。
void GameRuntime::Draw()
{
	Game::Draw();
}

// ゲームの終了処理を実行し、実行時リソースを解放する。
void GameRuntime::Shutdown()
{
	Game::Uninit();
}

// メインのカメラを参照として返す。
Camera& GameRuntime::MainCamera()
{
	return Camera::GetInstance();
}

// 実行中のゲームが保持するワールドを参照として返す。
GameWorld& GameRuntime::World()
{
	return Game::GetInstance()->m_RuntimeState->World();
}

// 存在確認をせず、実行中の共有 Game を借用する。
Game& GameRuntime::CurrentGame()
{
	return *Game::GetInstance();
}

// 指定したゲームに指定名のゲームオブジェクトを作成する。
GameObject* GameRuntime::CreateObject(
	Game& game,
	const std::string& name)
{
	return game.CreateGameObject(name);
}

// 実行中のゲームに指定名のゲームオブジェクトを作成する。
GameObject* GameRuntime::CreateObject(const std::string& name)
{
	return CurrentGame().CreateGameObject(name);
}

// 現在のワールドに所属する場合だけ、オブジェクトの遅延破棄を要求する。
void GameRuntime::DestroyObject(GameObject* object)
{
	Game::GetInstance()->DeleteGameObject(object);
}
