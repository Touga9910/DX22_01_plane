#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

cbuffer BilliardReflectionBuffer : register(b6)
{
    float4 Eye;    // xyz: ワールド空間のカメラ位置、w: FBX の研磨仕上げ
    float4 Params; // x: 鏡面反射の強さ、y: 光沢度、z: スタジオ環境、w: 撃破時のフェード
}

struct BILLIARD_PS_IN
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float3 normalWS : TEXCOORD2;
};

// 実際のゲーム台や近くの球ではなく、固定されたスタジオの映り込みを近似する。
/// <summary>
/// 反射の方向から、室内の環境光と固定照明の映り込みを近似する。
/// </summary>
float3 StudioReflection(float3 directionWS)
{
    float t = saturate(directionWS.y * 0.5f + 0.5f);
    float3 ambientRoom = lerp(float3(0.040f, 0.048f, 0.058f),
                              float3(0.16f, 0.19f, 0.23f), t);
    // 戦闘中は頭上の照明によって明るい映り込みを表現する。
    if (Light.Source.w != 0.0f)
    {
        return ambientRoom;
    }
    float3 keyPanel = normalize(float3(-0.42f, 0.85f, -0.30f));
    float3 fillPanel = normalize(float3(0.67f, 0.71f, 0.22f));
    float key = pow(saturate(dot(directionWS, keyPanel)), 38.0f);
    float fill = pow(saturate(dot(directionWS, fillPanel)), 76.0f);
    return ambientRoom + float3(0.90f, 0.92f, 0.97f) * key
                       + float3(0.48f, 0.56f, 0.67f) * fill;
}

/// <summary>
/// 球の基礎色に撃破時の色変化、鏡面光と周囲の映り込みを反映し、出力色を求める。
/// </summary>
float4 main(BILLIARD_PS_IN input) : SV_Target
{
    // 既存の litTexturePS.hlsl と同じ方法で基礎色を計算する。
    // Renderer は両方のシェーダーステージに Material b4 を設定する。テクスチャ色を基礎色として維持する。
    float4 color;
    if (Material.TextureEnable)
    {
        color = g_Texture.Sample(g_SamplerState, input.tex);
        color *= input.col;
        color.rgb *= Material.Diffuse.rgb;
    }
    else
    {
        color = input.col * Material.Diffuse;
    }

    const bool overheadLamp = Light.Source.w != 0.0f;
    const bool polished = Eye.w != 0.0f;
    if (overheadLamp && polished)
    {
        // 映り込みを加える前に、白い手球の明るさを画面上の白より低く抑える。
        const float peak = max(color.r, max(color.g, color.b));
        color.rgb /= 1.0f + 0.80f * max(peak - 0.35f, 0.0f);
    }

    float3 N = normalize(input.normalWS);
    float3 V = normalize(Eye.xyz - input.worldPos);
    // Renderer により、VS と PS の両方に Light b3 が設定される。
    float attenuation;
    float3 L = DirectionToLight(input.worldPos, attenuation);
    float3 H = normalize(L + V);

    // 球のマテリアルを適用する前に、照明の映り込みを計算する。
    const float shininess = overheadLamp ? 0.62f * Params.y : Params.y;
    float highlight = pow(saturate(dot(N, H)), max(4.0f, shininess));
    float3 specular = float3(1.0f, 1.0f, 1.0f) * (Params.x * highlight);
    if (overheadLamp)
    {
        specular *= Light.Diffuse.rgb * attenuation;
    }

    // 垂直入射時のフレネル反射率を小さくした環境反射を加える。
    float ndv = saturate(dot(N, V));
    float edgeFresnel = pow(1.0f - ndv, 5.0f);
    float fresnel = 0.04f + 0.96f * edgeFresnel;
    float3 reflected = reflect(-V, N);
    float3 environment = StudioReflection(normalize(reflected)) *
        (Params.z * fresnel);

    if (polished)
    {
        color.rgb += specular * saturate(Material.Specular.rgb) + environment;
    }

    const float defeatFade = smoothstep(0.0f, 1.0f, Params.w);
    if (defeatFade > 0.0f)
    {
        // すべての撃破済みの球を同じ灰色仕上げにし、シーンの照明で陰影を付ける。
        const float grayAlbedo = 0.36f;
        const float diffuse = saturate(dot(N, L) * attenuation);
        const float3 lighting = Light.Diffuse.rgb * diffuse + Light.Ambient.rgb;
        const float3 grayShading = grayAlbedo * lighting + 0.75f * specular + environment;
        const float gray = dot(grayShading, float3(0.2126f, 0.7152f, 0.0722f));
        color.rgb = defeatFade >= 1.0f
            ? gray.xxx
            : lerp(color.rgb, gray.xxx, defeatFade);
    }

    return color;
}
