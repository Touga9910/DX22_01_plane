#pragma once

#include "json/json.hpp"

#include <string>

class Game;

// ボスのショット探索結果を所有し、要求された計画ショットを選択する.
class BossShotPlanner final
{
public:
	nlohmann::json Evaluate(Game& game, bool includeOrdinary = false);
	bool Fire(
		Game& game,
		const std::string& candidateId,
		const std::string& stateKey, bool includeOrdinary = false);
	/// <summary>
	/// ボスのショット候補のキャッシュと識別キーを消去する。
	/// </summary>
	void Reset()
	{
		m_BossShotCache = nlohmann::json{};
		m_BossShotCacheKey.clear();
	}

private:
	nlohmann::json m_BossShotCache;
	std::string m_BossShotCacheKey;
};
