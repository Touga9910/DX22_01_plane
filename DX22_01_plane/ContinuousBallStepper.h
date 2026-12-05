#pragma once

#include "BallPhysicsRules.h"
#include "SynchronizedBallStepper.h"
#include <vector>

/// @brief 最初の接触時刻まで全有効球を同期移動する、連続衝突判定のステッパー。
/// @details 1回の Step() は1tick分の進行を試みる。時刻は従来の1/60秒の物理tickを1.0とした割合で表す。
/// 接触解決で変わった位置・速度を次の探索へ反映し、移動・接触の具体的な効果はAdapterへ委ねる。
/// @note 球が保持する接触継続状態と、接触時刻の探索反復回数は別の概念として扱う。
/// 摩擦やtick開始時の停止判定を実行する処理は、この名前空間には含まれない。
namespace ContinuousBallStepper
{
    /// @brief 1tick内の探索反復回数、進めた時間割合、処理限界の有無を表す結果型。
    /// @details substeps は初期時刻の処理を除く探索ループの実行回数で、時刻が進まない反復も数える。
    /// advancedFraction は進めたtick割合で、1.0が1tickに相当する。
    /// limitReached は検出した不正状態、または未処理時間を残した反復上限を表す。
    /// @note 空のワールドやAdapterの途中終了要求では、進行が1tick未満でも limitReached はfalseになり得る。
    /// 完了の判断では advancedFraction と呼び出し側の終了条件も確認する。
    using Result = SynchronizedBallStepper::Result;
    inline constexpr int MaxIterations = 256; ///< 1tick内で行う接触時刻探索・同期移動の反復上限。初期時刻の接触解決は回数に含めない。

    /// @brief 球の位置・速度・半径・質量が、このステッパーの検査条件を満たすかを返す。
    /// @param[in] body 検査する物理状態。
    /// @retval true 位置と速度の全成分が有限で、半径と質量も有限かつ正。
    /// @retval false 検査対象の値が上記の条件を満たさない。
    /// @note その他の状態やワールドとの整合性までは検査せず、bodyも変更しない。
    inline bool Valid(const BallPhysicsRules::Body& body)
    {
        return BallCcdGeometry::Finite(body.position) && BallCcdGeometry::Finite(body.velocity) &&
            std::isfinite(body.status.radius) && body.status.radius > 0 &&
            std::isfinite(body.status.mass) && body.status.mass > 0;
    }

    /// @brief 現在時刻の環境接触を先に呼び出し、その後で有効な球同士の接触を処理する。
    /// @tparam Adapter 件数・有効状態の照会と、環境・球同士の接触処理を提供する型。
    /// @param[in,out] world 接触処理によって位置・速度・有効状態などが変わるワールド。
    /// @details Adapterには Count()、IsActive(i)、ResolveEnvironment(i)、ResolvePair(i,j) が必要。
    /// 有効な各球への環境処理を終えてから、添字順の組合せ i < j を処理する。
    /// @pre 各照会とコールバックを通して、走査対象の添字を有効に保つこと。
    /// @note 環境処理で無効になった球は、続く球同士の処理から除外する。
    /// ポケットと壁の処理順やダメージなどの具体的な効果は、Adapter側の実装に従う。
    template<class Adapter>
    void ResolveContacts(Adapter& world)
    {
        // 同一時刻では環境処理を終えてから球同士の処理へ進む。
        for (std::size_t i = 0; i < world.Count(); ++i)
            if (world.IsActive(i)) world.ResolveEnvironment(i);
        for (std::size_t i = 0; i < world.Count(); ++i)
            for (std::size_t j = i + 1; j < world.Count(); ++j)
            {
                if (!world.IsActive(i)) break;
                if (world.IsActive(j)) world.ResolvePair(i, j);
            }
    }

