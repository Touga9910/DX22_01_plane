// Run the production collision adapter, EnemyBall damage/defeat transition,
// BallComponent, and object/component ownership without creating a GPU device.
// Rendering, logging, and Game's event routing are boundary adapters below.
#include "../BallCollisionComponent.h"
#include "../BallComponent.h"
#include "../BallFactory.h"
#include "../BallPhysicsComponent.h"
#include "../BallRenderComponent.h"
#include "../BallStatusComponent.h"
#include "../BalanceLogger.h"
#include "../BreakBall.h"
#include "../Camera.h"
#include "../EnemyBall.h"
#include "../EnemyPhaseActionRules.h"
#include "../GameBattleCommands.h"
#include "../GameBattleEvents.h"
#include "../GameBattleView.h"
#include "../GameObject.h"
#include "../GameRuntime.h"
#include "../GameWorld.h"
#include "../PlayerBall.h"
#include "../Pocket.h"
#include "../Renderer.h"
#include "../ShotRelicRules.h"
#include "../imgui/imgui.h"

#include <cassert>
#include <crtdbg.h>
#include <cstdlib>
#include <iostream>

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Matrix;
using DirectX::SimpleMath::Vector3;

namespace
{
    GameWorld world;
    ShotRelicRules shot;
    int physicalContacts=0;
    int liveEnemySynergyContacts=0;
    int currentImpactAttack=1;
    int defeatNotifications=0;
    int defeatRewardMoney=0;
    EnemyActionType observedDefeatAction=EnemyActionType::Wait;
    int observedDefeatAttack=0;
    bool observedDefeatCharging=false;
    EnemyDefeatSnapshot observedDefeatSnapshot{};
}

GameWorld& GameRuntime::World() { return world; }
Camera& GameRuntime::MainCamera() { std::abort(); }
void Camera::SetCamera(int) { std::abort(); }
ID3D11DeviceContext* Renderer::m_pDeviceContext=nullptr;
ID3D11Device* Renderer::m_pDevice=nullptr;
BallRenderComponent::~BallRenderComponent()=default;
void BallRenderComponent::OnDestroy() {}
void BallRenderComponent::LoadModel(const char*,const char*) {}
void BallRenderComponent::SetTint(const Color&) {}
void BallRenderComponent::SetDefeatVisualProgress(float) {}
void BallRenderComponent::BeginDraw() { std::abort(); }
void BallRenderComponent::DrawMesh(const Matrix&) { std::abort(); }
void PlayerBall::RefreshNuisanceDebuffs() { std::abort(); }
void BreakBall::HitBoss(EnemyBall&) { std::abort(); }
Collision::Sphere Pocket::GetSphere() const { std::abort(); }
NuisanceBall* BallFactory::CreateNuisanceBall(const NuisanceBallData&,const Vector3&) { std::abort(); }
namespace ImGui
{
    void PushID(const char*) { std::abort(); }
    void PopID() { std::abort(); }
    void Text(const char*,...) { std::abort(); }
    bool SliderFloat(const char*,float*,float,float,const char*,ImGuiSliderFlags) { std::abort(); }
    bool CollapsingHeader(const char*,ImGuiTreeNodeFlags) { std::abort(); }
}

BalanceLogger::BalanceLogger()=default;
BalanceLogger& BalanceLogger::GetInstance() { static BalanceLogger logger; return logger; }
void BalanceLogger::RecordEvent(const std::string&,const nlohmann::json&) {}
void BalanceLogger::RecordEnemyDamage(const std::string&,int) {}
void BalanceLogger::RecordNonCollisionEnemyDamage(const std::string&,const std::string&,int) { std::abort(); }
void BalanceLogger::RecordWallReflection(int,const std::string&,const std::string&,float,float,float,float,float,float,float,float) { std::abort(); }
void BalanceLogger::RecordEnemyEnemyCollision(std::uintptr_t,const std::string&,
    std::uintptr_t,const std::string&,float,float,float) { ++physicalContacts; }
void BalanceLogger::RecordDamageCollision(BalanceCollisionType,int,int) {}
void BalanceLogger::RecordPierceAttack(PierceAttackSource,std::uintptr_t,std::uintptr_t,int,int,bool) {}
void BalanceLogger::RecordBounceSpecialDamage(int,int,int) {}

