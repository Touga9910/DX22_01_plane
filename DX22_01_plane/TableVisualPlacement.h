#pragma once

#include "SimpleMath.h"
#include "TableConfig.h"

// 表示専用。物理処理とアクターは、中心面としてFIELD_HEIGHTを維持する。
// この試行は、ウィンドウへの収まり、価格、影の範囲から分離する。
namespace TableVisualPlacement
{
    // assets/data/player_status.jsonに定義されたstatus/player_standardの半径。
    inline constexpr float ReferenceBallRadius = 2.4f;
    inline constexpr float RenderOffsetY = -ReferenceBallRadius;
    inline constexpr float FeltHeight = TableConfig::FIELD_HEIGHT + RenderOffsetY;

    inline DirectX::SimpleMath::Matrix World(const DirectX::SimpleMath::Matrix& physicalWorld)
    {
        return physicalWorld * DirectX::SimpleMath::Matrix::CreateTranslation(0, RenderOffsetY, 0);
    }
}
