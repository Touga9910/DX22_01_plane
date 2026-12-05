#pragma once
#include	<Windows.h>
#include	<directxmath.h>
#include	<d3d11.h>
#include	<wrl/client.h>
#include	"renderer.h"

/// @brief CPU側のマテリアル値と、VS・PSのb4へ設定する定数バッファのCOM参照を保持する。
/// @details 色・光沢度のsetterはCPU側だけを変更する。Update()は保存値をGPUへ転送してバインドし、
/// SetGPU()は転送せずバインドだけを行う。SetMaterial()は引数をGPUへ転送するがCPU保存値を変更しない。
/// @note GPU資源の作成・更新・設定にはRendererの有効なデバイスやコンテキストを使う。
/// この型はそれらを所有せず、自身が保持する定数バッファのCOM参照だけを破棄時に解放する。
class Material {

	// GPUへ渡す定数バッファの内部配置。公開APIの型ではない。
	struct ConstantBufferMaterial {
		MATERIAL	Material;
	};

	MATERIAL	m_Material{};
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBufferMaterial;

public:
	/// @brief CPU側の値を既定構築し、定数バッファは未作成の状態にする。
	/// @note GPU資源の作成やパイプラインへの設定は行わない。
	Material() {}

	/// @brief Create()を呼び、指定値を用いた定数バッファの作成を試みる。
	/// @param[in] mtrl CPU側へコピーしてGPUへ転送するマテリアル値。
	/// @pre Rendererのデバイスとデバイスコンテキストが初期化済みであること。
	/// @note Create()の成否は保持・返却しないため、成功を確認する必要があれば既定構築後にCreate()を使う。
	Material(MATERIAL mtrl) {
		Create(mtrl);
	}

	/// @brief 空のUninit()を呼んだ後、メンバーの破棄により自身のCOM参照を解放する。
	/// @note GPUから明示的に外す処理は行わず、他の保持元が持つ参照までは解放しない。
	~Material() {
		Uninit();
	}

	/// @brief 定数バッファを作成し、CPU保存値へ入力の6項目をコピーしてUpdate()する。
	/// @param[in] mtrl Ambient・Diffuse・Specular・Emission・Shiness・TextureEnableのコピー元。
	/// @retval true バッファ作成に成功し、CPU値の設定とGPUへの更新・バインドを行った。
	/// @retval false バッファ作成が失敗した。CPU保存値は書き換えず、エラーダイアログを出して戻る。
	/// @pre Rendererのデバイスとデバイスコンテキストが初期化済みであること。
	/// @details MATERIALのDummy要素は入力からコピーしない。入力値の範囲や有限性も検査しない。
	/// @note 既存バッファを先にResetする処理はなく、作成済みインスタンスの安全な資源差し替えを保証しない。
	/// 新規インスタンスでの作成を前提とし、Uninit()を呼んでもバッファ未保持の状態へは戻らない。
	bool Create(MATERIAL mtrl) {

		ID3D11Device* dev;
		dev = Renderer::GetDevice();

		// コンスタントバッファ作成
		bool sts = Renderer::CreateConstantBuffer(
			sizeof(ConstantBufferMaterial),		// サイズ
			m_pConstantBufferMaterial.GetAddressOf());		// コンスタントバッファ４
		if (!sts) {
			MessageBox(NULL, "CreateBuffer(constant buffer Material) error", "Error", MB_OK);
			return false;
		}

		m_Material.Ambient = mtrl.Ambient;
		m_Material.Diffuse = mtrl.Diffuse;
		m_Material.Specular = mtrl.Specular;
		m_Material.Emission = mtrl.Emission;
		m_Material.Shiness = mtrl.Shiness;
		m_Material.TextureEnable = mtrl.TextureEnable;

		Update();

		return true;
	}

	/// @brief CPU保存値を定数バッファへ転送し、VS・PSのb4へ設定する。
	/// @pre Create()が成功しており、Rendererのデバイスコンテキストが有効であること。
	/// @note CPU保存値は変更しない。SetMaterial()で別の値をGPUへ書いた後でも、保存値で上書きする。
	/// 引数・資源・コンテキストの有効性検査や、描画は行わない。
	void Update() {
		ConstantBufferMaterial		cb{};

		cb.Material = m_Material;

		ID3D11DeviceContext* devcontext;
		devcontext = Renderer::GetDeviceContext();

		devcontext->UpdateSubresource(
			m_pConstantBufferMaterial.Get(),
			0,
			nullptr,
			&cb,
			0, 0);

		// コンスタントバッファ4をｂ4レジスタへセット（頂点シェーダー用）
		devcontext->VSSetConstantBuffers(4, 1, m_pConstantBufferMaterial.GetAddressOf());

		// コンスタントバッファ4をｂ4レジスタへセット(ピクセルシェーダー用)
		devcontext->PSSetConstantBuffers(4, 1, m_pConstantBufferMaterial.GetAddressOf());

	}

