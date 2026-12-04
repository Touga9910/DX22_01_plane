#pragma once

#include "SimpleMath.h"
#include "TableConfig.h"

// Presentation only. Physics and actors keep FIELD_HEIGHT as their center
// plane. Keep this trial separate from window fit, prices, and shadow coverage.
namespace TableVisualPlacement
{
    // Authored status/player_standard radius in assets/data/player_status.json.
    inline constexpr float ReferenceBallRadius = 2.4f;
    inline constexpr float RenderOffsetY = -ReferenceBallRadius;
    inline constexpr float FeltHeight = TableConfig::FIELD_HEIGHT + RenderOffsetY;

    inline DirectX::SimpleMath::Matrix World(const DirectX::SimpleMath::Matrix& physicalWorld)
    {
        return physicalWorld * DirectX::SimpleMath::Matrix::CreateTranslation(0, RenderOffsetY, 0);
    }
}
