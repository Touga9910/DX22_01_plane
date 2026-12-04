#pragma once

#include "EnemyValidationSettings.h"
#include "StageData.h"

#include <string>
#include <vector>

struct EnemyValidationLayoutResult
{
    std::vector<EnemySpawnData> enemies;
    std::string error;

    /// <summary>
    /// 敵の検証用配置の生成にエラーがなかったかを返す。
    /// </summary>
    bool Succeeded() const { return error.empty(); }
};

// 一戦限りの検証用構成と初期位置だけを作る.
// HP の補正や実行中の物理オブジェクトの変更は行わない.
namespace EnemyValidationLayout
{
    EnemyValidationLayoutResult Generate(
        const std::vector<EnemyData>& catalog,
        const EnemyValidationSettings& settings,
        const DirectX::SimpleMath::Vector3& playerPosition,
        float playerRadius);
}
