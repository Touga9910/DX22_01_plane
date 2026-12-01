#pragma once

#include "BallMechanics.h"
#include "ShotCombatRules.h"
#include "Collision.h"
#include "BallCcdGeometry.h"
#include "TableConfig.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <tuple>
#include <string>
#include <vector>

// Value-only rules: usable by real components and a disposable prediction world.
namespace BallPhysicsRules
{
    using DirectX::SimpleMath::Vector3;

    struct ShotMomentum
    {
        bool playerDriven = false;
        bool defeatedImpactSpent = false;
    };

    struct BodyMotion
    {
        Vector3 position;
        Vector3 velocity;
    };

    struct Body
    {
        std::uintptr_t id = 0;
        Vector3 position = Vector3::Zero, velocity = Vector3::Zero;
        BallStatus status;
        bool player = false, enemy = false, minion = false, breakBall = false, boss = false;
        int pierceUses = 0, pierceLimit = 0;
        float pierceRetention = 0.75f;
		float nextKnockbackMultiplier = 1.0f;
		bool consumedKnockbackMultiplier = false;
        ShotMomentum shotMomentum;
        std::vector<std::uintptr_t> pierced;
        std::vector<std::uintptr_t> touching;
    };

    // Closed rectangle only for the boss; ordinary balls retain pocket openings.
    /// <summary>
    /// 盤面の大きさからボス戦で使う四辺の壁の線分を組み立てる。
    /// </summary>
    inline auto BossWalls()
    {
        const float x = TableConfig::GetFieldWidth() * 0.5f;
        const float z = TableConfig::GetFieldDepth() * 0.5f;
        const float y = TableConfig::FIELD_HEIGHT;
        return std::array<Collision::Segment, 4>{{
            {{-x,y,-z},{x,y,-z}}, {{x,y,-z},{x,y,z}},
            {{x,y,z},{-x,y,z}}, {{-x,y,z},{-x,y,-z}}
        }};
    }

    // Only living-enemy contacts already traversed by piercing bypass ordinary
    // separation. Exhausted pierce charges still need an exit direction.
    /// <summary>
    /// プレイヤーが貫通した敵の中にいるとき、その接触から抜ける方向を求める。
    /// </summary>
    inline bool PierceExitDirection(const Body& player, const Body& enemy, Vector3& direction)
    {
        if (!player.player || !player.status.abilities.pierce || !enemy.enemy ||
            std::find(player.pierced.begin(), player.pierced.end(), enemy.id) == player.pierced.end()) return false;
        const float separation = player.status.radius + enemy.status.radius + BallCcdGeometry::ReleaseSlop;
        Vector3 away = player.position - enemy.position;
        away.y = 0;
        if (away.LengthSquared() > separation * separation) return false;
        direction = player.velocity;
        direction.y = 0;
        if (direction.LengthSquared() < 0.000001f) direction = away;
        if (direction.LengthSquared() < 0.000001f) direction = Vector3::UnitZ;
        direction.Normalize();
        return true;
    }

    /// <summary>
    /// 速度からボールに残留運動があるかを判定する。
    /// </summary>
    inline bool HasResidualMotion(const Vector3& velocity)
    {
        return velocity.LengthSquared() > 0.0f;
    }

    /// <summary>
    /// 球が停止したらショット由来の運動を解除し、灰色球の追突使用履歴は保持する。
    /// </summary>
    inline void ClearStoppedShotMomentum(ShotMomentum& momentum, const Vector3& velocity)
    {
        constexpr float stopSpeedSquared = 0.03f;
        if (momentum.playerDriven && !(velocity.LengthSquared() >= stopSpeedSquared))
            momentum.playerDriven = false;
    }

    inline void ClearStoppedShotMomentum(Body& body)
    {
        ClearStoppedShotMomentum(body.shotMomentum, body.velocity);
    }

