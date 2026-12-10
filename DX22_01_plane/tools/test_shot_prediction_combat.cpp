// 専用の値のみのワールドを含め、製品版の予測用接触アダプターを検証する。
// 以下の即時失敗するアダプターは、これらのテストから使用されない。
#include "../BallShotPrediction.cpp"
#include "../ShotRecoveryEvaluation.h"
#include "../OrdinaryShotDamageMetrics.h"
#include "../ShotEndRecoveryMetrics.h"

#include <cassert>
#include <iostream>

GameObject* Component::GetGameObject() const { std::abort(); }
bool BallCollisionComponent::CanSimulate() const { std::abort(); }
Vector3 BallComponent::GetPosition() const { std::abort(); }
int EnemyBall::GetAttack() const { std::abort(); }
Collision::Sphere Pocket::GetSphere() const { std::abort(); }
std::vector<Collision::Segment> TableFrame::GetWalls() const { std::abort(); }

namespace
{
    Ball MakePlayer()
    {
        Ball ball;
        ball.physics.id = 1;
        ball.physics.player = true;
        ball.physics.status.radius = 2.0f;
        ball.physics.velocity = Vector3(2.0f, 0.0f, 0.0f);
        ball.attack = 3;
        ball.hp = ball.maxHp = 20;
        return ball;
    }

    Ball MakeEnemy(std::uintptr_t id, const Vector3& position, int hp)
    {
        Ball ball;
        ball.physics.id = id;
        ball.physics.enemy = true;
        ball.physics.position = position;
        ball.physics.status.radius = 2.0f;
        ball.enemyId = "enemy_test";
        ball.attack = 7;
        ball.hp = ball.maxHp = hp;
        return ball;
    }

