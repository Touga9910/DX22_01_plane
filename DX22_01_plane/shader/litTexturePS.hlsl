#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);
#ifdef FELT_SHADOWS
Buffer<float4> BallShadows : register(t1);
#endif

/// <summary>
/// 頂点色にマテリアルの拡散色を掛け、テクスチャ使用時はサンプル色を使って出力色を求める。
/// </summary>
float4 main(in PS_IN input)  : SV_Target
{	
    float4 color;

    if(Material.TextureEnable)
    {
    
    // Sample関数→テクスチャから該当のUV位置のピクセル色を取って来る
        color = g_Texture.Sample(g_SamplerState, input.tex);
        color *= input.col;
        color.rgb *= Material.Diffuse.rgb;
    }
    else
    {
        color = input.col * Material.Diffuse;
    }

#ifdef FELT_SHADOWS
    const uint shadowCount = (uint)BallShadows[0].x;
    // Project the ball center from one radius above the felt onto its surface.
    const float2 shadowPerRadius = Light.Direction.xz / max(-Light.Direction.y, 0.01f);
    float closestDistanceSquared = 1.0f;
    for (uint i = 0; i < shadowCount; ++i)
    {
        const float4 ball = BallShadows[i + 1];
        const float2 center = ball.xy + shadowPerRadius * ball.z;
        const float2 offset = input.worldXZ - center;
        const float distanceSquared = dot(offset, offset) * ball.w;
        closestDistanceSquared = min(closestDistanceSquared, distanceSquared);
    }
    const float shadow = 1.0f - smoothstep(0.10f, 1.0f, closestDistanceSquared);
    color.rgb *= 1.0f - 0.68f * shadow;
#endif

    return color;
    
}