BattleState GameBattleView::State() { return BattleState::BallsMoving; }
bool GameBattleView::IsCurrentShotPierceCategory() { return false; }
bool GameBattleView::IsCurrentShotBounceCategory() { return false; }
bool GameBattleView::IsPinballTarget(std::uintptr_t) { return false; }
int GameBattleView::CurrentShotCollisionAttackBonus() { return shot.collisionBonus; }
int GameBattleView::CurrentShotImpactAttack() { return currentImpactAttack; }
int GameBattleView::ScaleEnemyCollisionDamage(int damage) { return damage; }
int GameBattleView::PierceMaximumUses() { return 0; }
float GameBattleView::PierceSpeedRetention() { return 1; }
int GameBattleCommands::ConsumeBankShotDamageMultiplier() { return 1; }
int GameBattleCommands::ConsumePlayerEnemyRelicDamageBonus() { return 0; }
int GameBattleEvents::EnemyEnemySynergyCollision(EnemyBall*,EnemyBall*,const Vector3&,const Vector3&)
{
    ++liveEnemySynergyContacts;
    return 0;
}
PlayerEnemySynergyResult GameBattleEvents::PlayerEnemySynergyCollision(EnemyBall*,const Vector3&) { return {}; }
void GameBattleEvents::EnemyAbilityStateChanged(const EnemyAbilityStateChangedEvent&) {}
void GameBattleEvents::EnemyDefeated(EnemyBall* enemy, const EnemyDefeatSnapshot& snapshot)
{
    ++defeatNotifications;
    defeatRewardMoney += enemy->GetRewardMoney();
    observedDefeatAction=enemy->GetPlannedAction();
    observedDefeatAttack=enemy->GetAttack();
    observedDefeatCharging=enemy->IsCharging();
    observedDefeatSnapshot=snapshot;
}
void GameBattleEvents::EnemyPocketed(EnemyBall*) { std::abort(); }
void GameBattleEvents::PlayerDirectionChange(const Vector3&) { std::abort(); }
void GameBattleEvents::PlayerWallCollision(int,const Vector3&,Vector3&) { std::abort(); }
void GameBattleEvents::EnemyWallCollision(EnemyBall*,const Vector3&,Vector3&) { std::abort(); }
void GameBattleEvents::WallImpact(const Vector3&,float,const void*) { std::abort(); }
void GameBattleEvents::PlayerPiercedEnemy(EnemyBall*,const Vector3&,const Vector3&) { std::abort(); }
void GameBattleEvents::PlayerChainImpact(const Vector3&,const EnemyBall*,int,float) { std::abort(); }
void GameBattleEvents::AnchorStopped(EnemyBall*) { std::abort(); }
void GameBattleEvents::DamageBallCollision(DamageBallCollisionType type)
{
    shot.Contact(type==DamageBallCollisionType::PlayerEnemy);
}
void GameBattleEvents::CombatFeedback(const Vector3&,int,bool,bool,const EnemyBall*) {}
void GameBattleEvents::CollisionImpact(const Vector3&,const Vector3&,const Vector3&,
    float,CombatCollisionKind,int,bool,const EnemyBall*,const EnemyBall*) {}
void GameBattleEvents::BalanceAutoFullHpEnemySurvived() {}

namespace
{
    EnemyBall* AddEnemy(const Vector3& position, bool chargeEnabled=true)
    {
        auto* object=world.Create("collision_test_enemy");
        object->AddComponent<BallStatusComponent>();
        auto* physics=object->AddComponent<BallPhysicsComponent>();
        object->AddComponent<SphereColliderComponent>(2.0f,false);
        object->AddComponent<BallRenderComponent>();
        auto* collision=object->AddComponent<BallCollisionComponent>();
        auto* ball=object->AddComponent<BallComponent>();
        collision->BindBall(*ball);
        EnemyData data;
        data.id="enemy_test";
        data.maxHp=20;
        data.rewardMoney=7;
        data.canCharge=chargeEnabled;
        data.status.radius=2.0f;
        data.status.mass=1.0f;
        data.status.restitution=0.8f;
        data.status.friction=0.02f;
        data.status.attack=7;
        data.status.defense=0;
        data.collisionDamageMultipliers={1.0f,1.0f};
        data.initPosition=position;
        auto* enemy=object->AddComponent<EnemyBall>(data);
        assert(!object->IsDestroyRequested()&&collision->CanSimulate());
        assert(ball->GetHP()==20&&ball->GetAttack()==7);
        physics->Velocity()=Vector3::Zero;
        return enemy;
    }

