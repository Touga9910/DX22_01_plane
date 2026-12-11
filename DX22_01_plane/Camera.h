#pragma once

#include	<SimpleMath.h>
#include "RenderViewOverride.h"
//#include "input.h"

/// @brief 共有カメラの位置・注視点・ビュー行列と、画面座標への変換を管理する。
/// @details GetInstance() で取得する単一インスタンスを使用する。通常の見下ろし更新と、
/// 台の表示領域から視点を計算する戦闘ビュー更新を提供する。
/// @note 描画時の一時的な視点上書きは GetPosition() と SetCamera(0) が参照する。
/// 保存済みの注視点・ビュー行列や、投影・逆投影の計算へは自動で適用しない。
class Camera {
private:
	DirectX::SimpleMath::Vector3	m_Position = DirectX::SimpleMath::Vector3(0.0f, 0.0f, 0.0f);
	DirectX::SimpleMath::Vector3	m_Target{};
	DirectX::SimpleMath::Matrix		m_ViewMatrix{};

	// カメラの移動関連の変数
	float m_CameraDirection = 0;	// カメラの角度
	float m_CameraDistanceY = 150;	// カメラのY座標の距離
	float m_TargetDistanceY = 150;	// カメラが向かってほしい目的地（Lerp実装で徐々に近づけるため）

	// ズーム関連の変数
	static constexpr float ZOOM_SPEED = 2.0f;					// ズームの速さ
    static constexpr float MIN_DISTANCE = 30.0f;				// ズームの限界（最近地点）
    static constexpr float MAX_DISTANCE = 500.0f;				// ズームの限界（最遠地点）
    static constexpr float ZOOM_INTERPOLATION_SPEED = 0.1f;		// ズームの適応速度（0.0f～1.0fの範囲で指定）

	//シングルトン構成化
	Camera();
	~Camera();

	// 共有カメラのコピー生成を禁止する。
	Camera(const Camera&) = delete;
	// 共有カメラのコピー代入を禁止する。
	Camera& operator=(const Camera&) = delete;



public:
	/// @brief 共有カメラを取得する。
	/// @return 初回呼び出しで生成したカメラへの借用参照。
	/// @note 呼び出し側で破棄しない。視点の初期設定には別途 Init() を使用する。
	static Camera& GetInstance()
	{
		static Camera instance;
		return instance;
	}

	/// @brief 位置・注視点・高さと戦闘ビューの設定を初期状態へ戻す。
	/// @details 通常視点の位置と注視点を設定し、高さを150へ戻す。戦闘ビューは真上からの表示に戻す。
	/// @note ビュー行列はここでは再計算しない。_DEBUG ビルドでは角度の明示指定も解除する。
	void Init();
	/// @brief 現在の注視点と高さから通常視点の位置・ビュー行列を更新する。
	/// @details 保存している戦闘用ビューポートをクリアし、RefreshPosition() と UpdateViewMatrix() を呼ぶ。
	/// @note 戦闘ビュー用の位置計算には UpdateBattleView() を使用する。
	void Update();
	/// @brief 指定した注視点を設定し、通常視点の位置・ビュー行列を更新する。
	/// @param[in] targetPos 保持する注視点のワールド座標。
	/// @note 引数なしの Update() を経由するため、戦闘用ビューポートもクリアする。
	void Update(const DirectX::SimpleMath::Vector3& targetPos);
	/// @brief 投影・逆投影に使用する画面上の矩形。
	/// @details 単位はピクセル。左上を基準とし、Xは右向き、Yは下向きを正とする。
	struct Viewport
	{
		float x = 0.0f/**< 左端の画面X座標（ピクセル）。 */, y = 0.0f/**< 上端の画面Y座標（ピクセル）。 */, width = 0.0f/**< 幅（ピクセル）。 */, height = 0.0f/**< 高さ（ピクセル）。 */;
	};

