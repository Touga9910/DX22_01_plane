#pragma once

#include "Collision.h"
#include <algorithm>
#include <cmath>
#include <limits>

/// @brief 球の連続衝突判定に使う接触時刻とXZ平面上の幾何を計算する。
/// @details 時刻は秒ではなく、従来の1/60秒の物理tickを1.0とした割合で表す。
/// 位置・半径はゲーム内の距離単位、速度は1tickあたりの同じ距離単位を使う。
/// Vector3 は DirectX::SimpleMath::Vector3 をこの名前空間へ導入したもの。
/// @note 各関数はワールドや入力オブジェクトを変更しない。ClosestXZ() の出力引数だけは書き込み先になる。
/// 幾何計算の関数は不正な入力を一括検証するものではなく、不正値に対して常に NoHit を返す保証はない。
namespace BallCcdGeometry
{
    using DirectX::SimpleMath::Vector3;
    inline constexpr float ContactSlop = 0.0001f;      ///< 接触判定の丸め誤差を吸収する距離の許容幅（ゲーム内距離単位）。
    inline constexpr float ReleaseSlop = 0.001f;       ///< 接触継続状態の解除判定に使う距離の余白（ゲーム内距離単位）。
    inline constexpr float ApproachEpsilon = 0.00001f; ///< 接近とみなす速度の微小しきい値（ゲーム内距離単位/tick）。
    inline constexpr double NoHit = (std::numeric_limits<double>::infinity)(); ///< 接触候補がないことを示す正の無限大。有限の接触時刻より後として比較できる。

    /// @brief ベクトルの3成分がすべて有限値かを判定する。
    /// @param[in] v 検査するベクトル。
    /// @retval true x、y、zのすべてが有限値。
    /// @retval false 少なくとも1成分がNaNまたは無限大。
    inline bool Finite(const Vector3& v)
    {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }
    /// @brief 3成分の内積をdouble精度で計算する。
    /// @param[in] a 内積の一方のベクトル。
    /// @param[in] b 内積の他方のベクトル。
    /// @return 各成分をdouble精度で乗算・加算した内積。
    /// @note 入力の有限性は検査しない。
    inline double Dot(const Vector3& a, const Vector3& b)
    {
        return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y + static_cast<double>(a.z) * b.z;
    }

    /// @brief 相対運動から、判定球面へ最初に接触する時刻を求める。
    /// @param[in] offset 判定球面の中心から移動点までの相対位置。3成分すべてを使う。
    /// @param[in] velocity 移動点の相対速度（ゲーム内距離単位/tick）。
    /// @param[in] radius 判定球面の半径。2球の判定では呼び出し側で半径の和を渡す。
    /// @param[in] remaining 探索する残り時間（tick割合）。
    /// @param[in] trigger 初期接触範囲内なら、移動方向によらず時刻0の接触として扱うか。
    /// @return 残り時間内の最初の接触時刻（tick割合）、または NoHit。
    /// @retval 0 許容幅内にあり、trigger がtrue、深い食い込み、十分な接近運動のいずれかに該当する場合。
    /// @retval NoHit 初期接触の即時判定に該当せず、有効な接近・移動・時間内の接触解が得られない場合。
    /// @pre 入力成分は有限で、radius と remaining は0以上であること。
    /// @details 初期距離が radius + ContactSlop 以下なら、trigger がtrue、
    /// 距離が max(0, radius - ContactSlop) より小さい、または相対位置と速度の内積が
    /// -ApproachEpsilon * radius 未満の場合に0を返す。それ以外の初期接触は NoHit とし、
    /// 離反・接線移動による時刻0の接触の繰り返しを避ける。
    /// @note この関数自身はY成分を除外しない。XZ平面だけの判定では呼び出し側でY成分を0にする。
    inline double SphereTime(const Vector3& offset, const Vector3& velocity, double radius,
        double remaining, bool trigger = false)
    {
        const double lengthSq = Dot(offset, offset);
        const double speedSq = Dot(velocity, velocity);
        const double approach = Dot(offset, velocity);
        const double c = lengthSq - radius * radius;
        const double outer = radius + ContactSlop;
        const double inner = (std::max)(0.0, radius - ContactSlop);
        if (lengthSq <= outer * outer)
        {
            if (trigger || lengthSq < inner * inner || approach < -ApproachEpsilon * radius) return 0.0;
            return NoHit; // 接触中でも離反・接線移動ならt=0衝突を繰り返さない
        }
        if (speedSq <= 1.0e-20 || approach >= 0.0) return NoHit;
        const double discriminant = approach * approach - speedSq * c;
        if (discriminant < 0.0) return NoHit;
        // 二次方程式の減算による桁落ちを避ける形で最初の接触時刻を計算
        const double time = c / (-approach + std::sqrt(discriminant));
        return time >= 0.0 && time <= remaining ? time : NoHit;
    }

    /// @brief XZ平面で対象点に最も近い線分上の座標を求める。
    /// @param[in] point 最近点を求める対象点。戻り値のY成分にもこの点のYを使う。
    /// @param[in] segment XZ平面へ投影して使う線分。
    /// @param[out] projection nullptr でなければ、始点を0・終点を1とした制限前の投影係数tを書き込む。
    /// @return tを[0,1]へ制限して求めたXZ座標と、point.yを組み合わせた最近点。
    /// @pre 入力の位置成分が有限で、projection が nullptr でない場合は書き込み可能であること。
    /// @note projection に書くtは[0,1]へ制限しないため、負値や1を超える値も返る。
    /// XZ方向の長さの二乗が1.0e-20以下ならtを0とし、始点のXZ座標を使う。
    inline Vector3 ClosestXZ(const Vector3& point, const Collision::Segment& segment, float* projection = nullptr)
    {
        Vector3 direction = segment.end - segment.start;
        direction.y = 0;
        Vector3 offset = point - segment.start;
        offset.y = 0;
        const double denominator = Dot(direction, direction);
        const float t = denominator > 1.0e-20 ? static_cast<float>(Dot(offset, direction) / denominator) : 0.0f;
        if (projection) *projection = t;
        Vector3 closest = segment.start + direction * std::clamp(t, 0.0f, 1.0f);
        closest.y = point.y;
        return closest;
    }

