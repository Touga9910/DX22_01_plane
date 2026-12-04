#pragma once

#include "json/json_fwd.hpp"

#include <cstdint>
#include <string>

class Game;
struct StageData;

// MCP コマンド処理は限定した特権的な変更を要求できるが、
// Game の物理的なメンバー構成には依存させない。ここでは要求を命名して
// 範囲を限定し、通常のゲーム操作は引き続き Game の公開された
// 検証済みコマンドを通す。
class GameMcpCommands final
{
public:
	static nlohmann::json InspectStageLayout(
		const Game& game,
		const nlohmann::json& layout);
	static void ProposeStageLayout(
		Game& game,
		const nlohmann::json& layout,
		std::uint64_t expectedRevision);
	static float GetDefaultPlayerRadius(const Game& game);
	static void QueueNextStageOverride(Game& game, StageData stage);
	static void ClearNextStageOverride(Game& game);
	static void PrunePendingBallAdjustments(Game& game);
	static void DisableAutoPlayForExternalControl(Game& game);
	static bool HasValidationVariant(
		const Game& game,
		const std::string& variantId);
	static bool ApplyExtraMoneyReward(Game& game, int amount);
};