	/// @brief 戦闘ビューに斜め視点を選択しているかを取得する。
	/// @retval true 斜め視点を選択している。
	/// @retval false 真上からの視点を選択している。
	/// @note 選択状態を返すだけで、現在の保存済みビュー行列を調べる処理ではない。
	bool IsBattleViewOblique() const noexcept;
	/// @brief 戦闘ビューの真上・斜めの選択を切り替える。
	/// @note 視点・ビュー行列はここでは更新しない。反映には UpdateBattleView() を呼ぶ。
	/// _DEBUG ビルドでは角度の明示指定も解除する。
	void ToggleBattleView() noexcept;
#if defined(_DEBUG)
	/// @brief 戦闘ビューへ明示指定する角度（度）。
	/// @note _DEBUG ビルドでのみ利用できる。
	struct BattleCameraAngles
	{
		float pitch = 0.0f/**< 真下を見る向きからの傾き（度）。 */, yaw = 0.0f/**< 水平方向の方位角（度）。 */, roll = 0.0f/**< 視線回りの回転角（度）。 */;
	};
	/// @brief 明示指定する傾きの絶対値の上限（度、_DEBUG ビルド専用）。
	static constexpr float DebugPitchLimit = 80.0f;
	/// @brief 明示指定する方位角・視線回り回転の絶対値の上限（度、_DEBUG ビルド専用）。
	static constexpr float DebugRotationLimit = 180.0f;
	/// @brief 明示指定した戦闘角度、または選択中のプリセット角度を取得する。
	/// @return 角度の値。明示指定がなければ、真上・斜めの選択に対応する角度を返す。
	/// @note _DEBUG ビルド専用。表示中のビュー行列から角度を逆算する処理ではない。
	BattleCameraAngles GetDebugBattleAngles() const noexcept;
	/// @brief 戦闘ビューへ使用する角度を明示指定する。
	/// @param[in] angles 指定角度（度）。傾きは DebugPitchLimit、方位角・視線回り回転は DebugRotationLimit の範囲へ制限する。
	/// @note 非有限の成分は現在の指定値またはプリセット値を維持する。ビュー行列の反映には UpdateBattleView() を呼ぶ。
	/// _DEBUG ビルドでのみ利用できる。
	void SetDebugBattleAngles(const BattleCameraAngles& angles) noexcept;
	/// @brief 戦闘角度の明示指定を解除して、プリセットを使用する状態へ戻す。
	/// @note _DEBUG ビルド専用。保存済みの位置・ビュー行列は変更しない。
	void ResetDebugBattleAngles() noexcept;
	/// @brief 戦闘角度が明示指定されているかを取得する。
	/// @retval true 明示指定が存在する。角度がすべて0でもtrueとなる。
	/// @retval false プリセットを使用する。
	/// @note _DEBUG ビルドでのみ利用できる。
	bool HasDebugBattleAngles() const noexcept;
#endif
	/// @brief 描画領域に台が収まる戦闘視点の位置・ビュー行列を計算する。
	/// @details 描画コンテキストからビューポート1件を取得し、真上・斜めの選択と保持する注視点を使う。
	/// 取得できない領域は GetViewport() のアプリケーション全体への代替で扱う。
	/// @note _DEBUG ビルドで角度が明示指定されていれば、その向きを使う。
	/// 内部状態を更新するだけで、レンダラーへの行列設定は SetCamera() が担当する。
	void UpdateBattleView();
	/// @brief 投影・逆投影に使用する描画領域を取得する。
	/// @return 最後に取得した戦闘用領域の幅・高さが正ならその領域、それ以外はアプリケーション全体の矩形。
	/// @note この呼び出しで描画コンテキストを再照会することはない。アプリケーションの幅・高さが0なら戻り値も0となり得る。
	Viewport GetViewport() const noexcept;
	/// @brief 現在の描画領域の縦横比から左手系の透視投影行列を作成する。
	/// @return 戦闘用の視野角・近遠クリップ距離を使った透視投影行列。
	/// @note 幅・高さは計算時に最低1として扱う。描画時の視点上書きは参照しない。
	DirectX::SimpleMath::Matrix GetProjectionMatrix() const;
	/// @brief 保存済みビュー行列と透視投影を使ってワールド座標を画面へ投影する。
	/// @param[in] position 投影するワールド座標。
	/// @param[out] screen 成功時の画面座標（ピクセル）。失敗時は値を変更しない。
	/// @retval true 有限な投影結果が得られ、深度が0以上1以下となった。
	/// @retval false 描画領域が正の大きさを持たない、投影結果が非有限、または深度が範囲外となった。
	/// @note X・Yが描画領域内にあることは判定しない。描画時の視点上書きも参照しない。
	bool TryProjectToViewport(const DirectX::SimpleMath::Vector3& position,
		DirectX::SimpleMath::Vector2& screen) const;
	/// @brief 画面位置から視線を求め、ワールドの水平面との交点を計算する。
	/// @param[in] mouseX 画面上のX座標（ピクセル）。描画領域の範囲へ制限する。
	/// @param[in] mouseY 画面上のY座標（ピクセル）。描画領域の範囲へ制限する。
	/// @param[in] planeY 交差させる水平面のワールドY座標。
	/// @param[out] position 成功時の交点。失敗時は値を変更しない。
	/// @retval true 近クリップ面から視線方向に水平面との交点が求まった。
	/// @retval false 描画領域が不正、視線のY成分がほぼ0、または交差係数が負・非有限となった。
	/// @note 交点を遠クリップ面までの区間には制限しない。描画時の視点上書きは参照しない。
	bool TryUnprojectToPlane(float mouseX, float mouseY, float planeY,
		DirectX::SimpleMath::Vector3& position) const;
    // 任意の描画領域と視点を使う。タイトルと戦闘で同じ逆投影を共有する。
    static bool TryUnprojectToPlane(float mouseX, float mouseY, float planeY,
        const Viewport& viewport, const DirectX::SimpleMath::Matrix& view,
        const DirectX::SimpleMath::Matrix& projection, DirectX::SimpleMath::Vector3& position);
	/// @brief 描画モードに対応するビュー行列・射影行列をレンダラーへ設定する。
	/// @param[in] mode 0は3D透視投影、1は画面サイズの2D正射影。それ以外では設定を変更しない。
	/// @note modeが0で描画時の視点上書きがあれば、そのビュー・射影行列を優先する。
	/// カメラ内部の位置・ビュー行列は更新しない。
	void SetCamera(int mode = 0);
	/// @brief カメラの終了処理用の入口。
	/// @note 現在の実装では状態やリソースを変更しない。
	void Uninit();
	/// @brief 保存済みの位置と注視点から、左手系のビュー行列を計算する。
	/// @note 上方向にはワールドのY軸正方向を使用し、描画時の視点上書きは参照しない。
	void UpdateViewMatrix();