    void CheckChainAfterContact(bool reverse, int targetHp)
    {
        Result result;
        Ball player = MakePlayer();
        player.physics.status.chainImpactRadius = 10.0f;
        result.balls = { player,
            MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), targetHp),
            MakeEnemy(3, Vector3(4.0f, 0.0f, 8.0f), 20) };
        result.shot.ballId = "player_chain_impact";
        result.shotStatus.heavyFinisherDamagePerCollision = 2.0f;
        result.shotStatus.heavyCollisionConsumeAmount = 3;
        result.heavyCollisions.stackCount = 3;
        World world{ result };
        world.playerId = 1;
        world.order = { 0, 1, 2 };
        world.starts.resize(3);
        world.ResolvePair(reverse ? 1 : 0, reverse ? 0 : 1);

        // 実動作のBallCollisionComponentは、直撃が致死でも接触前の
        // 撃破状態を使用してPlayerChainImpactを通知する。
        assert(result.balls[1].hp == (std::max)(0, targetHp - 3));
        assert(result.balls[2].hp == 11); // 接触攻撃3 + 重量ボーナス3*2。
        assert(result.chainImpactHits == 1);
        assert(result.playerEnemyHpDamage == (std::min)(targetHp, 3));
        assert(result.otherEnemyHpDamage == 9 && result.enemyEnemyHpDamage == 0);
        assert(result.damage == result.playerEnemyHpDamage + result.otherEnemyHpDamage);
        assert(result.heavyFinisherConsumed);
        assert(result.heavyCollisions.stackCount == 0);
        world.ResolvePair(reverse ? 1 : 0, reverse ? 0 : 1);
        assert(result.balls[2].hp == 11); // 継続接触では再発動しない。
    }

    void CheckGrayChain(bool killedThisShot, bool reverse, int impactAttack, const char* ballId = "player_standard")
    {
        Result result;
        result.balls = { MakePlayer(),
            MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 1),
            MakeEnemy(3, Vector3(8.0f, 0.0f, 0.0f), 20) };
        result.balls[0].physics.velocity = Vector3(4.0f, 0.0f, 0.0f);
        result.balls[0].hp = 10;
        result.shot.ballId = ballId;
        result.balls[0].physics.shotMomentum.playerDriven = true;
        result.balls[2].collisionDamageMultipliers = { 1.0f, 1.0f };
        result.balls[2].anchorStacks = 4;
        result.shotStatus.impactAttack = impactAttack;
        result.shotStatus.enemyCollisionShield = 4;
        result.playerShieldRemaining = 2;
        World world{ result };
        world.playerId = 1;
        world.order = { 0, 1, 2 };
        world.starts.resize(3);
        if (!killedThisShot)
        {
            result.balls[1].hp = 0;
            result.balls[1].defeated = true;
            result.balls[1].physics.enemy = false;
        }
        world.ResolvePair(0, 1);
        assert(result.balls[1].defeated);
        assert(!result.balls[1].physics.enemy);
        assert(world.Attack(result.balls[1]) == 0);
        assert(result.balls[1].physics.shotMomentum.playerDriven);
        world.ResolvePair(reverse ? 2 : 1, reverse ? 1 : 2);
        assert(result.balls[2].hp == 20 - impactAttack);
        assert(result.balls[2].physics.velocity.x > 0.0f);
        assert(result.balls[2].collisionStage == 0 && result.balls[2].anchorStacks == 4);
        assert(result.shot.playerEnemyContacts == (killedThisShot ? 1 : 0));
        assert(result.shot.enemyEnemyContacts == 0);
        assert(result.playerShieldRemaining == 2 && result.stopShieldGranted == 0);
        assert(result.enemyEnemyHpDamage == impactAttack && result.otherEnemyHpDamage == 0);
        assert(result.eventBallHealing == 0 && result.eventBallHealingPotential == 0);
        assert(result.balls[0].hp == 10); // 死体の追突を分類しても、生存敵同士の回復判定へは含めない。
        assert(result.damage == result.playerEnemyHpDamage + result.enemyEnemyHpDamage + result.otherEnemyHpDamage);
    }

    void CheckHeavyAreaGrowth(int stacks, int expectedHits)
    {
        Result result;
        auto player = MakePlayer();
        player.physics.status.chainImpactRadius = 12;
        result.balls = { player, MakeEnemy(2,Vector3::Zero,100),
            MakeEnemy(3,{0,0,6},20), MakeEnemy(4,{0,0,-6},20),
            MakeEnemy(5,{6,0,0},20), MakeEnemy(6,{10,0,0},20) };
        result.shot.ballId = "player_chain_impact";
        result.shotStatus.heavyFinisherDamagePerCollision = 1;
        result.shotStatus.heavyCollisionConsumeAmount = 5;
        result.heavyCollisions.stackCount = stacks;
        World world{result};
        const auto liveRule = HeavyCollisionRules::PreviewFinisher(result.heavyCollisions,1,5);
        world.ChainImpact(result.balls[0],Vector3::Zero,2,3,false);
        assert(result.chainImpactHits == expectedHits);
        assert(result.heavyFinisherConsumed == (stacks > 0));
        assert(result.heavyCollisions.stackCount == (std::max)(0,stacks-5));
        for (int index = 0; index < 4; ++index)
        {
            const auto& target = result.balls[index+2];
            const int applied = index < expectedHits ? 3 + liveRule.bonusDamage : 0;
            assert(target.hp == 20-applied);
            const auto liveVelocity = AreaImpactRules::OutwardVelocity(Vector3::Zero,
                target.physics.position,Vector3::Zero,applied,index+1);
            assert((target.physics.velocity-liveVelocity).LengthSquared() < 0.000001f);
            assert(target.physics.shotMomentum.playerDriven == (applied > 0));
        }
    }

    void CheckHeavyEmptyAndProtected()
    {
        Result result;
        auto player = MakePlayer();
        player.physics.status.chainImpactRadius = 12;
        result.balls = {player,MakeEnemy(2,Vector3::Zero,100)};
        result.shot.ballId = "player_chain_impact";
        result.shotStatus.heavyFinisherDamagePerCollision = 1;
        result.shotStatus.heavyCollisionConsumeAmount = 5;
        result.heavyCollisions.stackCount = 5;
        World world{result};
        world.ChainImpact(result.balls[0],Vector3::Zero,2,3,false);
        assert(!result.heavyFinisherConsumed && result.heavyCollisions.stackCount == 5);
        result.balls.push_back(MakeEnemy(3,{0,0,6},20));
        auto protection = MakeEnemy(4,{0,0,50},100);
        protection.boardAbility = EnemyBoardAbilityType::ProtectionResonator;
        protection.boardAbilityRadius = 100;
        protection.protectionDamageReduction = 100;
        result.balls.push_back(protection);
        world.ChainImpact(result.balls[0],Vector3::Zero,2,3,false);
        assert(result.chainImpactHits == 0 && result.balls[2].hp == 20);
        assert(result.balls[2].physics.velocity == Vector3::Zero);
        assert(!result.balls[2].physics.shotMomentum.playerDriven);
        assert(!result.heavyFinisherConsumed && result.heavyCollisions.stackCount == 5);
        result.balls[3].active = false;
        world.ChainImpact(result.balls[0],Vector3::Zero,2,3,false);
        assert(result.chainImpactHits == 1 && result.balls[2].hp == 12);
        assert(result.heavyFinisherConsumed && result.heavyCollisions.stackCount == 0);
    }

    void CheckAreaGrayRelay(bool reverse)
    {
        Result result;
        auto player = MakePlayer();
        player.physics.status.chainImpactRadius = 8;
        result.balls = {player,MakeEnemy(2,Vector3::Zero,100),
            MakeEnemy(3,{0,0,6},1),MakeEnemy(4,{0,0,10},20)};
        result.shot.ballId = "player_chain_impact";
        result.shotStatus.heavyFinisherDamagePerCollision = 1;
        result.shotStatus.heavyCollisionConsumeAmount = 5;
        result.shotStatus.impactAttack = 2;
        result.heavyCollisions.stackCount = 5;
        World world{result};
        world.order = {0,1,2,3};
        world.starts.resize(4);
        world.ChainImpact(result.balls[0],Vector3::Zero,2,3,false);
        assert(result.balls[2].defeated && !result.balls[2].physics.enemy);
        const auto liveVelocity = AreaImpactRules::OutwardVelocity(Vector3::Zero,
            {0,0,6},Vector3::Zero,1,1);
        assert(result.balls[2].physics.velocity == liveVelocity);
        assert(result.balls[2].physics.shotMomentum.playerDriven);
        world.ResolvePair(reverse ? 3 : 2,reverse ? 2 : 3);
        assert(result.balls[3].hp == 18 && result.balls[3].physics.velocity.z > 0);
        assert(result.balls[2].physics.shotMomentum.defeatedImpactSpent);
    }

    void CheckAnchorAreaBoundary(int stacks, int threshold, bool reverse,
        bool protectedTarget = false, bool coincident = false)
    {
        Result result;
        result.balls = {MakePlayer(),MakeEnemy(2,{4,0,0},100),
            MakeEnemy(3,coincident ? Vector3(4,0,0) : Vector3(4,0,6),20)};
        result.balls[1].anchorStacks = stacks;
        result.shot.ballId = "player_anchor_finisher";
        result.shotCategory = BallCategory::Anchor;
        result.shotStatus.anchorFinisherAoeThreshold = threshold;
        result.shotStatus.anchorFinisherAoeRadius = 8;
        if (protectedTarget)
        {
            auto protection = MakeEnemy(4,{4,0,50},100);
            protection.boardAbility = EnemyBoardAbilityType::ProtectionResonator;
            protection.boardAbilityRadius = 100;
            protection.protectionDamageReduction = 100;
            result.balls.push_back(protection);
        }
        World world{result};
        world.playerId = 1;
        world.order = {0,1,2};
        world.starts.resize(3);
        world.ResolvePair(reverse ? 1 : 0,reverse ? 0 : 1);
        const bool areaReady = stacks >= threshold;
        const int applied = areaReady && !protectedTarget ? stacks : 0;
        assert(result.balls[2].hp == 20-applied);
        const auto liveVelocity = AreaImpactRules::OutwardVelocity({4,0,0},
            result.balls[2].physics.position,Vector3::Zero,applied,1);
        assert((result.balls[2].physics.velocity-liveVelocity).LengthSquared() < 0.000001f);
        assert(result.balls[2].physics.shotMomentum.playerDriven == (applied > 0));
    }

    void CheckMinionLaunchPrediction(int stacks, int traceCount)
    {
        Result result;
        result.shot.ballId = "player_minion_finisher";
        result.shotStatus.radius = 3.7f;
        result.pierceTraces.stackCount = stacks;
        for (int index = 0; index < traceCount; ++index)
            PierceTraceRules::AddTrace(result.pierceTraces,{0,0,index*15.0f},{20,0,index*15.0f});
        const int consumed = PierceTraceRules::CalculateEffectiveMinionStackConsume(
            result.pierceTraces,15,true);
        const auto liveLaunches = PierceTraceRules::BuildMinionLaunches(
            result.pierceTraces,consumed,true,result.shotStatus.radius);
        World world{result};
        world.LaunchPierceMinions();
        assert(result.balls.size() == liveLaunches.size());
        assert(result.balls.size() == (stacks == 15 && traceCount == 3 ? 5u : static_cast<std::size_t>(traceCount)));
        assert(result.pierceTraces.stackCount == stacks-consumed);
        for (std::size_t index = 0; index < liveLaunches.size(); ++index)
        {
            const auto& minion = result.balls[index];
            const auto& live = liveLaunches[index];
            assert(minion.physics.position == live.start);
            assert(minion.physics.velocity == live.direction * PierceTraceRules::MinionLaunchSpeed);
            assert(minion.attack == live.attack);
            assert(minion.physics.status.radius == 3.7f * live.radiusScale);
            assert(minion.physics.status.knockbackTransfer == live.knockbackMultiplier);
            assert(!minion.physics.status.abilities.pierce);
        }
        if (result.balls.size() == 5)
        {
            const auto& main = result.balls[0];
            for (std::size_t branchIndex : {3u,4u})
            {
                const auto& branch = result.balls[branchIndex];
                const float separation = main.physics.status.radius + branch.physics.status.radius;
                assert((main.physics.position-branch.physics.position).LengthSquared() > separation*separation);
            }
        }
    }

    void CheckGrayDoesNotDamage(bool driven, float speed, float targetSpeed)
    {
        Result result;
        result.balls = { MakeEnemy(1, Vector3::Zero, 20),
            MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 20) };
        auto& gray = result.balls[0];
        auto& target = result.balls[1];
        gray.defeated = true;
        gray.hp = 0;
        gray.physics.enemy = false;
        gray.physics.shotMomentum.playerDriven = driven;
        gray.physics.velocity = Vector3(speed, 0.0f, 0.0f);
        target.physics.velocity = Vector3(targetSpeed, 0.0f, 0.0f);
        target.collisionDamageMultipliers = { 1.0f, 1.0f };
        result.shotStatus.impactAttack = 4;
        result.shotStatus.enemyCollisionShield = 4;

        World world{ result };
        world.order = { 0, 1 };
        world.starts.resize(2);
        world.ResolvePair(0, 1);
        assert(target.hp == 20 && target.collisionStage == 0);
        assert(!gray.physics.shotMomentum.defeatedImpactSpent);
        assert(result.shot.enemyEnemyContacts == 0 && result.stopShieldGranted == 0);
        if (speed > 0.0f) assert(target.physics.velocity.x > targetSpeed);
        else assert(gray.physics.velocity.x < 0.0f);
    }

    void CheckGrayBossEscort()
    {
        Result result;
        result.balls = { MakeEnemy(1, Vector3::Zero, 20),
            MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 20) };
        auto& escort = result.balls[0];
        auto& boss = result.balls[1];
        escort.bossMinion = true;
        escort.defeated = true;
        escort.hp = 0;
        escort.physics.enemy = false;
        escort.physics.shotMomentum.playerDriven = true;
        escort.physics.velocity = Vector3(4.0f, 0.0f, 0.0f);
        boss.physics.boss = true;
        auto expectedArmor = boss.bossState;
        const auto expected = BossEncounterRules::MinionImpact(expectedArmor, boss.hp);
        result.shotStatus.impactAttack = 12;

        World world{ result };
        world.order = { 0, 1 };
        world.starts.resize(2);
        world.ResolvePair(0, 1);
        assert(!escort.active && boss.hp == 20 - expected.damage);
        assert(boss.bossState.armor == expectedArmor.armor);
        assert(result.breakBallHits == 1 && result.bossFixedDamage == expected.damage);
    }

    void CheckProtection()
    {
        Result result;
        result.balls = { MakeEnemy(1, Vector3::Zero, 20),
            MakeEnemy(2, Vector3(0.0f, 0.0f, 8.0f), 20) };
        auto& target = result.balls[0];
        auto& source = result.balls[1];
        target.defense = 1;
        source.boardAbility = EnemyBoardAbilityType::ProtectionResonator;
        source.boardAbilityRadius = 10.0f;
        source.protectionDamageReduction = 1;
        World world{ result };
        world.Damage(target, 3, Vector3::Zero, false);
        assert(target.hp == 19); // EnemyBallと同じ、防御→保護の順序。
        world.Damage(target, 1, Vector3::Zero, false);
        assert(target.hp == 19); // 保護は最小ダメージを吸収できる。
        source.physics.position.x = 100.0f;
        world.Damage(target, 3, Vector3::Zero, false);
        assert(target.hp == 17); // 半径の外へ移動すると保護を解除する。
        source.physics.position.x = 0.0f;
        world.Damage(source, 100, Vector3::Zero, false);
        assert(source.defeated); // 共鳴体は自分自身を保護できない。
        world.Damage(target, 3, Vector3::Zero, false);
        assert(target.hp == 15); // 保持されたその残骸は、保護を提供しない。
    }

    void CheckStoppedPierceMinion()
    {
        Result result;
        Ball minion;
        minion.physics.id = 1;
        minion.physics.minion = true;
        minion.physics.status.radius = 2.0f;
        minion.physics.status.friction = 0.02f;
        minion.physics.velocity = Vector3(0.18f, 0.0f, 0.0f);
        minion.attack = 7;
        minion.hp = minion.maxHp = 1;
        result.balls = { minion,
            MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 20) };
        result.balls[1].physics.velocity = Vector3(-1.0f, 0.0f, 0.0f);
        World world{ result };

        // PierceMinion::FixedUpdateは、摩擦によって実動作と同じIsStoppedの
        // しきい値を下回った直後に小球を破棄する。
        BallPhysicsRules::EnemyFriction(
            result.balls[0].physics.velocity,
            result.balls[0].physics.status.friction);
        assert(result.balls[0].physics.velocity.LengthSquared() < 0.03f);
        world.BeginTick();
        assert(!result.balls[0].active);
        assert(result.balls[0].physics.velocity == Vector3::Zero);
        assert(world.Count() == 1);
        ContinuousBallStepper::Step(world);
        assert(result.balls[1].hp == 20); // 子球による幽霊のような命中や衝撃は発生しない。
        assert(result.balls[1].physics.velocity.x == -1.0f);

        // 移動する子球、停止した敵の残骸、中立球は、物理対象のまま残る。
        result.balls[0].active = true;
        result.balls[0].physics.velocity = Vector3(0.2f, 0.0f, 0.0f);
        result.balls[1].defeated = true;
        result.balls[1].physics.enemy = false;
        result.balls[1].physics.velocity = Vector3::Zero;
        Ball neutral;
        neutral.physics.id = 3;
        neutral.physics.breakBall = true;
        result.balls.push_back(neutral);
        world.BeginTick();
        assert(world.Count() == 3);
    }

    void CheckReflectionSupport(bool hasHeavy)
    {
        Result result;
        result.shot.ballId = "player_standard";
        result.shotCategory = BallCategory::Standard;
        result.deckCategories.heavy = hasHeavy;
        result.cushionCharges.pendingSetupBonus = 1;
        CushionChargeRules::BeginPlayerShot(result.cushionCharges);
        result.balls = { MakePlayer() };
        auto& player = result.balls[0];
        player.physics.position = Vector3(18.1f, 0.0f, 0.0f);
        World world{ result };
        world.playerId = 1;
        world.walls = { {Vector3(20.0f, 0.0f, -30.0f), Vector3(20.0f, 0.0f, 30.0f)} };
        world.Environment(player, player.physics.position);
        assert(result.cushionCharges.setupTriggeredThisShot);
        assert(result.cushionCharges.stackCount == 1);
        assert(result.heavyCollisions.stackCount == (hasHeavy ? 1 : 0));
        assert(result.crossAxisSupportGeneratedThisShot == (hasHeavy ? 1 : 0));
        assert(player.physics.velocity.x < 0.0f);
    }

    void CheckLightweightSupport(bool hasPierce, bool canGenerateHeavy)
    {
        Result result;
        result.shot.ballId = "player_lightweight";
        result.shotCategory = BallCategory::Heavy;
        result.shotStatus.abilities.lightweight = true;
        result.deckCategories.pierce = hasPierce;
        if (!canGenerateHeavy) result.heavyCollisions.gainLimitPerTurn = 0;
        result.balls = { MakePlayer(), MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 100) };
        World world{ result };
        world.playerId = 1;
        world.order = { 0, 1 };
        world.starts.resize(2);
        world.ResolvePair(0, 1);
        const int granted = hasPierce && canGenerateHeavy ? 1 : 0;
        assert(result.pierceTraces.stackCount == granted);
        assert(result.crossAxisSupportGeneratedThisShot == granted);
        assert(result.heavyCollisions.stackCount == (canGenerateHeavy ? 1 : 0));
    }

    void CheckShieldSupport(bool hasReflection)
    {
        Result result;
        result.shot.ballId = "player_stop_shield";
        result.shotCategory = BallCategory::Anchor;
        result.shotStatus.anchorEnemyConsumeLimit = 5;
        result.shotStatus.stopShieldPerStack = 1;
        result.shotStatus.stopShieldCapacity = 15;
        result.deckCategories.reflection = hasReflection;
        result.balls = { MakePlayer(), MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 100) };
        result.balls[1].anchorStacks = 5;
        World world{ result };
        world.playerId = 1;
        world.order = { 0, 1 };
        world.starts.resize(2);
        world.ResolvePair(0, 1);
        assert(result.stopShieldGranted == 5 && result.playerAnchorStacks == 1);
        assert(result.balls[1].anchorStacks == 1); // 共通の付与は消費の後に行う。
        assert(result.cushionCharges.stackCount == (hasReflection ? 1 : 0));
        assert(result.crossAxisSupportGeneratedThisShot == (hasReflection ? 1 : 0));
    }

    void CheckSupportCategoryWorldKey()
    {
        Input input;
        const auto ordinary = WorldKey(input);
        input.deckCategories.heavy = true;
        assert(WorldKey(input) != ordinary);
        input.deckCategories = {};
        input.deckCategories.pierce = true;
        assert(WorldKey(input) != ordinary);
        input.deckCategories = {};
        input.deckCategories.reflection = true;
        assert(WorldKey(input) != ordinary);
        input.deckCategories = {};
        input.shot.relics[static_cast<std::size_t>(RelicType::EmergencyRepairKit)] = true;
        assert(WorldKey(input) != ordinary);
        input.shot.relics[static_cast<std::size_t>(RelicType::EmergencyRepairKit)] = false;
        assert(WorldKey(input) == ordinary);
    }
}

