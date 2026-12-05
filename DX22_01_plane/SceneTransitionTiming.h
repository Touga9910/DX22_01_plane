#pragma once
#include <algorithm>
#include <cmath>

/// @brief フェードアウト・暗転保持・フェードインの所要時間を秒単位で保持する。
/// @note 公開フィールドへの直接代入では補正しない。必要な時点でNormalize()を呼ぶ。
struct SceneTransitionTiming
{
    static constexpr float MaximumSeconds = 3.0f;///< @brief 正規化で使う各段階の時間上限（秒）。
    float fadeOutSeconds = .55f;///< @brief フェードアウト時間（秒）。既定0.55、正規化後は0～3。
    float blackHoldSeconds = .5f;///< @brief 暗転状態の保持時間（秒）。既定0.5、正規化後は0～3。
    float fadeInSeconds = .75f;///< @brief フェードイン時間（秒）。既定0.75、正規化後は0～3。

    /// @brief 有限の秒数は0～MaximumSecondsへ制限し、非有限ならfallbackを返す。
    /// @param[in] value 補正する秒数。
    /// @param[in] fallback valueがNaNまたは無限大のときに、そのまま返す代替値。
    /// @return valueが有限なら0～MaximumSeconds秒の値、それ以外はfallback。
    /// @note fallbackの有限性や範囲は検査・補正しないため、常に有効な秒数を返す保証はない。
    static float ClampSeconds(float value, float fallback)
    {
        return std::isfinite(value) ? std::clamp(value, 0.0f, MaximumSeconds) : fallback;
    }
    /// @brief フェードアウト・暗転保持・フェードインの3時間を正規化する。
    /// @details 各値を0～MaximumSeconds秒へ制限し、非有限値は対応する既定構築値へ置き換える。
    /// @note 既定値は順に0.55秒、0.5秒、0.75秒。段階の進行や描画は行わない。
    void Normalize()
    {
        const SceneTransitionTiming defaults;
        fadeOutSeconds = ClampSeconds(fadeOutSeconds, defaults.fadeOutSeconds);
        blackHoldSeconds = ClampSeconds(blackHoldSeconds, defaults.blackHoldSeconds);
        fadeInSeconds = ClampSeconds(fadeInSeconds, defaults.fadeInSeconds);
    }
};
