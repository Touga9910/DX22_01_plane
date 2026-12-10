#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "BallStatus.h"

// プレイヤーボールの基本カテゴリを表す
// 個別のdefinitionIdとは別に、ビルド軸や共通処理の分類に使用
enum class BallCategory
{
	Standard,	// 標準カテゴリ
	Heavy,		// 重量カテゴリ
	Pierce,		// 貫通カテゴリ
	Bounce,		// 反射カテゴリ
	Anchor,		// アンカーカテゴリ
};

// BallCategoryを保存・データ参照用の文字列IDへ変換
// Standardおよび未定義値は"standard"を返す
/// <summary>
/// 球のカテゴリを保存用IDに変換し、不明なカテゴリには基本球のIDを返す。
/// </summary>
inline const char* BallCategoryId(BallCategory category)
{
	switch (category)
	{
	case BallCategory::Heavy: return "heavy";
	case BallCategory::Pierce: return "pierce";
	case BallCategory::Bounce: return "bounce";
	case BallCategory::Anchor: return "anchor";
	default: return "standard";
	}
}

// 文字列が現在対応しているBallCategoryのIDか判定
/// <summary>
/// 指定の文字列が対応済みの球カテゴリIDかを判定する。
/// </summary>
inline bool IsBallCategoryId(const std::string& categoryId)
{
	return categoryId == "standard" || categoryId == "heavy" ||
		categoryId == "pierce" || categoryId == "bounce" ||
		categoryId == "anchor";
}

// 文字列IDからBallCategoryを復元
// categoryIdが空または未対応の場合は旧データ互換のためdefinitionIdも確認し、
// どちらからも判定できない場合はStandardを返す
/// <summary>
/// カテゴリIDと球の定義IDからカテゴリを復元し、特定できない場合は基本球とする。
/// </summary>
inline BallCategory BallCategoryFromId(
	const std::string& categoryId,
	const std::string& definitionId = {})
{
	if (categoryId == "heavy") return BallCategory::Heavy;
	if (categoryId == "pierce") return BallCategory::Pierce;
	if (categoryId == "bounce") return BallCategory::Bounce;
	if (categoryId == "anchor") return BallCategory::Anchor;
	// categoryのない旧データは既存IDから安全に移行
	if (definitionId == "player_heavy") return BallCategory::Heavy;
	if (definitionId == "player_chain_impact" || definitionId == "player_collision_boost" ||
		definitionId == "player_lightweight") return BallCategory::Heavy;
	if (definitionId == "player_pierce" || definitionId == "player_refractive_pierce" ||
		definitionId == "player_pierce_finisher" ||
		definitionId == "player_minion_finisher")
		return BallCategory::Pierce;
	if (definitionId == "player_bounce" || definitionId == "player_cushion_charge" ||
		definitionId == "player_ricochet_finisher" || definitionId == "player_reflection_setup")
		return BallCategory::Bounce;
	if (definitionId == "player_anchor" || definitionId == "player_stop_shield" ||
		definitionId == "player_anchor_finisher" || definitionId == "player_origin_anchor")
		return BallCategory::Anchor;
	return BallCategory::Standard;
}

inline bool IsEventExclusiveBall(std::string_view id)
{
    return id == "player_healing" || id == "player_vampire" ||
        id == "player_ultimate_standard" || id == "player_ultimate_guard";
}

inline int EventBallCollisionHealing(std::string_view id, int attack, int impact, bool direct)
{
    if (id == "player_healing") return direct ? attack : impact;
    if (id == "player_vampire" && direct) return attack >= 4 ? 2 : 1;
    return 0;
}

namespace AxisStackGeneration
{
    /// <summary>
    /// 重量カテゴリまたは能力設定によって移動距離の重量スタックを得るかを返す。
    /// </summary>
    inline bool HeavyDistance(BallCategory category, const BallStatus& status)
    {
        return category == BallCategory::Heavy || status.abilities.heavyDistanceStacks;
    }

    /// <summary>
    /// 反射カテゴリの最低保証を反映した反射スタックの加算量を返す。
    /// </summary>
    inline int ReflectionAmount(BallCategory category, const BallStatus& status)
    {
        return category == BallCategory::Bounce
            ? (std::max)(1, status.cushionStackGenerateAmount) : status.cushionStackGenerateAmount;
    }

    /// <summary>
    /// 反射カテゴリの最低保証を反映した反射回数の上限を返す。
    /// </summary>
    inline int ReflectionLimit(BallCategory category, const BallStatus& status)
    {
        return category == BallCategory::Bounce
            ? (std::max)(1, status.cushionReflectionLimit) : status.cushionReflectionLimit;
    }

    /// <summary>
    /// アンカーカテゴリの最低保証を反映したアンカースタックの加算量を返す。
    /// </summary>
    inline int AnchorAmount(BallCategory category, const BallStatus& status)
    {
        return category == BallCategory::Anchor
            ? (std::max)(1, status.anchorEnemyStackGenerate) : status.anchorEnemyStackGenerate;
    }
}

// 各強化段階で適用するボール性能一式を表す
using BallUpgradeStep = BallStatus;

// プレイヤーのデッキに含まれる、ボール1個分の実行時データ
// 定義ID・個体ID・現在性能・強化段階ごとの性能をまとめて保持
struct PlayerBallData
{
	static constexpr int MaxUpgradeLevel = 2;	// ボール1個が到達できる最大強化段階

	std::string definitionId = "player_default";					// ボール定義を識別するID
	BallCategory category = BallCategory::Standard;					// このボールが属するビルドカテゴリ
	std::uint64_t instanceId = 0;									// デッキ内の個体を識別するID(未割り当て時は0)
	BallStatus status{};											// 現在適用されているボール性能
	std::array<BallUpgradeStep, MaxUpgradeLevel> upgradeTable{};	// +1、+2で適用する固定性能
	int upgradeLevel = 0;											// 現在の強化段階

	// 現在の強化段階から、さらに強化可能か判定
	/// <summary>
	/// 現在の強化段階が強化可能な範囲にあるかを判定する。
	/// </summary>
	bool CanUpgrade() const
	{
		return upgradeLevel >= 0 && upgradeLevel < MaxUpgradeLevel;
	}
};