    /// @brief 壁線分のXZ方向から、内側を向く単位法線を求める。
    /// @param[in] wall 法線の基準とする壁線分。Y成分は方向計算に使わない。
    /// @param[in] interior 法線を向けたい側を示す点。
    /// @return 通常はinterior側を向く、Y成分が0の単位法線。短すぎる線分では UnitX。
    /// @pre 入力の位置成分が有限であること。
    /// @note XZ方向の長さの二乗が1.0e-12以下なら、内側の向きにかかわらず UnitX を返す。
    /// interior が壁の支持直線上にある場合は、方向から最初に作った法線を反転せず使う。
    inline Vector3 InwardNormal(const Collision::Segment& wall, const Vector3& interior)
    {
        Vector3 direction = wall.end - wall.start;
        direction.y = 0;
        if (direction.LengthSquared() <= 1.0e-12f) return Vector3::UnitX;
        direction.Normalize();
        Vector3 normal(-direction.z, 0, direction.x);
        if ((interior - wall.start).Dot(normal) < 0) normal = -normal;
        return normal;
    }

    /// @brief 移動する球が壁の側面または端点へ最初に接触する時刻を求める。
    /// @param[in] position 球の中心位置（ゲーム内距離単位）。
    /// @param[in] velocity 球の速度（ゲーム内距離単位/tick）。計算ではY成分を0にする。
    /// @param[in] radius 球の半径（ゲーム内距離単位）。
    /// @param[in] wall XZ平面上の接触候補とする壁線分。
    /// @param[in] remaining 探索する残り時間（tick割合）。
    /// @return 側面と両端点の候補のうち、残り時間内の最初の接触時刻（tick割合）、または NoHit。
    /// @retval 0 すでに許容幅を超えて食い込んでいる、または許容幅内で十分に接近している場合。
    /// @retval NoHit 探索時間内に有効な接触候補がない場合。
    /// @pre 入力成分は有限で、radius と remaining は0以上であること。
    /// @note XZ方向の長さが1.0e-12以下の線分では、側面計算を行わず端点の候補だけを使う。
    /// 始点と終点が一致する場合は、1個の端点との接触に相当する。入力の位置・速度・壁は変更しない。
    inline double WallTime(const Vector3& position, Vector3 velocity, float radius,
        const Collision::Segment& wall, double remaining)
    {
        velocity.y = 0;
        const Vector3 closest = ClosestXZ(position, wall);
        const Vector3 offset = position - closest;
        const double distance = std::sqrt(Dot(offset, offset));
        if (distance < radius - ContactSlop) return 0;
        if (distance <= radius + ContactSlop && Dot(offset, velocity) < -ApproachEpsilon * radius) return 0;

        Vector3 first = position - wall.start, second = position - wall.end;
        first.y = second.y = 0;
        double earliest = (std::min)(SphereTime(first, velocity, radius, remaining),
            SphereTime(second, velocity, radius, remaining));
        Vector3 direction = wall.end - wall.start;
        direction.y = 0;
        const double length = std::sqrt(Dot(direction, direction));
        if (length <= 1.0e-12) return earliest; // 長さ0の線分は端点1個として判定
        direction /= static_cast<float>(length);
        const Vector3 normal(-direction.z, 0, direction.x);
        const double distanceToLine = Dot(first, normal);
        const double normalSpeed = Dot(velocity, normal);
        if (std::abs(normalSpeed) <= 1.0e-12) return earliest;
        for (const double side : { -1.0, 1.0 })
        {
            if (normalSpeed * side >= -ApproachEpsilon) continue;
            const double time = (side * radius - distanceToLine) / normalSpeed;
            if (time < 0 || time > remaining) continue;
            const double along = Dot(first, direction) + Dot(velocity, direction) * time;
            if (along >= 0 && along <= length) earliest = (std::min)(earliest, time);
        }
        return earliest;
    }

    /// @brief XZ平面で、移動する球がポケットの判定範囲へ接触する時刻を求める。
    /// @param[in] position 球の中心位置（ゲーム内距離単位）。
    /// @param[in] velocity 球の速度（ゲーム内距離単位/tick）。
    /// @param[in] radius 球の半径（ゲーム内距離単位）。
    /// @param[in] pocket 判定するポケットの中心と半径。
    /// @param[in] remaining 探索する残り時間（tick割合）。
    /// @return 残り時間内の最初の接触時刻（tick割合）、または NoHit。
    /// @retval 0 初期位置が許容幅込みの判定範囲内にある場合。静止中や離反中でも該当する。
    /// @retval NoHit 探索時間内に有効な接触候補がない場合。
    /// @pre 入力成分は有限で、球とポケットの半径および remaining は0以上であること。
    /// @details 球半径とポケット半径の和で判定し、相対位置と速度のY成分を0にして
    /// SphereTime() のトリガー判定を使う。入力オブジェクトは変更しない。
    inline double PocketTime(Vector3 position, Vector3 velocity, float radius,
        const Collision::Sphere& pocket, double remaining)
    {
        position -= pocket.center;
        position.y = velocity.y = 0;
        return SphereTime(position, velocity, static_cast<double>(radius) + pocket.radius, remaining, true);
    }
}