	/// @brief 描画時に使用するカメラ位置を取得する。
	/// @return 視点上書きがあればそのeye、それ以外は保存済みの位置のコピー。
	DirectX::SimpleMath::Vector3 GetPosition() { return RenderViewOverride::current ? RenderViewOverride::current->eye : m_Position; }
	/// @brief カメラが保持している注視点を取得する。
	/// @return 保存済み座標のコピー。戦闘ビューで補正した後の注視点を返すものではない。
	DirectX::SimpleMath::Vector3 GetTarget() const{	return m_Target; }
	/// @brief 保存済みのビュー行列を取得する。
	/// @return 行列のコピー。描画時の視点上書きは適用しない。
	DirectX::SimpleMath::Matrix GetViewMatrix() const { return m_ViewMatrix; }

	/// @brief 注視点を保持し、通常視点の位置だけを更新する。
	/// @param[in] target 保持する座標。通常更新では注視点、戦闘ビューでは台中心へ加えるオフセットとして使う。
	/// @note ビュー行列は再計算しない。反映には Update()、UpdateViewMatrix()、または UpdateBattleView() を呼ぶ。
	void SetTarget(DirectX::SimpleMath::Vector3 target);

	/// @brief 保存している水平角を取得する。
	/// @return 水平角（ラジアン）。現在のビュー行列から逆算する値ではない。
	float GetCameraDirection() { return m_CameraDirection; }

	/// @brief 通常視点の高さを設定し、位置だけを更新する。
	/// @param[in] dist 注視点からのワールドY方向の差。
	/// @note 範囲制限や有限値の検証、ビュー行列の再計算は行わない。
	void SetDistanceY(float dist);

	/// @brief 保存済みの注視点へ、保持する高さとZ方向-0.1の差を加えて位置を更新する。
	/// @note ビュー行列やビューポートは変更しない。
	void RefreshPosition();
};