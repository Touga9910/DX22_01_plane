#pragma once

#include <memory>

struct StageData;

// 外部から渡されたステージ配置を、Game の統括機能とは独立して所有する.
// MCP とデバッグ設定は、同じ待機列・現在状態の生存期間を共有する.
class GameStageOverrideState final
{
private:
	struct Impl;
	std::unique_ptr<Impl> m_Impl;

public:
	GameStageOverrideState();
	~GameStageOverrideState();

	/// <summary>
	/// 内部状態の所有権が重複するコピー構築を禁止する。
	/// </summary>
	GameStageOverrideState(const GameStageOverrideState&) = delete;
	/// <summary>
	/// 内部状態の所有権が重複するコピー代入を禁止する。
	/// </summary>
	GameStageOverrideState& operator=(const GameStageOverrideState&) = delete;

	void Queue(StageData stage);
	void ClearQueued();
	const StageData* Queued() const;

	StageData* PromoteQueuedToCurrent();
	void ClearCurrent();
	bool HasCurrent() const;
	const StageData* Current() const;
};
