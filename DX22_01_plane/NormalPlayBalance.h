#pragma once

#include <string>
#include <vector>

struct NormalPlayProgressRange final
{
	int minimumProgress = 1;
	int maximumProgress = 1;
	int enemyActionMaximumBudget = -1;
	std::vector<std::string> normalStageIds;
};

// 通常プレイで正式に使う、進行度に応じた戦闘条件を管理する.
// 既存のA/B比較ランの再現性を保つため、検証用の派生設定は分離しておく.
class NormalPlayBalance final
{
public:
	NormalPlayBalance();

	void Load(
		const std::string& filePath =
			"assets/data/normal_play_balance.json");

	int GetEnemyActionMaximumBudget(int progress) const;
	std::vector<std::string> GetAllowedNormalStageIds(int progress) const;
	std::string GetStagePoolId(int progress) const;
	/// <summary>
	/// バランス設定をデータファイルから読み込めたかを返す。
	/// </summary>
	bool IsLoadedFromData() const { return m_LoadedFromData; }

private:
	struct StagePool final
	{
		std::string id;
		int minimumProgress = 1;
		int maximumProgress = 1;
		std::vector<std::string> stageIds;
	};

	void ResetToSafeDefaults();
	const StagePool* FindStagePool(int progress) const;

	bool m_LoadedFromData = false;
	std::vector<NormalPlayProgressRange> m_AttackBudgetRanges;
	std::vector<StagePool> m_StagePools;
};