    /// <summary>
    /// プレイヤーボールを摩擦で減速させ、貫通から抜ける間の最低速度を確保する。
    /// </summary>
    inline bool PlayerFriction(Vector3& velocity, Vector3& acceleration,
        const BallStatus& status, float friction, int& stopCount, const Vector3* pierceExit = nullptr)
    {
        if (pierceExit)
        {
            // Stay above the world's sqrt(0.03) stopped threshold while inside
            // a pierced enemy. Resume ordinary braking immediately after exit.
            constexpr float minimumExitSpeed = 0.2f;
            const Vector3 previous = velocity;
            velocity = *pierceExit * (std::max)(minimumExitSpeed, velocity.Length() - friction);
            acceleration = velocity - previous;
            stopCount = 0;
            return false;
        }
        const float threshold = status.abilities.anchor ? status.anchorStopSpeedSquared : 0.03f;
        const float speedSquared = velocity.LengthSquared();
        stopCount = speedSquared < threshold ? stopCount + 1 : 0;
        const float speed = std::sqrt(speedSquared);
        const float brake = status.abilities.anchor ? status.anchorBrakeMultiplier : 1.0f;
        const float reduction = (std::min)(friction * brake, speed);
        const Vector3 previous = velocity;
        if (speed > 0.0f) velocity *= (speed - reduction) / speed;
        acceleration = velocity - previous;
        if (stopCount <= 10) return false;
        velocity = acceleration = Vector3::Zero;
        return true;
    }

    /// <summary>
    /// 速度域に応じて敵ボールを摩擦で減速させるか、速度をゼロにする。
    /// </summary>
    inline void EnemyFriction(Vector3& velocity, float friction)
    {
        if (velocity.LengthSquared() <= 0.001f) return;
        if (velocity.LengthSquared() < 0.03f) velocity = Vector3::Zero;
        else
        {
            Vector3 deceleration = -velocity;
            deceleration.Normalize();
            const float reduction = (std::min)(friction, velocity.Length());
            velocity += deceleration * reduction;
        }
    }

    /// <summary>
    /// ポケット中心とボールの移動区間の距離から接触を判定する。
    /// </summary>
    inline bool PocketHit(Vector3 start, Vector3 end, float radius, const Collision::Sphere& pocket)
    {
        start.y = end.y = pocket.center.y;
        const float trigger = radius + pocket.radius + BallCcdGeometry::ContactSlop;
        return Collision::DistanceSquaredPointToSegment(pocket.center, { start, end }) <= trigger * trigger;
    }

    // Defeated enemies remain on the table, so a pocket trigger cannot retire
    // them. Move the retained body back to the trigger rim and reflect only an
    // inward velocity; leaving it inside would make CCD rediscover TOI=0 for
    // every iteration of every fixed tick.
    /// <summary>
    /// 移動区間がポケットに入ったボールを外側に戻し、速度の向きを調整する。
    /// </summary>
    inline bool RetainOutsidePocket(Body& body, Vector3 movementStart,
        const Collision::Sphere& pocket)
    {
        if (!PocketHit(movementStart, body.position, body.status.radius, pocket))
        {
            return false;
        }

        Vector3 normal = body.position - pocket.center;
        normal.y = 0.0f;
        if (normal.LengthSquared() <= 0.000001f)
        {
            normal = movementStart - pocket.center;
            normal.y = 0.0f;
        }
        if (normal.LengthSquared() <= 0.000001f)
        {
            normal = -body.velocity;
            normal.y = 0.0f;
        }
        if (normal.LengthSquared() <= 0.000001f)
        {
            normal = Vector3::UnitZ;
        }
        normal.Normalize();

        const float triggerRadius = body.status.radius + pocket.radius +
            BallCcdGeometry::ReleaseSlop;
        body.position = pocket.center + normal * triggerRadius;
        body.position.y = movementStart.y;
        const float inwardSpeed = body.velocity.Dot(normal);
        if (inwardSpeed < -BallCcdGeometry::ApproachEpsilon)
        {
            body.velocity = (body.velocity - normal * (2.0f * inwardSpeed)) *
                body.status.restitution;
        }
        return true;
    }

    /// <summary>
    /// 球と壁の接触位置と法線を求め、押し戻しと反射を適用する。
    /// </summary>
    inline bool Wall(Body& body, const Collision::Segment& wall, const Vector3& interior,
        Vector3* resolvedContact = nullptr)
    {
        float projection;
        const Vector3 contact = BallCcdGeometry::ClosestXZ(body.position, wall, &projection);
        Vector3 normal = body.position - contact;
        const float distance = normal.Length();
        if (distance > body.status.radius + BallCcdGeometry::ContactSlop) return false;
        const Vector3 inward = BallCcdGeometry::InwardNormal(wall, interior);
        // The flat face points into the table. End caps use their radial normal,
        // preventing a glancing hit from snapping sideways onto the infinite line.
        if (projection > 0.0f && projection < 1.0f) normal = inward;
        else if (distance > 0.000001f) normal /= distance;
        else normal = inward;
        if (distance < body.status.radius || normal.Dot(body.position - contact) < 0)
            body.position = contact + normal * body.status.radius;
        const float dot = Collision::Dot(body.velocity, normal);
        if (dot >= -BallCcdGeometry::ApproachEpsilon) return false;
        body.velocity = (body.velocity - normal * (2.0f * dot)) * body.status.restitution;
        if (resolvedContact != nullptr) *resolvedContact = contact;
        return true;
    }

