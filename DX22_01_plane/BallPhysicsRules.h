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

/// @brief 球の値状態へ接触・摩擦・ショット効果の共有ルールを適用する。
/// @details 実行時と予測用のコピーから共用する。距離はゲーム内単位、速度は1/60秒の固定tick当たりの移動量。
/// @note Bodyやショット状態を更新する関数もある。実体の所有・寿命管理、HPへの適用やイベント通知は呼び出し側が担う。
/// 入力全体の妥当性は一括検証せず、数値の正規化と識別子・履歴の対応は呼び出し側が維持する。
namespace BallPhysicsRules
{
    using DirectX::SimpleMath::Vector3;

    /// @brief ショット由来の勢いと、撃破済み球の追突ダメージ使用履歴。
    /// @note 停止による勢いの解除では追突使用履歴を消さない。
    struct ShotMomentum
    {
        /// @brief ショット由来の勢いを持つか。接触による伝播と停止判定で更新する。
        bool playerDriven = false;
        /// @brief 撃破済み球の追突ダメージを使用済みか。停止時も保持し、別途初期化する。
        bool defeatedImpactSpent = false;
    };

    /// @brief 接触前の位置と速度を保存する値。勢いの伝播と追突判定へ渡す。
    struct BodyMotion
    {
        /// @brief 接触前の中心位置（ゲーム内距離単位）。
        Vector3 position;
        /// @brief 接触前の速度（ゲーム内距離単位/tick）。
        Vector3 velocity;
    };

    /// @brief 球の物理・能力設定と接触処理で更新する状態を保持する値。
    /// @details 位置・速度の3成分を保持し、XZだけを使うかは各ルールに従う。
    /// @note idと履歴内の値は比較用の不透明な識別子で、参照解除や実体の所有は行わない。
    /// 呼び出し側が球ごとの対応を保ち、消えた相手やidの再利用に応じて履歴を整理する。
    struct Body
    {
        /// @brief 接触履歴で自身を識別する不透明な値。ポインターとして参照解除しない。
        std::uintptr_t id = 0;
        Vector3 position = Vector3::Zero/**< @brief 球の中心位置（ゲーム内距離単位）。 */, velocity = Vector3::Zero/**< @brief 球の速度（ゲーム内距離単位/tick）。 */;
        /// @brief 接触・摩擦・能力計算用の性能値。現在HPや撃破状態そのものは含まない。
        BallStatus status;
        bool player = false/**< @brief プレイヤー球として扱うか。 */, enemy = false/**< @brief 敵との能力相互作用の対象か。撃破済み球を物理に残す場合はfalseにできる。 */, minion = false/**< @brief 貫通ミニオンとして扱うか。 */, breakBall = false/**< @brief 中立のBreak球として扱うか。 */, boss = false/**< @brief ボス用の追加壁判定の対象か。 */;
        int pierceUses = 0/**< @brief 使用済み貫通回数。 */, pierceLimit = 0/**< @brief 貫通を許可する使用回数の上限。 */;
        /// @brief 貫通成立後の速度へ掛ける保持倍率。
        float pierceRetention = 0.75f;
		/// @brief 通常接触による速度変化へ追加で掛ける倍率。1を超える場合に適用する。
		float nextKnockbackMultiplier = 1.0f;
		/// @brief ノックバック倍率の適用を呼び出し側へ伝えるフラグ。Pair() が適用時にtrueを設定する。
		bool consumedKnockbackMultiplier = false;
        /// @brief ショット由来の勢いと撃破済み球の追突使用履歴。
        ShotMomentum shotMomentum;
        /// @brief 貫通した相手のid一覧。ReleaseSlop内で再接触を抑える判定に使う。
        std::vector<std::uintptr_t> pierced;
        /// @brief 新規接触の攻撃を重複させないために保持する相手のid一覧。
        std::vector<std::uintptr_t> touching;
    };

    /// @brief 盤面の寸法からボス用の閉じた矩形の壁を作る。
    /// @return 盤面を四辺で囲む4線分の値。座標はゲーム内距離単位。
    /// @note ポケット開口を閉じる追加形状で、通常球用の壁一覧は変更しない。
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

