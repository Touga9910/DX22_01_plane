#pragma once

#include "BallStatus.h"
#include <cmath>
#include <utility>

/// @brief 球の衝突応答・貫通・方向補正・ポケットダメージに使う値を計算する。
/// @note 入力やワールドへ結果を書き戻さず、BallStatus の正規化も行わない。
/// 速度は1/60秒の固定tick当たりのワールド座標の移動量を基準とする。
namespace BallMechanics
{
    /// @brief 共通の衝突軸上の速度から、2球の衝突応答後の軸方向速度を計算する。
    /// @param[in] first 第1球の衝突前の軸方向速度（ワールド単位/tick）。
    /// @param[in] second 第2球の同じ軸方向の速度（ワールド単位/tick）。
    /// @param[in] firstMass 第1球の相対質量。
    /// @param[in] secondMass 第2球の相対質量。
    /// @param[in] restitution 応答の速度変化へ掛ける反発係数（無次元）。範囲補正はしない。
    /// @param[in] firstTransfer 第1球から第2球へ伝える速度変化の倍率（無次元）。
    /// @param[in] secondTransfer 第2球から第1球へ伝える速度変化の倍率（無次元）。
    /// @param[in] firstLocked true なら第1球の速度を維持し、第2球の速度を -second * restitution にする。
    /// @param[in] secondLocked 第1球が固定されていないとき、true なら第2球の速度を維持し、第1球を -first * restitution にする。
    /// @return first 要素が第1球、second 要素が第2球の応答後の軸方向速度。
    /// @pre 通常の非固定応答では両質量が有限かつ正であり、和と計算結果も有限であること。
    /// @details 両方が固定されていても firstLocked の分岐を優先する。固定応答では質量と転送倍率を使わない。
    /// @note 接近判定、質量・係数の検証、接線方向の計算は行わない。入力やワールドは変更せず、得た値の反映は呼び出し側に委ねる。
    inline std::pair<float, float> ResolveNormalImpact(
        float first, float second, float firstMass, float secondMass,
        float restitution, float firstTransfer, float secondTransfer,
        bool firstLocked, bool secondLocked)
    {
        if (firstLocked) return { first, -second * restitution };
        if (secondLocked) return { -first * restitution, second };
        const float totalMass = firstMass + secondMass;
        const float relative = first - second;
        return {
            first - (2.0f * secondMass / totalMass) * relative * restitution * secondTransfer,
            second + (2.0f * firstMass / totalMass) * relative * restitution * firstTransfer
        };
    }

    /// @brief 貫通能力とチャージ状態から、ショットの貫通可能回数を計算する。
    /// @param[in] status 貫通能力と基本貫通回数を読む調整値。
    /// @param[in] charged true なら貫通能力を持つ場合の回数へ1を加える。
    /// @return 貫通能力があれば pierceMaxUses にチャージ分を加えた値、能力がなければ0。
    /// @note 入力を正規化せず、回数の範囲補正や使用済み回数の差し引きも行わない。加算が int の範囲で表せる値を使う。
    inline int PierceUses(const BallStatus& status, bool charged)
    {
        return status.abilities.pierce ? status.pierceMaxUses + (charged ? 1 : 0) : 0;
    }

    /// @brief チャージ状態に対応する貫通後の速度保持率を取得する。
    /// @param[in] status 非チャージ時に使う速度保持率を読む調整値。
    /// @param[in] charged true なら速度保持率1を返す。
    /// @return charged がtrueなら1、それ以外は pierceSpeedRetention の値（無次元）。
    /// @note 貫通能力の有無を確認せず、入力の正規化や戻り値の範囲補正も行わない。
    inline float PierceRetention(const BallStatus& status, bool charged)
    {
        return charged ? 1.0f : status.pierceSpeedRetention;
    }

    /// @brief 向きの条件を満たす場合に、倍率を掛けて切り上げたダメージを計算する。
    /// @param[in] damage 補正前の整数ダメージ。
    /// @param[in] facingDot 向きの判定値。0.5以上なら倍率を適用する。
    /// @param[in] multiplier 条件成立時に掛ける倍率（無次元）。
    /// @return 条件成立時は ceil(damage * multiplier) を整数化して最低1にした値。それ以外は damage をそのまま返す。
    /// @pre 倍率を適用する場合、積の切り上げ結果が有限かつ int の範囲で表せること。
    /// @note 向きのベクトル計算や正規化、係数の有限性・範囲検査は行わない。
    inline int DirectionalDamage(int damage, float facingDot, float multiplier)
    {
        return facingDot >= 0.5f
            ? (std::max)(1, static_cast<int>(std::ceil(damage * multiplier)))
            : damage;
    }

    /// @brief 最大HPと割合から、切り上げた整数のポケットダメージを計算する。
    /// @param[in] maxHp 計算の基準にする最大HP。関数内では下限補正しない。
    /// @param[in] ratio 最大HPに掛ける割合（無次元）。
    /// @return ratio が正なら ceil(maxHp * ratio) を整数化して最低1にした値。それ以外は0。
    /// @pre ratio が正の場合、積の切り上げ結果が有限かつ int の範囲で表せること。
    /// @note HPの減算や撃破処理は行わず、入力値の正規化や割合の範囲検査も行わない。
    inline int PocketDamage(int maxHp, float ratio)
    {
        return ratio > 0.0f ? (std::max)(1, static_cast<int>(std::ceil(maxHp * ratio))) : 0;
    }
}
