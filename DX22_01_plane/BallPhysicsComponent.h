#pragma once

#include "Component.h"
#include "SimpleMath.h"

/// @brief ボールの速度・物理係数・位置履歴・転がり回転を保持するコンポーネント。
/// @details この型自体は時間積分、摩擦適用、停止状態の継続管理を行わない。
/// 1tickは従来の1/60秒の固定更新に対応し、速度はワールド距離/tickで扱う。
/// 加速度は1tickごとの速度差を記録する値で、秒単位への換算は行わない。
/// @note 参照を返す関数の戻り値は、このコンポーネント内の値の借用であり、破棄後は使えない。
/// 変更可能な参照への書き込みや各設定関数では、有限性・範囲・正規化を検査しない。
/// 保持値を変えても、ステータス、コライダー、座標変換など他のコンポーネントへ自動同期しない。
class BallPhysicsComponent final : public Component
{
public:
    /// @brief 速度・加速度・質量・反発係数・摩擦係数の5値を、そのままコピーする。
    /// @param[in] velocity 速度（ワールド距離/tick）。
    /// @param[in] acceleration 1tickごとの速度差を記録する加速度。
    /// @param[in] mass ゲーム内の質量値。衝突時の質量比に使用する。
    /// @param[in] restitution 無次元の反発係数。
    /// @param[in] friction 1tickで減らす速さ（ワールド距離/tick）の基準値。
    /// @note 入力値を補正しない。半径、初期位置、移動前位置、転がり回転は変更せず、
    /// 他コンポーネントへの同期も行わない。
    void Synchronize(
        const DirectX::SimpleMath::Vector3& velocity,
        const DirectX::SimpleMath::Vector3& acceleration,
        float mass,
        float restitution,
        float friction)
    {
        m_Velocity = velocity;
        m_Acceleration = acceleration;
        m_Mass = mass;
        m_Restitution = restitution;
        m_Friction = friction;
    }

    /// @brief 保持中の速度を読み取る。
    /// @return 内部速度への借用参照。単位はワールド距離/tick。
    const DirectX::SimpleMath::Vector3& GetVelocity() const { return m_Velocity; }
    /// @brief 保持中の加速度を読み取る。
    /// @return 1tickごとの速度差を記録する内部値への借用参照。
    const DirectX::SimpleMath::Vector3& GetAcceleration() const { return m_Acceleration; }
    /// @brief 保持中の速度を直接変更するための参照を返す。
    /// @return 内部速度への借用参照。単位はワールド距離/tick。
    DirectX::SimpleMath::Vector3& Velocity() { return m_Velocity; }
    /// @brief 保持中の加速度を直接変更するための参照を返す。
    /// @return 1tickごとの速度差を記録する内部値への借用参照。
    DirectX::SimpleMath::Vector3& Acceleration() { return m_Acceleration; }
    /// @brief 保持中の質量を返す。
    /// @return 衝突時の質量比に使うゲーム内の質量値。
    float GetMass() const { return m_Mass; }
    /// @brief 保持中の反発係数を返す。
    /// @return 無次元の反発係数。
    float GetRestitution() const { return m_Restitution; }
    /// @brief 保持中の摩擦係数を返す。
    /// @return 1tickで減らす速さ（ワールド距離/tick）の基準値。
    float GetFriction() const { return m_Friction; }
    /// @brief 保持中の質量を直接変更するための参照を返す。
    /// @return ゲーム内の質量値への借用参照。
    float& Mass() { return m_Mass; }
    /// @brief 保持中の反発係数を直接変更するための参照を返す。
    /// @return 無次元の反発係数への借用参照。
    float& Restitution() { return m_Restitution; }
    /// @brief 保持中の摩擦係数を直接変更するための参照を返す。
    /// @return 1tickで減らす速さ（ワールド距離/tick）の基準値への借用参照。
    float& Friction() { return m_Friction; }

    /// @brief 保持中の衝突半径を返す。
    /// @return ワールド距離単位の半径。
    float GetRadius() const { return m_Radius; }
    /// @brief 入力値を補正せず、内部の半径だけを書き換える。
    /// @param[in] radius ワールド距離単位の半径。
    /// @note 負値や非有限値もそのまま保持する。BallComponent::SetRadius()と異なり、
    /// ステータスやコライダーには同期しない。
    void SetRadius(float radius) { m_Radius = radius; }
    /// @brief 保持中の半径を直接変更するための参照を返す。
    /// @return ワールド距離単位の内部半径への借用参照。
    float& Radius() { return m_Radius; }

    /// @brief リセット先として使う初期位置の保存値を直接変更するための参照を返す。
    /// @return ワールド座標の内部値への借用参照。
    /// @note この値への書き込みだけでは、ボールの現在位置は移動しない。
    DirectX::SimpleMath::Vector3& InitialPosition() { return m_InitialPosition; }
    /// @brief 物理ステップ開始時の位置を保存するための参照を返す。
    /// @return ワールド座標の内部値への借用参照。
    /// @note BallComponent::BeginPhysicsStep()が保存し、BallComponent::FinishPhysicsStep()が転がり回転の計算に使う。
    DirectX::SimpleMath::Vector3& OldPosition() { return m_OldPosition; }
    /// @brief 転がり回転の保存値を直接変更するための参照を返す。
    /// @return 内部クォータニオンへの借用参照。
    /// @note 書き込み時の正規化や、所有オブジェクトの姿勢への反映は行わない。
    DirectX::SimpleMath::Quaternion& RollingRotation() { return m_RollingRotation; }
    /// @brief 保持中の転がり回転を読み取る。
    /// @return 内部クォータニオンへの借用参照。
    const DirectX::SimpleMath::Quaternion& GetRollingRotation() const { return m_RollingRotation; }

    /// @brief 現時点の速度の二乗を、指定しきい値と比較する。
    /// @param[in] speedSquaredThreshold 速さの二乗のしきい値。単位は（ワールド距離/tick）の二乗。
    /// @retval true 速度の二乗がしきい値を厳密に下回る。
    /// @retval false 上記の比較が成立しない。
    /// @note 速度や停止カウンターを変更しない瞬間判定であり、BallPhysicsRules::PlayerFriction()の連続停止判定とは別。
    /// しきい値の非負性・有限性や、速度の有限性を検査する関数ではない。
    bool IsStopped(float speedSquaredThreshold = 0.03f) const
    {
        return m_Velocity.LengthSquared() < speedSquaredThreshold;
    }

private:
    DirectX::SimpleMath::Vector3 m_Velocity = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 m_Acceleration = DirectX::SimpleMath::Vector3::Zero;
    float m_Mass = 1.0f;
    float m_Restitution = 0.8f;
    float m_Friction = 0.02f;
    float m_Radius = 2.4f;
    DirectX::SimpleMath::Vector3 m_InitialPosition = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 m_OldPosition = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Quaternion m_RollingRotation =
        DirectX::SimpleMath::Quaternion::Identity;
};
