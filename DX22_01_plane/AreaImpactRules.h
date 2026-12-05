#pragma once

#include "SimpleMath.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

/// @brief 実行時と予測で共有する、範囲効果の成立判定・対象順序・押し出し速度の値計算。
/// @details 距離はワールド単位、速度は1/60秒の固定tick当たりのワールド距離で扱う。
/// @note 実体やHPへ直接適用せず、対象の収集・生存条件・消費・ショット勢いの記録は呼び出し側が担う。入力値全体の正規化は行わない。
namespace AreaImpactRules
{
    using DirectX::SimpleMath::Vector3;

    /// @brief 範囲効果の対象候補を、距離と呼び出し側の安定した順序で並べるための値。
    /// @note 敵やオブジェクトを所有・参照する型ではなく、対象の有効性や範囲内かの判定も行わない。
    struct Target
    {
        /// @brief 呼び出し側の対象一覧へ対応する添字。NearerFirst() は比較に使わない。
        std::size_t index = 0;
        /// @brief 中心から対象までの距離の二乗（ワールド距離の二乗）。比較前に呼び出し側が計算する。
        float distanceSquared = 0.0f;
        /// @brief 同距離の場合の順序キー。対象の列挙順に基づく値を呼び出し側が用意する。
        std::size_t stableOrder = 0;
    };

    /// @brief 距離の二乗が小さい候補を優先し、同値なら順序キーで比較する。
    /// @param[in] first 先行するかを調べる候補。
    /// @param[in] second 比較相手の候補。
    /// @return first の距離二乗が小さい場合、または距離二乗が等しく stableOrder が小さい場合に true。それ以外は false。
    /// @pre distanceSquared は有限の非負値であること。NaN等を含む比較を整列順序として使わない。
    /// @note 2値は変更せず、index や敵の実体は調べない。距離二乗と順序キーが両方等しければ false。
    inline bool NearerFirst(const Target& first, const Target& second)
    {
        if (first.distanceSquared != second.distanceSquared)
            return first.distanceSquared < second.distanceSquared;
        return first.stableOrder < second.stableOrder;
    }

    /// @brief アンカーの範囲効果に必要な消費数・しきい値・ダメージ・半径の条件を判定する。
    /// @param[in] consumed 消費済みとして渡すスタック数。
    /// @param[in] threshold 必要消費数。0未満は0相当で比較する。
    /// @param[in] areaDamage 範囲へ適用する予定ダメージ。
    /// @param[in] radius 予定する範囲半径（ワールド距離）。
    /// @return consumed が正で非負にした threshold 以上、かつ areaDamage と radius がともに正なら true。
    /// @pre radius は有限値であること。有限性を検査する処理はない。
    /// @note しきい値が0でも正の消費数が必要である。スタック消費、対象収集、幾何判定、HPへの適用は行わない。
    inline bool AnchorAreaReady(int consumed, int threshold, int areaDamage, float radius)
    {
        return consumed > 0 && consumed >= (std::max)(0, threshold) &&
            areaDamage > 0 && radius > 0.0f;
    }

    /// @brief 押し出し方向へ加える速度の上限（ワールド距離/tick）。合成後の球の速さの上限ではない。
    inline constexpr float MaximumAddedSpeed = 1.2f;
    /// @brief 合成後の水平速さの制限に使う基準値（ワールド距離/tick）。入力が既にこれより速い場合は入力の水平速さを上限に使う。
    inline constexpr float MaximumPlanarSpeed = 4.0f;

    /// @brief 適用済みダメージから水平方向の押し出しを加えた速度のコピーを求める。
    /// @param[in] center 範囲効果の中心ワールド座標。方向計算ではYを使わない。
    /// @param[in] position 対象のワールド座標。中心との差のXZ成分を使う。
    /// @param[in] velocity 加算前の速度（ワールド距離/tick）。戻り値でもY成分はそのまま保持する。
    /// @param[in] appliedDamage 実際に適用したダメージ。0以下なら元の velocity をそのまま返す。
    /// @param[in] stableEnemyOrder 中心とほぼ重なった場合の方向選択に使う、呼び出し側の安定した敵順序。
    /// @return 押し出しと水平速さの制限を反映した新しい速度。入力の球・速度やHPは変更しない。
    /// @pre 計算に使う座標・速度と、差・二乗和・正規化・加算の中間結果が有限であること。有限性の検査は行わない。
    /// @details 正のダメージなら対象へ向かうXZ方向を正規化する。方向の長さ二乗が0.000001以下なら、順序を4で割った余りに応じて+X、+Z、-X、-Zを使う。
    /// 加算する速さは min(1.2, 0.4 + 0.1 * min(8, appliedDamage))。合成後の水平速さは max(4.0, 加算前の水平速さ) を超える場合だけ切り詰める。
    /// @note 4.0を絶対上限にする処理ではなく、入力が速ければその速さまで保持する。致死ダメージ後の球も呼び出し側の判断で対象にできる。
    /// 物理的な連鎖へ使う場合、戻り値の適用とプレイヤー由来の勢いの記録は呼び出し側が行う。
    inline Vector3 OutwardVelocity(const Vector3& center, const Vector3& position,
        const Vector3& velocity, int appliedDamage, std::size_t stableEnemyOrder)
    {
        if (appliedDamage <= 0) return velocity;
        Vector3 direction = position - center;
        direction.y = 0.0f;
        if (direction.LengthSquared() <= 0.000001f)
        {
            switch (stableEnemyOrder % 4)
            {
            case 0: direction = Vector3::UnitX; break;
            case 1: direction = Vector3::UnitZ; break;
            case 2: direction = -Vector3::UnitX; break;
            default: direction = -Vector3::UnitZ; break;
            }
        }
        direction.Normalize();
        const float addedSpeed = (std::min)(MaximumAddedSpeed,
            0.4f + 0.1f * static_cast<float>((std::min)(8, appliedDamage)));
        const float beforeSpeed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        Vector3 result = velocity + direction * addedSpeed;
        const float afterSpeed = std::sqrt(result.x * result.x + result.z * result.z);
        const float speedLimit = (std::max)(MaximumPlanarSpeed, beforeSpeed);
        if (afterSpeed > speedLimit)
        {
            result.x *= speedLimit / afterSpeed;
            result.z *= speedLimit / afterSpeed;
        }
        return result;
    }
}
