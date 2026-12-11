#pragma once

#include "Renderer.h"
#include "TableVisualMesh.h"
#include "TableVisualPlacement.h"
#include "TitlePhysicsWorld.h"
#include <array>
#include <wrl/client.h>

// タイトルが私有する球だけを照らし、同じ球の状態からラシャ上の影を描く。
// 本編の光源バッファや、Worldに登録された球の描画設定には触れない。
class TitleBallLighting final
{
    template<class T> using ComPtr=Microsoft::WRL::ComPtr<T>;
public:
    struct ShadowConstants
    {
        DirectX::SimpleMath::Vector4 cast;
        std::array<DirectX::SimpleMath::Vector4,16> balls{}; // x/z、半径、有効フラグ
    };

    // 球のDrawMesh()が使うb3だけを差し替える。共有バッファの中身は変更しない。
    class LightScope final
    {
    public:
        explicit LightScope(const TitleBallLighting* lighting)
        {
            if(!lighting||!lighting->m_LightBuffer)return;
            m_Context=Renderer::GetDeviceContext();
            m_Context->VSGetConstantBuffers(3,1,m_PreviousVS.GetAddressOf());
            m_Context->PSGetConstantBuffers(3,1,m_PreviousPS.GetAddressOf());
            auto* buffer=lighting->m_LightBuffer.Get();
            m_Context->VSSetConstantBuffers(3,1,&buffer);
            m_Context->PSSetConstantBuffers(3,1,&buffer);
        }
        ~LightScope()
        {
            if(!m_Context)return;
            auto* vs=m_PreviousVS.Get();auto* ps=m_PreviousPS.Get();
            m_Context->VSSetConstantBuffers(3,1,&vs);
            m_Context->PSSetConstantBuffers(3,1,&ps);
        }
        LightScope(const LightScope&)=delete;
        LightScope& operator=(const LightScope&)=delete;
    private:
        ID3D11DeviceContext* m_Context=nullptr;
        ComPtr<ID3D11Buffer> m_PreviousVS,m_PreviousPS;
    };

    bool Initialize()
    {
        using namespace DirectX::SimpleMath;
        auto* device=Renderer::GetDevice();
        LIGHT light{};light.Enable=TRUE;
        DirectX::SimpleMath::Vector3 direction(.32f,-.86f,.40f);direction.Normalize();
        light.Source=Vector4{direction.x,direction.y,direction.z,0};
        light.Diffuse=Color{.82f,.80f,.76f,1};
        light.Ambient=Color{.16f,.18f,.20f,1};
        if(!CreateConstant(device,sizeof(light),&light,m_LightBuffer))return false;
        m_ShadowData.cast=Vector4{direction.x/-direction.y,direction.z/-direction.y,0,0};
        if(!CreateConstant(device,sizeof(m_ShadowData),nullptr,m_ShadowBuffer))return false;
        const auto world=DirectX::SimpleMath::Matrix::CreateTranslation(
            0,TableVisualPlacement::FeltHeight+.008f,0).Transpose();
        if(!CreateConstant(device,sizeof(world),&world,m_WorldBuffer))return false;

        const auto mesh=TableVisualMesh::BuildFelt();
        std::vector<VERTEX_3D> vertices;vertices.reserve(mesh.size());
        for(const auto& source:mesh)
        {
            VERTEX_3D vertex{};
            vertex.position=Vector3{source.position.x,source.position.y,source.position.z};
            vertex.normal=DirectX::SimpleMath::Vector3::UnitY;
            vertex.color=Color{1,1,1,1};vertices.push_back(vertex);
        }
        m_VertexCount=static_cast<UINT>(vertices.size());
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=m_VertexCount*static_cast<UINT>(sizeof(VERTEX_3D));
        desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{};data.pSysMem=vertices.data();
        if(FAILED(device->CreateBuffer(&desc,&data,m_Vertices.GetAddressOf())))return false;
        if(!CreateShaders(device))return false;

        D3D11_BLEND_DESC blend{};auto& target=blend.RenderTarget[0];
        target.BlendEnable=TRUE;target.SrcBlend=D3D11_BLEND_SRC_ALPHA;
        target.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOp=D3D11_BLEND_OP_ADD;
        target.SrcBlendAlpha=D3D11_BLEND_ONE;target.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
        target.BlendOpAlpha=D3D11_BLEND_OP_ADD;target.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        if(FAILED(device->CreateBlendState(&blend,m_Blend.GetAddressOf())))return false;
        D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;
        depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        if(FAILED(device->CreateDepthStencilState(&depth,m_Depth.GetAddressOf())))return false;
        m_ShadowReady=true;return true;
    }

