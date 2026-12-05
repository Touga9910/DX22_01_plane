#pragma once

#include "TableGeometry.h"

#include <algorithm>
#include <cmath>
#include <limits>

/// @brief 標準のテーブル形状から、最寄りポケット・中央方向・落球後の復帰候補を値で計算する。
/// @details TableConfig の盤面寸法から得る6つの中心を使う。実ワールドの Pocket 一覧や個別の Transform を取得する処理ではない。
/// @note 返すベクトルはコピーで、入力を変更しない。安全な復帰先の探索・障害物検査・球の移動は呼び出し側が担う。
namespace PocketReturnRules
{
    /// @brief 入力位置からXZ平面上で最も近い標準ポケット中心を求める。
    /// @param[in] entryPosition 落球位置などのワールド座標。距離比較にYは使わない。
    /// @return TableConfig の6中心から選んだ座標のコピー。Yも中心の保存値を返し、FIELD_HEIGHTへ置き換えない。
    /// @pre 座標差とXZ距離の二乗が有限であること。有限性を検査する処理はない。
    /// @details 距離の二乗が厳密に小さくなる場合だけ候補を置き換えるため、同距離なら定義順で最初の中心を選ぶ。
    /// @note 球の半径や実際の入球先は調べず、ポケット内にいるかの判定もしない。
    inline DirectX::SimpleMath::Vector3 ClosestPocketCenter(
        const DirectX::SimpleMath::Vector3& entryPosition)
    {
        const auto pocketCenters = TableConfig::GetPocketCenters();
        DirectX::SimpleMath::Vector3 closest = pocketCenters.front();
        float closestDistanceSquared = (std::numeric_limits<float>::max)();
        for (const auto& center : pocketCenters)
        {
            const float dx = entryPosition.x - center.x;
            const float dz = entryPosition.z - center.z;
            const float distanceSquared = dx * dx + dz * dz;
            if (distanceSquared < closestDistanceSquared)
            {
                closest = center;
                closestDistanceSquared = distanceSquared;
            }
        }
        return closest;
    }

    /// @brief 最寄りの標準ポケット中心から、盤面中央へ向く水平単位方向を求める。
    /// @param[in] entryPosition 最寄りポケットを選ぶための位置。Yは使わない。
    /// @return 最寄り中心のX/Zを原点方向へ正規化した、Yが0のベクトル。中心の水平長が0.0001以下なら-Z方向を返す。
    /// @pre 最寄り中心の選択と長さ計算が有限であること。
    /// @note 向きは entryPosition 自体からではなく、選んだポケット中心から求める。盤面中心はXZの原点として扱い、ワールドの台枠変換は取得しない。
    inline DirectX::SimpleMath::Vector3 InwardDirection(
        const DirectX::SimpleMath::Vector3& entryPosition)
    {
        const auto pocketCenter = ClosestPocketCenter(entryPosition);
        const float length = std::sqrt(
            pocketCenter.x * pocketCenter.x +
            pocketCenter.z * pocketCenter.z);
        if (length <= 0.0001f)
        {
            return DirectX::SimpleMath::Vector3(0.0f, 0.0f, -1.0f);
        }
        return DirectX::SimpleMath::Vector3(
            -pocketCenter.x / length,
            0.0f,
            -pocketCenter.z / length);
    }

    /// @brief 最寄りポケット中心から指定距離だけ中央方向へ進めた復帰候補を求める。
    /// @param[in] entryPosition 最寄りポケットを選ぶためのワールド座標。Yは使わない。
    /// @param[in] inwardDistance ポケット中心から中央方向へ進める距離（ワールド単位）。負値は0として扱う。
    /// @return 最寄り中心のXZへ内向き方向と非負の距離を加え、Yを TableConfig::FIELD_HEIGHT にした座標のコピー。
    /// @pre 入力距離と、最寄り中心・方向・座標加算の計算が有限であること。有限性は検査しない。
    /// @note 距離0では最寄り中心のXZを返す。盤面への収まり・球やポケットとの非重複・復帰の安全性は保証せず、実球を移動する処理も行わない。
    inline DirectX::SimpleMath::Vector3 ReturnAnchor(
        const DirectX::SimpleMath::Vector3& entryPosition,
        float inwardDistance)
    {
        const auto pocketCenter = ClosestPocketCenter(entryPosition);
        const auto inward = InwardDirection(entryPosition);
        const float distance = (std::max)(0.0f, inwardDistance);
        return DirectX::SimpleMath::Vector3(
            pocketCenter.x + inward.x * distance,
            TableConfig::FIELD_HEIGHT,
            pocketCenter.z + inward.z * distance);
    }
}