    /// @brief 貫通済みの敵との接触から抜ける水平単位方向を求める。
    /// @param[in] player プレイヤー種別・貫通能力・履歴を判定する球。
    /// @param[in] enemy 敵フラグ、id、位置と半径を参照する相手。
    /// @param[out] direction trueの場合だけ書くYが0の単位方向。falseなら変更しない。
    /// @retval true 貫通済みの敵とのXZ距離が半径和とReleaseSlopの範囲内だった。
    /// @retval false 種別・能力・履歴・距離の条件を満たさなかった。
    /// @details 水平速度を優先し、微小なら相手から離れる方向、さらに微小ならUnitZを使う。
    /// @note 残り貫通回数を検査せず、使い切った後も脱出方向を求める。球や履歴は変更しない。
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

    /// @brief 速度に厳密なゼロ以外の残留運動があるか調べる。
    /// @param[in] velocity 3成分を使う速度（ゲーム内距離単位/tick）。
    /// @return 速度二乗が0より大きければtrue、それ以外はfalse。
    /// @note 通常の停止しきい値や連続停止回数は判定しない。
    inline bool HasResidualMotion(const Vector3& velocity)
    {
        return velocity.LengthSquared() > 0.0f;
    }

    /// @brief 停止しきい値を満たさなくなったショットの勢いを解除する。
    /// @param[in,out] momentum playerDrivenを必要に応じてfalseにする状態。
    /// @param[in] velocity 判定する速度（ゲーム内距離単位/tick）。
    /// @details 速度二乗が0.03以上でない場合にplayerDrivenを解除する。
    /// @note defeatedImpactSpentは保持し、速度や停止回数は変更しない。
    inline void ClearStoppedShotMomentum(ShotMomentum& momentum, const Vector3& velocity)
    {
        constexpr float stopSpeedSquared = 0.03f;
        if (momentum.playerDriven && !(velocity.LengthSquared() >= stopSpeedSquared))
            momentum.playerDriven = false;
    }

    /// @brief 球の現在速度を用いてショットの勢いを整理する。
    /// @param[in,out] body shotMomentum.playerDrivenを必要に応じて解除する球。
    /// @details ShotMomentumと速度を受け取る同名関数へ委譲し、位置・速度と追突使用履歴は変更しない。
    inline void ClearStoppedShotMomentum(Body& body)
    {
        ClearStoppedShotMomentum(body.shotMomentum, body.velocity);
    }

