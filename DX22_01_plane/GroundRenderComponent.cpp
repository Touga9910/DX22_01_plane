#include "GroundRenderComponent.h"

#include "BallRenderComponent.h"
#include "BreakBall.h"
#include "Camera.h"
#include "EnemyBall.h"
#include "GameObject.h"
#include "GameRuntime.h"
#include "GameWorld.h"
#include "PlayerBall.h"
#include "PierceMinion.h"
#include "Renderer.h"
#include "TableVisualMesh.h"
#include "TableVisualPlacement.h"
#include "TransformComponent.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

using namespace DirectX::SimpleMath;

namespace
{
    constexpr UINT kShadowResourceSlot = 1;
    constexpr float kShadowRadiusScale = 1.65f;

    // Battle arenas own these resources alongside the felt renderer.
    class FeltBallShadows final : public Component
    {
    public:
        void Awake() override;
        bool Bind(ID3D11DeviceContext* deviceContext);

    private:
        bool Upload(ID3D11DeviceContext* deviceContext);
        bool CreateBuffer(UINT count);

        Shader m_Shader;
        bool m_ShaderReady = false;
        // Header: ball count, cushion count, cushion falloff width.
        // Then ball footprints and the endpoints of the six cushion noses.
        std::vector<DirectX::XMFLOAT4> m_ShadowData;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_ShadowBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_ShadowView;
        UINT m_ShadowBufferCount = 0;
    };
}

void GroundRenderComponent::AttachTo(GameObject& owner, bool enableBallShadows)
{
    owner.AddComponent<GroundRenderComponent>();
    if (enableBallShadows)
    {
        owner.AddComponent<FeltBallShadows>();
    }
}

/// <summary>
/// フェルト面のメッシュをローカル座標に変換し、盤面を描画するリソースを用意する。
/// </summary>
void GroundRenderComponent::Awake()
{
    // Ground keeps its existing field-size transform. Normalize the render-only
    // cut-out mesh here so neither the field bounds nor gameplay coordinates move.
    const auto felt = TableVisualMesh::BuildFelt();
    m_Vertices.clear();
    m_Vertices.reserve(felt.size());
    for (const auto& source : felt)
    {
        VERTEX_3D vertex{};
        const float x = source.position.x / TableConfig::GetFieldWidth();
        const float z = source.position.z / TableConfig::GetFieldDepth();
        vertex.position = Vector3(x, 0.0f, z);
        vertex.uv = Vector2(x + 0.5f, 0.5f - z);
        vertex.color = Color(1.0f, 1.0f, 1.0f, 1.0f);
        vertex.normal = Vector3::UnitY;
        m_Vertices.push_back(vertex);
    }

    m_VertexBuffer.Create(m_Vertices);

    m_Indices.resize(m_Vertices.size());
    for (std::size_t index = 0; index < m_Indices.size(); ++index)
    {
        m_Indices[index] = static_cast<unsigned int>(index);
    }
    m_IndexBuffer.Create(m_Indices);

    m_Shader.Create("shader/litTextureVS.hlsl", "shader/litTexturePS.hlsl");

    const bool textureLoaded =
        m_Texture.Load("assets/texture/billiard_felt.png");
    assert(textureLoaded);

    m_Material = std::make_unique<Material>();
    MATERIAL material{};
    // Dark billiard green (#176C4B). Applying it as a material tint keeps the
    // existing felt texture and its weave while leaving balls and rails alone.
    material.Diffuse = Color(
        23.0f / 255.0f,
        108.0f / 255.0f,
        75.0f / 255.0f,
        1.0f);
    material.TextureEnable = true;
    m_Material->Create(material);
}

/// <summary>
/// カメラとワールド変換を設定し、フェルト面を描画する。
/// </summary>
void GroundRenderComponent::Draw()
{
    Camera* camera = &GameRuntime::MainCamera();
    TransformComponent* transform = GetTransform();
    if (camera == nullptr || transform == nullptr || m_Material == nullptr)
    {
        return;
    }

    camera->SetCamera();

    Matrix worldMatrix = TableVisualPlacement::World(transform->GetWorldMatrix());
    Renderer::SetWorldMatrix(&worldMatrix);

    ID3D11DeviceContext* deviceContext = Renderer::GetDeviceContext();
    deviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    auto* shadows = GetGameObject()->GetComponent<FeltBallShadows>();
    const bool drawBallShadows = shadows != nullptr && shadows->Bind(deviceContext);
    if (!drawBallShadows)
    {
        m_Shader.SetGPU();
    }

    m_VertexBuffer.SetGPU();
    m_IndexBuffer.SetGPU();
    m_Texture.SetGPU();
    m_Material->SetGPU();

    deviceContext->DrawIndexed(
        static_cast<UINT>(m_Indices.size()),
        0,
        0);

    if (drawBallShadows)
    {
        ID3D11ShaderResourceView* emptyView = nullptr;
        deviceContext->PSSetShaderResources(kShadowResourceSlot, 1, &emptyView);
    }
}

