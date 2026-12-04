#pragma once
#include "DebugBattleSetup.h"
#include "DebugRunSetup.h"
#include <filesystem>

// ショット途中のチェックポイントではなく、再現可能なラン開始設定。
struct DebugRunPreset
{
    DebugRunSetup run;
    DebugBattleSetup battle;

    nlohmann::json ToJson() const;
    static DebugRunPreset FromJson(const nlohmann::json& value,
        const std::vector<PlayerBallData>& balls, const std::vector<EnemyData>& enemies,
        const std::vector<StageData>& stages);
};

struct DebugRunPresetComparisonRow
{
    std::string key;
    std::string label;
    std::string before;
    std::string after;
    bool changed = false;
};

// 検証済み記録を読み取り専用で比較する。デッキ枠は保存時の順序を維持し、
// 生成されたインスタンス ID の違いをゲームプレイの差とはみなさない。
std::vector<DebugRunPresetComparisonRow> CompareDebugRunPresets(
    const DebugRunPreset& before, const DebugRunPreset& after);

class DebugRunPresetStore
{
public:
    static std::vector<std::string> List(const std::filesystem::path& path);
    static nlohmann::json Load(const std::filesystem::path& path, const std::string& name);
    static void Save(const std::filesystem::path& path, const std::string& name,
        const nlohmann::json& preset);
    static void Rename(const std::filesystem::path& path, const std::string& oldName,
        const std::string& newName);
    static void Duplicate(const std::filesystem::path& path, const std::string& sourceName,
        const std::string& newName);
    static void Delete(const std::filesystem::path& path, const std::string& name);
};