    void ResetFixture(int impactAttack=1)
    {
        world.Clear();
        shot={};
        physicalContacts=0;
        liveEnemySynergyContacts=0;
        currentImpactAttack=impactAttack;
        defeatNotifications=0;
        defeatRewardMoney=0;
        observedDefeatAction=EnemyActionType::Wait;
        observedDefeatAttack=0;
        observedDefeatCharging=false;
        observedDefeatSnapshot={};
    }

    BallCollisionComponent& CollisionOf(EnemyBall& enemy)
    {
        return *enemy.GetGameObject()->GetComponent<BallCollisionComponent>();
    }

    void Drive(EnemyBall& body, float velocity)
    {
        auto& collision=CollisionOf(body);
        auto physics=collision.CapturePhysicsBody();
        physics.velocity=Vector3(velocity,0,0);
        physics.shotMomentum.playerDriven=true;
        collision.CommitPhysicsBody(physics);
    }

    void CheckContact(bool corpseFirst,bool defeated)
    {
        ResetFixture();
        auto* moving=AddEnemy(Vector3(-2,0,0));
        auto* stationary=AddEnemy(Vector3(2,0,0));
        if(defeated)
        {
            moving->TakeDamage(100);
            assert(moving->IsDefeated()&&!moving->CanParticipateInCombat());
            // The value remains in BallComponent; the live adapter must filter it.
            assert(moving->GetBall()->GetAttack()==7);
        }
        moving->GetBall()->GetMutableVelocity()=Vector3(1,0,0);
        auto* first=moving->GetGameObject()->GetComponent<BallCollisionComponent>();
        auto* second=stationary->GetGameObject()->GetComponent<BallCollisionComponent>();
        if(corpseFirst) first->ResolveBallPair(*second);
        else second->ResolveBallPair(*first);
        if(stationary->GetHP()!=(defeated?20:19))
            std::cerr<<"Unexpected living target HP: corpse_first="<<corpseFirst
                <<", defeated="<<defeated<<", hp="<<stationary->GetHP()<<"\n";
        assert(stationary->GetHP()==(defeated?20:19));
        assert(moving->GetHP()==(defeated?0:19));
        assert(stationary->GetBall()->GetVelocity().x>0.0f);
        assert(physicalContacts==1);
        assert(shot.enemyEnemyContacts==(defeated?0:1));
        // A persistent overlap must not apply another attack or count a contact.
        first->ResolveBallPair(*second);
        assert(stationary->GetHP()==(defeated?20:19));
        assert(physicalContacts==1);
    }

    void CheckGrayImpact(bool reverse, bool driven, float velocity, float targetVelocity, int impactAttack, int damage)
    {
        ResetFixture(impactAttack);
        auto& gray=*AddEnemy(Vector3(-2,0,0));
        auto& target=*AddEnemy(Vector3(2,0,0));
        gray.TakeDamage(100);
        assert(gray.IsDefeated() && CollisionOf(gray).CanSimulate());
        if (driven) Drive(gray,2.0f);
        gray.GetBall()->GetMutableVelocity()=Vector3(velocity,0,0);
        target.GetBall()->GetMutableVelocity()=Vector3(targetVelocity,0,0);

        if (reverse) CollisionOf(target).ResolveBallPair(CollisionOf(gray));
        else CollisionOf(gray).ResolveBallPair(CollisionOf(target));

        assert(gray.GetHP()==0 && gray.GetBall()->GetAttack()==7);
        assert(target.GetHP()==20-damage);
        assert(CollisionOf(gray).CapturePhysicsBody().shotMomentum.defeatedImpactSpent==(damage>0));
        if (velocity>0.0f) assert(target.GetBall()->GetVelocity().x>targetVelocity);
        else assert(gray.GetBall()->GetVelocity().x<0.0f);
        assert(target.GetCollisionStage()==0);
        assert(physicalContacts==1 && liveEnemySynergyContacts==0 && shot.enemyEnemyContacts==0);
    }

