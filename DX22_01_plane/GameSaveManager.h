#pragma once

#include "GameTypes.h"

#include <string>

struct GameRunRestoreRequest;
struct GameRunSaveSnapshot;

// セーブ文書の検証と移行に必要な値。これを Game から分離することで、
// 既存の移行ルールを維持しながら、永続化の層が実行時の
// 統括処理へ直接アクセスすることを防ぐ。
struct GameRunLoadRules
{
	bool enduranceMode = false;
	int normalRouteAreaGoal = 0;
	int relicCount = 0;
	int ballCatalogCount = 0;
};

struct RunSaveInfo
{
	bool exists = false;
	bool valid = false;
	int floor = 1;
	int currentHp = 0;
	int maxHp = 0;
	int money = 0;
	std::string savedAt;
	std::string error;
};

class GameSaveManager final
{
public:
	static RunSaveInfo Inspect();
	static bool Save(
		const GameRunSaveSnapshot& snapshot,
		SceneType resumeScene,
		bool debugMode,
		bool restActionUsed,
		std::string& message);
	static bool Load(
		const GameRunLoadRules& rules,
		GameRunRestoreRequest& request,
		std::string& message);
	static bool Remove(std::string* error = nullptr);
};
