#pragma once

#include <algorithm>

#include "Collision.h"
#include "Component.h"
#include "TransformComponent.h"

/// @brief 所有オブジェクトの位置を中心とする球の半径と、トリガーフラグを保持する。
/// @details 球の情報を提供するだけで、接触検出、衝突応答、イベント通知は実行しない。
/// 半径はワールド距離単位の保存値をそのまま使い、所有元の拡縮率を掛けない。
class SphereColliderComponent final : public Component
{
public:
    /// @brief 半径の下限補正とトリガーフラグの保存を行う。
    /// @param[in] radius ワールド距離単位の半径。std::max(0.0f, radius)を保持する。
    /// @param[in] isTrigger 保存するトリガーフラグ。
    /// @note 負値は0になるが、有限性を検査する処理ではない。正の無限大は残る。
    /// 所有元への登録や、座標・拡縮率の取得は構築時には行わない。
    explicit SphereColliderComponent(float radius = 1.0f, bool isTrigger = false)
        : m_Radius((std::max)(0.0f, radius)),
        m_IsTrigger(isTrigger)
    {
    }

    /// @brief 半径に下限補正を行って保存する。
    /// @param[in] radius ワールド距離単位の半径。std::max(0.0f, radius)を保持する。
    /// @note 負値は0になるが、有限性は検査せず正の無限大も保持する。他コンポーネントへの同期は行わない。
    void SetRadius(float radius) { m_Radius = (std::max)(0.0f, radius); } // 半径を0以上へ補正して設定
    /// @brief 現在保存している半径を取得する。
    /// @return 拡縮率を掛けていないワールド距離単位の半径。
    float GetRadius() const { return m_Radius; } // 現在の球半径を返す

    /// @brief トリガーフラグだけを書き換える。
    /// @param[in] isTrigger trueでトリガー設定、falseで通常の設定を保存する。
    /// @note 接触判定や応答はここでは行わず、フラグの利用は呼び出し側に委ねる。
    void SetTrigger(bool isTrigger) { m_IsTrigger = isTrigger; } // Triggerとして扱うかを設定
    /// @brief 保存中のトリガーフラグを取得する。
    /// @retval true トリガー設定を保持している。
    /// @retval false 通常の設定を保持している。
    /// @note 接触の有無や、イベント通知の実行状態を表す値ではない。
    bool IsTrigger() const { return m_IsTrigger; } // Trigger設定ならtrueを返す

    /// @brief 所有元の現在位置と保存半径から、球の値を作る。
    /// @return 中心がTransformComponentの位置、半径が保存値である球のコピー。
    /// TransformComponentを取得できない場合は、中心に原点を使う。
    /// @note 戻り値は内部状態の借用ではない。所有元の回転・拡縮率やトリガーフラグは球の値へ反映しない。
    /// 所有元や自身の有効状態、破棄要求、半径・座標の有限性は検査しない。
    Collision::Sphere GetSphere() const
    {
        const TransformComponent* transform = GetTransform();
        const auto center = transform != nullptr
            ? transform->GetPosition()
            : DirectX::SimpleMath::Vector3::Zero;

        return { center, m_Radius };
    }

private:
    float m_Radius = 1.0f;    // 球形コライダーの半径
    bool m_IsTrigger = false; // trueの場合、接触検出用のTriggerとして扱う
};
