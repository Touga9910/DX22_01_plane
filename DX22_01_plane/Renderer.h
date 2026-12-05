/// @file
/// @brief 描画用データ型と、共有Direct3D資源の作成・更新・設定APIを公開する。
#pragma once
/// @brief このヘッダー以降でCRTのセキュリティ非推奨警告を抑制する既存のコンパイル指定。
#define _CRT_SECURE_NO_WARNINGS
#include	<d3d11.h>
#include	<DirectXMath.h>
#include	<SimpleMath.h>
#include	<io.h>
#include	<string>
#include	<vector>
#include	<d3dcompiler.h>
#include	<locale.h>

//外部ライブラリ
#pragma comment(lib,"directxtk.lib")
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")

/// @brief 非nullのCOMポインターをReleaseし、同じ変数へNULLを代入する。
/// @param[in,out] p 呼び出し側が所有するCOM参照のポインター変数。
/// @pre 変更可能な左辺値を渡し、式の複数回評価で副作用が生じないこと。
/// @note nullなら何もしない。借用ポインターや、未所有の参照を解放するためには使わない。
#define SAFE_RELEASE(p) { if( NULL != p ) { p->Release(); p = NULL; } }

/// @brief 共通の頂点入力レイアウトに対応する、位置・法線・色・UVの値。
/// @note 値の検査や法線の正規化は行わず、必要な成分は呼び出し側で設定する。
struct VERTEX_3D
{
	DirectX::SimpleMath::Vector3 position;///< @brief 頂点の位置。通常はオブジェクトのローカル座標。
	DirectX::SimpleMath::Vector3 normal;///< @brief 頂点法線。座標系と正規化は利用するシェーダーに合わせる。
	DirectX::SimpleMath::Color color;///< @brief 頂点色のRGBA成分。
	DirectX::SimpleMath::Vector2 uv;///< @brief テクスチャ座標のUV成分。
};

/// @brief Init()が作成する4つのブレンドステートを選ぶ配列インデックス。
enum EBlendState {
	BS_NONE = 0,							///< @brief 色のブレンドを無効にする。
	BS_ALPHABLEND,							///< @brief SrcAlphaとInvSrcAlphaによる通常のアルファ合成。
	BS_ADDITIVE,							///< @brief SrcAlphaとOneによる加算合成。
	BS_SUBTRACTION,							///< @brief SrcAlphaとOneを用い、合成先から差し引く逆減算合成。
	MAX_BLENDSTATE///< @brief ステート数4の終端値。有効な設定番号ではない。
};

/// @brief 共通シェーダーへ渡す光源パラメーター。Source.wで平行光と位置光源を区別する。
/// @note Rendererは値をそのまま転送し、入力値の正規化や範囲補正を行わない。
struct LIGHT
{
	BOOL Enable;							///< @brief シェーダーへ渡す光源の有効フラグ。Rendererの転送処理自体はこの値で分岐しない。
	BOOL Dummy[3];							///< @brief HLSL側の配置に合わせるための3要素の余白。
	DirectX::SimpleMath::Vector4 Source;	///< @brief xyzはワールド位置（w=1）または光線の方向（w=0）。
	DirectX::SimpleMath::Color Diffuse;		///< @brief 拡散照明の強さとRGBA成分。
	DirectX::SimpleMath::Color Ambient;		///< @brief 環境照明の強さとRGBA成分。
};

/// @brief メッシュの部分描画で使う件数・開始位置・マテリアル識別を保持する値。
struct SUBSET
{
	std::string MtrlName;			///< @brief 自身が所有するマテリアル名の文字列。
	unsigned int IndexNum = 0;		///< @brief 部分描画で使うインデックスの個数。
	unsigned int VertexNum = 0;		///< @brief 部分メッシュの頂点数。
	unsigned int IndexBase = 0;		///< @brief インデックス列内の開始位置。単位は要素数で、バイト位置ではない。
	unsigned int VertexBase = 0;	///< @brief インデックスへ加える基準頂点番号。単位は頂点数。
	unsigned int MaterialIdx = 0;	///< @brief 利用側のマテリアル一覧内の番号。Rendererは範囲を検査しない。
} ;

