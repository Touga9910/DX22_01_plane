#pragma once
#include	<wrl/client.h>
#include	<string>
#include	<d3d11.h>

using Microsoft::WRL::ComPtr;

//-----------------------------------------------------------------------------
/// @brief 頂点シェーダー・ピクセルシェーダー・頂点入力レイアウトのCOM参照を保持する。
/// @details 作成とパイプラインへの設定は別操作。ComPtrが保持する自身の参照は破棄時に解放する。
/// 作成し直すと旧参照を最初に解放し、作成失敗時に以前の資源へ戻す処理は行わない。
///
class Shader{
public:
	/// @brief CreateChecked()を呼び、成否を呼び出し側へ返さずに終了する。
	/// @param[in] vs 頂点シェーダーの入力ファイル名。値として受け取り、作成処理へ渡す。
	/// @param[in] ps ピクセルシェーダーの入力ファイル名。値として受け取り、作成処理へ渡す。
	/// @note 旧資源の解放や失敗時の状態はCreateChecked()と同じ。成否が必要ならそちらを使う。
	void Create(std::string vs, std::string ps);
	/// @brief 旧資源を解放してから、指定ファイルを使って3種のGPU資源を作成する。
	/// @param[in] vs 頂点シェーダーの入力ファイル名。呼び出し中だけ参照し、保持しない。
	/// @param[in] ps ピクセルシェーダーの入力ファイル名。呼び出し中だけ参照し、保持しない。
	/// @retval true 頂点シェーダー・入力レイアウト・ピクセルシェーダーの作成がすべて成功した。
	/// @retval false 頂点側またはピクセル側の作成に失敗した。Rendererのデバイス未取得も失敗になる。
	/// @details 最初に3資源をResetし、頂点シェーダーと入力レイアウト、次にピクセルシェーダーを作る。
	/// 入力はPOSITION(float3)、NORMAL(float3)、COLOR(float4)、TEXCOORD(float2)の1ストリームに固定する。
	/// ファイルの探索・読み込みはRendererへ委譲する。ソースのコンパイル時はmainをvs_5_0/ps_5_0として扱う。
	/// @note 頂点側の失敗時はRenderer側の後始末後に即座に戻り、この型では追加のResetを行わない。
	/// 入力レイアウト作成失敗時の頂点シェーダー解放はRenderer内で行われる。
	/// ピクセル側の失敗時は頂点シェーダーと入力レイアウトをResetし、ピクセル側の出力状態はそのまま保持する。
	/// 失敗後の状態を一律に成功前へ復元する処理ではない。失敗時にはデバッグ出力とエラーダイアログを出す。
	/// 成功時もGPUへのバインドは行わない。
	bool CreateChecked(const std::string& vs, const std::string& ps);
	/// @brief 保持中の頂点・ピクセルシェーダーと入力レイアウトだけを描画パイプラインへ設定する。
	/// @pre Rendererが初期化済みで、有効なデバイスコンテキストを取得できること。null検査は行わない。
	/// @note 資源の作成、成否判定、定数バッファ・テクスチャ・頂点バッファの設定や描画は行わない。
	/// 未作成または失敗経路で保持するポインターがnullなら、その値をそのまま設定する。
	void SetGPU();
private:
	ComPtr<ID3D11VertexShader> m_pVertexShader;
	ComPtr<ID3D11PixelShader>  m_pPixelShader;
	ComPtr<ID3D11InputLayout>  m_pVertexLayout;
};