namespace
{
    void CheckEndOfShotRecovery(const char* ballId, int hp, int contacts, bool owned = true)
    {
        const auto sourcePlayer = MakePlayer();
        Result result;
        result.balls = {sourcePlayer,MakeEnemy(2,{4,0,0},20),
            MakeEnemy(3,{4,0,0},20),MakeEnemy(4,{4,0,0},20)};
        result.balls[0].hp = hp;
        result.shot.ballId = ballId;
        result.shotStatus.attack = 2;
        result.shotStatus.impactAttack = 1;
        result.shot.relics[static_cast<std::size_t>(RelicType::EmergencyRepairKit)] = owned;
        World world{result};
        world.playerId = 1;
        world.order = {0,1,2,3};
        world.starts.resize(4);
        for (int contact=0;contact<contacts;++contact)
        {
            result.balls[0].physics.position = Vector3::Zero;
            result.balls[0].physics.velocity = Vector3(2,0,0);
            world.ResolvePair(0,contact+1);
        }
        assert(result.shot.playerEnemyContacts == contacts);
        const auto before = result;
        const auto oldMetrics = OrdinaryShotDamageMetrics::Write(result,result.damage);
        const int expectedPotential = owned && contacts >= 3 ? 1 : 0;
        const int expectedEffective = (std::min)(20-result.balls[0].hp,expectedPotential);
        const int orbEffective = result.eventBallHealing;
        const int orbPotential = result.eventBallHealingPotential;
        const int orbLost = result.eventBallHealingLost;
        // 未完了の予測では終点回復を先取りしない。
        ApplyEndOfShotRelicRecovery(result,false);
        assert(!result.endOfShotRelicRecoveryResolved && result.balls[0].hp == before.balls[0].hp);
        result.complete = true;
        ApplyEndOfShotRelicRecovery(result,false);
        assert(result.endOfShotRelicRecoveryResolved);
        assert(result.endOfShotRelicHealing.potential == expectedPotential);
        assert(result.endOfShotRelicHealing.effective == expectedEffective);
        assert(result.endOfShotRelicHealing.lost == expectedPotential-expectedEffective);
        assert(result.balls[0].hp == before.balls[0].hp+expectedEffective);
        assert(result.eventBallHealing == orbEffective && result.eventBallHealingPotential == orbPotential && result.eventBallHealingLost == orbLost);
        assert(result.damage == before.damage && result.shot.playerEnemyContacts == before.shot.playerEnemyContacts);
        assert(OrdinaryShotDamageMetrics::Write(result,result.damage) == oldMetrics);
        for (std::size_t index=1;index<result.balls.size();++index)
            assert(BallJson(result.balls[index]) == BallJson(before.balls[index]));
        assert(result.balls[0].physics.position == before.balls[0].physics.position);
        assert(result.balls[0].physics.velocity == before.balls[0].physics.velocity);
        if (!owned)
            for (std::size_t index=0;index<result.balls.size();++index)
                assert(BallJson(result.balls[index]) == BallJson(before.balls[index]));
        // 同じ予測結果へ終了通知を重ねても一度だけ。
        ApplyEndOfShotRelicRecovery(result,false);
        assert(result.balls[0].hp == before.balls[0].hp+expectedEffective);
        assert(sourcePlayer.hp == 20);
        auto ordinary = oldMetrics;
        ShotEndRecoveryMetrics::Append(ordinary,result,hp,result.balls[0].hp);
        nlohmann::json boss = {{"direct_damage",before.playerEnemyHpDamage},{"fixed_damage",0},{"player_hp_loss",0}};
        ShotEndRecoveryMetrics::Append(boss,result,hp,result.balls[0].hp);
        for (const auto* value : {&ordinary,&boss})
        {
            assert((*value)["player_hp_scope"] == "after_shot_end_effects_before_enemy_turn");
            assert((*value)["player_hp_before"] == hp && (*value)["player_hp_after"] == result.balls[0].hp);
            assert((*value)["end_of_shot_relic_healing"]["potential_healing"] == expectedPotential);
            assert((*value)["end_of_shot_relic_healing"]["effective_healing"] == expectedEffective);
            assert((*value)["end_of_shot_relic_healing"]["lost_healing"] == expectedPotential-expectedEffective);
            assert((*value)["end_of_shot_relic_healing"]["source"] == "emergency_repair_kit");
            assert((*value)["end_of_shot_relic_healing"]["triggered"] == (expectedEffective>0));
        }
        if (std::string_view(ballId)=="player_healing" && contacts==3)
            assert(orbPotential == 6);
        if (std::string_view(ballId)=="player_vampire" && contacts==3)
            assert(orbPotential == 3);
    }