    /// <summary>
    /// 停止中のプレイヤーボールにアンカーのノックバック無効が働くかを判定する。
    /// </summary>
    inline bool AnchorLocked(const Body& body)
    {
        return body.player && body.status.abilities.anchor && body.status.anchorKnockbackImmune &&
            body.velocity.LengthSquared() <= 0.0001f;
    }

    /// <summary>
    /// 以前に貫通した2球がまだ接触範囲内にあり、再衝突を抑えるべきかを判定する。
    /// </summary>
    inline bool IgnoresPiercedPair(const Body& a, const Body& b)
    {
        const float separation = a.status.radius + b.status.radius + BallCcdGeometry::ReleaseSlop;
        if ((a.position - b.position).LengthSquared() > separation * separation) return false;
        return std::find(a.pierced.begin(), a.pierced.end(), b.id) != a.pierced.end() ||
            std::find(b.pierced.begin(), b.pierced.end(), a.id) != b.pierced.end();
    }

    // True means a NEW approaching contact episode (one attack event). Further
    // solver iterations can still adjust velocity/position without dealing damage.
    /// <summary>
    /// 球同士の接触を解決し、貫通、アンカー、反発を踏まえて位置と速度を更新する。
    /// </summary>
    inline bool Pair(Body& a, Body& b)
    {
        Vector3 normal = a.position - b.position;
        const float distance = normal.Length();
        const float separation = a.status.radius + b.status.radius;
        if (distance > separation + BallCcdGeometry::ReleaseSlop)
        {
            std::erase(a.pierced, b.id);
            std::erase(b.pierced, a.id);
            std::erase(a.touching, b.id);
            std::erase(b.touching, a.id);
        }
        if (distance > separation + BallCcdGeometry::ContactSlop || IgnoresPiercedPair(a, b)) return false;
        if (distance > 0.0001f) normal /= distance;
        else
        {
            normal = b.velocity - a.velocity;
            if (normal.LengthSquared() > 0.0001f) normal.Normalize();
            else normal = Vector3::UnitX;
        }
        const bool aPierces = a.player && b.enemy && a.status.abilities.pierce && a.pierceUses < a.pierceLimit;
        const bool bPierces = b.player && a.enemy && b.status.abilities.pierce && b.pierceUses < b.pierceLimit;
        const bool aLocked = AnchorLocked(a), bLocked = AnchorLocked(b);
        if (!aPierces && !bPierces)
        {
            const float overlap = (std::max)(0.0f, separation - distance);
            if (!aLocked) a.position += normal * overlap * (bLocked ? 1.0f : 0.5f);
            if (!bLocked) b.position += -normal * overlap * (aLocked ? 1.0f : 0.5f);
        }
        const float av = Collision::Dot(a.velocity, normal), bv = Collision::Dot(b.velocity, normal);
        if (av - bv >= -BallCcdGeometry::ApproachEpsilon) return false;
        const bool newContact = std::find(a.touching.begin(), a.touching.end(), b.id) == a.touching.end() &&
            std::find(b.touching.begin(), b.touching.end(), a.id) == b.touching.end();
        if (newContact) { a.touching.push_back(b.id); b.touching.push_back(a.id); }
        if (aPierces || bPierces)
        {
            Body& piercing = aPierces ? a : b;
            ++piercing.pierceUses;
            piercing.pierced.push_back(aPierces ? b.id : a.id);
			if (piercing.status.abilities.refractAfterPierce)
			{
				// Give the piercing ball the line-of-centres trajectory that the
				// struck target would receive in an ordinary collision. The target
				// itself keeps its pre-impact velocity. A centred hit therefore
				// continues straight, while an off-centre hit bends toward its centre.
				Vector3 transferDirection = aPierces ? -normal : normal;
				transferDirection.y = 0.0f;
				const float speed = piercing.velocity.Length();
				if (transferDirection.LengthSquared() > 0.000001f)
				{
					transferDirection.Normalize();
					piercing.velocity = transferDirection * speed;
				}
			}
			piercing.velocity *= piercing.pierceRetention;
        }
        else
        {
			const Vector3 aVelocityBeforeImpact = a.velocity;
			const Vector3 bVelocityBeforeImpact = b.velocity;
            const float restitution = a.player ? a.status.restitution :
                (b.player ? b.status.restitution : (std::min)(a.status.restitution, b.status.restitution));
            const auto response = BallMechanics::ResolveNormalImpact(av, bv, a.status.mass, b.status.mass,
                restitution, (a.player || a.minion) && (b.enemy || b.breakBall) ? a.status.knockbackTransfer : 1.0f,
                (b.player || b.minion) && (a.enemy || a.breakBall) ? b.status.knockbackTransfer : 1.0f, aLocked, bLocked);
            a.velocity += normal * (response.first - av);
            b.velocity += normal * (response.second - bv);
			if (a.nextKnockbackMultiplier > 1.0f)
			{
				a.velocity = aVelocityBeforeImpact +
					(a.velocity - aVelocityBeforeImpact) * a.nextKnockbackMultiplier;
				a.consumedKnockbackMultiplier = true;
			}
			if (b.nextKnockbackMultiplier > 1.0f)
			{
				b.velocity = bVelocityBeforeImpact +
					(b.velocity - bVelocityBeforeImpact) * b.nextKnockbackMultiplier;
				b.consumedKnockbackMultiplier = true;
			}
			const auto reduceLightweightSpeedLoss = [](
				Body& body,
				const Vector3& velocityBefore,
				bool collidedWithEnemy)
			{
				if (!body.player || !collidedWithEnemy ||
					!body.status.abilities.lightweight ||
					body.status.lightweightSpeedLossReduction <= 0.0f)
				{
					return;
				}
				const float beforeSpeed = velocityBefore.Length();
				const float normalSpeed = body.velocity.Length();
				if (beforeSpeed <= normalSpeed || normalSpeed <= 0.000001f) return;
				const float lostSpeed = beforeSpeed - normalSpeed;
				const float correctedSpeed = beforeSpeed - lostSpeed *
					(1.0f - body.status.lightweightSpeedLossReduction);
				body.velocity *= correctedSpeed / normalSpeed;
			};
			reduceLightweightSpeedLoss(a, aVelocityBeforeImpact, b.enemy);
			reduceLightweightSpeedLoss(b, bVelocityBeforeImpact, a.enemy);
            if (!newContact)
            {
                // The legacy 2*restitution response may retain closing velocity
                // for low restitution. Project persistent contacts to non-closing
                // motion without introducing another attack or artificial bounce.
                const float closing = (a.velocity - b.velocity).Dot(normal);
                if (closing < 0.0f)
                {
                    const float aWeight = aLocked ? 0.0f : 1.0f / a.status.mass;
                    const float bWeight = bLocked ? 0.0f : 1.0f / b.status.mass;
                    const float total = aWeight + bWeight;
                    if (total > 0.0f)
                    {
                        a.velocity -= normal * (closing * aWeight / total);
                        b.velocity += normal * (closing * bWeight / total);
                    }
                }
                if (a.player && (b.enemy || b.breakBall) && a.status.abilities.anchor) a.velocity = Vector3::Zero;
                if (b.player && (a.enemy || a.breakBall) && b.status.abilities.anchor) b.velocity = Vector3::Zero;
            }
        }
        return newContact;
    }

