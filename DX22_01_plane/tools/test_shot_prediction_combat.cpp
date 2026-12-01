// Exercise the production prediction contact adapter, including its private
// value-only world. The fail-fast adapters below are never used by these tests.
#include "../BallShotPrediction.cpp"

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

        // Live BallCollisionComponent dispatches PlayerChainImpact using the
        // pre-contact defeat state, including when the direct hit is lethal.
        assert(result.balls[1].hp == (std::max)(0, targetHp - 3));
        assert(result.balls[2].hp == 11); // 3 contact attack + 3*2 Heavy bonus.
        assert(result.chainImpactHits == 1);
        assert(result.heavyFinisherConsumed);
        assert(result.heavyCollisions.stackCount == 0);
        world.ResolvePair(reverse ? 1 : 0, reverse ? 0 : 1);
        assert(result.balls[2].hp == 11); // Persistent contact cannot retrigger.
    }

    void CheckGrayChain(bool killedThisShot, bool reverse, int impactAttack)
    {
        Result result;
        result.balls = { MakePlayer(),
            MakeEnemy(2, Vector3(4.0f, 0.0f, 0.0f), 1),
            MakeEnemy(3, Vector3(8.0f, 0.0f, 0.0f), 20) };
        result.balls[0].physics.velocity = Vector3(4.0f, 0.0f, 0.0f);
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
        assert(target.hp == 19); // Same defense -> protection order as EnemyBall.
        world.Damage(target, 1, Vector3::Zero, false);
        assert(target.hp == 19); // Protection can absorb the minimum damage.
        source.physics.position.x = 100.0f;
        world.Damage(target, 3, Vector3::Zero, false);
        assert(target.hp == 17); // Moving outside the radius removes protection.
        source.physics.position.x = 0.0f;
        world.Damage(source, 100, Vector3::Zero, false);
        assert(source.defeated); // A resonator cannot protect itself.
        world.Damage(target, 3, Vector3::Zero, false);
        assert(target.hp == 15); // Its retained corpse provides no protection.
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

        // PierceMinion::FixedUpdate destroys the small ball immediately after
        // friction puts it below the same IsStopped threshold used by runtime.
        BallPhysicsRules::EnemyFriction(
            result.balls[0].physics.velocity,
            result.balls[0].physics.status.friction);
        assert(result.balls[0].physics.velocity.LengthSquared() < 0.03f);
        world.BeginTick();
        assert(!result.balls[0].active);
        assert(result.balls[0].physics.velocity == Vector3::Zero);
        assert(world.Count() == 1);
        ContinuousBallStepper::Step(world);
        assert(result.balls[1].hp == 20); // No ghost hit or impulse from the minion.
        assert(result.balls[1].physics.velocity.x == -1.0f);

        // A moving minion, a stopped enemy corpse and a neutral remain physical.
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
        assert(result.balls[1].anchorStacks == 1); // Common grant follows consumption.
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
    }
}

int main()
{
    CheckChainAfterContact(false, 1);
    CheckChainAfterContact(true, 1);
    CheckChainAfterContact(false, 10);
    CheckChainAfterContact(true, 10);
    CheckGrayChain(true, false, 5);
    CheckGrayChain(false, false, 5);
    CheckGrayChain(false, true, 5);
    CheckGrayChain(false, true, 0);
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
