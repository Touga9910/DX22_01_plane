#include "common.hlsl"

/// <summary>
/// 頂点をクリップ空間へ変換し、法線と光源から求めた色と元のUV座標をピクセルシェーダーへ渡す。
/// </summary>
PS_IN main(in VS_IN input)
{
    PS_IN output;

	// 頂点位置の変換
	// ワールド、ビュー、プロジェクション行列を掛け合わせて座標変換を行う
	matrix wvp;
	wvp = mul(World, View);
	wvp = mul(wvp, Projection);
    output.pos = mul(input.pos, wvp);
    const float3 worldPos = mul(input.pos, World).xyz;
#ifdef FELT_SHADOWS
    // The felt has long triangles. Evaluate the lamp in the pixel shader.
    output.worldPos = worldPos;
    output.col.rgb = input.col.rgb;
#else
	
	// 光源を反映した頂点色の計算
	// 法線ベクトルの変換と正規化を行う
	// 入力された法線をワールド空間に変換し、正規化する
    float4 normal = float4(input.nrm.xyz, 0.0);	//入力法線をfloat4に変換(w=0)
    float4 worldNormal = mul(normal, World);	//法線をワールド空間に変換
    worldNormal = normalize(worldNormal);		//法線ベクトルを正規化
	
	// 光源方向と法線ベクトルの内積を計算して拡散光を求める
    float attenuation;
    const float3 toLight = DirectionToLight(worldPos, attenuation);
    float d = dot(toLight, worldNormal.xyz) * attenuation;	//光の方向と法線の内積を計算
	
    d = saturate(d);	// dの値を0～１にクランプ
	
    output.col.xyz = input.col.xyz * d * Light.Diffuse.xyz; // 拡散光の影響を乗算
    output.col.xyz += input.col.xyz * Light.Ambient.xyz; // アンビエント光を加算
    output.col.xyz += Material.Emission.xyz;	// 自己発光色を加算
#endif
    output.col.a = input.col.a * Material.Diffuse.a; // アルファ値にマテリアルの値をかける
	
	// UV座標の受け渡し
	// テクスチャ座標はそのまま使用
    output.tex = input.tex;
	
    return output;
}