    void DrawShadows(const TitlePhysicsWorld& physics)
    {
        if(!m_ShadowReady)return;
        for(std::size_t i=0;i<physics.balls.size();++i)
        {
            const auto& ball=physics.balls[i];
            m_ShadowData.balls[i]=DirectX::SimpleMath::Vector4{ball.position.x,ball.position.z,ball.status.radius,physics.active[i]?1.0f:0.0f};
        }
        auto* context=Renderer::GetDeviceContext();
        context->UpdateSubresource(m_ShadowBuffer.Get(),0,nullptr,&m_ShadowData,0,0);
        ShadowScope state(context);
        context->VSSetShader(m_VS.Get(),nullptr,0);context->PSSetShader(m_PS.Get(),nullptr,0);
        context->IASetInputLayout(m_Layout.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        UINT stride=sizeof(VERTEX_3D),offset=0;auto* vertices=m_Vertices.Get();
        context->IASetVertexBuffers(0,1,&vertices,&stride,&offset);
        auto* world=m_WorldBuffer.Get();auto* shadows=m_ShadowBuffer.Get();
        context->VSSetConstantBuffers(0,1,&world);context->PSSetConstantBuffers(7,1,&shadows);
        const float factor[4]{};context->OMSetBlendState(m_Blend.Get(),factor,0xffffffff);
        context->OMSetDepthStencilState(m_Depth.Get(),0);
        context->Draw(m_VertexCount,0);
    }

private:
    struct ShadowScope
    {
        ID3D11DeviceContext* context;
        ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
        ComPtr<ID3D11InputLayout> layout;
        ComPtr<ID3D11Buffer> vertex,world,shadows;
        ComPtr<ID3D11BlendState> blend;ComPtr<ID3D11DepthStencilState> depth;
        UINT stride=0,offset=0,mask=0,stencil=0;float factor[4]{};
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        explicit ShadowScope(ID3D11DeviceContext* value):context(value)
        {
            context->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
            context->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
            context->IAGetInputLayout(layout.GetAddressOf());
            context->IAGetVertexBuffers(0,1,vertex.GetAddressOf(),&stride,&offset);
            context->IAGetPrimitiveTopology(&topology);
            context->VSGetConstantBuffers(0,1,world.GetAddressOf());
            context->PSGetConstantBuffers(7,1,shadows.GetAddressOf());
            context->OMGetBlendState(blend.GetAddressOf(),factor,&mask);
            context->OMGetDepthStencilState(depth.GetAddressOf(),&stencil);
        }
        ~ShadowScope()
        {
            context->VSSetShader(vs.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
            context->IASetInputLayout(layout.Get());context->IASetPrimitiveTopology(topology);
            auto* vb=vertex.Get();context->IASetVertexBuffers(0,1,&vb,&stride,&offset);
            auto* wb=world.Get();auto* sb=shadows.Get();
            context->VSSetConstantBuffers(0,1,&wb);context->PSSetConstantBuffers(7,1,&sb);
            context->OMSetBlendState(blend.Get(),factor,mask);context->OMSetDepthStencilState(depth.Get(),stencil);
        }
        ShadowScope(const ShadowScope&)=delete;
        ShadowScope& operator=(const ShadowScope&)=delete;
    };

    static bool CreateConstant(ID3D11Device* device,UINT size,const void* value,ComPtr<ID3D11Buffer>& buffer)
    {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=size;
        desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA initial{};initial.pSysMem=value;
        return SUCCEEDED(device->CreateBuffer(&desc,value?&initial:nullptr,buffer.GetAddressOf()));
    }

    bool CreateShaders(ID3D11Device* device)
    {
        // 埋め込みのタイトル専用コード。配布時も追加CSOや共有シェーダーの変更を必要としない。
        static constexpr char code[]=R"hlsl(
cbuffer WorldBuffer : register(b0) { matrix World; }
cbuffer ViewBuffer : register(b1) { matrix View; }
cbuffer ProjectionBuffer : register(b2) { matrix Projection; }
cbuffer Shadows : register(b7) { float4 Cast; float4 Balls[16]; }
struct Input { float3 pos:POSITION; float3 normal:NORMAL; float4 color:COLOR; float2 uv:TEXCOORD; };
struct Output { float4 pos:SV_POSITION; float3 world:TEXCOORD0; };
Output VS(Input input)
{
    Output output;float4 world=mul(float4(input.pos,1),World);
    output.pos=mul(mul(world,View),Projection);output.world=world.xyz;return output;
}
float4 PS(Output input):SV_Target
{
    float coverage=0;
    [unroll] for(int i=0;i<16;++i)
    {
        if(Balls[i].w<.5)continue;
        float radius=max(Balls[i].z,.001);
        float2 contact=(input.world.xz-Balls[i].xy)/radius;
        float2 cast=contact-Cast.xy;
        float core=1-smoothstep(.02,.95,dot(contact,contact));
        float soft=1-smoothstep(.08,2.8,dot(cast,cast));
        coverage=max(coverage,.30*core+.28*soft);
    }
    return float4(.012,.019,.020,coverage);
}
)hlsl";
        ComPtr<ID3DBlob> vs,ps,error;
        if(FAILED(D3DCompile(code,sizeof(code)-1,"TitleBallShadows",nullptr,nullptr,"VS","vs_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS,0,vs.GetAddressOf(),error.GetAddressOf())))return false;
        error.Reset();
        if(FAILED(D3DCompile(code,sizeof(code)-1,"TitleBallShadows",nullptr,nullptr,"PS","ps_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS,0,ps.GetAddressOf(),error.GetAddressOf())))return false;
        if(FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,m_VS.GetAddressOf())))return false;
        if(FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,m_PS.GetAddressOf())))return false;
        const D3D11_INPUT_ELEMENT_DESC elements[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,40,D3D11_INPUT_PER_VERTEX_DATA,0}};
        return SUCCEEDED(device->CreateInputLayout(elements,4,vs->GetBufferPointer(),vs->GetBufferSize(),m_Layout.GetAddressOf()));
    }

    ComPtr<ID3D11Buffer> m_LightBuffer,m_WorldBuffer,m_ShadowBuffer,m_Vertices;
    ComPtr<ID3D11VertexShader> m_VS;ComPtr<ID3D11PixelShader> m_PS;
    ComPtr<ID3D11InputLayout> m_Layout;
    ComPtr<ID3D11BlendState> m_Blend;ComPtr<ID3D11DepthStencilState> m_Depth;
    ShadowConstants m_ShadowData{};
    UINT m_VertexCount=0;
    bool m_ShadowReady=false;
};
