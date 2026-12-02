#pragma once

#include "imgui/imgui.h"
#include <cstdint>
#include <utility>
#include <vector>

struct EnemyInfoLink
{
    ImVec2 start;
    ImVec2 end;
};

struct EnemyInfoPlacement
{
    ImVec2 position;
    EnemyInfoLink link{};
    bool moved = false;
    bool hidden = false;
};

// One frame's placement reservations. This has no Game, camera, or renderer
// dependency; projected body regions and viewport bounds are explicit inputs.
class EnemyInfoLayout final
{
public:
    using BodyRegions = std::vector<std::pair<std::uintptr_t, ImVec4>>;
    /// <summary>
    /// 敵情報の配置に使うビューポート、安全領域の上端、球の表示領域を保持する。
    /// </summary>
    EnemyInfoLayout(ImVec2 position, ImVec2 size, float safeTop, const BodyRegions& bodies,
        const std::vector<ImVec4>& protectedRegions = {})
        : m_ViewportPosition(position), m_ViewportSize(size),
          m_SafeTop(safeTop), m_BodyRegions(bodies), m_ProtectedRegions(protectedRegions) {}

    ImVec2 ClampHoverPosition(const ImVec2& base, float width, float height) const;
    EnemyInfoLink MakeLink(const ImVec2& pos, float width, float height,
        bool upper, const ImVec2& ball, float radius) const;
    EnemyInfoPlacement Resolve(const ImVec2& base, float width, float height,
        bool upper, std::uintptr_t owner, const ImVec2& ball, float radius);

private:
    ImVec4 MakeFrameRect(const ImVec2& pos, float width, float height) const;
    ImVec2 ClampToViewport(const ImVec2& base, float width, float height) const;
    std::vector<ImVec2> BoundaryCandidates(const ImVec2& base, float width, float height) const;
    bool OverlapsProtectedRegion(const ImVec4& frame) const;
    static float PointSegmentDistanceSquared(const ImVec2& point,
        const ImVec2& a, const ImVec2& b);

    ImVec2 m_ViewportPosition;
    ImVec2 m_ViewportSize;
    float m_SafeTop;
    const BodyRegions& m_BodyRegions;
    std::vector<ImVec4> m_ProtectedRegions;
    std::vector<ImVec4> m_OccupiedFrames;
    std::vector<EnemyInfoLink> m_OccupiedLinks;
};