    void CheckNoEndOfShotRecoveryAfterDeathOrInvalidContacts()
    {
        Result result;
        result.balls = {MakePlayer(),MakeEnemy(2,{4,0,0},0)};
        result.balls[0].hp = 10;
        result.balls[1].defeated = true;
        result.balls[1].physics.enemy = false;
        result.shot.relics[static_cast<std::size_t>(RelicType::EmergencyRepairKit)] = true;
        result.shot.playerEnemyContacts = 2;
        World world{result};
        world.playerId = 1;
        world.order = {0,1};
        world.starts.resize(2);
        world.ResolvePair(0,1); // 死体への物理接触は閾値へ足さない。
        for (int contact=0;contact<4;++contact) result.shot.Wall();
        assert(result.shot.playerEnemyContacts == 2 && result.shot.enemyEnemyContacts == 0);
        result.complete = true;
        ApplyEndOfShotRelicRecovery(result,false);
        assert(result.balls[0].hp == 10 && result.endOfShotRelicHealing.potential == 0);

        Result death;
        death.balls = {MakePlayer()};
        death.balls[0].hp = 2;
        death.shot = result.shot;
        death.shot.playerEnemyContacts = 3;
        World pocket{death};
        pocket.playerId = 1;
        pocket.playerPocketDamage = 2;
        pocket.pockets = {{Vector3::Zero,6.0f}};
        assert(pocket.CheckPocket(death.balls[0],Vector3::Zero));
        assert(pocket.gameOver && death.balls[0].defeated && death.balls[0].hp == 0);
        death.complete = true;
        ApplyEndOfShotRelicRecovery(death,pocket.gameOver);
        assert(!death.endOfShotRelicRecoveryResolved && death.endOfShotRelicHealing.potential == 0);
        assert(death.balls[0].hp == 0 && death.balls[0].defeated);
        ApplyEndOfShotRelicRecovery(death,false); // 不整合入力でも死亡フラグは復活させない。
        assert(death.balls[0].hp == 0 && death.balls[0].defeated);
        nlohmann::json deathMetrics;
        ShotEndRecoveryMetrics::Append(deathMetrics,death,2,0);
        assert(deathMetrics["player_hp_after"] == 0 && deathMetrics["net_healing"] == 0);
        assert(deathMetrics["player_hp_scope"] == "physical_stop_before_shot_end_effects");
        assert(deathMetrics["end_of_shot_relic_healing"]["resolved"] == false);
        assert(deathMetrics["end_of_shot_relic_healing"]["effective_healing"] == 0);
    }

