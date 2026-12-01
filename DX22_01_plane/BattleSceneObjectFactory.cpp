#include "BattleSceneObjectFactory.h"

#include "BallFactory.h"
#include "BattleSceneServices.h"
#include "BreakBall.h"
#include "EnemyBall.h"
#include "GameRuntime.h"
#include "GameObject.h"
#include "Ground.h"
#include "GroundRenderComponent.h"
#include "PlayerBall.h"
#include "Pocket.h"
#include "PocketFactory.h"
#include "StageData.h"
#include "TableConfig.h"
#include "TableFrame.h"
#include "TableFrameCollisionComponent.h"
#include "TableFrameRenderComponent.h"
#include "TagComponent.h"

#include <algorithm>
#include <typeinfo>

/// <summary>
/// プレイヤー、地面、盤面の枠、ポケットを生成し、シーンの管理対象へ登録する。
/// </summary>
BattleArenaObjects BattleSceneObjectFactory::CreateArena(
    std::vector<GameObject*>& sceneObjects) const
{
    Game& game = m_Services.GameContext();

    PlayerBall* player = BallFactory::CreatePlayer(game);
    m_Services.ApplyDebugPlayer(player);
    sceneObjects.emplace_back(player->GetGameObject());

    GameObject* groundObject =
        GameRuntime::CreateObject(game, typeid(Ground).name());
    groundObject->AddComponent<TagComponent>(GameObjectTag::Ground);
    GroundRenderComponent::AttachTo(*groundObject, /*enableBallShadows=*/true);
    groundObject->AddComponent<Ground>();
    sceneObjects.emplace_back(groundObject);

    GameObject* tableFrameObject =
        GameRuntime::CreateObject(game, typeid(TableFrame).name());
    tableFrameObject->AddComponent<TagComponent>(GameObjectTag::Rail);
    tableFrameObject->AddComponent<TableFrameCollisionComponent>();
    tableFrameObject->AddComponent<TableFrameRenderComponent>();
    TableFrame* tableFrame = tableFrameObject->AddComponent<TableFrame>();
    sceneObjects.emplace_back(tableFrameObject);

    for (const Collision::Sphere& pocketSphere : tableFrame->GetPocketSpheres())
    {
        Pocket* pocket = PocketFactory::Create(
            game,
            pocketSphere.center,
            pocketSphere.radius);
        sceneObjects.emplace_back(pocket->GetGameObject());
    }

    return { player, tableFrame };
}

/// <summary>
/// ステージ設定の敵と初期ボスミニオンを配置し、反映後のステージの開始を通知する。
/// </summary>
void BattleSceneObjectFactory::CreateStageObjects(
    const StageData& stage,
    std::vector<GameObject*>& sceneObjects) const
{
    Game& game = m_Services.GameContext();

    for (std::size_t enemyIndex = 0;
        enemyIndex < stage.enemies.size();
        ++enemyIndex)
    {
        const EnemySpawnData& spawn = stage.enemies[enemyIndex];
        EnemyData enemyData = spawn.enemyData;
        enemyData.initPosition = spawn.position;
        enemyData.initPosition.y = TableConfig::FIELD_HEIGHT;

        EnemyBall* enemy = BallFactory::CreateEnemy(game, enemyData);
        enemy->InitializeAttackTimer(
            spawn.attackInterval > 0
                ? spawn.attackInterval
                : stage.phaseBattle.defaultAttackInterval);
        m_Services.ApplyDebugEnemy(enemy, enemyIndex);
        sceneObjects.emplace_back(enemy->GetGameObject());
    }

    StageData actualStage = stage;
    const bool hasBoss = std::any_of(stage.enemies.begin(), stage.enemies.end(),
        [](const EnemySpawnData& spawn) { return spawn.enemyData.id == "enemy_boss_core"; });
    if (hasBoss)
    {
        for (auto* minion : m_Services.SpawnInitialBossMinions())
        {
            sceneObjects.push_back(minion->GetGameObject());
            EnemySpawnData spawn;
            spawn.enemyData = minion->GetEnemyData();
            spawn.position = minion->GetPosition();
            actualStage.enemies.push_back(spawn);
        }
    }
    m_Services.NotifyStageStarted(actualStage);
}

/// <summary>
/// プレイヤーボールをシミュレーション状態に切り替える。
/// </summary>
void BattleSceneObjectFactory::BeginSimulation(PlayerBall& player) const
{
    player.SetState(PlayerBall::State::Simulation);
}
