#pragma once

#include "TableConfig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

/// @brief 上部HUDを避ける盤面表示領域と、台の外形に必要なカメラ距離・上下位置を計算する。
/// @details 画面寸法と余白は呼び出し側の画面座標のピクセル単位、距離・上下オフセットはワールド単位で扱う。
/// 角度定数は度、投影の傾斜と三角関数の値は無次元である。描画領域やカメラ、GPUの状態を変更しない。
/// @note カメラはビューポート全体へ描画し、選択判定と予測も同じ投影を使うことを想定する。
/// 既定構築値だけで画面に整合した結果は保証しないため、表示条件に応じて計算関数を使う。
/// @note 寸法の下限補正は入力全体の有限性検査ではない。極端な入力に対して、有限値や遠方クリップ面への収まりを保証するものではない。
struct BattleViewportLayout
{
	static constexpr float VerticalFieldOfViewDegrees = 45.0f;///< @brief 透視投影で使う縦の視野角（度）。
	static constexpr float ObliqueElevationDegrees = 65.0f;///< @brief oblique 指定時の、水平面からの視点の仰角（度）。
	static constexpr float NearPlane = 1.0f;///< @brief カメラ投影の近方クリップ距離（ワールド単位）。距離計算の横方向制約にも使う。
	static constexpr float FarPlane = 1000.0f;///< @brief カメラ投影の遠方クリップ距離（ワールド単位）。この値で計算距離の上限は設定しない。
	static constexpr float BottomHudMargin = 16.0f;///< @brief 手札の山や準備パネルを画面下から離す余白（px）。HUD配置側が使い、この型の計算本体では使わない。

	/// @brief 画面高さの6%を基準に、手札の山の表示高さを求める。
	/// @param[in] height 表示領域の高さ（px）。
	/// @return height の6%を52から60pxの範囲へ制限した高さ。
	/// @pre height は有限値であること。
	/// @note noexcept は有限性の検査や、不正値を拒否することを意味しない。
	static float CalculatePileHeight(float height) noexcept
	{
		return std::clamp(height * 0.06f, 52.0f, 60.0f);
	}

	float viewportWidth = 1.0f;///< @brief 計算に使った幅（px）。CalculateForAxes() で入力幅と1の大きい方を設定する。
	float viewportHeight = 1.0f;///< @brief 計算に使った高さ（px）。CalculateForAxes() で入力高さと1の大きい方を設定する。
	float hudHeight = 46.0f;///< @brief 上部HUDの高さ（px）。計算時はビューポート高さの5.2%を46から56pxへ制限する。
	float stagePadding = 8.0f;///< @brief 盤面表示領域の周囲に確保する余白（px）。画面の短辺に応じて決める。
	float stageTop = 54.0f;///< @brief 盤面表示に利用する領域の上端（ビューポート内のY座標、px）。
	float stageBottom = 1.0f;///< @brief 盤面表示に利用する領域の下端（ビューポート内のY座標、px）。
	float cameraDistance = 150.0f;///< @brief 計算した視点と注視点の距離（ワールド単位）。通常の有効な条件では80以上にする。
	float cameraCenterOffset = 0.0f;///< @brief 台の中心を基準に、注視点を視点の上方向へずらす量（ワールド単位）。
	float cameraElevationSin = 1.0f;///< @brief Calculate() が設定する仰角の正弦。CalculateForAxes() 単独では既定値1のまま。
	float cameraElevationCos = 0.0f;///< @brief Calculate() が設定する仰角の余弦。CalculateForAxes() 単独では既定値0のまま。

	/// @brief 真上または既定の斜め視点の軸を作り、盤面の表示領域とカメラ配置を求める。
	/// @param[in] width ビューポートの幅（px）。計算では1以上に補正する。
	/// @param[in] height ビューポートの高さ（px）。計算では1以上に補正する。
	/// @param[in] oblique true なら ObliqueElevationDegrees の仰角、false なら真上からの視点を使う。
	/// @param[in] viewportTop 呼び出し側の画面座標におけるビューポート上端のY（px）。上部HUDとの重なり量に使う。
	/// @return CalculateForAxes() の結果に、選択した仰角の正弦・余弦を設定した値。
	/// @pre width、height、viewportTop は有限値であること。
	/// @details right をワールドX方向、up と forward を選択した仰角から構成し、上下の中心位置は自動で選ぶ。
	/// @note カメラ行列や実際のビューポートを設定する関数ではない。得た値はカメラとHUD配置へ渡して使う。
	static BattleViewportLayout Calculate(float width, float height,
		bool oblique = false, float viewportTop = 0.0f) noexcept
	{
		constexpr float radiansPerDegree = 3.14159265358979323846f / 180.0f;
		constexpr float elevation = ObliqueElevationDegrees * radiansPerDegree;
		const float elevationSin = oblique ? std::sin(elevation) : 1.0f;
		const float elevationCos = oblique ? std::cos(elevation) : 0.0f;
		auto result = CalculateForAxes(width, height, viewportTop,
			{1.0f, 0.0f, 0.0f}, {0.0f, elevationCos, elevationSin},
			{0.0f, -elevationSin, elevationCos});
		result.cameraElevationSin = elevationSin;
		result.cameraElevationCos = elevationCos;
		return result;
	}

