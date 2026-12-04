#pragma once

#include "TableConfig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

// 上部に常時表示する HUD より下の画面領域に戦闘テーブルを収める.
// カメラは引き続きビューポート全体へ描画するため、選択判定と予測には
// 表示中のテーブルと同じ投影を使う.
struct BattleViewportLayout
{
	static constexpr float VerticalFieldOfViewDegrees = 45.0f;
	static constexpr float ObliqueElevationDegrees = 65.0f;
	static constexpr float NearPlane = 1.0f;
	static constexpr float FarPlane = 1000.0f;
	static constexpr float BottomHudMargin = 16.0f;

	static float CalculatePileHeight(float height) noexcept
	{
		return std::clamp(height * 0.06f, 52.0f, 60.0f);
	}

	float viewportWidth = 1.0f;
	float viewportHeight = 1.0f;
	float hudHeight = 46.0f;
	float stagePadding = 8.0f;
	float stageTop = 54.0f;
	float stageBottom = 1.0f;
	float cameraDistance = 150.0f;
	float cameraCenterOffset = 0.0f;
	float cameraElevationSin = 1.0f;
	float cameraElevationCos = 0.0f;

	/// <summary>
	/// 画面寸法からHUDの余白と盤面の表示領域を決め、全体が収まるカメラ位置を計算する。
	/// </summary>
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

	/// <summary>
	/// 視点の軸に合わせて台の八隅を投影し、必要な距離と上下の位置を求める。
	/// </summary>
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