    void CheckGrayRelay(bool newlyDefeated)
    {
        ResetFixture(5);
        auto& driver=*AddEnemy(Vector3(-4,0,0));
        auto& relay=*AddEnemy(Vector3(0,0,0));
        auto& target=*AddEnemy(Vector3(4,0,0));
        if (newlyDefeated)
        {
            relay.SetHP(1);
        }
        else
        {
            driver.TakeDamage(100);
            relay.TakeDamage(100);
        }
        Drive(driver,4.0f);

        CollisionOf(driver).ResolveBallPair(CollisionOf(relay));
        assert(relay.IsDefeated() && CollisionOf(relay).CanSimulate());
        assert(CollisionOf(relay).CapturePhysicsBody().shotMomentum.playerDriven);
        CollisionOf(relay).ResolveBallPair(CollisionOf(target));
        assert(target.GetHP()==15 && target.GetCollisionStage()==0);
        assert(physicalContacts==2);
        assert(liveEnemySynergyContacts==(newlyDefeated?1:0));
        assert(shot.enemyEnemyContacts==(newlyDefeated?1:0));

        // A second physical contact after another push in this shot is inert.
        auto& later=*AddEnemy(Vector3(24,0,0));
        relay.GetBall()->SetPosition(Vector3(20,0,0));
        Drive(relay,4.0f);
        CollisionOf(relay).ResolveBallPair(CollisionOf(later));
        assert(later.GetBall()->GetVelocity().x>0.0f && later.GetHP()==20);
        CollisionOf(relay).ResetShotAbilityState();
        const auto state=CollisionOf(relay).CapturePhysicsBody().shotMomentum;
        assert(!state.playerDriven && !state.defeatedImpactSpent);
    }

    void CheckOnceOnlyDefeatReward(bool pocketFirst)
    {
        ResetFixture();
        auto* enemy=AddEnemy(Vector3::Zero);
        if (pocketFirst) enemy->Defeat();
        else enemy->TakeDamage(100);
        assert(enemy->IsDefeated());
        assert(defeatNotifications==1 && defeatRewardMoney==7);
        // Pocketing an already defeated gray ball must not pay a second time.
        enemy->Defeat();
        enemy->TakeDamage(100);
        enemy->RemoveFromFieldAfterPocket();
        world.RequestDestroy(enemy->GetGameObject());
        world.RemoveDestroyed();
        assert(world.GetComponents<EnemyBall>().empty());
        assert(defeatNotifications==1 && defeatRewardMoney==7);
    }

    void CheckDefeatIntent(EnemyActionType action, bool directDefeat)
    {
        ResetFixture();
        auto* enemy=AddEnemy(Vector3::Zero);
        if (action==EnemyActionType::ChargeAttack)
        {
            enemy->SetPlannedAction(EnemyActionType::ChargeStart,0,2.5f);
            enemy->BeginCharge();
            assert(enemy->IsCharging());
        }
        enemy->SetPlannedAction(action,0,2.5f);
        assert(enemy->GetPlannedAction()==action && enemy->GetAttack()==7);
        if (directDefeat) enemy->Defeat();
        else enemy->TakeDamage(100);
        assert(defeatNotifications==1);
        assert(observedDefeatSnapshot.plannedAction==action);
        assert(observedDefeatSnapshot.attack==7);
        assert(observedDefeatSnapshot.plannedDamageMultiplier==
            (action==EnemyActionType::ChargeAttack ? 2.5f : 1.0f));
        assert(observedDefeatSnapshot.charging==(action==EnemyActionType::ChargeAttack));
        // The telemetry fix must not revive attacks on the actual gray ball.
        assert(observedDefeatAction==EnemyActionType::Wait);
        assert(observedDefeatAttack==0 && !observedDefeatCharging);
        std::cout<<"Defeat snapshot: action="<<ToString(observedDefeatSnapshot.plannedAction)
            <<", attack="<<observedDefeatSnapshot.attack
            <<", multiplier="<<observedDefeatSnapshot.plannedDamageMultiplier
            <<", charging="<<observedDefeatSnapshot.charging<<"; live attack="<<observedDefeatAttack<<"\n";
    }

    void CheckDefeatModifiedAttack()
    {
        ResetFixture();
        auto* enemy=AddEnemy(Vector3::Zero);
        enemy->GetGameObject()->GetComponent<BallStatusComponent>()->SetCombatModifiers(4,0);
        enemy->SetPlannedAction(EnemyActionType::NormalAttack,0,2.5f);
        assert(enemy->GetAttack()==11);
        enemy->TakeDamage(100);
        assert(observedDefeatSnapshot.attack==11);
        assert(enemy->GetAttack()==0);
    }