	/// @brief 保持中の定数バッファをVS・PSのb4へ設定する。
	/// @pre Rendererのデバイスコンテキストが有効であること。null検査は行わない。
	/// @note CPU保存値のGPU転送や描画は行わない。未作成ならnullのバッファをそのまま渡す。
	void SetGPU() {

		ID3D11DeviceContext* devcontext;
		devcontext = Renderer::GetDeviceContext();

		// コンスタントバッファ4をｂ4レジスタへセット（頂点シェーダー用）
		devcontext->VSSetConstantBuffers(4, 1, m_pConstantBufferMaterial.GetAddressOf());

		// コンスタントバッファ4をｂ4レジスタへセット(ピクセルシェーダー用)
		devcontext->PSSetConstantBuffers(4, 1, m_pConstantBufferMaterial.GetAddressOf());
	}

	/// @brief 引数の値を定数バッファへ転送し、VS・PSのb4へ設定する。
	/// @param[in] mtrl GPUへコピーするMATERIAL全体。参照は呼び出し中だけ借用し、保持しない。
	/// @pre Create()が成功しており、Rendererのデバイスコンテキストが有効であること。
	/// @note CPU側のm_Materialは変更しない。後でUpdate()すると、CPU保存値がGPUへ再転送される。
	/// 値や資源の検査、描画は行わない。
	void SetMaterial(const MATERIAL& mtrl) {
		ConstantBufferMaterial		cb{};

		cb.Material = mtrl;

		ID3D11DeviceContext* devcontext;
		devcontext = Renderer::GetDeviceContext();

		devcontext->UpdateSubresource(
			m_pConstantBufferMaterial.Get(),
			0,
			nullptr,
			&cb,
			0, 0);

		// コンスタントバッファ4をｂ4レジスタへセット（頂点シェーダー用）
		devcontext->VSSetConstantBuffers(4, 1, m_pConstantBufferMaterial.GetAddressOf());

		// コンスタントバッファ4をｂ4レジスタへセット(ピクセルシェーダー用)
		devcontext->PSSetConstantBuffers(4, 1, m_pConstantBufferMaterial.GetAddressOf());

	}

	/// @brief 互換用の終了処理の入口。現在の実装では何もしない。
	/// @note CPU保存値の初期化、COM参照の解放、GPUからの解除はいずれも行わない。
	/// 自身のCOM参照はメンバーの破棄時に解放される。
	void Uninit() {
	}

	/// @brief CPU保存値の拡散反射色だけを書き換える。
	/// @param[in] diffuse RGBAの4成分。値の検査や範囲補正は行わない。
	/// @note GPUへ反映するには、別途Update()が必要。
	void SetDiffuse(DirectX::XMFLOAT4 diffuse) {
		m_Material.Diffuse = diffuse;
	}

	/// @brief CPU保存値の環境光反射色だけを書き換える。
	/// @param[in] ambient RGBAの4成分。値の検査や範囲補正は行わない。
	/// @note GPUへ反映するには、別途Update()が必要。
	void SetAmbient(DirectX::XMFLOAT4 ambient) {
		m_Material.Ambient = ambient;
	}

	/// @brief CPU保存値の鏡面反射色だけを書き換える。
	/// @param[in] specular RGBAの4成分。値の検査や範囲補正は行わない。
	/// @note GPUへ反映するには、別途Update()が必要。
	void SetSpecular(DirectX::XMFLOAT4 specular) {
		m_Material.Specular = specular;
	}

	/// @brief CPU保存値の発光色だけを書き換える。
	/// @param[in] emission RGBAの4成分。値の検査や範囲補正は行わない。
	/// @note GPUへ反映するには、別途Update()が必要。
	void SetEmission(DirectX::XMFLOAT4 emission) {
		m_Material.Emission = emission;
	}

	/// @brief CPU保存値の光沢度だけを書き換える。
	/// @param[in] shiness 保存する光沢パラメーター。値の検査や範囲補正は行わない。
	/// @note GPUへ反映するには、別途Update()が必要。
	void SetShiness(float shiness) {
		m_Material.Shiness = shiness;
	}

	/// @brief CPU保存値のTextureEnableがTRUEと等しいかを返す。
	/// @retval true 保存値がTRUE（1）と等しい。
	/// @retval false 保存値がそれ以外である。
	/// @note GPUの現状態やテクスチャの読み込み成否は調べない。SetMaterial()だけで渡した値も参照しない。
	bool isTextureEnable() {
		return m_Material.TextureEnable == TRUE;
	}
};