#pragma once

#include "SettingsManager.h"

// Game の統括処理が SettingsManager の格納詳細を公開せずに済むよう、
// アプリケーション設定と、その永続化・表示に伴う作用を所有する。
class GameSettingsRuntime final
{
public:
	void Initialize();
	void ApplyDisplaySettings();
	void ToggleFullscreen();
	void SaveIfDirty();

	const GameSettings& Current() const;
	bool Replace(const GameSettings& settings);

	bool IsVibrationEnabled() const;
	bool IsScreenFlashEnabled() const;
	bool IsCameraShakeEnabled() const;
	bool IsCollisionImpactEffectsEnabled() const;
	bool IsHeavyChainEffectsEnabled() const;
	bool IsEnemyHitFlashEnabled() const;
	bool IsDefeatVfxEnabled() const;
	bool IsMultiDefeatEffectsEnabled() const;
	bool IsFrameTimeMeasurementEnabled() const;
	int GetDecorativeRingAmount() const;
	const EnemyHpDisplaySettings& GetEnemyHpDisplaySettings() const;

private:
	SettingsManager m_Manager;
};
