#include "common.hlsl"

// This input exactly matches Shader.cpp's VERTEX_3D input layout.
struct BILLIARD_VS_IN
{
    float3 pos : POSITION0;
    float3 nrm : NORMAL0;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
};

// Same base lighting as litTextureVS.hlsl, with world geometry supplied
// to the pixel shader for reflections. No camera-facing geometry or rotation.
struct BILLIARD_PS_IN
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float3 normalWS : TEXCOORD2;
};

/// <summary>
/// 球の頂点をクリップ空間へ変換し、照明後の色、UV、ワールド座標と法線を渡す。
/// </summary>
BILLIARD_PS_IN main(BILLIARD_VS_IN input)
{
    BILLIARD_PS_IN output;

    matrix wvp = mul(World, View);
    wvp = mul(wvp, Projection);
    const float4 localPosition = float4(input.pos, 1.0f);
    output.pos = mul(localPosition, wvp);

    const float3 worldPos = mul(localPosition, World).xyz;
    float4 normal = float4(input.nrm, 0.0f);
    float4 worldNormal = mul(normal, World);
    worldNormal = normalize(worldNormal);
    float attenuation;
    const float3 toLight = DirectionToLight(worldPos, attenuation);
    float d = dot(toLight, worldNormal.xyz) * attenuation;
    d = saturate(d);
    output.col.xyz = input.col.xyz * d * Light.Diffuse.xyz;
    output.col.xyz += input.col.xyz * Light.Ambient.xyz;
    output.col.xyz += Material.Emission.xyz;
    output.col.a = input.col.a * Material.Diffuse.a;
    output.tex = input.tex;

    output.worldPos = worldPos;
    output.normalWS = worldNormal.xyz;
    return output;
}