    void CheckEventHealingPrediction(const char* ballId, bool direct, int hp, bool defeatedTarget = false,
        int attack = 3, int impact = 2)
    {
        const Ball sourcePlayer = MakePlayer();
        const Ball sourceEnemy = MakeEnemy(2,Vector3(4.0f,0,0),20);
        Result result;
        result.balls = {sourcePlayer,sourceEnemy};
        result.balls[0].hp = hp;
        result.shot.ballId = ballId;
        result.shotStatus.attack = attack;
        result.shotStatus.impactAttack = impact;
        result.balls[0].attack = 100; // レリック/オーラの攻撃補正は回復量に加えない。
        if (!direct)
        {
            result.balls.push_back(MakeEnemy(3,Vector3(8.0f,0,0),20));
            result.balls[1].physics.velocity = Vector3(2,0,0);
            result.balls[1].physics.shotMomentum.playerDriven = true;
        }
        if (defeatedTarget)
        {
            result.balls[1].defeated = true;
            result.balls[1].physics.enemy = false;
            result.balls[1].hp = 0;
        }
        World world{result};
        world.playerId = 1;
        world.order = direct ? std::vector<std::size_t>{0,1} : std::vector<std::size_t>{0,1,2};
        world.starts.resize(result.balls.size());
        world.ResolvePair(direct ? 0 : 1,direct ? 1 : 2);
        const bool healing = std::string_view(ballId) == "player_healing";
        const int potential = defeatedTarget ? 0 : (healing ? (direct ? attack : impact) : (direct ? (attack >= 4 ? 2 : 1) : 0));
        const int expected = (std::min)(20-hp,potential);
        assert(result.eventBallHealing == expected);
        assert(result.eventBallHealingPotential == potential);
        assert(result.eventBallHealingLost == potential-expected);
        assert(result.balls[0].hp == hp+expected);
        if (!defeatedTarget && healing)
            for (std::size_t i=1; i<result.balls.size(); ++i) assert(result.balls[i].hp == 20);
        if (!defeatedTarget && !healing && direct) assert(result.balls[1].hp < 20);
        const auto metrics = OrdinaryShotDamageMetrics::Write(result, result.damage);
        assert(metrics["damage"] == result.playerEnemyHpDamage + result.enemyEnemyHpDamage + result.otherEnemyHpDamage);
        assert(metrics["pocket_removed_hp"] == 0);
        if (healing || defeatedTarget) assert(metrics["damage"] == 0 && metrics["direct_damage"] == 0);
        else if (direct) assert(metrics["direct_damage"] == 20); // 攻撃100でも残HP20を超えて数えない。
        const int once = result.eventBallHealing;
        const int potentialOnce = result.eventBallHealingPotential;
        const int lostOnce = result.eventBallHealingLost;
        world.ResolvePair(direct ? 0 : 1,direct ? 1 : 2);
        assert(result.eventBallHealing == once); // 同じ有効接触は重複計上しない。
        assert(result.eventBallHealingPotential == potentialOnce && result.eventBallHealingLost == lostOnce);
        assert(sourcePlayer.hp == 20 && sourceEnemy.hp == 20); // コピーの更新は入力を変更しない。
    }

