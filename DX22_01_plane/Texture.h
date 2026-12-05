#pragma once

#include	<d3d11.h>
#include	<string>
#include	<wrl/client.h> // ComPtrの定義を含むヘッダファイル
#include	<filesystem>

using Microsoft::WRL::ComPtr;

//-----------------------------------------------------------------------------
/// @brief デコードした画像をGPUへ転送し、ピクセルシェーダー用のビューを保持する。
/// @details GPU上の資源はComPtrによるCOM参照で保持し、自身の破棄時にその参照を解放する。
/// 読み込みはRGBA各8bitのUNORM、1ミップ・1枚の2Dテクスチャを作る。
/// @note 読み込み失敗時は以前のビューと幅・高さ・元画像の成分数を維持する。
/// 読み込みが成功しても、描画パイプラインへの設定はSetGPU()を別途呼ぶ。
///
class Texture
{
	std::string m_texname{}; // ファイル名
	ComPtr<ID3D11ShaderResourceView> m_srv{}; // シェーダーリソースビュー

	int m_width{}; // 幅
	int m_height{}; // 高さ
	int m_bpp{}; // 読み込んだ画像の色成分数
	bool UploadRgba(const unsigned char* pixels, int width, int height, int channels);
public:
	/// @brief ファイルをRGBA画像へデコードし、成功した場合だけ保持中のGPUビューを置き換える。
	/// @param[in] filename デコーダーへ渡す画像ファイル名。呼び出し中に読み取る借用文字列。
	/// @retval true デコード、テクスチャ作成、シェーダーリソースビュー作成がすべて成功した。
	/// @retval false 上記のいずれかに失敗した、またはRendererのデバイスを取得できなかった。
	/// @note 失敗時は旧ビューと画像寸法を維持する。デコード失敗時は標準出力へエラーを出す。
	/// GPUへのバインド、ミップ生成、サンプラー設定は行わない。
	bool Load(const std::string& filename);
	/// @brief メモリー内の画像ファイル形式のバイト列をデコードし、GPUビューを作成する。
	/// @param[in] data 圧縮画像などの入力バイト列。生のRGBA画素列ではなく、デコーダーが読める画像形式を渡す。
	/// @param[in] len dataから読み取れるバイト数。正の値が必要。
	/// @pre dataが非nullでlenが正の場合、lenバイトの入力領域を呼び出し完了まで有効に保つこと。
	/// @retval true デコードとGPU資源の作成がすべて成功し、保持状態を置き換えた。
	/// @retval false dataがnull、lenが0以下、またはデコード・GPU資源作成に失敗した。
	/// @note 入力は借用するだけで、解放や保持をしない。失敗時は旧ビュー・寸法・成分数を維持する。
	/// 出力形式はLoad()と同じRGBA8で、GPUへのバインドは行わない。
	bool LoadFromFemory(const unsigned char* data,int len);

	/// @brief 保持中のビューをピクセルシェーダーのリソーススロット0へ設定する。
	/// @note Rendererのデバイスコンテキストがなければ何もしない。未読み込みならnullのビューを渡す。
	/// 画像の読み込みや転送、サンプラー設定、描画は行わない。
	void SetGPU();
};