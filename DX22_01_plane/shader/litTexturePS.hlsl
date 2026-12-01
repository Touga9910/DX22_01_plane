#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);
#ifdef FELT_SHADOWS
Buffer<float4> FeltShadows : register(t1);

float BallShadow(float3 worldPos, uint ballCount)
{
    const float lampHeight = Light.Source.y - worldPos.y;
    float nearest = 1.0f;
    for (uint i = 0; i < ballCount; ++i)
    {
        const float4 ball = FeltShadows[1 + i];
        // The rendered contact center is one model radius above the felt.
        const float scale = lampHeight / max(lampHeight - ball.z, 0.5f * lampHeight);
        const float2 center = Light.Source.xz + (ball.xy - Light.Source.xz) * scale;
        const float2 offset = worldPos.xz - center;
        const float distanceSquared = dot(offset, offset) * ball.w / (scale * scale);
        nearest = min(nearest, distanceSquared);
    }
    return 1.0f - smoothstep(0.10f, 1.0f, nearest);
}

float CushionShadow(float2 worldXZ, uint firstSpan, uint spanCount, float reach)
{
    if (spanCount == 0 || reach <= 0.0f)
    {
        return 0.0f;
    }
    float nearestSquared = reach * reach;
    for (uint i = 0; i < spanCount; ++i)
    {
        const float4 span = FeltShadows[firstSpan + i];
        const float2 edge = span.zw - span.xy;
        const float2 fromStart = worldXZ - span.xy;
        const float u = saturate(dot(fromStart, edge) / dot(edge, edge));
        const float2 delta = fromStart - u * edge;
        nearestSquared = min(nearestSquared, dot(delta, delta));
    }
    return 1.0f - smoothstep(0.0f, reach, sqrt(nearestSquared));
}
#endif

/// <summary>
/// 頂点色にマテリアルの拡散色を掛け、テクスチャ使用時はサンプル色を使って出力色を求める。
/// </summary>
float4 main(in PS_IN input)  : SV_Target
{	
    float4 vertexColor = input.col;
#ifdef FELT_SHADOWS
    float attenuation;
    const float3 toLight = DirectionToLight(input.worldPos, attenuation);
    const float diffuse = saturate(toLight.y) * attenuation;
    vertexColor.rgb *= Light.Diffuse.rgb * diffuse + Light.Ambient.rgb;
    vertexColor.rgb += Material.Emission.rgb;
#endif
    float4 color;

    if(Material.TextureEnable)
    {
    
    // Sample関数→テクスチャから該当のUV位置のピクセル色を取って来る
        color = g_Texture.Sample(g_SamplerState, input.tex);
        color *= vertexColor;
        color.rgb *= Material.Diffuse.rgb;
    }
    else
    {
        color = vertexColor * Material.Diffuse;
    }

#ifdef FELT_SHADOWS
    const float4 header = FeltShadows[0];
    const uint ballCount = (uint)header.x;
    const float ballShadow = BallShadow(input.worldPos, ballCount);
    const float cushionShadow = CushionShadow(input.worldPos.xz, 1 + ballCount, (uint)header.y, header.z);
    color.rgb *= (1.0f - 0.68f * ballShadow) * (1.0f - 0.50f * cushionShadow);
#endif

    return color;
    
}