	/// @brief 指定した視点の軸へ台の外形8頂点を投影し、必要な距離と上下の注視点オフセットを求める。
	/// @param[in] width ビューポートの幅（px）。計算では1以上に補正する。
	/// @param[in] height ビューポートの高さ（px）。計算では1以上に補正する。
	/// @param[in] viewportTop 呼び出し側の画面座標におけるビューポート上端のY（px）。
	/// @param[in] right 視点の右方向を表す、ワールド座標の3成分。
	/// @param[in] up 視点の上方向を表す、ワールド座標の3成分。
	/// @param[in] forward 視線の前方向を表す、ワールド座標の3成分。
	/// @param[in] fixedCenterSlope 指定時に維持する台中心の縦方向の投影傾斜（無次元）。結果の -cameraCenterOffset / cameraDistance に対応する。
	/// @return HUDを避ける画面領域、カメラ距離、注視点の上下オフセットを格納した値。
	/// @pre 寸法・上端・軸成分は有限で、軸はカメラの向きと一致する正規直交基底であること。
	/// fixedCenterSlope を指定する場合は有限で、内部で求める下端と上端の投影傾斜の間に置き、距離計算の分母を0にしないこと。
	/// @details X/Zは台の外寸の半分に2を足した正負の位置、Yは-4と4とする8頂点の箱を使う（ワールド単位）。
	/// 視野角と画面余白から横・上・下の制約を計算し、距離を少なくとも80にする。傾斜の指定がなければ、
	/// 上下の制約を満たすオフセット区間の中点を使う。指定があれば cameraCenterOffset = -fixedCenterSlope * cameraDistance とする。
	/// @note 軸の正規化・直交化、入力全体の有限性検査、傾斜の範囲検査は行わない。寸法の下限補正だけを安全性の保証としない。
	/// @note cameraElevationSin と cameraElevationCos は計算し直さず、既定値1と0を返す。
	/// 任意の軸を与えた場合の向きは呼び出し側で保持し、この2値から復元しない。
	static BattleViewportLayout CalculateForAxes(float width, float height, float viewportTop,
		const std::array<float, 3>& right, const std::array<float, 3>& up,
		const std::array<float, 3>& forward,
		std::optional<float> fixedCenterSlope = std::nullopt) noexcept
	{
		BattleViewportLayout result{};
		result.viewportWidth = (std::max)(1.0f, width);
		result.viewportHeight = (std::max)(1.0f, height);
		result.hudHeight = std::clamp(
			result.viewportHeight * 0.052f, 46.0f, 56.0f);
		const float shorterSide = (std::min)(result.viewportWidth, result.viewportHeight);
		result.stagePadding = (std::min)(shorterSide * 0.125f,
			std::clamp(shorterSide * 0.012f, 8.0f, 14.0f));
		const float hudOverlap = (std::max)(0.0f, result.hudHeight - viewportTop);
		result.stageTop = (std::min)(result.viewportHeight * 0.45f, hudOverlap) + result.stagePadding;
		result.stageBottom = result.viewportHeight - result.stagePadding;

		constexpr float radiansPerDegree = 3.14159265358979323846f / 180.0f;
		const float tanHalfFov = std::tan(VerticalFieldOfViewDegrees * radiansPerDegree * 0.5f);
		const float topSlope = (1.0f - 2.0f * result.stageTop / result.viewportHeight) * tanHalfFov;
		const float bottomSlope = (1.0f - 2.0f * result.stageBottom / result.viewportHeight) * tanHalfFov;
		const float sideSlope = (result.viewportWidth - 2.0f * result.stagePadding) * tanHalfFov /
			result.viewportHeight;

		// 高さも含めたレールとポケットの外形を収める。傾斜視点では、手前と奥の
		// レールで遠近法による倍率が異なる.
		constexpr float halfWidth = TableConfig::TABLE_OUTER_WIDTH * 0.5f + 2.0f;
		constexpr float halfDepth = TableConfig::TABLE_OUTER_DEPTH * 0.5f + 2.0f;
		float widthDistance = 0.0f;
		float topConstraint = -(std::numeric_limits<float>::max)();
		float bottomConstraint = (std::numeric_limits<float>::max)();
		for (float x : {-halfWidth, halfWidth})
		{
			for (float y : {-4.0f, 4.0f})
			{
				for (float z : {-halfDepth, halfDepth})
				{
					const auto component = [&](const std::array<float, 3>& axis) {
						return x * axis[0] + y * axis[1] + z * axis[2];
					};
					const float depthOffset = component(forward);
					const float vertical = component(up);
					const float horizontal = std::abs(component(right));
					widthDistance = (std::max)(widthDistance,
						(std::max)(horizontal / sideSlope, NearPlane) - depthOffset);
					topConstraint = (std::max)(topConstraint, vertical - topSlope * depthOffset);
					bottomConstraint = (std::min)(bottomConstraint, vertical - bottomSlope * depthOffset);
				}
			}
		}
		if (fixedCenterSlope)
		{
			// 開始時プリセットの画面位置にテーブル中心を保つ.
			const float topDistance = topConstraint / (topSlope - *fixedCenterSlope);
			const float bottomDistance = -bottomConstraint / (*fixedCenterSlope - bottomSlope);
			result.cameraDistance = (std::max)({80.0f, widthDistance, topDistance, bottomDistance});
			result.cameraCenterOffset = -*fixedCenterSlope * result.cameraDistance;
			return result;
		}
		const float heightDistance = (topConstraint - bottomConstraint) / (topSlope - bottomSlope);
		result.cameraDistance = (std::max)({80.0f, widthDistance, heightDistance});
		const float minOffset = topConstraint - topSlope * result.cameraDistance;
		const float maxOffset = bottomConstraint - bottomSlope * result.cameraDistance;
		result.cameraCenterOffset = (minOffset + maxOffset) * 0.5f;
		return result;
	}
};
