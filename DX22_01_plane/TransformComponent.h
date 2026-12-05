#pragma once

#include <SimpleMath.h>

#include "Component.h"

/// @brief 位置・回転・拡縮率を保持し、ワールド変換行列を生成するコンポーネント。
/// @details 初期値は位置がゼロ、回転が単位クォータニオン、各軸の拡縮率が1。
/// @note getter の参照は自身のメンバーへの借用値。setter による変更は同じ参照からも観測され、
/// 自身の破棄後は使用できない。設定時の有限性検査や回転の正規化は行わない。
class TransformComponent : public Component
{
public:
    /// @brief 保持する位置を取得する。
    /// @return 位置のワールド座標への借用参照。値のコピーではない。
    const DirectX::SimpleMath::Vector3& GetPosition() const
    {
        return m_Position;
    }

    /// @brief 保持する位置を指定座標へ置き換える。
    /// @param[in] position 設定するワールド座標。値をコピーして保持する。
    /// @note 入力の有限性を検査しない。
    void SetPosition(
        const DirectX::SimpleMath::Vector3& position
    )
    {
        m_Position = position;
    }

    /// @brief 保持する回転を取得する。
    /// @return 回転クォータニオンへの借用参照。値のコピーではない。
    const DirectX::SimpleMath::Quaternion& GetRotation() const
    {
        return m_Rotation;
    }

    /// @brief 保持する回転を指定クォータニオンへ置き換える。
    /// @param[in] rotation 設定する回転。値をコピーして保持する。
    /// @note 有限性や単位長を検査せず、正規化も行わない。
    void SetRotation(
        const DirectX::SimpleMath::Quaternion& rotation
    )
    {
        m_Rotation = rotation;
    }

    /// @brief 保持する各軸の拡縮率を取得する。
    /// @return X・Y・Z軸の倍率への借用参照。値のコピーではない。
    const DirectX::SimpleMath::Vector3& GetScale() const
    {
        return m_Scale;
    }

    /// @brief 保持する各軸の拡縮率を置き換える。
    /// @param[in] scale X・Y・Z軸の倍率。値をコピーして保持する。
    /// @note 有限性や符号を検査せず、ゼロや負値もそのまま保持する。
    void SetScale(
        const DirectX::SimpleMath::Vector3& scale
    )
    {
        m_Scale = scale;
    }

    /// @brief 現在の位置へ指定した移動量を加える。
    /// @param[in] movement ワールド座標の各成分へ加算する移動量。
    /// @note 回転や拡縮率は変更せず、入力の有限性も検査しない。
    void Translate(
        const DirectX::SimpleMath::Vector3& movement
    )
    {
        m_Position += movement;
    }

    /// @brief 保持する拡縮率・回転・位置からワールド変換行列を生成する。
    /// @return Scale * Rotation * Translation の順で乗算した行列の値。
    /// @note 保持している値は変更しない。回転値の正規化や不正値の補正も行わない。
    DirectX::SimpleMath::Matrix GetWorldMatrix() const
    {
        using namespace DirectX::SimpleMath;

        return Matrix::CreateScale(m_Scale) *
            Matrix::CreateFromQuaternion(m_Rotation) *
            Matrix::CreateTranslation(m_Position);
    }

private:
    DirectX::SimpleMath::Vector3 m_Position =
        DirectX::SimpleMath::Vector3::Zero;

    DirectX::SimpleMath::Quaternion m_Rotation =
        DirectX::SimpleMath::Quaternion::Identity;

    DirectX::SimpleMath::Vector3 m_Scale =
        DirectX::SimpleMath::Vector3::One;
};