    /// <summary>
    /// 新しい衝突でショットの勢いを伝え、灰色球から生存中の敵への追突ダメージを求める。
    /// </summary>
    inline std::pair<int, int> ResolveDefeatedImpact(
        Body& a, Body& b,
        const BodyMotion& beforeA, const BodyMotion& beforeB,
        bool defeatedA, bool defeatedB, int impactAttack)
    {
        ClearStoppedShotMomentum(a.shotMomentum, beforeA.velocity);
        ClearStoppedShotMomentum(b.shotMomentum, beforeB.velocity);
        if (!a.shotMomentum.playerDriven && !b.shotMomentum.playerDriven) return {};

        Vector3 towardB = beforeB.position - beforeA.position;
        if (towardB.LengthSquared() <= 0.00000001f)
            towardB = beforeA.velocity - beforeB.velocity;
        if (towardB.LengthSquared() <= 0.00000001f) return {};
        towardB.Normalize();

        constexpr float minimumDefeatedImpactSpeed = 0.35f;
        const float speedA = beforeA.velocity.Dot(towardB);
        const float speedB = -beforeB.velocity.Dot(towardB);
        const bool meaningfulImpact = speedA + speedB >= minimumDefeatedImpactSpeed;
        const auto dealtDamage = [impactAttack, meaningfulImpact](
            Body& source, bool defeated, const Body& target, float incomingSpeed)
        {
            if (!meaningfulImpact || !defeated || !target.enemy || !source.shotMomentum.playerDriven ||
                source.shotMomentum.defeatedImpactSpent ||
                !(incomingSpeed >= minimumDefeatedImpactSpeed) || impactAttack <= 0)
                return 0;
            source.shotMomentum.defeatedImpactSpent = true;
            return impactAttack;
        };
        const int damageA = dealtDamage(b, defeatedB, a, speedB);
        const int damageB = dealtDamage(a, defeatedA, b, speedA);

        // Use both pre-contact owners so a single impact cannot relay its own momentum back.
        const float velocityGainA = (beforeA.velocity - a.velocity).Dot(towardB);
        const float velocityGainB = (b.velocity - beforeB.velocity).Dot(towardB);
        const bool drivesA = b.shotMomentum.playerDriven && speedB > 0.0f &&
            velocityGainA > BallCcdGeometry::ApproachEpsilon && a.velocity.Dot(towardB) < 0.0f;
        const bool drivesB = a.shotMomentum.playerDriven && speedA > 0.0f &&
            velocityGainB > BallCcdGeometry::ApproachEpsilon && b.velocity.Dot(towardB) > 0.0f;
        a.shotMomentum.playerDriven |= drivesA;
        b.shotMomentum.playerDriven |= drivesB;
        ClearStoppedShotMomentum(a);
        ClearStoppedShotMomentum(b);
        return { damageA, damageB };
    }