/// @brief 共通シェーダーの定数バッファ配置に対応する、色・光沢・テクスチャ使用指定。
/// @note CPU側の値だけを持ち、GPU資源を所有しない。Rendererは値を検査・正規化せず転送する。
struct MATERIAL
{
	DirectX::SimpleMath::Color Ambient;		///< @brief 環境光に対する反射色のRGBA成分。
	DirectX::SimpleMath::Color Diffuse;		///< @brief 拡散反射色のRGBA成分。
	DirectX::SimpleMath::Color Specular;	///< @brief 鏡面反射色のRGBA成分。
	DirectX::SimpleMath::Color Emission;	///< @brief 発光色のRGBA成分。
	float Shiness;			///< @brief 光沢のパラメーター。利用するシェーダーが解釈する。
	BOOL TextureEnable;		///< @brief シェーダーへ渡すテクスチャ使用フラグ。テクスチャ資源自体は含まない。
	BOOL Dummy[2];///< @brief HLSL側の配置に合わせるための2要素の余白。
};


//-----------------------------------------------------------------------------
/// @brief 描画デバイス・描画先・共通定数バッファとパイプライン状態を静的に管理する。
/// @details 資源の所有参照はInit()からUninit()まで保持する。行列・光源などの設定関数は内部バッファを更新し、
/// 通常はInit()で設定したスロットを使う。更新だけの関数は、他の描画処理が変更したバインドを戻さない。
/// @note 明記されたnull検査以外は初期化済みの資源を前提とする。複数インスタンスごとの独立状態ではない。
/// COM出力を返す作成関数は、呼び出し側が出力先の旧参照を解放し、成功時の所有参照を管理する。
class Renderer
{
private:

	static D3D_FEATURE_LEVEL       m_FeatureLevel;

	static ID3D11Device*           m_pDevice;
	static ID3D11DeviceContext*    m_pDeviceContext;
	static IDXGISwapChain*         m_pSwapChain;
	static ID3D11RenderTargetView* m_pRenderTargetView;
	static ID3D11DepthStencilView* m_pDepthStencilView;

	static ID3D11Buffer*			m_pWorldBuffer;
	static ID3D11Buffer*			m_pViewBuffer;
	static ID3D11Buffer*			m_pProjectionBuffer;

	static ID3D11Buffer*			m_pLightBuffer;	//平行光源追加時に追記
	static ID3D11Buffer*			m_pMaterialBuffer;	//平行光源追加時に追記
	static ID3D11Buffer*			m_pTextureBuffer;	//UV設定


	static ID3D11DepthStencilState* m_pDepthStateEnable;
	static ID3D11DepthStencilState* m_pDepthStateDisable;

	static ID3D11BlendState*		m_pBlendState[MAX_BLENDSTATE]; // ブレンド ステート;
	static ID3D11BlendState*		m_pBlendStateATC;

	static HRESULT CreateRenderAndDepthResources();
	static ID3D11PixelShader* m_pSolidWhitePixelShader;

public:

	/// @brief ApplicationのウィンドウにDirect3Dデバイス・スワップチェーンと共通描画資源を作成する。
	/// @return 必須資源の初期化を終えればS_OK。途中の必須資源作成に失敗すれば、そのHRESULT。
	/// @pre Applicationのウィンドウ・正の描画寸法が準備済みで、Rendererが未初期化またはUninit()済みであること。
	/// @details RGBA8のバックバッファ、深度ビュー、全画面ビューポート、通常アルファ合成、深度有効、PSサンプラー0を設定する。
	/// 行列はVSのb0～b2、光源はVS・PSのb3、マテリアルはVS・PSのb4、UV行列はVSのb5へ設定する。
	/// @note 途中失敗時の一括解放や以前の状態への復元は行わず、作成済みの資源が残り得る。後始末にはUninit()を使う。
	/// 白一色の補助PSが作成に失敗しても、デバッグ出力後にInit()はS_OKを返す。ATC専用ステートは作成しない。
	static HRESULT Init();
	/// @brief コンテキストの設定をClearStateで解除し、自身の全COM参照を解放してnullへ戻す。
	/// @note 各ポインターはnullなら解放を省くため、未初期化・途中失敗後・解放済みでも呼べる。
	/// 外部が所有するCOM参照までは解放しない。借用getterの戻り値を、この呼び出し後も借用として使い続けない。
	static void Uninit();
	/// @brief 自身の描画先・深度ビューを設定し、背景色と深度1でクリアする。
	/// @note コンテキスト、描画先ビュー、深度ビューのいずれかがnullなら何もしない。
	/// 背景はRGBA(0.35, 0.35, 0.35, 1)。深度だけをクリアし、ステンシルはクリアしない。
	/// 画面への表示やメッシュの描画、ビューポート・シェーダーなど全状態の復元は行わない。
	static void DrawStart();
	/// @brief スワップチェーンへPresent(1, 0)を呼び、バックバッファの表示を要求する。
	/// @pre 有効なスワップチェーンがあること。DrawStart()と異なりnull検査は行わない。
	/// @note PresentのHRESULTは破棄するため、表示成功やデバイス喪失を呼び出し側へ返す関数ではない。
	static void DrawEnd();

