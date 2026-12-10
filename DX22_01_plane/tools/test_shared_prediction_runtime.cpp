#include "../BallPhysicsRules.h"
#include "../ShotRelicRules.h"
#include "../BallShotPrediction.h"
#include "../BallTrajectoryPreview.h"
#include "../TableFrameCollisionComponent.h"
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>

using namespace BallPhysicsRules;
/// <summary>
/// 二つの浮動小数点値の差がテストの許容値未満かを返す。
/// </summary>
bool Near(float a, float b) { return std::abs(a-b) < 0.00001f; }

/// <summary>
/// 指定した敵数で弾道予測を繰り返し、予測一回あたりの平均時間を求める。
/// </summary>
double MeasurePreviewMilliseconds(int enemyCount, int iterations)
{
	BallTrajectoryPreview::Input input;
	BallTrajectoryPreview::BallSnapshot player;
	player.physics.id = 1;
	player.physics.player = true;
	player.physics.status.radius = 2.4f;
	player.physics.status.mass = 2.0f;
	player.physics.status.restitution = 0.8f;
	player.physics.status.friction = 0.02f;
	input.playerId = player.physics.id;
	input.balls.push_back(player);
	for (int index = 0; index < enemyCount; ++index)
	{
		BallTrajectoryPreview::BallSnapshot enemy;
		enemy.physics.id = static_cast<std::uintptr_t>(index + 2);
		enemy.physics.enemy = true;
		enemy.physics.position = Vector3(
			-42.0f + static_cast<float>(index % 6) * 14.0f,
			0.0f,
			18.0f + static_cast<float>(index / 6) * 12.0f);
		enemy.physics.status.radius = 2.4f;
		enemy.physics.status.mass = 2.0f;
		enemy.physics.status.restitution = 0.8f;
		input.balls.push_back(enemy);
	}
	const auto started = std::chrono::steady_clock::now();
	std::size_t observedPoints = 0;
	for (int iteration = 0; iteration < iterations; ++iteration)
	{
		const auto result = BallTrajectoryPreview::Predict(
			input,
			Vector3(0.0f, 0.0f, 5.0f),
			true);
		observedPoints += result.path.size();
	}
	assert(observedPoints > 0);
	return std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - started).count() /
		static_cast<double>(iterations);
}

