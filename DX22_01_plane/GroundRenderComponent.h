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
    bool UploadBallShadows(ID3D11DeviceContext* deviceContext);
    bool CreateShadowBuffer(UINT count);

    std::vector<VERTEX_3D> m_Vertices;       // 地面メッシュのローカル頂点
    std::vector<unsigned int> m_Indices;     // 描画に使用する頂点インデックス

    VertexBuffer<VERTEX_3D> m_VertexBuffer;  // 地面頂点を保持するGPU頂点バッファ
    IndexBuffer m_IndexBuffer;               // 地面インデックスを保持するGPUインデックスバッファ
    Shader m_Shader;                         // 地面描画用シェーダー
    Shader m_ShadowShader;
    bool m_ShadowShaderReady = false;
    // The first entry stores the count. The rest store world X/Z,
    // model radius and the inverse squared radius of the shadow.
    std::vector<DirectX::XMFLOAT4> m_BallShadows;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ShadowBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_ShadowView;
    UINT m_ShadowBufferCount = 0;

    Texture m_Texture;                       // ビリヤードクロスのテクスチャ
    std::unique_ptr<Material> m_Material;    // 地面描画に使用するマテリアル
};
