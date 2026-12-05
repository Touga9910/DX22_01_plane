#pragma once

#include "Collision.h"
#include "Component.h"
#include "TableConfig.h"

#include <vector>

class TableFrameCollisionComponent;
class TableFrameRenderComponent;

/// @brief 同じ所有元の台枠コンポーネントから、ゲーム処理向けの形状と設定寸法を提供する。
/// @details 衝突壁とポケット中心は兄弟コンポーネントが保持し、この型はそれらを借用する。
/// 借用先と所有元は利用中に有効であること。形状の新規生成や兄弟の自動追加は行わない。
/// @note GetWalls()とGetPocketSpheres()は現在の座標変換を適用した新しい値を返す。
/// 寸法getterはTableConfigの未変換の設定値を返し、変換後の外接寸法や球半径を求める関数ではない。
class TableFrame final : public Component
{
public:
    /// @brief 既存の描画・衝突コンポーネントを借用し、所有元を盤面の基準高さへ配置する。
    /// @details 所有元がなければ何もしない。同じ所有元にTableFrameCollisionComponentと
    /// TableFrameRenderComponentのいずれかがなければ、所有元に破棄を要求して配置せず戻る。
    /// 両方があれば、取得できるTransformComponentの位置を(0, FIELD_HEIGHT, 0)へ書き換える。
    /// @note 既存の回転・拡縮率は維持する。通常は両兄弟コンポーネントを先に追加し、
    /// それぞれの初期化を済ませておく。ここではローカル形状を再生成しない。
    void Awake() override;

    /// @brief 借用したローカル壁の両端点へ、現在のワールド変換行列を適用する。
    /// @return ワールド座標の線分を所有する新しいvector。衝突コンポーネントが未取得なら空。
    /// @details 現在保持されるローカル壁を読み、TransformComponentの拡縮・回転・平行移動を反映する。
    /// TransformComponentを取得できない場合は単位行列を使い、ローカル座標のまま返す。
    /// @note 呼び出すたびに結果vectorを作り、非空の壁一覧には格納容量を確保する。無割当の関数ではない。
    /// 戻り値は内部vectorの借用ではなく、書き換えても元の壁や後の取得結果へは反映しない。
    /// 借用先・所有元の有効フラグや破棄要求、座標・行列の有限性は検査しない。
    std::vector<Collision::Segment> GetWalls() const;
    /// @brief 描画コンポーネントのポケット中心をワールド座標へ変換し、球の一覧を作る。
    /// @return 球の値を所有する新しいvector。描画コンポーネントが未取得なら空。
    /// @details 中心には現在のワールド変換行列を適用し、半径には設定値POCKET_RADIUSと
    /// 所有元のscale.x・scale.y・scale.zの符号付き最大値を掛ける。
    /// TransformComponentを取得できなければ、単位行列と拡縮率(1, 1, 1)を使う。
    /// @note スケールの絶対値や非負性・有限性の補正は行わず、負の半径も生じ得る。
    /// 呼び出すたびに結果vectorを作り、非空の中心一覧には格納容量を確保する。
    /// 戻り値は借用ではなく、この関数で実際のPocketやコライダーを生成・更新することもない。
    /// 借用先・所有元の有効フラグや破棄要求、座標・行列の有限性は検査しない。
    std::vector<Collision::Sphere> GetPocketSpheres() const;

    /// @brief 設定上の台の外幅を取得する。
    /// @return TABLE_OUTER_WIDTHの値（ワールド距離単位）。所有元の拡縮・回転は反映しない。
    float GetOuterWidth() const { return TableConfig::TABLE_OUTER_WIDTH; }
    /// @brief 設定上の台の外奥行きを取得する。
    /// @return TABLE_OUTER_DEPTHの値（ワールド距離単位）。所有元の拡縮・回転は反映しない。
    float GetOuterDepth() const { return TableConfig::TABLE_OUTER_DEPTH; }
    /// @brief 設定上の外幅から左右の枠幅を引いた盤面幅を取得する。
    /// @return TableConfig::GetFieldWidth()の値（ワールド距離単位）。所有元の拡縮・回転は反映しない。
    float GetFieldWidth() const { return TableConfig::GetFieldWidth(); }
    /// @brief 設定上の外奥行きから前後の枠幅を引いた盤面奥行きを取得する。
    /// @return TableConfig::GetFieldDepth()の値（ワールド距離単位）。所有元の拡縮・回転は反映しない。
    float GetFieldDepth() const { return TableConfig::GetFieldDepth(); }
    /// @brief 設定上の盤面基準高さを取得する。
    /// @return FIELD_HEIGHTの値（ワールド距離単位）。現在の所有元の位置や変換後形状からは計算しない。
    float GetFieldHeight() const { return TableConfig::FIELD_HEIGHT; }
    /// @brief 設定上の枠幅を取得する。
    /// @return RAIL_WIDTHの値（ワールド距離単位）。所有元の拡縮・回転は反映しない。
    float GetRailWidth() const { return TableConfig::RAIL_WIDTH; }
    /// @brief 設定上のポケット半径を取得する。
    /// @return POCKET_RADIUSの値（ワールド距離単位）。GetPocketSpheres()と異なり拡縮率を掛けない。
    float GetPocketRadius() const { return TableConfig::POCKET_RADIUS; }

private:
    TableFrameCollisionComponent* m_CollisionComponent = nullptr;
    TableFrameRenderComponent* m_RenderComponent = nullptr;
};
