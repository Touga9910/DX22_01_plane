#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

struct EncounterThreatInput
{
	std::string stageId;
	std::vector<std::string> enemyIds;
	bool usesMcpOverride = false;
	bool usesDenseAutoLayout = false;
};

struct EncounterThreatSnapshot
{
	std::string layoutSource;
	float baseBudget = 0.0f;
	float layoutMultiplier = 1.0f;
	float actualBudget = 0.0f;
	std::optional<float> targetBudget;
};

// 遭遇戦の脅威度の調整を所有し、バランスログへ書き込む不変の値を評価する。
// ステージ選択の決定や戦闘値の変更は行わない。
class GameEncounterBalance final
{
public:
	void Load(const std::string& filePath);
	EncounterThreatSnapshot Evaluate(const EncounterThreatInput& input) const;

private:
	std::unordered_map<std::string, float> m_EnemyThreatCosts;
	std::unordered_map<std::string, float> m_StageThreatTargets;
	float m_StageDataLayoutMultiplier = 1.0f;
	float m_DenseLayoutMultiplier = 1.25f;
	float m_McpLayoutMultiplier = 1.0f;
};