    void CheckOrdinaryDamageMeasurement()
    {
        Result result;
        const auto source = MakeEnemy(2,Vector3::Zero,8);
        result.balls = {source, MakeEnemy(3,{100,0,0},3), MakeEnemy(4,{200,0,0},3)};
        World world{result};
        world.Damage(result.balls[0],2,{},false,EnemyDamageSource::PlayerEnemyContact);
        world.Damage(result.balls[0],1,{},false,EnemyDamageSource::EnemyEnemyContact);
        for (int index : {1,2})
        {
            world.Damage(result.balls[index],2,{},false,EnemyDamageSource::PlayerEnemyContact);
            world.Damage(result.balls[index],1,{},false,EnemyDamageSource::EnemyEnemyContact);
        }
        assert(result.damage == 9 && result.balls[0].hp == 5);
        world.pockets = {{Vector3::Zero,6.0f}};
        assert(world.CheckPocket(result.balls[0],{}));
        assert(result.damage == 14 && result.balls[0].hp == 0); // 旧集計・物理終点は不変。
        const auto metrics = OrdinaryShotDamageMetrics::Write(result,14,true);
        assert(metrics["damage"] == 9 && metrics["direct_damage"] == 6);
        assert(metrics["enemy_enemy_damage"] == 3 && metrics["other_enemy_damage"] == 0);
        assert(metrics["pocket_removed_hp"] == 5 && metrics["total_hp_reduction"] == 14);
        assert(metrics["damage_measurement_schema_version"] == 3);
        assert(metrics["source_attribution_scope"] == "per_effect_source_not_actual_log_last_contact_context");
        assert(metrics["phase_cleared"] == true && metrics["encounter_cleared"] == true);
        Input phaseInput;
        phaseInput.phaseBattle = true;
        phaseInput.currentPhase = 1;
        phaseInput.totalPhases = 2;
        auto phasePrediction = result;
        phasePrediction.bossPendingPhases = BossCompletion(result.balls,phaseInput).pendingPhases;
        const auto firstPhase = OrdinaryShotDamageMetrics::Write(phasePrediction,14,true);
        assert(firstPhase["phase_cleared"] == true && firstPhase["encounter_cleared"] == false);
        assert(firstPhase["pending_phases"] == true && firstPhase["clear_score_scope"] == "current_board_enemy_clear");
        const auto notCleared = OrdinaryShotDamageMetrics::Write(phasePrediction,9,false);
        assert(notCleared["phase_cleared"] == false && notCleared["encounter_cleared"] == false);
        phaseInput.currentPhase = 2;
        phasePrediction.bossPendingPhases = BossCompletion(result.balls,phaseInput).pendingPhases;
        const auto lastPhase = OrdinaryShotDamageMetrics::Write(phasePrediction,14,true);
        assert(lastPhase["phase_cleared"] == true && lastPhase["encounter_cleared"] == true);
        assert(lastPhase["pending_phases"] == false);
        const nlohmann::json candidate = {
            {"candidate_id", "4:44"}, {"target_id", "enemy:1"}, {"metrics", metrics},
            {"score", 39.7}, {"score_breakdown", {{"damage",9},{"pocket_removal",5}}},
            {"contact_kind", "direct"}, {"power", 6.0},
            {"direction", {{"x",1},{"z",0}}}, {"velocity", {{"x",6},{"z",0}}},
        };
        auto scored = candidate;
        scored["metrics"]["enemy_kills"] = 3;
        scored["metrics"]["enemy_chain_contacts"] = 1;
        nlohmann::json ordinaryTelemetry = {{"model","ordinary_shared_ccd_v1"},
            {"state_key","state"}, {"boss_evaluation",scored}};
        OrdinaryShotDamageMetrics::AppendDecisionTelemetry(ordinaryTelemetry,scored);
        const auto& canonical = ordinaryTelemetry["build_evaluation"];
        assert(canonical["metrics"]["damage"] == 9 && canonical["predicted_kill_count"] == 3);
        assert(canonical["target_id"] == "enemy:1" && canonical["score"] == 39.7);
        assert(canonical["predicted_chain_count"] == 1 && canonical["shot_path"]["candidate_id"] == "4:44");
        assert(ordinaryTelemetry["boss_evaluation"] == scored && ordinaryTelemetry["state_key"] == "state");
        nlohmann::json bossTelemetry = {{"model","boss_shared_ccd_v4_escorts"},
            {"state_key","boss"}, {"boss_evaluation",scored}};
        const auto unchangedBoss = bossTelemetry;
        OrdinaryShotDamageMetrics::AppendDecisionTelemetry(bossTelemetry,scored);
        assert(bossTelemetry == unchangedBoss);
        for (const char* id : {"player_standard","player_healing","player_vampire"})
        {
            const float weight = ShotRecoveryEvaluation::DamageWeight(id);
            assert((metrics["damage"].get<int>() + metrics["pocket_removed_hp"].get<int>()) * weight == result.damage * weight);
        }
        assert(world.CheckPocket(result.balls[0],{})); // 入球済み/死体の残HPは二重に数えない。
        assert(result.damage == 14 && result.normalPocketRemovedHp == 5);
        assert(source.hp == 8 && source.active && !source.defeated);

        Result overkill;
        overkill.balls = {MakeEnemy(2,{},3)};
        World damageWorld{overkill};
        damageWorld.Damage(overkill.balls[0],100,{},false,EnemyDamageSource::PlayerEnemyContact);
        damageWorld.Damage(overkill.balls[0],100,{},false,EnemyDamageSource::PlayerEnemyContact);
        assert(overkill.damage == 3 && overkill.playerEnemyHpDamage == 3);
        damageWorld.pockets = {{Vector3::Zero,6.0f}};
        assert(damageWorld.CheckPocket(overkill.balls[0],{}));
        assert(overkill.damage == 3 && overkill.normalPocketRemovedHp == 0);
        const auto overkillMetrics = OrdinaryShotDamageMetrics::Write(overkill,3);
        assert(overkillMetrics["damage"] == 3 && overkillMetrics["pocket_removed_hp"] == 0);

        Result bossResult;
        auto boss = MakeEnemy(2,{},5);
        boss.maxHp = 40;
        boss.physics.boss = true;
        boss.bossState.armor = 0;
        boss.bossState.shotsRemaining = 2;
        bossResult.balls = {boss};
        World bossWorld{bossResult};
        bossWorld.pockets = {{Vector3::Zero,6.0f}};
        assert(bossWorld.CheckPocket(bossResult.balls[0],{}));
        assert(bossResult.balls[0].defeated && bossResult.damage == 5);
        assert(bossResult.bossPocketDamage == 5 && bossResult.normalPocketRemovedHp == 0);
        assert(bossResult.otherEnemyHpDamage == 5); // 実戦でも記録するボス入球HPダメージは除外しない。
        assert(bossWorld.CheckPocket(bossResult.balls[0],{}));
        assert(bossResult.damage == 5 && bossResult.otherEnemyHpDamage == 5);
        const auto bossMetrics = OrdinaryShotDamageMetrics::Write(bossResult,5);
        assert(bossMetrics["damage"] == 5 && bossMetrics["pocket_removed_hp"] == 0);
    }
}

