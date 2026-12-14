#pragma once

#include <string>
#include "SceneTransitionTiming.h"

enum class EnemyHpDisplayMode : int
{
	OverheadBar = 0,
	CircularGauge = 1,
	Hidden = 2,
};

enum class EnemyHpRingDrawLayer : int
{
	Background = 0,
	Foreground = 1,
};

struct EnemyHpDisplaySettings
{
	EnemyHpDisplayMode mode = EnemyHpDisplayMode::CircularGauge;
	float ringOffsetX = 0.0f;
	float ringOffsetY = 0.0f;
	float ringDiameterScale = 0.82f;
	float ringThickness = 4.0f;
	float ringOpacity = 0.92f;
	EnemyHpRingDrawLayer ringDrawLayer = EnemyHpRingDrawLayer::Foreground;
};

struct GameSettings
{
	SceneTransitionTiming sceneTransition{};
	float bgmVolume = 0.8f;
	float seVolume = 0.8f;
	bool vibrationEnabled = true;
	bool screenFlashEnabled = true;
	bool cameraShakeEnabled = true;
	bool collisionImpactEffectsEnabled = true;
	bool heavyChainEffectsEnabled = true;
	bool enemyHitFlashEnabled = true;
	bool defeatVfxEnabled = true;
	bool multiDefeatEffectsEnabled = true;
#if defined(DX22_DISTRIBUTION)
	bool frameTimeMeasurementEnabled = false;
#else
	bool frameTimeMeasurementEnabled = true;
#endif
	int decorativeRingAmount = 2;
	EnemyHpDisplaySettings enemyHpDisplay{};
	bool fullscreen = false;
	int resolutionIndex = 0;
};

class SettingsManager final
{
public:
	bool Load(const std::string& path = "saves/settings.json");
	bool Save(const std::string& path = "saves/settings.json");
	bool SaveIfDirty(const std::string& path = "saves/settings.json");
	void ApplyDisplaySettings();

	/// <summary>
	/// 現在の設定を読み取り専用の参照で返す。
	/// </summary>
	const GameSettings& Get() const { return m_Settings; }
	/// <summary>
	/// 設定を編集できる参照を返す。
	/// </summary>
	GameSettings& Edit() { return m_Settings; }
	/// <summary>
	/// 設定が変更され、保存が必要になったことを記録する。
	/// </summary>
	void MarkDirty() { m_Dirty = true; }
	/// <summary>
	/// 保存されていない設定変更があるかを返す。
	/// </summary>
	bool IsDirty() const { return m_Dirty; }

	static int GetResolutionCount();
	static const char* GetResolutionLabel(int index);

private:
	GameSettings m_Settings{};
	bool m_Dirty = false;
};
