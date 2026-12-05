/// @file
/// @brief 敵の衝突段階に対応する倍率・ダメージ・表示の明るさの値計算を公開する。
#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

/// @brief 衝突段階を入力に、ダメージ倍率と表示用の明るさを計算する。
/// @details ベクトルは呼び出し中だけ読み取る借用参照で、内部へ保持しない。
/// 入力表や衝突回数を変更せず、接触判定、段階の進行、HPや描画色への適用は呼び出し側が行う。
namespace EnemyGimmickRules
{
    /// @brief 衝突段階を表の範囲へ収め、該当する非負のダメージ倍率を返す。
    /// @param[in] multipliers 段階順の倍率表（無次元）。呼び出し中だけ読み取り、変更・保持しない。
    /// @param[in] collisionCount 0を先頭とする衝突段階。負値は0、末尾を超える値は最終要素へ制限する。
    /// @return 空の表なら1。表があれば選択値へstd::max(0.0f, 値)を適用した倍率のコピー。
    /// @note 負値と、この比較順でのNaN要素は0になる。正の無限大は残るため、有限な倍率を保証する検査ではない。
    /// 衝突回数の加算や初期化は行わない。
    inline float CollisionDamageMultiplier(
        const std::vector<float>& multipliers,
        int collisionCount)
    {
        if (multipliers.empty()) return 1.0f;
        const std::size_t index = (std::min)(
            static_cast<std::size_t>((std::max)(0, collisionCount)),
            multipliers.size() - 1);
        return (std::max)(0.0f, multipliers[index]);
    }

    /// @brief 正のダメージへ正の倍率を掛け、整数化した結果を最低1にする。
    /// @param[in] damage 補正前の整数ダメージ。0以下なら0を返す。
    /// @param[in] multiplier 無次元の倍率。0以下なら0を返す。
    /// @return いずれかが0以下なら0。それ以外はmax(1, int(damage * multiplier + 0.5f))の値。
    /// @pre 乗算へ進む場合、multiplierと積が有限で、0.5を加えた値をintの範囲で表せること。
    /// @note 有限性やオーバーフローを検査する処理はなく、NaNや正の無限大を自動で0へ直すものではない。
    /// 状態やHPは変更せず、防御・シールド・防護共鳴による軽減も別の処理で行う。
    inline int ScaleCollisionDamage(int damage, float multiplier)
    {
        if (damage <= 0 || multiplier <= 0.0f) return 0;
        return (std::max)(1, static_cast<int>(damage * multiplier + 0.5f));
    }

    /// @brief 衝突段階の進行割合から、表示色へ掛ける明るさ係数を求める。
    /// @param[in] multipliers 段階数を決める表。要素の倍率値は読まず、件数だけを使う。
    /// @param[in] collisionCount 0を先頭とする衝突段階。負値は0、末尾を超える値は最終段階として扱う。
    /// @return 表が0～1件なら1。それ以外は1 - 0.65 * 段階/(件数 - 1)で、約0.35～1の無次元の係数。
    /// @note 時間に応じたアニメーションや倍率値そのものの大小には依存しない。
    /// 入力表や段階は変更せず、RGB・アルファ・マテリアルの更新や描画は行わない。
    inline float CollisionStageBrightness(
        const std::vector<float>& multipliers,
        int collisionCount)
    {
        if (multipliers.size() <= 1) return 1.0f;
        const float progress = static_cast<float>((std::min)(
            static_cast<std::size_t>((std::max)(0, collisionCount)),
            multipliers.size() - 1)) /
            static_cast<float>(multipliers.size() - 1);
        return 1.0f - progress * 0.65f;
    }
}