	/// @brief バックバッファとビューを作り直し、Applicationの縦横比を保つ中央ビューポートを設定する。
	/// @param[in] width 変更先の幅（px）。正の値。
	/// @param[in] height 変更先の高さ（px）。正の値。
	/// @return 寸法が0以下ならE_INVALIDARG。スワップチェーンまたはコンテキストがなければS_FALSEで無操作。
	/// ビュー再作成が失敗すればそのHRESULT、再作成できてもResizeBuffersが失敗していればそのHRESULT。全処理成功時はS_OK。
	/// @pre 描画資源の再作成中はデバイスが有効で、Applicationの基準幅・高さも正であること。
	/// @details 現在の描画先バインドを外して旧ビューを解放した後、ResizeBuffersの成否にかかわらず現在のバックバッファからビューを再作成する。
	/// サイズ変更失敗時でも再作成が成功すれば描画先を再利用できるが、ビューポートは更新せず元のサイズ変更エラーを返す。
	/// 再作成も失敗すれば一部資源だけが残る場合があり、完全な巻き戻しは保証しない。
	/// @note Applicationの寸法値や投影行列は変更しない。再作成したビューの描画先への設定は次のDrawStart()が行う。
	static HRESULT ResizeWindow(int width, int height);
		
	/// @brief 深度テストと深度書き込みを有効・無効の既存ステートで切り替える。
	/// @param[in] Enable trueなら深度テスト有効・書き込み有効、falseなら両方無効。
	/// @pre Init()が成功し、コンテキストと対応ステートが有効であること。null検査は行わない。
	/// @note 深度比較は有効時LESS_EQUAL。深度バッファのクリアは行わない。
	static void SetDepthEnable(bool Enable);

	/// @brief ATC用ポインターまたはブレンド無効ステートを、出力合成へ設定する。
	/// @param[in] Enable trueならATC用ポインター、falseならBS_NONEのステートを渡す。
	/// @pre デバイスコンテキストが有効であること。null検査は行わない。
	/// @note 現在のInit()はATC用ステートを作成しないため、trueでもnullを設定するだけでATC有効化を保証しない。
	/// ブレンド係数は全成分0、サンプルマスクは全bit有効で設定する。
	static void SetATCEnable(bool Enable);

	/// @brief ワールド・ビューを単位行列、投影を左上原点の左手系2D平行投影にして転送する。
	/// @pre コンテキストと3行列バッファが有効で、Applicationの幅・高さが正であること。
	/// @details 表示範囲はXが0～Application幅、Yが0～Application高さ、深度が0～1。各行列は転置して内部バッファへ送る。
	/// @note バッファの再バインド、ビューポート変更、深度状態の変更や描画は行わない。
	static void SetWorldViewProjection2D();
	/// @brief 入力行列の転置コピーを、内部のWorld行列バッファへ転送する。
	/// @param[in] WorldMatrix 呼び出し中に借用する非nullの行列。入力そのものは変更しない。
	/// @pre コンテキストと対応バッファが有効であること。入力ポインターや値の検査は行わない。
	/// @note Init()時にVSのb0へ設定した内部バッファだけを更新し、再バインドは行わない。
	static void SetWorldMatrix(DirectX::SimpleMath::Matrix* WorldMatrix);
	/// @brief 入力行列の転置コピーを、内部のView行列バッファへ転送する。
	/// @param[in] ViewMatrix 呼び出し中に借用する非nullの行列。入力そのものは変更しない。
	/// @pre コンテキストと対応バッファが有効であること。入力ポインターや値の検査は行わない。
	/// @note Init()時にVSのb1へ設定した内部バッファだけを更新し、再バインドは行わない。
	static void SetViewMatrix(DirectX::SimpleMath::Matrix* ViewMatrix);
	/// @brief 入力行列の転置コピーを、内部のProjection行列バッファへ転送する。
	/// @param[in] ProjectionMatrix 呼び出し中に借用する非nullの行列。入力そのものは変更しない。
	/// @pre コンテキストと対応バッファが有効であること。入力ポインターや値の検査は行わない。
	/// @note Init()時にVSのb2へ設定した内部バッファだけを更新し、再バインドは行わない。
	static void SetProjectionMatrix(DirectX::SimpleMath::Matrix* ProjectionMatrix);

