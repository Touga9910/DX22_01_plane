//二つのhlslファイルの共通点をまとめたもの。
//これ単体で動くことはない（エントリポイントがないから動かない）ので、ビルドから除外しないとエラーが出る

cbuffer WorldBuffer : register(b0)
{
	matrix World;
}
cbuffer ViewBuffer : register(b1)
{
	matrix View;
}
cbuffer ProjectionBuffer : register(b2)
{
	matrix Projection;
}

struct VS_IN
{
    float4 pos : POSITION0;
	float4 nrm : NORMAL0;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
};

struct PS_IN
{
	float4 pos : SV_POSITION;
	float4 col : COLOR0;
	float2 tex : TEXCOORD0;
#ifdef FELT_SHADOWS
    float3 worldPos : TEXCOORD1;
#endif
};

struct LIGHT
{
    bool Enable;        // 使用するか否か
    bool3 Dummy;        // アライメント調整用
    float4 Source;      // xyz: position (w=1) or ray direction (w=0)
    float4 Diffuse;     // 拡散反射用の光の強さ
    float4 Ambient;     // 環境光用の光の強さ
};

cbuffer LightBuffer : register(b3)  //三番目の定数バッファに光源情報
{
    LIGHT Light;
}

float3 DirectionToLight(float3 worldPos, out float attenuation)
{
    if (Light.Source.w == 0.0f)
    {
        attenuation = 1.0f;
        return -Light.Source.xyz;
    }

    const float3 direction = normalize(Light.Source.xyz - worldPos);
    // Relative inverse-square falloff across a surface at the same height.
    attenuation = direction.y * direction.y;
    return direction;
}

struct MATERIAL
{
    float4 Ambient; // 環境光用の光の強さ
    float4 Diffuse; // 拡散反射用の光の強さ
    float4 Specular;
    float4 Emission;
    float Shininess;
    bool TextureEnable;
    bool2 Dummy;
};

cbuffer MaterialBuffer : register(b4) //四番目の定数バッファにマテリアル情報
{
    MATERIAL Material;
}

cbuffer TextureBuffer : register(b5) //五番目の定数バッファにUV情報
{
    matrix matrixTex;
}
