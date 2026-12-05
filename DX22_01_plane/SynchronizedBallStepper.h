#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

/// @brief 全活動球を同じ時間幅で移動してから接触を解決する同期分割処理。
/// @details ゲーム固有の状態変更はAdapterへ委譲する。時間は1/60秒の物理tickを1.0とした割合。
/// @note 現行の実行時物理はContinuousBallStepperの連続判定を使い、このStep()は同期分割の検証用テストで使う。Resultは両実装で共有する。
namespace SynchronizedBallStepper
{
    inline constexpr int MaxSubsteps = 256; ///< @brief この同期分割処理で1tick内に許可する移動・接触解決の反復上限。
    /// @brief ステッパーが試みた1tick分の進行結果。
    /// @details 同期分割と連続判定で共有し、反復回数・進行割合・処理限界を報告する。
    /// @note 空のワールドや継続条件による途中終了では、1tick未満でもlimitReachedはfalseになり得る。
    struct Result
    {
        int substeps = 0;               ///< @brief 呼び出したステッパーが数えた反復回数。同期分割では移動・接触解決、連続判定では接触時刻探索の回数。
        double advancedFraction = 0.0; ///< @brief 実際に進めたtick割合。1.0が1/60秒の固定更新1回分で、未処理時間は含めない。
        bool limitReached = false;     ///< @brief 不正状態、または未処理時間を残した反復上限の通知。falseだけでは1tick完了を保証しない。
    };

    /// @brief 速度と半径から時間幅を分割し、全活動球を同期して最大1tick進める。
    /// @tparam Adapter Count()、IsActive(i)、Velocity(i)、Radius(i)、BeginSubstep()、Move(i,dt)、ResolveEnvironment(i)、ResolvePair(i,j)、ShouldContinue()を呼べる型。
    /// @param[in,out] world 移動と接触解決の結果をその場で反映するワールド。
    /// @return 反復回数、進行tick割合、不正状態または上限による未処理の有無。
    /// @details Count()は対象数、IsActive(i)は処理参加条件、Velocity(i)はLength()を呼べる速度値（ゲーム内距離単位/tick）、Radius(i)は半径（ゲーム内距離単位）を返す。
    /// 各反復でBeginSubstep()を呼び、全活動球のMove(i,dt)の後、環境、iが小さい順の球ペアへ解決を委譲する。dtは秒でなくtick割合。
    /// Count()が0なら初期値のResultを返す。
    /// @pre 呼び出し中の全indexを有効に保ち、各操作からの構造変更で参照先を無効にしないこと。距離と速度は共通のゲーム内単位を使うこと。
    /// @note 各反復で活動球の速度長と半径を検査し、非有限値または半径0以下ならlimitReachedをtrueにして終了する。
    /// 有限で正の時間幅を得られない場合も終了する。位置やゲーム固有状態を含む完全な妥当性検査ではない。
    /// @note ShouldContinue()は移動・接触解決後に問い合わせる。最初の反復より前には確認せず、falseなら進行済み状態を残して途中終了する。
    /// 途中終了自体はlimitReachedをtrueにしないが、同時に反復上限へ達して未処理時間が残ればtrueになる。
    /// @note 最大MaxSubsteps回まで反復する。1.0e-9を超える残り時間があっても未検証区間を強制移動せず、適用済み結果も巻き戻さない。
    /// 摩擦・停止回数・ダメージ規則はこの関数では実装せず、Adapter側が必要に応じて扱う。
    template<class Adapter>
    Result Step(Adapter& world)
    {
        Result result;
        if (world.Count() == 0) return result;
        double remaining = 1.0;
        while (remaining > 1.0e-9 && result.substeps < MaxSubsteps)
        {
            // 重量衝突などで速度が変化するため、接触解決後は毎回最大速度を再計算
            double maxSpeed = 0.0;
            double minRadius = (std::numeric_limits<double>::max)();
            for (std::size_t i = 0; i < world.Count(); ++i)
            {
                if (!world.IsActive(i)) continue;
                const double speed = world.Velocity(i).Length();
                const double radius = world.Radius(i);
                if (!std::isfinite(speed) || !std::isfinite(radius) || radius <= 0.0)
                {
                    result.limitReached = true;
                    return result;
                }
                maxSpeed = (std::max)(maxSpeed, speed);
                minRadius = (std::min)(minRadius, radius);
            }
            // 2倍の最大速度を、任意の2球間で起こりうる相対速度の上限として扱う
            // 不正な移動状態では未検証のまま1tick全体を進めない
            if (!std::isfinite(maxSpeed) || minRadius <= 0.0)
            {
                result.limitReached = true;
                break;
            }
            const double interval = maxSpeed > 1.0e-8
                ? (std::min)(remaining, minRadius * 0.5 / (2.0 * maxSpeed))
                : remaining;
            if (!(interval > 0.0) || !std::isfinite(interval))
            {
                result.limitReached = true;
                break;
            }
            world.BeginSubstep();
            for (std::size_t i = 0; i < world.Count(); ++i)
                if (world.IsActive(i)) world.Move(i, static_cast<float>(interval));
            // すべての有効ボールを同一時刻まで移動し終えるまで接触判定を行わない
            for (std::size_t i = 0; i < world.Count(); ++i)
                if (world.IsActive(i)) world.ResolveEnvironment(i);
            for (std::size_t i = 0; i < world.Count(); ++i)
            {
                for (std::size_t j = i + 1; j < world.Count(); ++j)
                {
                    if (!world.IsActive(i)) break;
                    if (world.IsActive(j)) world.ResolvePair(i, j);
                }
            }
            remaining -= interval;
            result.advancedFraction += interval;
            ++result.substeps;
            if (!world.ShouldContinue()) break;
        }
        result.limitReached = result.limitReached ||
            (result.substeps == MaxSubsteps && remaining > 1.0e-9);
        return result;
    }
}
