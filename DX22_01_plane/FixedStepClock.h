#pragma once

#include <algorithm>
#include <cmath>

/// @brief 実時間から60 Hzの固定更新回数を計算するクロック。
/// @details 固定更新1回を StepSeconds 秒とし、1回分に満たない時間を次回へ持ち越す。
/// Advance() は回数の計算と時間の集計だけを行い、物理更新そのものは実行しない。
/// @note 入力、コマンド、ターンの進行は呼び出し側で管理する。
class FixedStepClock final
{
public:
    static constexpr double StepSeconds = 1.0 / 60.0;   ///< 固定更新1回分の秒数（1/60秒）。
    static constexpr int MaxStepsPerFrame = 8;          ///< Advance() が一度に返す固定更新回数の上限。
    static constexpr double MaxFrameSeconds = 0.25;     ///< Advance() が一度に受け入れる経過時間の上限（秒）。

    /// @brief 経過時間を蓄積し、この呼び出しで実行すべき固定更新回数を返す。
    /// @param[in] elapsedSeconds 前回からの実時間の経過秒数。
    /// @return 0以上 MaxStepsPerFrame 以下の固定更新回数。
    /// @retval 0 固定更新が不要と判定された場合、または入力が0以下・非有限の場合。
    /// @details 前回の端数に、最大 MaxFrameSeconds 秒までの経過時間を加えて回数へ換算する。
    /// 受け入れ上限を超えた入力時間と、回数上限を超えた固定更新分は
    /// DroppedSeconds() の累積値へ加算し、次回へ持ち越さない。
    /// 固定更新1回分に満たない端数だけを RemainderSeconds() に残す。
    /// @note 入力が0以下、NaN、無限大の場合は、端数時間と破棄時間のどちらも変更しない。
    /// @see Reset()
    int Advance(double elapsedSeconds)
    {
        if (!std::isfinite(elapsedSeconds) || elapsedSeconds <= 0.0)
        {
            return 0;
        }
        const double accepted = (std::min)(elapsedSeconds, MaxFrameSeconds);
        m_DroppedSeconds += elapsedSeconds - accepted;
        m_RemainderSeconds += accepted;
        // 144Hzで1秒進めた場合など、丸め誤差で正確な1tickを失わないよう微小値を加える
        const int due = static_cast<int>(
            std::floor((m_RemainderSeconds + 1.0e-10) / StepSeconds));
        m_RemainderSeconds = (std::max)(0.0,
            m_RemainderSeconds - due * StepSeconds);
        const int steps = (std::min)(due, MaxStepsPerFrame);
        m_DroppedSeconds += (due - steps) * StepSeconds;
        return steps;
    }

    /// @brief 次の固定更新へ持ち越していた端数時間を0にする。
    /// @details ポーズ、シーン切替、新しいショットの開始時などに、未処理時間を破棄するために使う。
    /// @note DroppedSeconds() の累積値は維持し、ここで破棄する端数時間も累積値へ加算しない。
    /// @see RemainderSeconds()
    void Reset() { m_RemainderSeconds = 0.0; }

    /// @brief 次回へ持ち越している、固定更新1回分未満の端数時間を取得する。
    /// @return 未処理の端数時間（秒）。
    double RemainderSeconds() const { return m_RemainderSeconds; }  // 次回以降へ持ち越す未満tickの秒数
    /// @brief 処理上限によって固定更新へ使用しなかった累積時間を取得する。
    /// @return Advance() の時間上限・回数上限によって破棄した時間の累積値（秒）。
    /// @note Reset() を呼び出しても、この累積値は初期化されない。
    double DroppedSeconds() const { return m_DroppedSeconds; }      // 上限処理によって物理更新へ使用しなかった累積秒数

private:
    double m_RemainderSeconds = 0.0;   ///< 固定更新1回分に満たない持ち越し時間（秒）。
    double m_DroppedSeconds = 0.0;     ///< Advance() の処理上限によって破棄した累積時間（秒）。
};
