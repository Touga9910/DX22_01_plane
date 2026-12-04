#pragma once

struct ImVec2;
namespace DirectX::SimpleMath { struct Vector3; }
enum class AxisResourceKind;
enum class AxisResourceChangeReason;

// 演出用の翻訳単位間でだけ共有する実装補助処理。
// ゲームルールや実行時状態は、ここにある ImGui や GPU リソースに依存しない。
namespace GamePresentationPrimitives
{
    const char* PresentationUtf8(const char8_t* text) noexcept;
    unsigned int WithAlpha(unsigned int color, float alpha);
    const char* AxisResourceLabel(AxisResourceKind axis);
    unsigned int AxisResourceColor(AxisResourceKind axis);
    const char* AxisResourceReasonLabel(AxisResourceChangeReason reason);
    bool TryProjectToScreen(
        const DirectX::SimpleMath::Vector3& worldPosition, ImVec2& screenPosition);
}