	/// @brief 保持中のDirect3Dデバイスを取得する。
	/// @return 所有権を移さない借用ポインター。未作成またはUninit()後はnullptr。
	/// @note AddRefは行わず、呼び出し側でReleaseしない。利用中はRenderer側の参照を有効に保つ。
	static ID3D11Device* GetDevice( void ){ return m_pDevice; }
	/// @brief 保持中のDirect3D即時デバイスコンテキストを取得する。
	/// @return 所有権を移さない借用ポインター。未作成またはUninit()後はnullptr。
	/// @note AddRefは行わず、呼び出し側でReleaseしない。利用中はRenderer側の参照を有効に保つ。
	static ID3D11DeviceContext* GetDeviceContext( void ){ return m_pDeviceContext; }

	/// @brief HLSLソースのコンパイル、またはCSO読み込みでバイトコードの所有配列を返す。
	/// @param[in] szFileName 探索するソース名の終端NUL付き文字列。呼び出し中だけ借用する。
	/// @param[in] szEntryPoint ソースのエントリーポイント名。呼び出し中だけ借用する。
	/// @param[in] szShaderModel ソースのシェーダープロファイル名。呼び出し中だけ借用する。
	/// @param[out] ppShaderObject 成功時にnew unsigned char[]で確保した配列の先頭を受け取る場所。
	/// @param[out] pShaderObjectSize 成功時にバイトコードのサイズ（byte）を受け取る場所。
	/// @return 正常にバイトコードを返せばS_OK。null引数やパス変換失敗ではE_INVALIDARG、読み込み不備ではE_FAIL、コンパイル失敗ではそのHRESULT。
	/// @pre 出力先は既存の所有配列を解放済みとし、入力文字列・出力先を呼び出し完了まで有効に保つこと。
	/// @details 全引数が非nullなら出力をnullと0へ初期化する。null引数で即時終了した場合は出力を書き換えない。
	/// カレント・親・プロジェクト下などから指定名のソースを優先探索し、見つからなければ拡張子を.csoへ変えた候補を読む。
	/// CSOを読めなければ指定ソース名のコンパイルを試みる。コンパイル時は標準includeと厳格チェック、Debug時はデバッグ情報を用いる。
	/// @note 配列はCOMオブジェクトではない。成功時の呼び出し側はunsigned char*へ戻してdelete[]し、Releaseは使わない。
	/// ソース経路ではプロセスのCロケールをjapaneseへ設定してパスをワイド文字列へ変換する。メモリー確保などの例外はHRESULTへ変換しない。
	static HRESULT CompileShader(const char* szFileName, LPCSTR szEntryPoint, LPCSTR szShaderModel, void** ppShaderObject, int* pShaderObjectSize);
	/// @brief 同じバイトコードから頂点シェーダーと入力レイアウトを作成する。
	/// @param[out] ppVertexShader 成功時の頂点シェーダーの所有COM参照を受け取る場所。
	/// @param[out] ppVertexLayout 成功時の入力レイアウトの所有COM参照を受け取る場所。
	/// @param[in] pLayout numElements個の有効な頂点要素定義。呼び出し中だけ借用する。
	/// @param[in] numElements 頂点要素定義の個数。0はE_INVALIDARG。
	/// @param[in] szFileName CompileShader()へ渡すソース名。ソースのエントリーポイントはmain、プロファイルはvs_5_0。
	/// @return デバイス未取得、出力先・要素定義ポインターがnull、または要素数0ならE_INVALIDARG。それ以外はコンパイルまたはDirect3D作成処理のHRESULT。
	/// @pre 出力変数の旧COM参照は解放済みでnullであること。文字列と配列・出力先を呼び出し中有効に保つこと。
	/// @details デバイスや必須引数の検査・コンパイルで失敗した場合は、出力を一括初期化しない。
	/// 入力レイアウト作成だけが失敗した場合、直前に作った頂点シェーダーをReleaseしてその出力をnullへ戻す。
	/// @note 成功時の2参照は呼び出し側でReleaseまたはComPtrにより管理する。旧状態の保存や復元、パイプラインへの設定は行わない。
	static HRESULT CreateVertexShader(ID3D11VertexShader** ppVertexShader, ID3D11InputLayout** ppVertexLayout, D3D11_INPUT_ELEMENT_DESC* pLayout, unsigned int numElements, const char* szFileName);
	/// @brief ファイルからピクセルシェーダーを作成し、所有COM参照を返す。
	/// @param[out] PixelShader 成功時のピクセルシェーダーを受け取る場所。
	/// @param[in] FileName CompileShader()へ渡すソース名。ソースのエントリーポイントはmain、プロファイルはps_5_0。
	/// @return デバイス未取得または出力先がnullならE_INVALIDARG。それ以外はコンパイルまたはDirect3D作成処理のHRESULT。
	/// @pre 出力変数は旧COM参照を解放してnullにし、文字列と出力先を呼び出し中有効に保つこと。
	/// @note 事前の検査・コンパイル失敗時は出力を書き換えず、旧資源の解放や失敗後の一括初期化も行わない。
	/// 成功時の参照は呼び出し側でReleaseまたはComPtrにより管理する。パイプラインへの設定は行わない。
	static HRESULT CreatePixelShader(ID3D11PixelShader** PixelShader, const char* FileName);
	/// @brief 白一色出力の補助ピクセルシェーダーだけを設定する。
	/// @retval true コンテキストと補助PSがあり、そのPSを設定した。
	/// @retval false どちらかが未取得で、何も設定しなかった。
	/// @note 頂点シェーダー、入力レイアウト、その他の描画状態は変更しない。描画は行わない。
	static bool BindSolidWhitePixelShader();

