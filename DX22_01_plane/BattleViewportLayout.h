#pragma once

#include "TableConfig.h"

#include <algorithm>
#include <cmath>
#include <limits>

// Keeps the battle table inside the screen area below the persistent top HUD.
// The camera still renders to the full viewport, so picking and prediction keep
// using the same projection as the visible table.
struct BattleViewportLayout
{
	static constexpr float VerticalFieldOfViewDegrees = 45.0f;
	static constexpr float NearPlane = 1.0f;
	static constexpr float FarPlane = 1000.0f;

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
		if (oblique)
		{
			constexpr float elevation = 65.0f * radiansPerDegree;
			result.cameraElevationSin = std::sin(elevation);
			result.cameraElevationCos = std::cos(elevation);
		}
		const float tanHalfFov = std::tan(VerticalFieldOfViewDegrees * radiansPerDegree * 0.5f);
		const float topSlope = (1.0f - 2.0f * result.stageTop / result.viewportHeight) * tanHalfFov;
		const float bottomSlope = (1.0f - 2.0f * result.stageBottom / result.viewportHeight) * tanHalfFov;
		const float sideSlope = (result.viewportWidth - 2.0f * result.stagePadding) * tanHalfFov /
			result.viewportHeight;

		// Fit the rail and pocket envelope including height. Near and far rails
		// have different perspective scale in the tilted view.
		constexpr float halfWidth = TableConfig::TABLE_OUTER_WIDTH * 0.5f + 2.0f;
		constexpr float halfDepth = TableConfig::TABLE_OUTER_DEPTH * 0.5f + 2.0f;
		float nearestDepthOffset = (std::numeric_limits<float>::max)();
		float topConstraint = -(std::numeric_limits<float>::max)();
		float bottomConstraint = (std::numeric_limits<float>::max)();
		for (float y : {-4.0f, 4.0f})
		{
			for (float z : {-halfDepth, halfDepth})
			{
				const float depthOffset = -y * result.cameraElevationSin + z * result.cameraElevationCos;
				const float vertical = y * result.cameraElevationCos + z * result.cameraElevationSin;
				nearestDepthOffset = (std::min)(nearestDepthOffset, depthOffset);
				topConstraint = (std::max)(topConstraint, vertical - topSlope * depthOffset);
				bottomConstraint = (std::min)(bottomConstraint, vertical - bottomSlope * depthOffset);
			}
		}
		const float widthDistance = halfWidth / sideSlope - nearestDepthOffset;
		const float heightDistance = (topConstraint - bottomConstraint) / (topSlope - bottomSlope);
		result.cameraDistance = (std::max)({80.0f, widthDistance, heightDistance});
		const float minOffset = topConstraint - topSlope * result.cameraDistance;
		const float maxOffset = bottomConstraint - bottomSlope * result.cameraDistance;
		result.cameraCenterOffset = (minOffset + maxOffset) * 0.5f;
		return result;
	}
};
