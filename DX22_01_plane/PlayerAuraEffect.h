#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

struct ImVec2;

// 表示専用の状態。物理、球のモデル、ショットのルールから独立している.
class PlayerAuraEffect final
{
public:
    struct Position { float x=0, y=0, z=0; };
    using Color = std::array<float,3>;
    using Project = bool (*)(const Position&, ImVec2&);

    /// <summary>
    /// オーラを無効にしてアニメーションの位相を初期化する。
    /// </summary>
    void Reset() { m_Active=false; m_Phase=0; }
    /// <summary>
    /// オーラが有効かを返す。
    /// </summary>
    bool IsActive() const { return m_Active; }
    /// <summary>
    /// オーラが追従している現在の位置を返す。
    /// </summary>
    Position FollowPosition() const { return m_Follow; }
    /// <summary>
    /// オーラのアニメーション位相を返す。
    /// </summary>
    float Phase() const { return m_Phase; }

    /// <summary>
    /// 対象球の識別子、位置、半径、色と経過時間を使ってオーラを更新する。
    /// </summary>
    void Update(Position target, float radius, Color color,
        std::uintptr_t identity, float deltaSeconds)
    {
        if (!std::isfinite(target.x) || !std::isfinite(target.y) ||
            !std::isfinite(target.z) || !std::isfinite(radius) || radius<=0)
        {
            Reset();
            return;
        }
        const float dt=std::isfinite(deltaSeconds) ? std::clamp(deltaSeconds,0.0f,0.1f) : 0;
        Position delta{target.x-m_Follow.x,target.y-m_Follow.y,target.z-m_Follow.z};
        const float distance=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
        if (!m_Active || identity!=m_Identity || color!=m_Color || distance>radius*8)
        {
            m_Follow=target;
            m_Phase=0;
        }
        else if (dt>0)
        {
            const float blend=1-std::exp(-14.0f*dt);
            m_Follow.x+=delta.x*blend;
            m_Follow.y+=delta.y*blend;
            m_Follow.z+=delta.z*blend;
            // 高速ショット中や壁への衝突時も、光が球から離れないようにする.
            const float lag=distance*(1-blend);
            const float maxLag=radius*0.8f;
            if (lag>maxLag)
            {
                const float scale=maxLag/distance;
                m_Follow={target.x-delta.x*scale,target.y-delta.y*scale,target.z-delta.z*scale};
            }
        }
        m_Color=color;
        m_Identity=identity;
        m_Active=true;
        m_Phase=std::fmod(m_Phase+dt*1.8f,6.283185307f);
    }

    // 追従更新がこのフレームの固定物理ティックより前に行われていても、.
    // 主となる光輪は現在の描画位置を使う.
    void Draw(Position current, float projectedRadius, Project project) const;

private:
    bool m_Active=false;
    Position m_Follow{};
    Color m_Color{0.25f,0.63f,1.0f};
    std::uintptr_t m_Identity=0;
    float m_Phase=0;
};