    /// <summary>
    /// アンカー能力のあるプレイヤーボールの速度と加速度をゼロにする。
    /// </summary>
    inline bool StopAnchor(Body& body, Vector3& acceleration)
    {
        if (!body.player || !body.status.abilities.anchor) return false;
        body.velocity = acceleration = Vector3::Zero;
        return true;
    }

    /// <summary>
    /// 攻撃元と対象の位置から向きを求め、正面ダメージの補正を適用する。
    /// </summary>
    inline int DirectionalDamage(int damage, const Vector3& target, const Vector3& source, float multiplier)
    {
        Vector3 incoming = source - target;
        incoming.y = 0.0f;
        if (incoming.LengthSquared() <= 0.0001f) return damage;
        incoming.Normalize();
        return BallMechanics::DirectionalDamage(damage, incoming.Dot(-Vector3::UnitZ), multiplier);
    }

    /// <summary>
    /// 衝突した2球の攻撃力を基に、ショット効果を加味した互いへのダメージを求める。
    /// </summary>
    template<class Shot>
    std::pair<int, int> ContactDamage(const Body& a, const Body& b, int attackA, int attackB,
        bool defeatedA, bool defeatedB, Shot& shot, int impactAttack = 1)
    {
        int damageA = attackB, damageB = attackA;
        if ((a.player && b.enemy && !defeatedB) || (b.player && a.enemy && !defeatedA))
        {
            int& damage = a.player ? damageB : damageA;
            damage *= shot.ConsumeBankShotDamageMultiplier();
            damage += shot.ConsumePlayerEnemyRelicDamageBonus();
        }
        if (a.enemy && b.enemy)
        {
            damageA = damageB = ShotCombatRules::EnemyCollisionDamage(
                impactAttack, shot.GetCurrentShotCollisionAttackBonus());
        }
        return { damageA, damageB };
    }

    /// <summary>
    /// 物理状態と戦闘値を並べ、ボールを安定した順序で扱うための比較キーを作る。
    /// </summary>
    inline auto OrderingKey(const Body& body, int hp, int attack, const std::string& enemyId)
    {
        const auto& p = body.position;
        const auto& v = body.velocity;
        const auto& s = body.status;
        return std::make_tuple(!body.player, p.x, p.z, p.y, v.x, v.z, s.radius, s.mass,
            s.restitution, s.friction, hp, attack, enemyId);
    }
}