/// <summary>
/// 摩擦やショット威力、衝突、ポケット、レリックが実際の物理と弾道予測で一致することを検証する。
/// </summary>
int main()
{
	{
		BallTrajectoryPreview::Input input;
		BallTrajectoryPreview::BallSnapshot playerPreview;
		playerPreview.physics.id = 101;
		playerPreview.physics.player = true;
		playerPreview.physics.status.radius = 2.0f;
		playerPreview.physics.status.mass = 2.0f;
		playerPreview.physics.status.restitution = 0.8f;
		playerPreview.physics.status.friction = 0.02f;
		BallTrajectoryPreview::BallSnapshot enemyPreview;
		enemyPreview.physics.id = 102;
		enemyPreview.physics.enemy = true;
		enemyPreview.physics.position = Vector3(10.0f, 0.0f, 0.0f);
		enemyPreview.physics.status.radius = 2.0f;
		enemyPreview.physics.status.mass = 1.0f;
		enemyPreview.physics.status.restitution = 0.8f;
		enemyPreview.guideEnemy = true;
		enemyPreview.guideChainCenter = true;
		input.playerId = playerPreview.physics.id;
		input.balls = { playerPreview, enemyPreview };
		const auto directPreview = BallTrajectoryPreview::Predict(
			input, Vector3(4.0f, 0.0f, 0.0f), true);
		assert(directPreview.complete);
		assert(directPreview.reachedBlockingContact);
		assert(directPreview.initialContactGuide.hitBall);
		assert(directPreview.initialContactGuide.hitEnemy);
		assert(Near(directPreview.initialContactGuide.playerPosition.x, 6.0f));
		assert(directPreview.initialContactGuide.ballDirection.x > 0.99f);

		input.balls[1].physics.position = Vector3(1000.0f, 0.0f, 0.0f);
		const auto stoppedPreview = BallTrajectoryPreview::Predict(
			input, Vector3(1.0f, 0.0f, 0.0f), true);
		assert(stoppedPreview.complete);
		assert(!stoppedPreview.reachedBlockingContact);
		assert(!stoppedPreview.initialContactGuide.hitBall);

		input.balls = { playerPreview, enemyPreview };
		input.balls[0].physics.status.abilities.pierce = true;
		input.balls[0].physics.pierceLimit = 1;
		input.balls[0].physics.pierceRetention = 1.0f;
		input.balls[1].physics.position = Vector3(8.0f, 0.0f, 0.0f);
		BallTrajectoryPreview::BallSnapshot corpsePreview = enemyPreview;
		corpsePreview.physics.id = 103;
		corpsePreview.physics.enemy = false;
		corpsePreview.physics.position = Vector3(16.0f, 0.0f, 0.0f);
		corpsePreview.guideEnemy = false;
		corpsePreview.guideChainCenter = false;
		input.balls.push_back(corpsePreview);
		const auto piercePreview = BallTrajectoryPreview::Predict(
			input, Vector3(5.0f, 0.0f, 0.0f), true);
		assert(piercePreview.reachedBlockingContact);
		assert(piercePreview.initialContactGuide.hitBall);
		assert(!piercePreview.initialContactGuide.hitEnemy);
		assert(piercePreview.initialContactGuide.ballPosition.x > 15.9f);
	}
    {
        Body piercer, target;
        piercer.id = 1; piercer.player = true;
        target.id = 2; target.enemy = true;
        piercer.status.radius = target.status.radius = 2.4f;
        piercer.status.abilities.pierce = true;
        piercer.pierceLimit = 1;
        piercer.velocity = Vector3(0.2f,0,0);
        target.position = Vector3(4.8f,0,0);
        assert(Pair(piercer,target));
        assert(piercer.pierceUses == piercer.pierceLimit); // 最後の貫通回数を使い切った後も、敵の外へ出る必要がある。
        int stopped = 0, extraHits = 0;
        Vector3 a, exit;
        bool finished = false, protectedOverlap = false;
        for (int tick=0;tick<200 && !finished;++tick)
        {
            const bool overlap = PierceExitDirection(piercer,target,exit);
            finished = PlayerFriction(piercer.velocity,a,piercer.status,0.02f,stopped,overlap?&exit:nullptr);
            if (overlap)
            {
                protectedOverlap = true;
                assert(!finished && stopped==0 && piercer.velocity.LengthSquared()>0.03f);
            }
            piercer.position += piercer.velocity;
            if (Pair(piercer,target)) ++extraHits;
        }
        assert(finished && protectedOverlap && extraHits==0 && piercer.pierceUses==1);
        assert((piercer.position-target.position).Length()>4.8f);
        piercer.position = target.position; piercer.velocity = Vector3::Zero;
        piercer.pierced = {target.id};
        assert(PierceExitDirection(piercer,target,exit) && exit.LengthSquared()>0.99f);
        piercer.velocity = Vector3(-0.1f,0,0); // 壁で反射した後の進行方向を使う。
        assert(PierceExitDirection(piercer,target,exit) && exit.x<0);
        piercer.pierced.clear();
        assert(!PierceExitDirection(piercer,target,exit)); // 新たに重なった球との押し離しは省略しない。
        piercer.pierced = {target.id}; target.enemy = false;
        assert(!PierceExitDirection(piercer,target,exit)); // 中立球は貫通しない。

        // 撃破済みの敵球を盤面に残した際の旧分類を再現する。
        // 戦闘対象の敵として扱うと、貫通時に押し離しが省略され、
        // 重なりが解消するまで脱出時の摩擦処理で手球の速度が 0.2（> sqrt(0.03)）に保たれる。
        Body corpse;
        piercer = Body{};
        piercer.id = 3; corpse.id = 4;
        piercer.player = true;
        piercer.status.radius = corpse.status.radius = 2.4f;
        piercer.status.abilities.pierce = true;
        piercer.pierceLimit = 3;
        piercer.velocity = Vector3(2.0f, 0, 0);
        corpse.position = Vector3(4.8f, 0, 0);
        corpse.enemy = true;
        assert(Pair(piercer, corpse));
        Vector3 exitDirection = Vector3::Zero;
        assert(PierceExitDirection(piercer, corpse, exitDirection));
        Vector3 acceleration = Vector3::Zero;
        int stopCount = 0;
        for (int step = 0; step < 100; ++step)
            assert(!PlayerFriction(piercer.velocity, acceleration,
                piercer.status, 0.02f, stopCount, &exitDirection));
        assert(Near(piercer.velocity.LengthSquared(), 0.04f));
        assert(stopCount == 0);

        // 修正後は撃破済みの敵球を物理ワールドに残し、戦闘対象のフラグを解除する。
        // 重なりは通常の衝突インパルスで解消される。
        piercer = Body{};
        corpse = Body{};
        piercer.id = 3; corpse.id = 4;
        piercer.player = true;
        piercer.status.radius = corpse.status.radius = 2.4f;
        piercer.status.abilities.pierce = true;
        piercer.pierceLimit = 3;
        piercer.velocity = Vector3(2.0f, 0, 0);
        corpse.position = Vector3(4.8f, 0, 0);
        corpse.enemy = false;
        assert(Pair(piercer, corpse));
        assert(piercer.pierced.empty() && piercer.pierceUses == 0);
        assert(corpse.velocity.LengthSquared() > 0.03f);
    }
    // 反射回数が1回の場合、接触前と接触後の軌道を次の接触まで表示する。
    // AI 用には軌道全体を保持する。
    BallShotPrediction::Result preview;
    preview.path.resize(20);
    assert(preview.PreviewPointCount(1) == 20 && !preview.PreviewReachesLimit(1));
    preview.reflectionPathIndices = {4};
    assert(preview.PreviewPointCount(0) == 5 && preview.PreviewPointCount(1) == 20);
    preview.reflectionPathIndices = {4, 9, 14, 17};
    assert(preview.PreviewPointCount(1) == 10 && preview.PreviewReachesLimit(1));
    assert(preview.PreviewPointCount(2) == 15 && preview.PreviewPointCount(3) == 18);
    assert(preview.path.size() == 20);
    preview.reflectionPathIndices = {4, 4}; // 角で複数の接触が同時に起きる。
    assert(preview.PreviewPointCount(1) == 5);
    BallStatus status;
    status.radius = 2.0f;
    Vector3 velocity(0.1f, 0, 0), acceleration(1, 0, 0);
    int count = 0;
    // 動いている敵球が停止中の手球に当たると、手球に停止しきい値未満の速度が生じることがある。
    assert(HasResidualMotion(velocity));
    assert(!PlayerFriction(velocity, acceleration, status, 0.02f, count));
    assert(Near(velocity.x, 0.08f) && Near(acceleration.x, -0.02f));
    for (int i = 1; i < 10; ++i) assert(!PlayerFriction(velocity, acceleration, status, 0.02f, count));
    assert(PlayerFriction(velocity, acceleration, status, 0.02f, count));
    assert(velocity == Vector3::Zero && acceleration == Vector3::Zero);

    // 有効な高摩擦の設定では、減速で速度の符号が反転し続けて
    // +0.4 と -0.6 を繰り返すことなく停止する。
    for (const float friction : { 0.02f, 0.4f, 1.0f, 10.0f })
    {
        Vector3 enemyVelocity(0.4f, 0, 0);
        float previousSpeed = enemyVelocity.Length();
        for (int tick = 0; tick < 100; ++tick)
        {
            EnemyFriction(enemyVelocity, friction);
            assert(enemyVelocity.x >= 0.0f);
            assert(enemyVelocity.Length() <= previousSpeed + 0.00001f);
            previousSpeed = enemyVelocity.Length();
        }
        assert(enemyVelocity == Vector3::Zero);
    }

    // 選択したショット威力と摩擦が移動距離に影響する。威力を暗黙に 8 へ正規化しない。
    auto distance = [&](float power) {
        Vector3 v(power, 0, 0), a = Vector3::Zero;
        int stop = 0;
        float x = 0;
        while (!PlayerFriction(v, a, status, 0.02f, stop)) x += v.x;
        return x;
    };
    assert(distance(4) > distance(2) * 3);

    Body player, enemy;
    player.id = 1; enemy.id = 2;
    player.player = true; enemy.enemy = true;
    player.status = enemy.status = status;
    player.velocity = Vector3(4, 0, 0);
    enemy.position = Vector3(3.9f, 0, 0);
    player.status.abilities.pierce = true;
    player.pierceLimit = 2;
    assert(Pair(player, enemy));
    assert(player.pierceUses == 1 && Near(player.velocity.x, 3));
    assert(!Pair(player, enemy)); // 貫通した球と重なり続けている間、ダメージは1回だけ発生する。
    player.position = Vector3(10, 0, 0);
    assert(!Pair(player, enemy) && player.pierced.empty());
    player.position = Vector3::Zero;
    assert(Pair(player, enemy) && player.pierceUses == 2);

	Body refracting{}, stationaryEnemy{};
	refracting.id = 11; stationaryEnemy.id = 12;
	refracting.player = true; stationaryEnemy.enemy = true;
	refracting.status.radius = 2.0f;
	refracting.status.abilities.pierce = true;
	refracting.status.abilities.refractAfterPierce = true;
	refracting.pierceLimit = 1;
	refracting.pierceRetention = 0.7f;
	// 中心に当たった球は通常の貫通と同様に直進する。
	refracting.velocity = Vector3(5.0f, 0.0f, 0.0f);
	stationaryEnemy.position = Vector3(4.0f, 0.0f, 0.0f);
	stationaryEnemy.status.radius = 2.4f;
	assert(Pair(refracting, stationaryEnemy));
	assert(Near(refracting.velocity.x, 3.5f) && Near(refracting.velocity.z, 0.0f));
	assert(stationaryEnemy.velocity == Vector3::Zero);
	assert(refracting.pierceUses == 1);

	// 右下から当てると、法線方向の衝突による軌道を貫通球に適用する。
	// 貫通球は左上に曲がり、敵球は動かない。
	refracting = Body{}; stationaryEnemy = Body{};
	refracting.id = 13; stationaryEnemy.id = 14;
	refracting.player = true; stationaryEnemy.enemy = true;
	refracting.status.radius = 2.0f;
	refracting.status.abilities.pierce = true;
	refracting.status.abilities.refractAfterPierce = true;
	refracting.pierceLimit = 1;
	refracting.pierceRetention = 0.7f;
	refracting.position = Vector3(3.0f, 0.0f, -3.0f);
	refracting.velocity = Vector3(0.0f, 0.0f, 5.0f);
	stationaryEnemy.status.radius = 2.4f;
	assert(Pair(refracting, stationaryEnemy));
	assert(refracting.velocity.x < 0.0f && refracting.velocity.z > 0.0f);
	assert(Near(refracting.velocity.x, -refracting.velocity.z));
	assert(Near(refracting.velocity.Length(), 3.5f));
	assert(stationaryEnemy.velocity == Vector3::Zero);

    player = Body{}; enemy = Body{};
    player.id = 1; enemy.id = 2;
    player.player = true; enemy.enemy = true;
    player.status = enemy.status = status;
    player.status.abilities.anchor = true;
    player.status.anchorKnockbackImmune = true;
    enemy.position = Vector3(3.9f, 0, 0);
    enemy.velocity = Vector3(-3, 0, 0);
    assert(Pair(player, enemy));
    assert(player.position == Vector3::Zero && player.velocity == Vector3::Zero);
    assert(enemy.position.x >= 4 && enemy.velocity.x > 0);

    player.status.abilities.anchor = false;
    player.position = Vector3(9, 0, 0);
    player.velocity = Vector3(4, 0, 0);
    player.status.restitution = 0.5f;
    assert(Wall(player, {Vector3(10, 0, -10), Vector3(10, 0, 10)}, Vector3::Zero));
    assert(Near(player.position.x, 8) && Near(player.velocity.x, -2));
    assert(!Wall(player, {Vector3(10, 0, -10), Vector3(10, 0, 10)}, Vector3::Zero));
    assert(PocketHit(Vector3(-10, 50, 0), Vector3(10, 50, 0), 2, {Vector3::Zero, 1}));

    // プレイ面の縦横比は長辺と短辺で 2:1 とし、サイドポケットは広くする。
    // 全6個のポケットの開口部には、判定範囲の外側に奥のクッションを設ける。
    assert(Near(TableConfig::GetFieldWidth(), TableConfig::GetFieldDepth() * 2.0f));
    assert(TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH >
        TableConfig::CORNER_POCKET_MOUTH_HALF_WIDTH);
    assert(TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH <
        TableConfig::RAIL_WIDTH);
    const auto tableWalls = TableFrameCollisionComponent::BuildLocalWalls();
    assert(tableWalls.size() == 16);
    const float rearZ = TableConfig::GetFieldDepth() * 0.5f +
        TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH;
    bool foundTopSidePocketRear = false;
    Collision::Segment topSidePocketRear{};
    for (const auto& tableWall : tableWalls)
    {
        if (Near(tableWall.start.x, -TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH) &&
            Near(tableWall.end.x, TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH) &&
            Near(tableWall.start.z, rearZ) && Near(tableWall.end.z, rearZ))
        {
            foundTopSidePocketRear = true;
            topSidePocketRear = tableWall;
        }
    }
    assert(foundTopSidePocketRear);

    // ポケットの中央を通るショットは奥のクッションに届く前にポケットに入る。
    const Collision::Sphere topSidePocket{
        Vector3(0.0f, 0.0f, TableConfig::GetFieldDepth() * 0.5f),
        TableConfig::POCKET_RADIUS
    };
    assert(PocketHit(
        Vector3(0.0f, 0.0f, topSidePocket.center.z - 10.0f),
        Vector3(0.0f, 0.0f, rearZ),
        2.4f,
        topSidePocket));

    // ポケット判定のすぐ外側を通る球は、開口部から盤面の外に出る代わりに、
    // 奥のクッションの丸い端部に当たる。
    Body pocketNearMiss;
    pocketNearMiss.status.radius = 2.4f;
    pocketNearMiss.status.restitution = 1.0f;
    const float lateralMiss = 2.0f;
    const float approachZ = std::sqrt(
        pocketNearMiss.status.radius * pocketNearMiss.status.radius -
        lateralMiss * lateralMiss);
    pocketNearMiss.position = Vector3(
        topSidePocketRear.start.x - lateralMiss,
        0.0f,
        rearZ - approachZ);
    pocketNearMiss.velocity =
        topSidePocketRear.start - pocketNearMiss.position;
    assert(!PocketHit(
        pocketNearMiss.position,
        pocketNearMiss.position,
        pocketNearMiss.status.radius,
        topSidePocket));
    assert(Wall(pocketNearMiss, topSidePocketRear, Vector3::Zero));
    assert(pocketNearMiss.velocity.z < 0.0f);

    ShotRelicRules shot;
    shot.ballId = "player_bounce";
    shot.relics[static_cast<std::size_t>(RelicType::BankShot)] = true;
    shot.relics[static_cast<std::size_t>(RelicType::BounceBallSpring)] = true;
    shot.relics[static_cast<std::size_t>(RelicType::CollisionAttackUp)] = true;
    for (int i=0;i<5;++i) shot.Wall();
    auto damage = ContactDamage(player, enemy, 2, 1, false, false, shot);
    assert(damage.second == 7 && shot.bankConsumed && shot.bounceBonus == 0);
    shot.Contact(true);
    damage = ContactDamage(player, enemy, 3, 1, false, false, shot);
    assert(damage.second == 3 && shot.collisionBonus == 1);
    shot.ballId = "player_anchor";
    shot.relics[static_cast<std::size_t>(RelicType::AnchorBallChain)] = true;
    shot.Anchor();
    assert(shot.ConsumePlayerEnemyRelicDamageBonus() == 1);
    shot.ballId = "player_standard";
    shot.relics[static_cast<std::size_t>(RelicType::StandardBallScope)] = true;
    shot.wallContacts = 0; shot.launchPower = 4;
    assert(shot.ConsumePlayerEnemyRelicDamageBonus() == 1);
    shot.launchPower = 4.1f;
    assert(shot.ConsumePlayerEnemyRelicDamageBonus() == 0);
    {
        ShotRelicRules repair;
        repair.playerEnemyContacts = 2;
        repair.enemyEnemyContacts = 1;
        assert(repair.EmergencyRepairRecovery(10,20).potential == 0);
        repair.relics[static_cast<std::size_t>(RelicType::EmergencyRepairKit)] = true;
        const ShotRelicRules saved = repair;
        const auto healed = repair.EmergencyRepairRecovery(10,20);
        assert(healed.potential == 1 && healed.effective == 1 && healed.lost == 0);
        assert(healed.hpBefore == 10 && healed.hpAfter == 11);
        const auto capped = repair.EmergencyRepairRecovery(20,20);
        assert(capped.potential == 1 && capped.effective == 0 && capped.lost == 1);
        const auto boundary = repair.EmergencyRepairRecovery(19,20);
        assert(boundary.hpAfter == 20 && boundary.effective == 1 && boundary.lost == 0);
        assert(repair.EmergencyRepairRecovery(10,20).hpAfter == 11);
        assert(repair.relics == saved.relics && repair.playerEnemyContacts == 2 && repair.enemyEnemyContacts == 1);
        repair.enemyEnemyContacts = 0;
        for (int contacts : {0,2,3,4})
        {
            repair.playerEnemyContacts = contacts;
            const auto value = repair.EmergencyRepairRecovery(10,20);
            assert(value.potential == (contacts >= 3 ? 1 : 0));
        }
    }
    {
        ShotRelicRules ordinaryShot;
        Body firstEnemy, secondEnemy, cue;
        firstEnemy.enemy = secondEnemy.enemy = true;
        cue.player = true;
        auto direct = ContactDamage(cue, firstEnemy, 1, 99, false, false, ordinaryShot, 3);
        assert(direct.second == 1); // 攻撃と衝突は別々に扱う。
        auto secondary = ContactDamage(firstEnemy, secondEnemy, 99, 77,
            false, false, ordinaryShot, 3);
        assert(secondary.first == 3 && secondary.second == 3);
        auto zero = ContactDamage(firstEnemy, secondEnemy, 99, 77,
            false, false, ordinaryShot, 0);
        assert(zero.first == 0 && zero.second == 0);
    }
    assert(DirectionalDamage(10, Vector3::Zero, Vector3(0,0,-10), 0.5f) == 5);
    assert(DirectionalDamage(10, Vector3::Zero, Vector3(0,0,10), 0.5f) == 10);
	std::cout << "Detailed prediction ball bytes="
		<< sizeof(BallShotPrediction::Ball)
		<< " lightweight preview ball bytes="
		<< sizeof(BallTrajectoryPreview::BallSnapshot) << '\n';
	for (const int enemyCount : std::array{ 6, 10, 12 })
	{
		std::cout << "Preview benchmark enemies=" << enemyCount
			<< " average_ms="
			<< MeasurePreviewMilliseconds(enemyCount, 300)
			<< '\n';
	}
	std::cout << "Shared friction, power, pierce/refraction, anchor lock, table, pocket and relic rules PASS\n";
}
