#pragma once

#include "Component.h"
#include "IndexBuffer.h"
#include "Material.h"
#include "Shader.h"
#include "Texture.h"
#include "VertexBuffer.h"

#include <memory>
#include <vector>

// ポケット入口を切り欠いた正規化クロスメッシュとGPUリソースを所有
// TransformComponentのワールド行列を使用してフィールドへ描画
class GroundRenderComponent final : public Component
{
public:
    // 確保と初期化を同じ翻訳単位で行い、戦闘盤面では落ち影も有効にする。
    static void AttachTo(GameObject& owner, bool enableBallShadows = false);

    // クロスの頂点・インデックス、シェーダー、テクスチャ、マテリアルを生成
    void Awake() override;

    // カメラとTransformが有効な場合に、保持しているGPUリソースを使って地面を描画
    void Draw() override;

    // 生成済みのローカル頂点一覧を返す
    /// <summary>
    /// 描画に使用するローカル座標の頂点一覧を返す。
    /// </summary>
    const std::vector<VERTEX_3D>& GetLocalVertices() const
    {
        return m_Vertices;
    }

private:
    std::vector<VERTEX_3D> m_Vertices;       // 地面メッシュのローカル頂点
    std::vector<unsigned int> m_Indices;     // 描画に使用する頂点インデックス

    VertexBuffer<VERTEX_3D> m_VertexBuffer;  // 地面頂点を保持するGPU頂点バッファ
    IndexBuffer m_IndexBuffer;               // 地面インデックスを保持するGPUインデックスバッファ
    Shader m_Shader;                         // 地面描画用シェーダー
    Texture m_Texture;                       // ビリヤードクロスのテクスチャ
    std::unique_ptr<Material> m_Material;    // 地面描画に使用するマテリアル
};
