#include "TableFrameCollisionComponent.h"

#include "TableConfig.h"

using namespace DirectX::SimpleMath;

/// <summary>
/// 台枠のローカル座標で衝突線分を生成して保存する。
/// </summary>
void TableFrameCollisionComponent::Awake()
{
    m_Walls = BuildLocalWalls();
}

/// <summary>
/// 台の寸法とポケットの開口幅から、枠や開口部の縁の衝突線分を組み立てる。
/// </summary>
std::vector<Collision::Segment>
TableFrameCollisionComponent::BuildLocalWalls()
{
    std::vector<Collision::Segment> walls;

    const float fieldHalfWidth = TableConfig::GetFieldWidth() * 0.5f;
    const float fieldHalfDepth = TableConfig::GetFieldDepth() * 0.5f;
    const float cornerMouth =
        TableConfig::CORNER_POCKET_MOUTH_HALF_WIDTH;
    const float sideMouth = TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH;
    const float cornerRearWallX = fieldHalfWidth + cornerMouth;
    const float cornerRearWallZ = fieldHalfDepth + cornerMouth;
    const float sideRearWallZ = fieldHalfDepth + sideMouth;
    constexpr float y = 0.0f;

    // クッションの先端。サイドポケットの口はコーナーポケットの口より広い。
    AddWall(
        walls,
        Vector3(-fieldHalfWidth + cornerMouth, y, fieldHalfDepth),
        Vector3(-sideMouth, y, fieldHalfDepth));
    AddWall(
        walls,
        Vector3(sideMouth, y, fieldHalfDepth),
        Vector3(fieldHalfWidth - cornerMouth, y, fieldHalfDepth));
    AddWall(
        walls,
        Vector3(-fieldHalfWidth + cornerMouth, y, -fieldHalfDepth),
        Vector3(-sideMouth, y, -fieldHalfDepth));
    AddWall(
        walls,
        Vector3(sideMouth, y, -fieldHalfDepth),
        Vector3(fieldHalfWidth - cornerMouth, y, -fieldHalfDepth));

    AddWall(
        walls,
        Vector3(-fieldHalfWidth, y, -fieldHalfDepth + cornerMouth),
        Vector3(-fieldHalfWidth, y, fieldHalfDepth - cornerMouth));
    AddWall(
        walls,
        Vector3(fieldHalfWidth, y, -fieldHalfDepth + cornerMouth),
        Vector3(fieldHalfWidth, y, fieldHalfDepth - cornerMouth));

    // 後方のクッションで、すべてのポケット通路のテーブル外側を閉じる。
    // 正しく狙った球は先にポケット判定へ到達し、わずかに外れた球はここで受け止める。
    // これにより、従来の開いたレール形状を通り抜けて台外へ逃げることを防ぐ。
    AddWall(walls,
        Vector3(-cornerRearWallX, y, cornerRearWallZ),
        Vector3(-fieldHalfWidth + cornerMouth, y, cornerRearWallZ));
    AddWall(walls,
        Vector3(-sideMouth, y, sideRearWallZ),
        Vector3(sideMouth, y, sideRearWallZ));
    AddWall(walls,
        Vector3(fieldHalfWidth - cornerMouth, y, cornerRearWallZ),
        Vector3(cornerRearWallX, y, cornerRearWallZ));

    AddWall(walls,
        Vector3(-cornerRearWallX, y, -cornerRearWallZ),
        Vector3(-fieldHalfWidth + cornerMouth, y, -cornerRearWallZ));
    AddWall(walls,
        Vector3(-sideMouth, y, -sideRearWallZ),
        Vector3(sideMouth, y, -sideRearWallZ));
    AddWall(walls,
        Vector3(fieldHalfWidth - cornerMouth, y, -cornerRearWallZ),
        Vector3(cornerRearWallX, y, -cornerRearWallZ));

    AddWall(walls,
        Vector3(-cornerRearWallX, y, -cornerRearWallZ),
        Vector3(-cornerRearWallX, y, -fieldHalfDepth + cornerMouth));
    AddWall(walls,
        Vector3(-cornerRearWallX, y, fieldHalfDepth - cornerMouth),
        Vector3(-cornerRearWallX, y, cornerRearWallZ));
    AddWall(walls,
        Vector3(cornerRearWallX, y, -cornerRearWallZ),
        Vector3(cornerRearWallX, y, -fieldHalfDepth + cornerMouth));
    AddWall(walls,
        Vector3(cornerRearWallX, y, fieldHalfDepth - cornerMouth),
        Vector3(cornerRearWallX, y, cornerRearWallZ));

    return walls;
}

/// <summary>
/// 十分な長さのある線分を壁の当たり判定に追加する。
/// </summary>
void TableFrameCollisionComponent::AddWall(
    std::vector<Collision::Segment>& walls,
    const Vector3& start,
    const Vector3& end)
{
    if ((end - start).LengthSquared() <= 0.0001f)
    {
        return;
    }

    walls.push_back({ start, end });
}
