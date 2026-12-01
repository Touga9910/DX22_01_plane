#pragma once

#include "PlayerBallText.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <vector>

namespace BallUpgradePresentationData
{
    struct Change
    {
        const char* label;
        std::string before;
        std::string after;
    };

    namespace Detail
    {
        enum class Unit { Number, Multiplier, Percent };

        inline std::string Format(int value, Unit)
        {
            return std::to_string(value);
        }

        inline std::string Format(bool value, Unit)
        {
            return PlayerBallText::Utf8(value ? u8"あり" : u8"なし");
        }

        inline std::string Format(float value, Unit unit)
        {
            char buffer[192];
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer),
                value == 0.0f ? 0.0f : value, std::chars_format::fixed);
            std::string number(buffer, result.ptr);
            if (unit == Unit::Multiplier) return PlayerBallText::Utf8(u8"×") + number;
            if (unit == Unit::Number) return number;

            // Shift the decimal point without adding floating-point rounding noise.
            const auto point = number.find('.');
            if (point == std::string::npos) return number == "0" ? "0%" : number + "00%";
            number.erase(point, 1);
            const auto percentPoint = point + 2;
            if (number.size() < percentPoint) number.resize(percentPoint, '0');
            if (number.size() > percentPoint) number.insert(percentPoint, 1, '.');
            number.erase(0, (std::min)(number.find_first_not_of('0'), percentPoint - 1));
            return number + "%";
        }

        template<class T>
        std::string Format(const std::optional<T>& value, Unit unit)
        {
            return value ? Format(*value, unit) : PlayerBallText::Utf8(u8"—");
        }
    }

    inline std::vector<Change> GetChanges(const PlayerBallData& ball)
    {
        using Detail::Unit;
        std::vector<Change> changes;
        if (!ball.CanUpgrade()) return changes;

        const BallStatus& before = ball.status;
        const BallStatus after = NormalizeBallStatus(ball.upgradeTable[ball.upgradeLevel]);
        const auto compare = [&](const char8_t* label, auto current, auto next, Unit unit = Unit::Number)
        {
            if (current == next) return;
            changes.push_back({ PlayerBallText::Utf8(label),
                Detail::Format(current, unit), Detail::Format(next, unit) });
        };
        const auto field = [&](const char8_t* label, auto member, Unit unit = Unit::Number)
        {
            compare(label, before.*member, after.*member, unit);
        };
        const auto activeField = [&](const char8_t* label, float BallStatus::* member,
            bool activeBefore, bool activeAfter, Unit unit)
        {
            compare(label, activeBefore ? std::optional{before.*member} : std::nullopt,
                activeAfter ? std::optional{after.*member} : std::nullopt, unit);
        };

        field(u8"攻撃力", &BallStatus::attack);
        field(u8"追突力", &BallStatus::impactAttack);
        field(u8"ショット時のシールド", &BallStatus::shotShield);
        field(u8"敵同士の有効衝突で得るシールド", &BallStatus::enemyCollisionShield);
        field(u8"質量", &BallStatus::mass);
        field(u8"球の半径", &BallStatus::radius);
        field(u8"反発係数", &BallStatus::restitution);
        field(u8"摩擦係数", &BallStatus::friction);
        field(u8"押し出し倍率", &BallStatus::knockbackTransfer, Unit::Multiplier);

        compare(u8"移動距離による重量生成", AxisStackGeneration::HeavyDistance(ball.category, before),
            AxisStackGeneration::HeavyDistance(ball.category, after));
        compare(u8"距離で重量を生成できた時の追加数",
            before.abilities.heavyDistanceStacks ? before.eventStackGenerationBonus : 0,
            after.abilities.heavyDistanceStacks ? after.eventStackGenerationBonus : 0);
        compare(u8"敵の次のノックバックを強化", before.abilities.lightweight, after.abilities.lightweight);
        activeField(u8"敵の次のノックバック倍率", &BallStatus::lightweightKnockbackMultiplier,
            before.abilities.lightweight, after.abilities.lightweight, Unit::Multiplier);
        activeField(u8"敵に当たった際の自球の減速軽減", &BallStatus::lightweightSpeedLossReduction,
            before.abilities.lightweight, after.abilities.lightweight, Unit::Percent);
        compare(u8"敵への初回接触で生成する重量",
            before.abilities.lightweight ? 1 + before.eventStackGenerationBonus : 0,
            after.abilities.lightweight ? 1 + after.eventStackGenerationBonus : 0);

        compare(u8"敵を貫通", before.abilities.pierce, after.abilities.pierce);
        compare(u8"貫通後に屈折", before.abilities.pierce && before.abilities.refractAfterPierce,
            after.abilities.pierce && after.abilities.refractAfterPierce);
        compare(u8"1ショットで貫通できる基本回数",
            before.abilities.pierce ? before.pierceMaxUses : 0,
            after.abilities.pierce ? after.pierceMaxUses : 0);
        activeField(u8"貫通後の速度維持率", &BallStatus::pierceSpeedRetention,
            before.abilities.pierce, after.abilities.pierce, Unit::Percent);
        if (ball.category == BallCategory::Pierce)
            compare(u8"敵1体の貫通で生成する貫通スタック",
                before.abilities.pierce ? 1 + before.eventStackGenerationBonus : 0,
                after.abilities.pierce ? 1 + after.eventStackGenerationBonus : 0);

        const std::string& id = ball.definitionId;
        if (ball.category == BallCategory::Bounce || id == "player_cushion_charge")
        {
            compare(u8"壁反射1回で生成する反射スタック",
                AxisStackGeneration::ReflectionAmount(ball.category, before),
                AxisStackGeneration::ReflectionAmount(ball.category, after));
            compare(u8"反射スタックを生成できる回数",
                AxisStackGeneration::ReflectionLimit(ball.category, before),
                AxisStackGeneration::ReflectionLimit(ball.category, after));
        }
        compare(u8"次球の最初の壁反射で追加する反射スタック",
            before.abilities.reflectionSetup ? before.reflectionSetupAmount : 0,
            after.abilities.reflectionSetup ? after.reflectionSetupAmount : 0);

        compare(u8"敵に当たると自球が停止", before.abilities.anchor, after.abilities.anchor);
        activeField(u8"アンカーの減速倍率", &BallStatus::anchorBrakeMultiplier,
            before.abilities.anchor, after.abilities.anchor, Unit::Multiplier);
        compare(u8"アンカーのノックバック無効",
            before.abilities.anchor && before.anchorKnockbackImmune,
            after.abilities.anchor && after.anchorKnockbackImmune);
        compare(u8"最初に当てた敵に付与する錨（基本）",
            AxisStackGeneration::AnchorAmount(ball.category, before),
            AxisStackGeneration::AnchorAmount(ball.category, after));
        if (AxisStackGeneration::AnchorAmount(ball.category, before) > 0 ||
            AxisStackGeneration::AnchorAmount(ball.category, after) > 0)
            field(u8"錨付与を1個増やすのに必要な自分の錨", &BallStatus::anchorPlayerStacksPerBonus);
        compare(u8"次ターンにショット始点へ復帰", before.abilities.returnToShotStart,
            after.abilities.returnToShotStart);

        if (id == "player_bounce")
        {
            field(u8"反射スタック消費後の追加ダメージ", &BallStatus::cushionBounceAttackBonus);
            field(u8"反射スタックの消費上限（1ショット）", &BallStatus::cushionConsumptionLimit);
            field(u8"反射スタック消費時の速度倍率", &BallStatus::cushionReflectionSpeedMultiplier, Unit::Multiplier);
        }
        else if (id == "player_chain_impact")
            field(u8"連鎖衝撃の範囲半径", &BallStatus::chainImpactRadius);
        else if (id == "player_stop_shield")
        {
            field(u8"敵の錨を1個消費して得るシールド", &BallStatus::stopShieldPerStack);
            field(u8"錨の消費で得たシールドの上限", &BallStatus::stopShieldCapacity);
        }
        else if (id == "player_pierce_finisher")
        {
            field(u8"貫通決着の基本追加ダメージ", &BallStatus::pierceFinisherBaseBonus);
            field(u8"2体目以降の貫通1体ごとの追加ダメージ", &BallStatus::pierceFinisherMultiTargetBonus);
        }
        else if (id == "player_ricochet_finisher")
        {
            field(u8"跳弾が成長するまでの衝突回数", &BallStatus::pinballCollisionsPerStage);
            field(u8"跳弾の速度維持率", &BallStatus::pinballSpeedRetention, Unit::Percent);
        }
        else if (id == "player_anchor_finisher")
        {
            field(u8"敵の錨を1個消費するごとの追加ダメージ", &BallStatus::anchorFinisherDamagePerStack);
            field(u8"範囲攻撃に必要な錨の消費数", &BallStatus::anchorFinisherAoeThreshold);
            field(u8"錨回収の範囲攻撃半径", &BallStatus::anchorFinisherAoeRadius);
        }
        else if (id == "player_collision_boost")
            field(u8"重量消費で得る次球の敵同士衝突倍率", &BallStatus::heavyEnemyCollisionMultiplier, Unit::Multiplier);
        else if (id == "player_origin_anchor")
            field(u8"次回のアンカー球で追加する錨", &BallStatus::nextAnchorGrantBonus);

        return changes;
    }
}