	/// @brief 旧頂点バッファ作成APIの宣言。現在のプロジェクトには定義がない。
	/// @param[in] stride 1頂点のサイズ（byte）を渡すための宣言上の引数。
	/// @param[in] vertexnum 頂点数を渡すための宣言上の引数。
	/// @param[in] vertexdata 初期頂点列を渡すための宣言上の引数。
	/// @param[out] pVertexBuffer バッファ出力先として宣言された引数。
	/// @return 成否用のbool型を宣言しているが、定義がないため実行時の結果の契約はない。
	/// @note 現構成で直接呼ぶには定義が必要となる。実装済みの作成関数はCreateVertexBufferWrite()。
	static bool CreateVertexBuffer(unsigned int stride, unsigned int vertexnum, void* vertexdata, ID3D11Buffer** pVertexBuffer);
	/// @brief 初期頂点列をコピーした、CPU書き込み可能な動的頂点バッファを作成する。
	/// @param[in] stride 1頂点当たりのサイズ（byte）。
	/// @param[in] vertexnum 頂点の個数。
	/// @param[in] vertexdata stride * vertexnumバイトの初期データ。呼び出し中だけ借用する。
	/// @param[out] pVertexBuffer 成功時のバッファの所有COM参照を受け取る場所。
	/// @retval true Direct3Dのバッファ作成が成功した。
	/// @retval false 作成が失敗し、エラーダイアログを出した。
	/// @pre デバイス、入力領域、出力先が有効で、積がUINTの範囲で表せる有効なサイズであること。出力変数の旧COM参照は解放しておく。
	/// @note D3D11_USAGE_DYNAMICとCPU書き込みフラグを用いる。引数の事前検査や出力の一括初期化は行わない。
	/// 成功時の参照は呼び出し側で管理する。バインドや作成後の書き込みは行わない。
	static bool CreateVertexBufferWrite(unsigned int stride, unsigned int vertexnum, void* vertexdata, ID3D11Buffer** pVertexBuffer);