    /// @brief プレイヤー球を1tick分減速し、連続低速状態から停止を確定する。
    /// @param[in,out] velocity 更新する速度（ゲーム内距離単位/tick）。
    /// @param[out] acceleration 今回の速度差（ゲーム内距離単位/tick）を代入する。停止確定時は0にする。
    /// @param[in] status アンカー能力、停止しきい値と減速倍率を参照する性能。
    /// @param[in] friction 1tick当たりの速度減少量。秒ベースの係数ではない。
    /// @param[in,out] stopCount 減速前の速度二乗がしきい値未満だった連続回数。
    /// @param[in] pierceExit nullptrなら通常減速。非nullなら呼び出し中に有効な水平単位脱出方向を借用する。
    /// @retval true 通常減速でstopCountが10を超え、速度と加速度を0にした。
    /// @retval false 停止確定前、または貫通脱出中だった。
    /// @pre 速度・減速設定は有限、frictionは0以上、停止回数は0以上で整数加算できる範囲であること。
    /// @details 通常時は減速前の速度二乗をアンカー用しきい値または0.03と比較し、条件外なら停止回数を0にする。
    /// 最初の回数が0なら11回連続で条件を満たすと停止する。速度減少量は現在速度を上限とする。
    /// @note 貫通脱出中は方向へ最低速度0.2を確保し、停止回数を0に戻す。最低速度の保証には単位方向が必要。
    inline bool PlayerFriction(Vector3& velocity, Vector3& acceleration,
        const BallStatus& status, float friction, int& stopCount, const Vector3* pierceExit = nullptr)
    {
        if (pierceExit)
        {
            // 貫通した敵の内部では、速度をワールドの停止しきい値 sqrt(0.03) より大きく保つ。
            // 敵から抜けた直後に通常の減速へ戻す。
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

    /// @brief 敵球の速度域に応じて1tick分の減速または停止を適用する。
    /// @param[in,out] velocity 更新する速度（ゲーム内距離単位/tick）。
    /// @param[in] friction 1tick当たりの非負の速度減少量。
    /// @pre 速度とfrictionは有限であること。
    /// @details 速度二乗が0.001以下なら変更せず、0.001より大きく0.03未満なら0にする。それ以外は現在速度を上限にfrictionだけ減速する。
    /// @note 微小な残留速度を必ずゼロにする関数ではなく、連続停止回数も管理しない。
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

    /// @brief 球の移動区間が、半径を加えたポケットのトリガー範囲へ入るか調べる。
    /// @param[in] start 移動開始位置のコピー（ゲーム内距離単位）。
    /// @param[in] end 移動終了位置のコピー（ゲーム内距離単位）。
    /// @param[in] radius 球の半径。
    /// @param[in] pocket ポケットの中心と半径。
    /// @return 移動線分と中心の距離が半径和とContactSlopの範囲内ならtrue。
    /// @pre 位置と半径は有限で、両半径は0以上であること。
    /// @details startとendのYをポケット中心Yへ揃え、ゼロ長の移動区間は点として扱う。
    /// @note 接近方向を条件にしないトリガー判定で、引数の位置や形状は変更しない。
    inline bool PocketHit(Vector3 start, Vector3 end, float radius, const Collision::Sphere& pocket)
    {
        start.y = end.y = pocket.center.y;
        const float trigger = radius + pocket.radius + BallCcdGeometry::ContactSlop;
        return Collision::DistanceSquaredPointToSegment(pocket.center, { start, end }) <= trigger * trigger;
    }

    /// @brief ポケットへ入った球を、盤面に残すため判定範囲外へ戻す。
    /// @param[in,out] body 位置を戻し、必要なら速度を反射する球。
    /// @param[in] movementStart 移動開始位置。補正後のYにも使う。
    /// @param[in] pocket 接触判定と押し戻しの基準にするポケット。
    /// @retval true PocketHit()が成立し、位置を境界外へ補正した。
    /// @retval false 移動区間がポケット範囲に入らず、bodyを変更しなかった。
    /// @details 水平法線は現在位置、開始位置、逆速度、UnitZの順で求める。中心から半径和とReleaseSlopだけ離し、Yを開始位置へ戻す。
    /// 内向き速度がApproachEpsilonを超える場合だけ反射する。
    /// @note 撃破済み球を盤面に残す用途に対応し、TOI=0の反復検出を避ける。ここでは撃破状態や種別を検査しない。
    /// trueでも速度は変わらない場合があり、HP適用や実体の削除は行わない。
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

    /// @brief 球と壁の接触を補正し、接近している速度を反射する。
    /// @param[in,out] body 位置と速度を更新する球。
    /// @param[in] wall 接触候補の壁線分。最近点はXZで求める。
    /// @param[in] interior 壁の内向き法線を選ぶ基準点。
    /// @param[out] resolvedContact 非nullならtrueの場合だけ接触点を書き、falseなら変更しない。
    /// @retval true 接触範囲内で法線へ接近する速度を反射した。
    /// @retval false 範囲外、または反射を要する接近速度がなかった。
    /// @details 半径とContactSlopの範囲を調べ、線分内部では内向き法線、端部では端点からの外向き法線を使う。
    /// 押し戻し後の法線速度が-ApproachEpsilon未満なら、反発係数を掛けて反射する。
    /// @note falseでも位置を押し戻し得る。返り値は位置変更や接触の有無すべてを表さない。
    inline bool Wall(Body& body, const Collision::Segment& wall, const Vector3& interior,
        Vector3* resolvedContact = nullptr)
    {
        float projection;
        const Vector3 contact = BallCcdGeometry::ClosestXZ(body.position, wall, &projection);
        Vector3 normal = body.position - contact;
        const float distance = normal.Length();
        if (distance > body.status.radius + BallCcdGeometry::ContactSlop) return false;
        const Vector3 inward = BallCcdGeometry::InwardNormal(wall, interior);
        // 壁の平面部では盤面の内側を向く法線を使う。端部では中心から外向きの法線を使い、
        // かすめた球が壁の延長線まで横に押し出されるのを防ぐ。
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

    /// @brief アンカーのノックバック固定条件を満たすか調べる。
    /// @param[in] body 種別・能力・免疫設定・速度を読む球。
    /// @return プレイヤー球でアンカー能力と免疫設定があり、速度二乗が0.0001以下ならtrue。
    /// @note 停止回数や位置は検査せず、状態も変更しない。
    inline bool AnchorLocked(const Body& body)
    {
        return body.player && body.status.abilities.anchor && body.status.anchorKnockbackImmune &&
            body.velocity.LengthSquared() <= 0.0001f;
    }

    /// @brief 貫通履歴と距離から2球の再接触を抑制するか調べる。
    /// @param[in] a 第1球。id、位置、半径と貫通履歴を読む。
    /// @param[in] b 第2球。id、位置、半径と貫通履歴を読む。
    /// @return 3次元距離が半径和とReleaseSlop以内で、片側以上の履歴に相手のidがあればtrue。
    /// @note 種別や残り貫通回数は調べず、履歴の追加・削除も行わない。
    inline bool IgnoresPiercedPair(const Body& a, const Body& b)
    {
        const float separation = a.status.radius + b.status.radius + BallCcdGeometry::ReleaseSlop;
        if ((a.position - b.position).LengthSquared() > separation * separation) return false;
        return std::find(a.pierced.begin(), a.pierced.end(), b.id) != a.pierced.end() ||
            std::find(b.pierced.begin(), b.pierced.end(), a.id) != b.pierced.end();
    }

    /// @brief 球同士の接触を補正し、新しい攻撃接触の成立を返す。
    /// @param[in,out] a 第1球。位置・速度・貫通回数・履歴・強化消費フラグを更新し得る。
    /// @param[in,out] b 第2球。位置・速度・貫通回数・履歴・強化消費フラグを更新し得る。
    /// @retval true 互いの接触履歴に相手がない接近接触を新たに記録した。
    /// @retval false 範囲外、貫通抑制中、非接近、または記録済み接触だった。
    /// @pre 位置・速度・物理設定は有限、半径は0以上、質量は正で、idは球を区別できる値であること。
    /// @details 半径和とReleaseSlopより離れた相手は互いの履歴から除く。接触範囲では貫通、アンカー固定、反発と追加速度補正を適用する。
    /// @note falseでも履歴の削除、押し戻し、継続接触の速度補正が起こり得る。
    /// trueは呼び出し側が新規攻撃を1回処理する契機で、この関数自身はHP適用やイベント通知を行わない。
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
				// 通常の衝突で衝突相手が受ける、両球の中心を結ぶ方向の軌道を貫通球に与える。
				// 衝突相手は衝突前の速度を保つ。
				// 中心に当たると貫通球は直進し、
				// 中心を外して当たると相手の中心へ向けて軌道が曲がる。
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
                // 従来の反発係数を2倍する処理では、反発係数が小さいと球同士が近づく相対速度が残ることがある。
                // 接触が続く間は、球同士が近づかないように速度を補正する。
                // この補正による追加の攻撃や反発は発生させない。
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

    /// @brief 接触前後の運動からショットの勢いを伝え、撃破済み球の追突ダメージを求める。
    /// @param[in,out] a 接触解決後の第1球。勢いと追突使用履歴を更新する。
    /// @param[in,out] b 接触解決後の第2球。勢いと追突使用履歴を更新する。
    /// @param[in] beforeA 接触前の第1球の位置と速度。
    /// @param[in] beforeB 接触前の第2球の位置と速度。
    /// @param[in] defeatedA 第1球が接触前から撃破済みだったか。
    /// @param[in] defeatedB 第2球が接触前から撃破済みだったか。
    /// @param[in] impactAttack 追突成立時のダメージ。0以下なら追突ダメージなし。
    /// @return firstがaへ、secondがbへ与える追突ダメージ。条件を満たさない側は0。
    /// @details 新規接触の解決後に、同じ接触の保存値を渡す。合計接近速度と撃破済み攻撃元の接近速度がともに0.35以上で、ショット勢い、未使用履歴、相手のenemyフラグも必要とする。
    /// 成立した攻撃元は追突使用済みにする。接近速度の単位はゲーム内距離単位/tick。
    /// @note 現在HPは変更しない。ダメージ0でも停止による勢いの解除や、速度変化による勢いの伝播は起こり得る。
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

        // 両球の接触前のショット所有者を参照し、同じ衝突で伝えた勢いが元の球に伝わり返すのを防ぐ。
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

    /// @brief アンカー能力を持つプレイヤー球を停止させる。
    /// @param[in,out] body 条件成立時に速度を0にする球。
    /// @param[out] acceleration trueの場合だけ0を代入し、falseなら変更しない加速度。
    /// @retval true プレイヤー球でアンカー能力があり、速度と加速度を0にした。
    /// @retval false 種別か能力の条件を満たさず、状態を変更しなかった。
    /// @note AnchorLocked()と異なり免疫設定や速度しきい値を条件にしない。
    inline bool StopAnchor(Body& body, Vector3& acceleration)
    {
        if (!body.player || !body.status.abilities.anchor) return false;
        body.velocity = acceleration = Vector3::Zero;
        return true;
    }

    /// @brief 水平位置関係から対象の正面ダメージ倍率を適用する。
    /// @param[in] damage 補正前の整数ダメージ。
    /// @param[in] target 対象の位置。
    /// @param[in] source 攻撃元の位置。
    /// @param[in] multiplier 条件成立時に掛ける有限の倍率。
    /// @return 正面との内積が0.5以上なら倍率適用後を切り上げて最低1にした値。それ以外は元damage。
    /// @details source-targetのYを除き、長さ二乗が0.0001以下なら補正しない。正面は固定の-UnitZ。
    /// @note 各球の姿勢から正面を取得する処理やHPへの適用は行わない。
    inline int DirectionalDamage(int damage, const Vector3& target, const Vector3& source, float multiplier)
    {
        Vector3 incoming = source - target;
        incoming.y = 0.0f;
        if (incoming.LengthSquared() <= 0.0001f) return damage;
        incoming.Normalize();
        return BallMechanics::DirectionalDamage(damage, incoming.Dot(-Vector3::UnitZ), multiplier);
    }

    /// @brief 球の種別とショット効果から2球への接触ダメージを計算する。
    /// @tparam Shot ConsumeBankShotDamageMultiplier()、ConsumePlayerEnemyRelicDamageBonus()、GetCurrentShotCollisionAttackBonus()を呼べるショット状態型。
    /// @param[in] a プレイヤー・敵の種別フラグを読む第1球。
    /// @param[in] b プレイヤー・敵の種別フラグを読む第2球。
    /// @param[in] attackA 第1球から相手へ与える基礎攻撃力。
    /// @param[in] attackB 第2球から相手へ与える基礎攻撃力。
    /// @param[in] defeatedA 第1球が撃破済みか。
    /// @param[in] defeatedB 第2球が撃破済みか。
    /// @param[in,out] shot プレイヤー対未撃破の敵では、バンクショット倍率とレリック追加値を消費する状態。
    /// @param[in] impactAttack 両球のenemyフラグがtrueなら共通の基礎ダメージとして使う値。
    /// @return firstがaへ、secondがbへ与えるダメージ。通常は相手の攻撃力を基にする。
    /// @details プレイヤー対未撃破の敵では敵側へのダメージをショット効果で補正し、両球がenemyなら共通のショット衝突ダメージへ置き換える。
    /// @note aとbや現在HPは変更しないが、shotの消費には副作用がある。防御・シールドや実体への適用は呼び出し側が行う。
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

    /// @brief 同時接触を一定順序で扱うための値比較キーを作る。
    /// @param[in] body 種別、位置・水平速度と物理性能を読む球。
    /// @param[in] hp キーへ含める現在HP。
    /// @param[in] attack キーへ含める戦闘攻撃値。
    /// @param[in] enemyId キーへコピーする敵定義ID。
    /// @return プレイヤー優先、位置X/Z/Y、速度X/Z、半径・質量・反発・摩擦、HP・攻撃・敵IDの順に比較するtupleの値。
    /// @pre キーの浮動小数値は有限であること。
    /// @note idや全能力は含めず、一意な識別や完全な状態同値は保証しない。同値キーの順序は呼び出し側の並べ替え方に依存する。
    inline auto OrderingKey(const Body& body, int hp, int attack, const std::string& enemyId)
    {
        const auto& p = body.position;
        const auto& v = body.velocity;
        const auto& s = body.status;
        return std::make_tuple(!body.player, p.x, p.z, p.y, v.x, v.z, s.radius, s.mass,
            s.restitution, s.friction, hp, attack, enemyId);
    }
}
