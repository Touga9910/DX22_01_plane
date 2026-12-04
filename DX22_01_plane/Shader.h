#pragma once
#include	<wrl/client.h>
#include	<string>
#include	<d3d11.h>

using Microsoft::WRL::ComPtr;

//-----------------------------------------------------------------------------
// シェーダーのラッパー
//-----------------------------------------------------------------------------
class Shader{
public:
	// 既存の描画コンポーネントと増分ビルドのために、元のABIを維持する。
	void Create(std::string vs, std::string ps);
	bool CreateChecked(const std::string& vs, const std::string& ps);
	void SetGPU();
private:
	ComPtr<ID3D11VertexShader> m_pVertexShader;
	ComPtr<ID3D11PixelShader>  m_pPixelShader;
	ComPtr<ID3D11InputLayout>  m_pVertexLayout;
};