    /// @brief 1tick内の最初の接触時刻を繰り返し探索し、ワールドを同期移動させる。
    /// @tparam Adapter 物理状態と環境の照会、移動・接触処理、継続判定を提供する型。
    /// @param[in,out] world 移動と接触処理の結果を直接反映するワールド。
    /// @return 探索反復回数、実際に進めたtick割合、処理限界の有無を格納した Result。
    /// @details Adapterには Count()、IsActive(i)、PhysicsBody(i)、Walls()、PocketSpheres()、
    /// BeginSubstep()、Move(i,dt)、ResolveEnvironment(i)、ResolvePair(i,j)、ShouldContinue() が必要。
    /// PhysicsBody(i) はコピー可能な球の物理状態、環境の照会は壁線分とポケット球の範囲を返す。
    /// Move(i,dt) のdtは秒ではなくtick割合であり、BeginSubstep() は接触処理の準備に使う。
    /// @pre 各照会とコールバックを通して、走査対象の添字と物理状態へのアクセスを有効に保つこと。
    /// @details 球が0個なら初期値の結果を返す。最初に有効球の位置・速度の有限性、有限かつ正の半径・質量、
    /// 壁端点の有限性、ポケット中心の有限性と有限かつ0以上の半径を検査する。
    /// 以降の探索反復でも有効球の物理状態を検査し、不正値を検出すると limitReached をtrueにして終了する。
    /// 初期時刻の重なりを先に処理し、その後は最短時刻まで全有効球を動かして接触を解決する。
    /// @note 探索ループは最大 MaxIterations 回（256回）。初期時刻の接触処理は substeps に含めない。
    /// 反復上限で1.0e-9を超える未処理時間が残っても、未検証区間を強制移動せず limitReached で通知する。
    /// すでにAdapterへ適用した移動・接触結果は巻き戻さない。
    /// @note ShouldContinue() が初期接触処理後、または探索反復後にfalseを返すと、その時点で結果を返す。
    /// この途中終了では limitReached をtrueにしないため、falseだけで1tick完了と判断しない。
    template<class Adapter>
    Result Step(Adapter& world)
    {
        Result result;
        if (world.Count() == 0) return result;
        for (std::size_t i = 0; i < world.Count(); ++i)
            if (world.IsActive(i) && !Valid(world.PhysicsBody(i))) { result.limitReached = true; return result; }
        for (const auto& wall : world.Walls())
            if (!BallCcdGeometry::Finite(wall.start) || !BallCcdGeometry::Finite(wall.end))
            {
                result.limitReached = true; return result;
            }
        for (const auto& pocket : world.PocketSpheres())
            if (!BallCcdGeometry::Finite(pocket.center) || !std::isfinite(pocket.radius) || pocket.radius < 0)
            {
                result.limitReached = true; return result;
            }
        // 開始時点の重なりを、時間を進めずに接触処理へ渡す。
        // ポケットの初期重なりも処理する。具体的な効果はAdapter側で決める。
        world.BeginSubstep();
        ResolveContacts(world);
        if (!world.ShouldContinue()) return result;

        double remaining = 1.0;
        std::vector<BallPhysicsRules::Body> bodies;
        std::vector<bool> active;
        while (remaining > 1.0e-9 && result.substeps < MaxIterations)
        {
            // TOI反復間で各Bodyの接触管理vectorの容量を再利用
            bodies.resize(world.Count());
            active.resize(world.Count());
            for (std::size_t i = 0; i < world.Count(); ++i)
            {
                bodies[i] = world.PhysicsBody(i);
                active[i] = world.IsActive(i);
                const auto& b = bodies[i];
                if (active[i] && !Valid(b))
                {
                    result.limitReached = true;
                    return result;
                }
            }
            double earliest = remaining;
            for (std::size_t i = 0; i < bodies.size(); ++i)
            {
                if (!active[i]) continue;
                const auto& a = bodies[i];
                if (!a.boss) for (const auto& pocket : world.PocketSpheres())
                    earliest = (std::min)(earliest, BallCcdGeometry::PocketTime(a.position, a.velocity,
                        a.status.radius, pocket, remaining));
                if (a.boss) for (const auto& wall : BallPhysicsRules::BossWalls())
                    earliest = (std::min)(earliest, BallCcdGeometry::WallTime(a.position, a.velocity,
                        a.status.radius, wall, remaining));
                for (const auto& wall : world.Walls())
                    earliest = (std::min)(earliest, BallCcdGeometry::WallTime(a.position, a.velocity,
                        a.status.radius, wall, remaining));
                for (std::size_t j = i + 1; j < bodies.size(); ++j)
                {
                    if (!active[j]) continue;
                    const auto& b = bodies[j];
                    if (BallPhysicsRules::IgnoresPiercedPair(a, b)) continue;
                    earliest = (std::min)(earliest, BallCcdGeometry::SphereTime(a.position - b.position,
                        a.velocity - b.velocity, static_cast<double>(a.status.radius) + b.status.radius, remaining));
                }
            }
            world.BeginSubstep();
            for (std::size_t i = 0; i < world.Count(); ++i)
                if (world.IsActive(i)) world.Move(i, static_cast<float>(earliest));
            ResolveContacts(world);
            remaining -= earliest;
            result.advancedFraction += earliest;
            ++result.substeps;
            if (!world.ShouldContinue()) return result;
        }
        // 接触群が反復上限まで収束しない場合、未検証区間を強制移動して形状をすり抜けさせない
        // 未処理時間が残ったことをlimitReachedで通知し、実行時計測や予測の未完了判定に利用
        result.limitReached = remaining > 1.0e-9;
        return result;
    }
}