int main()
{
    CheckEndOfShotRecovery("player_standard",10,2);
    CheckEndOfShotRecovery("player_standard",10,3);
    CheckEndOfShotRecovery("player_standard",20,3);
    CheckEndOfShotRecovery("player_healing",13,3);
    CheckEndOfShotRecovery("player_healing",14,3);
    CheckEndOfShotRecovery("player_vampire",16,3);
    CheckEndOfShotRecovery("player_vampire",17,3);
    CheckEndOfShotRecovery("player_standard",10,3,false);
    CheckEndOfShotRecovery("player_healing",13,3,false);
    CheckEndOfShotRecovery("player_vampire",16,3,false);
    CheckNoEndOfShotRecoveryAfterDeathOrInvalidContacts();
    CheckOrdinaryDamageMeasurement();
    {
        BallStatus unspecified;
        unspecified.radius = 0;
        const auto resolved = OfferedPhysicsStatus(unspecified,1.0f,Vector3(2.4f,2.4f,2.4f));
        assert(resolved.radius == 2.4f);
        BallPhysicsRules::Body body;
        body.status = resolved;
        assert(ContinuousBallStepper::Valid(body));
        unspecified.radius = 3.0f;
        assert(OfferedPhysicsStatus(unspecified,2.0f,Vector3(2.4f,2.4f,2.4f)).radius == 3.0f);
        unspecified.radius = 0;
        assert(OfferedPhysicsStatus(unspecified,2.0f,Vector3(1.0f,2.0f,1.0f)).radius == 4.0f);
        assert(unspecified.radius == 0); // 保存済みの調整値自体は変更しない。
    }
    CheckEventHealingPrediction("player_healing",true,10);
    CheckEventHealingPrediction("player_healing",false,10);
    CheckEventHealingPrediction("player_healing",true,19);
    CheckEventHealingPrediction("player_healing",true,20);
    CheckEventHealingPrediction("player_healing",true,10,true);
    CheckEventHealingPrediction("player_vampire",true,10);
    CheckEventHealingPrediction("player_vampire",false,10);
    for (int level=0; level<3; ++level)
    {
        CheckEventHealingPrediction("player_healing",true,10,false,2+level,level==2?2:1);
        CheckEventHealingPrediction("player_healing",false,10,false,2+level,level==2?2:1);
        CheckEventHealingPrediction("player_vampire",true,10,false,2+level,level==2?2:1);
        CheckEventHealingPrediction("player_vampire",false,10,false,2+level,level==2?2:1);
    }
    assert(ShotRecoveryEvaluation::RecoveryWeight("player_healing",20) > ShotRecoveryEvaluation::DamageWeight("player_healing"));
    assert(ShotRecoveryEvaluation::RecoveryWeight("player_vampire",20) > 0);
    assert(ShotRecoveryEvaluation::DamageWeight("player_vampire") > 0);
    {
        auto core = MakeEnemy(2,Vector3::Zero,0);
        core.physics.boss = true;
        core.defeated = true;
        auto escort = MakeEnemy(3,{10,0,0},3);
        escort.bossMinion = true;
        escort.hasPlannedAttack = true;
        escort.plannedAttackDamage = 2;
        auto ordinary = MakeEnemy(4,{20,0,0},5);
        ordinary.hasPlannedAttack = true;
        ordinary.plannedAttackDamage = 3;
        const std::vector<Ball> remaining = {core,escort,ordinary};
        Input input;
        auto completion = BossCompletion(remaining,input);
        assert(completion.coreDefeated && completion.battleCleared);
        assert(completion.retiring == 1 && completion.ordinaryRemaining == 1);
        assert(PostShotEnemyTurnDamage(remaining,completion,0) == 0); // 旧形式ではコアの死亡で勝利する。
        input.phaseBattle = true;
        input.currentPhase = input.totalPhases = 2;
        completion = BossCompletion(remaining,input);
        assert(completion.coreDefeated && !completion.battleCleared && !completion.pendingPhases);
        assert(completion.retiring == 1 && completion.ordinaryRemaining == 1);
        assert(PostShotEnemyTurnDamage(remaining,completion,1) == 2); // 退場した取り巻きは除外する。
        assert(PostShotEnemyTurnDamage(remaining,completion,9) == 0);
        auto cleared = remaining;
        cleared[2].defeated = true;
        cleared[2].hp = 0;
        completion = BossCompletion(cleared,input);
        assert(completion.battleCleared && completion.retiring == 1);
        assert(PostShotEnemyTurnDamage(cleared,completion,0) == 0);
        input.currentPhase = 1;
        completion = BossCompletion(cleared,input);
        assert(completion.coreDefeated && !completion.battleCleared && completion.pendingPhases);
        assert(completion.ordinaryRemaining == 0 && completion.retiring == 1);
        assert(PostShotEnemyTurnDamage(cleared,completion,0) == 0); // 後のフェーズは、この敵ターンの後に出現する。
        auto alive = remaining;
        alive[0].hp = 60;
        alive[0].defeated = false;
        alive[0].hasPlannedAttack = true;
        alive[0].plannedAttackDamage = 2;
        completion = BossCompletion(alive,input);
        assert(!completion.coreDefeated && !completion.battleCleared && completion.retiring == 0);
        assert(PostShotEnemyTurnDamage(alive,completion,2) == 5); // ボス2 + 取り巻き2 + 通常敵3 - シールド2。
        alive[2].plannedAttackDamage = 0;
        alive[0].hasPlannedAttack = alive[1].hasPlannedAttack = false;
        assert(PostShotEnemyTurnDamage(alive,completion,0) == 1); // 発射された攻撃の最小ダメージは1。
        alive[2].hasPlannedAttack = false;
        assert(PostShotEnemyTurnDamage(alive,completion,0) == 0);
    }
    {
        const auto preview = [](EnemyActionType action,bool phase,int timer,bool stun,bool charge,bool charging) {
            return PreviewEnemyAttack(action,phase,timer,stun,charge,charging,2,1.0f,2.0f);
        };
        assert(preview(EnemyActionType::Wait,true,1,false,false,false) == std::make_pair(true,2));
        assert(!preview(EnemyActionType::Wait,true,2,false,false,false).first);
        assert(!preview(EnemyActionType::Wait,false,1,false,false,false).first); // ボスステージで確定済みの待機。
        assert(!preview(EnemyActionType::Wait,true,1,false,true,false).first); // ChargeStart
        assert(preview(EnemyActionType::Wait,true,1,false,true,true) == std::make_pair(true,4));
        assert(!preview(EnemyActionType::Wait,true,1,true,true,true).first);
        assert(!preview(EnemyActionType::ChargeAttack,false,1,false,true,false).first);
        Input input;
        const auto legacyKey = WorldKey(input);
        input.phaseBattle = true;
        assert(WorldKey(input) != legacyKey);
        const auto phaseKey = WorldKey(input);
        input.totalPhases = 2;
        assert(WorldKey(input) != phaseKey);
        const auto countKey = WorldKey(input);
        input.currentPhase = 1;
        assert(WorldKey(input) != countKey);
    }
    CheckHeavyAreaGrowth(0,2);
    CheckHeavyAreaGrowth(4,2);
    CheckHeavyAreaGrowth(5,3);
    CheckHeavyAreaGrowth(9,3);
    CheckHeavyEmptyAndProtected();
    CheckAreaGrayRelay(false);
    CheckAreaGrayRelay(true);
    for (bool reverse : {false,true})
    {
        CheckAnchorAreaBoundary(4,5,reverse);
        CheckAnchorAreaBoundary(5,5,reverse);
        CheckAnchorAreaBoundary(4,4,reverse);
        CheckAnchorAreaBoundary(5,5,reverse,true);
        CheckAnchorAreaBoundary(5,5,reverse,false,true);
    }
    for (int stacks = 9; stacks <= 15; ++stacks)
        CheckMinionLaunchPrediction(stacks,3);
    CheckMinionLaunchPrediction(15,1);
    CheckMinionLaunchPrediction(15,2);
    CheckChainAfterContact(false, 1);
    CheckChainAfterContact(true, 1);
    CheckChainAfterContact(false, 10);
    CheckChainAfterContact(true, 10);
    CheckGrayChain(true, false, 5);
    CheckGrayChain(false, false, 5);
    CheckGrayChain(false, true, 5);
    CheckGrayChain(false, true, 0);
    CheckGrayChain(false, false, 5, "player_healing");
    CheckGrayChain(false, true, 5, "player_healing");
    CheckGrayChain(false, false, 5, "player_vampire");
    CheckGrayDoesNotDamage(false, 2.0f, 0.0f);
    CheckGrayDoesNotDamage(true, 0.2f, 0.0f);
    CheckGrayDoesNotDamage(true, 0.0f, -2.0f);
    CheckGrayDoesNotDamage(true, 2.0f, 1.9f);
    CheckGrayBossEscort();
    CheckProtection();
    CheckStoppedPierceMinion();
    CheckReflectionSupport(false);
    CheckReflectionSupport(true);
    CheckLightweightSupport(false, true);
    CheckLightweightSupport(true, false);
    CheckLightweightSupport(true, true);
    CheckShieldSupport(false);
    CheckShieldSupport(true);
    CheckSupportCategoryWorldKey();
    std::cout << "shot prediction combat regressions passed\n";
}