    void CheckPhaseDefeatIntent(int timer, bool chargeEnabled, bool charging, bool stunned,
        EnemyActionType expectedAction, bool directDefeat)
    {
        ResetFixture();
        auto* enemy=AddEnemy(Vector3::Zero,chargeEnabled);
        if (charging)
        {
            enemy->SetPlannedAction(EnemyActionType::ChargeStart,0,2.0f);
            enemy->BeginCharge();
            assert(enemy->IsCharging());
        }
        enemy->InitializeAttackTimer(timer);
        enemy->SetPlannedAction(EnemyActionType::Wait,0,2.0f);
        if (stunned) enemy->ApplyStun(1);
        assert(EnemyPhaseActionRules::Preview(enemy->GetPlannedAction(),true,
            enemy->GetTurnsUntilAttack(),enemy->IsStunned(),enemy->CanUseCharge(),enemy->IsCharging()) == expectedAction);
        assert(enemy->GetPlannedAction()==EnemyActionType::Wait && enemy->GetTurnsUntilAttack()==timer);
        if (directDefeat) enemy->Defeat();
        else enemy->TakeDamage(100);
        assert(defeatNotifications==1 && observedDefeatSnapshot.plannedAction==EnemyActionType::Wait);
        assert(observedDefeatSnapshot.turnsUntilAttack==timer);
        assert(observedDefeatSnapshot.stunned==stunned && observedDefeatSnapshot.chargeEnabled==chargeEnabled);
        const auto preview=EnemyPhaseActionRules::PreviewDefeat(observedDefeatSnapshot,true,2.0f);
        assert(preview.plannedAction==expectedAction && preview.attack==7);
        assert(preview.plannedDamageMultiplier==(expectedAction==EnemyActionType::ChargeAttack ? 2.0f : 1.0f));
        assert(observedDefeatAction==EnemyActionType::Wait && observedDefeatAttack==0 && !observedDefeatCharging);
    }
}

int main()
{
    _CrtSetReportMode(_CRT_ASSERT,_CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
    CheckContact(true,true);
    CheckContact(false,true);
    CheckContact(true,false);
    CheckContact(false,false);
    CheckGrayImpact(false,true,2.0f,0.0f,4,4);
    CheckGrayImpact(true,true,2.0f,0.0f,4,4);
    CheckGrayImpact(false,true,2.0f,0.0f,0,0);
    CheckGrayImpact(false,true,0.2f,0.0f,4,0);
    CheckGrayImpact(true,true,0.0f,-2.0f,4,0);
    CheckGrayImpact(false,false,2.0f,0.0f,4,0);
    CheckGrayImpact(false,true,2.0f,1.9f,4,0);
    CheckGrayRelay(false);
    CheckGrayRelay(true);
    CheckOnceOnlyDefeatReward(false);
    CheckOnceOnlyDefeatReward(true);
    for (const bool directDefeat : {false,true})
    {
        CheckDefeatIntent(EnemyActionType::NormalAttack,directDefeat);
        CheckDefeatIntent(EnemyActionType::ChargeStart,directDefeat);
        CheckDefeatIntent(EnemyActionType::ChargeAttack,directDefeat);
    }
    CheckDefeatModifiedAttack();
    for (const bool directDefeat : {false,true})
    {
        CheckPhaseDefeatIntent(1,false,false,false,EnemyActionType::NormalAttack,directDefeat);
        CheckPhaseDefeatIntent(2,false,false,false,EnemyActionType::Wait,directDefeat);
        CheckPhaseDefeatIntent(1,true,false,false,EnemyActionType::ChargeStart,directDefeat);
        CheckPhaseDefeatIntent(2,true,false,false,EnemyActionType::Wait,directDefeat);
        CheckPhaseDefeatIntent(1,true,true,false,EnemyActionType::ChargeAttack,directDefeat);
        CheckPhaseDefeatIntent(2,true,true,false,EnemyActionType::Wait,directDefeat);
        CheckPhaseDefeatIntent(1,false,false,true,EnemyActionType::Wait,directDefeat);
        CheckPhaseDefeatIntent(1,true,true,true,EnemyActionType::Wait,directDefeat);
    }
    world.Clear();
    std::cout<<"PASS: gray impact ownership, physical contacts, relay, shot reset, live-only rewards and defeat snapshots\n";
}