	/// @brief 既定用途の定数バッファを、初期データなしで作成する。
	/// @param[in] bytesize 作成するバッファサイズ（byte）。Direct3Dの定数バッファ作成条件に従う。
	/// @param[out] pConstantBuffer 成功時のバッファの所有COM参照を受け取る場所。
	/// @retval true Direct3Dのバッファ作成が成功した。
	/// @retval false 作成が失敗し、エラーダイアログを出した。
	/// @pre デバイスと出力先が有効で、出力変数の旧COM参照を解放済みであること。nullやサイズの事前検査は行わない。
	/// @note D3D11_USAGE_DEFAULT（CPU直接書き込みなし）を用いる。成功時の参照は呼び出し側で管理する。
	/// 出力の事前初期化、旧資源の解放・復元、値の転送やバインドは行わない。
	static bool CreateConstantBuffer(unsigned int bytesize, ID3D11Buffer** pConstantBuffer);
	/// @brief CPU書き込み可能な動的定数バッファを、初期データなしで作成する。
	/// @param[in] bytesize 作成するバッファサイズ（byte）。Direct3Dの定数バッファ作成条件に従う。
	/// @param[out] pConstantBuffer 成功時のバッファの所有COM参照を受け取る場所。
	/// @retval true Direct3Dのバッファ作成が成功した。
	/// @retval false 作成が失敗し、エラーダイアログを出した。
	/// @pre デバイスと出力先が有効で、出力変数の旧COM参照を解放済みであること。nullやサイズの事前検査は行わない。
	/// @note D3D11_USAGE_DYNAMICとCPU書き込みフラグを用いる。成功時の参照は呼び出し側で管理する。
	/// 出力の事前初期化、旧資源の解放・復元、値の転送やバインドは行わない。
	static bool CreateConstantBufferWrite(unsigned int bytesize, ID3D11Buffer** pConstantBuffer);

	/// @brief 戦闘用の頭上光源または通常の平行光源の値を作り、内部光源バッファへ転送する。
	/// @param[in] battle trueなら台の中心上方の位置光源、falseなら正規化した平行光の方向を使う。
	/// @pre コンテキストと光源バッファが有効であること。
	/// @note シェーダーや光源バッファを再バインドする処理ではない。
	static void SetBattleLighting(bool battle);
	/// @brief 光源の値を内部の光源定数バッファへそのまま転送する。
	/// @param[in] Light コピーして転送する光源パラメーター。値の検査や正規化は行わない。
	/// @pre コンテキストと光源バッファが有効であること。
	/// @note Init()でVS・PSのb3へ設定した内部バッファを更新し、再バインドは行わない。
	static void SetLight(LIGHT Light);			//平行光源追加時に追記
	/// @brief マテリアル値を内部の定数バッファへそのまま転送する。
	/// @param[in] Material コピーして転送するマテリアル全体。値の検査は行わない。
	/// @pre コンテキストと内部マテリアルバッファが有効であること。
	/// @note Init()でVS・PSのb4へ設定した内部バッファを更新するだけで、他のMaterialインスタンスのCPU値やバインドは変更しない。
	static void SetMaterial(MATERIAL Material);	//マテリアル追加時に追記
	/// @brief UV拡縮と移動の行列を作り、内部UV定数バッファへ転送する。
	/// @param[in] u UVのU方向の移動量。ピクセル数ではない。
	/// @param[in] v UVのV方向の移動量。ピクセル数ではない。
	/// @param[in] uw U方向の拡縮率。
	/// @param[in] vh V方向の拡縮率。
	/// @pre コンテキストとUVバッファが有効であること。入力の有限性や範囲は検査しない。
	/// @details S(uw, vh, 1) * Transpose(T(u, v, 0))をそのまま転送する。積全体を転置する処理ではない。
	/// @note Init()でVSのb5へ設定した内部バッファを更新し、再バインドやテクスチャ設定は行わない。
	static void SetUV(float u, float v, float uw, float vh);

	/// @brief 有効な番号なら、対応する既存ブレンドステートを設定する。
	/// @param[in] nBlendState BS_NONEからMAX_BLENDSTATE未満の番号。範囲外なら何もしない。
	/// @pre 有効な番号を使う場合、コンテキストとそのステートが初期化済みであること。
	/// @note ブレンド係数は全成分0、サンプルマスクは全bit有効。null検査や描画は行わない。
	static void SetBlendState(int nBlendState)
	{
		if (nBlendState >= 0 && nBlendState < MAX_BLENDSTATE) {
			float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			m_pDeviceContext->OMSetBlendState(m_pBlendState[nBlendState], blendFactor, 0xffffffff);
		}
	}
};