void FeltBallShadows::Awake()
{
    m_ShaderReady = m_Shader.CreateChecked("shader/feltVS.hlsl", "shader/feltPS.hlsl");
}

bool FeltBallShadows::Bind(ID3D11DeviceContext* deviceContext)
{
    if (!m_ShaderReady || !Upload(deviceContext))
    {
        return false;
    }

    m_Shader.SetGPU();
    deviceContext->PSSetShaderResources(
        kShadowResourceSlot, 1, m_ShadowView.GetAddressOf());
    return true;
}

/// <summary>
/// 描画中の自球と敵球から、フェルトに投影する影の位置と半径を集める。
/// </summary>
bool FeltBallShadows::Upload(ID3D11DeviceContext* deviceContext)
{
    m_ShadowData.clear();
    m_ShadowData.emplace_back();
    GameRuntime::World().ForEachComponent<BallRenderComponent>(
        [this](const BallRenderComponent* render)
        {
            const GameObject* owner = render->GetGameObject();
            if (owner == nullptr || !owner->IsActive() || owner->IsDestroyRequested() ||
                !render->IsEnabled() || !render->IsModelReady())
            {
                return;
            }

            const auto* player = owner->GetComponent<PlayerBall>();
            const auto* enemy = owner->GetComponent<EnemyBall>();
            const auto* breakBall = owner->GetComponent<BreakBall>();
            const auto* minion = owner->GetComponent<PierceMinion>();
            const bool visible = player != nullptr
                ? player->IsEnabled() && player->IsBallVisible()
                : enemy != nullptr ? enemy->IsEnabled() && enemy->IsBallVisible()
                : breakBall != nullptr ? breakBall->IsEnabled() && breakBall->GetBall() != nullptr &&
                    !breakBall->IsPocketed() && !breakBall->IsUsed()
                : minion != nullptr && minion->IsEnabled() && minion->GetBall() != nullptr;
            if (!visible)
            {
                return;
            }

            const TransformComponent* transform = render->GetTransform();
            if (transform == nullptr) return;
            const Vector3 scale = transform->GetScale();
            const float modelRadius = render->GetModelBaseRadius() *
                (std::max)({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
            if (modelRadius <= 0.0f)
            {
                return;
            }

            const Vector3 position = transform->GetPosition();
            if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
                !std::isfinite(position.z) || position.y < -100.0f) return;
            const float shadowRadius = modelRadius * kShadowRadiusScale;
            m_ShadowData.emplace_back(
                position.x, position.z, modelRadius,
                1.0f / (shadowRadius * shadowRadius));
        });

    static const auto cushions = TableVisualMesh::CushionSpans();
    const float ballCount = static_cast<float>(m_ShadowData.size() - 1);
    m_ShadowData.front() = DirectX::XMFLOAT4(
        ballCount, static_cast<float>(cushions.size()),
        3.0f * TableVisualMesh::CushionShoulderHeight, 0.0f);
    for (const auto& cushion : cushions)
    {
        const auto start = cushion.NoseStart();
        const auto end = cushion.NoseEnd();
        m_ShadowData.emplace_back(start.x, start.z, end.x, end.z);
    }

    const UINT count = static_cast<UINT>(m_ShadowData.size());
    if (m_ShadowBufferCount != count && !CreateBuffer(count))
    {
        return false;
    }

    deviceContext->UpdateSubresource(
        m_ShadowBuffer.Get(), 0, nullptr, m_ShadowData.data(), 0, 0);
    return true;
}

/// <summary>
/// 影を描く球の数が変わったとき、球ごとのデータを渡すバッファを作り直す。
/// </summary>
bool FeltBallShadows::CreateBuffer(UINT count)
{
    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = count * static_cast<UINT>(sizeof(DirectX::XMFLOAT4));
    bufferDesc.Usage = D3D11_USAGE_DEFAULT;
    bufferDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    ID3D11Device* device = Renderer::GetDevice();
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    if (FAILED(device->CreateBuffer(&bufferDesc, nullptr, buffer.GetAddressOf())))
    {
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
    viewDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    viewDesc.Buffer.NumElements = count;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateShaderResourceView(buffer.Get(), &viewDesc, view.GetAddressOf())))
    {
        return false;
    }

    m_ShadowBuffer = std::move(buffer);
    m_ShadowView = std::move(view);
    m_ShadowBufferCount = count;
    return true;
}
