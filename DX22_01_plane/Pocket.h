#pragma once

#include "Collision.h"
#include "Component.h"

class SphereColliderComponent;

/// @brief 同じ所有元にある球コライダーを、ポケットのトリガー形状として使うマーカー。
/// @details Awake()は既存のSphereColliderComponentを借用し、新規追加はしない。
/// 借用先と所有オブジェクトは、このコンポーネントから利用する間、有効に保つこと。
/// 入球判定や入球後の効果は、この型では実行しない。
class Pocket final : public Component
{
public:
    /// @brief Awake()でコライダーへ設定する初期半径を保存する。
    /// @param[in] initialRadius ワールド距離単位の半径。std::max(0.0f, initialRadius)を保持する。
    /// @note コライダーの検索や生成は行わない。下限補正は有限性検査ではなく、正の無限大も保持する。
    explicit Pocket(float initialRadius = 2.0f);

    /// @brief 同じ所有元の既存コライダーを取得し、初期半径とトリガー設定を適用する。
    /// @details 所有元がなければ何もしない。SphereColliderComponentがなければ、所有元に破棄を要求する。
    /// 見つかったコライダーは借用し、半径を保存済みの初期半径へ、トリガーフラグをtrueへ書き換える。
    /// @note コライダーを自動追加しないため、通常はPocketを追加する前に同じ所有元へ登録しておく。
    void Awake() override;

    /// @brief 取得できるTransformComponentの位置を書き換える。
    /// @param[in] position 設定するワールド座標。有限性の検査は行わない。
    /// @note Awake()前でも所有元のTransformComponentがあれば反映する。
    /// 取得できなければ何も保存せず、その値を後のAwake()へ持ち越さない。
    void SetPosition(const DirectX::SimpleMath::Vector3& position);
    /// @brief 保存半径を下限補正し、取得済みのコライダーにも反映する。
    /// @param[in] radius ワールド距離単位の半径。std::max(0.0f, radius)を保持する。
    /// @note Awake()前など借用先が未取得の間は保存値だけを変更し、後のAwake()で適用する。
    /// コライダーの検索・追加やトリガーフラグの変更は行わず、有限性も検査しない。
    void SetRadius(float radius);

    /// @brief 現在のポケット形状を球の値として取得する。
    /// @return 借用コライダーが取得済みなら、そのGetSphere()の値。
    /// 未取得ならTransformComponentの位置（取得できなければ原点）と保存半径で作った球のコピー。
    /// @note コライダーへ外部から加えた半径変更も取得済みの経路では観測する。
    /// 戻り値は借用ではなく、どちらの経路でも所有元の拡縮率を半径へ掛けない。
    /// 自身・所有元の有効状態や破棄要求、座標・半径の有限性は検査しない。
    Collision::Sphere GetSphere() const;

private:
    float m_InitialRadius = 2.0f;
    SphereColliderComponent* m_ColliderComponent = nullptr;
};
