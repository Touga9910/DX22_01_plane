#pragma once

#include "TableConfig.h"
#include "SimpleMath.h"

#include <array>

// ベクトルを用いる形状定義は、軽量な寸法ヘッダーから分離する.
namespace TableConfig
{
    /// <summary>
    /// 盤面の寸法から四隅と長辺中央のポケットの中心座標を求める。
    /// </summary>
    inline std::array<DirectX::SimpleMath::Vector3, 6>
        GetPocketCenters()
    {
        const float halfWidth = GetFieldWidth() * 0.5f;
        const float halfDepth = GetFieldDepth() * 0.5f;
        constexpr float y = 0.05f;
        return {
            DirectX::SimpleMath::Vector3(-halfWidth, y, halfDepth),
            DirectX::SimpleMath::Vector3(0.0f, y, halfDepth),
            DirectX::SimpleMath::Vector3(halfWidth, y, halfDepth),
            DirectX::SimpleMath::Vector3(-halfWidth, y, -halfDepth),
            DirectX::SimpleMath::Vector3(0.0f, y, -halfDepth),
            DirectX::SimpleMath::Vector3(halfWidth, y, -halfDepth),
        };
    }
}
