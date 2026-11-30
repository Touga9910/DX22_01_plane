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
int GameBattleView::CurrentShotImpactAttack() { return 1; }
int GameBattleView::ScaleEnemyCollisionDamage(int damage) { return damage; }
int GameBattleView::PierceMaximumUses() { return 0; }
float GameBattleView::PierceSpeedRetention() { return 1; }
int GameBattleCommands::ConsumeBankShotDamageMultiplier() { return 1; }
int GameBattleCommands::ConsumePlayerEnemyRelicDamageBonus() { return 0; }
int GameBattleEvents::EnemyEnemySynergyCollision(EnemyBall*,EnemyBall*,const Vector3&,const Vector3&) { return 0; }
PlayerEnemySynergyResult GameBattleEvents::PlayerEnemySynergyCollision(EnemyBall*,const Vector3&) { return {}; }
void GameBattleEvents::EnemyAbilityStateChanged(const EnemyAbilityStateChangedEvent&) {}
void GameBattleEvents::EnemyDefeated(EnemyBall*) {}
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
    EnemyBall* AddEnemy(const Vector3& position)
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
        data.status.radius=2.0f;
        data.status.mass=1.0f;
        data.status.restitution=0.8f;
        data.status.friction=0.02f;
        data.status.attack=7;
        data.status.defense=0;
        data.initPosition=position;
        auto* enemy=object->AddComponent<EnemyBall>(data);
        assert(!object->IsDestroyRequested()&&collision->CanSimulate());
        assert(ball->GetHP()==20&&ball->GetAttack()==7);
        physics->Velocity()=Vector3::Zero;
        return enemy;
    }

    void CheckContact(bool corpseFirst,bool defeated)
    {
        world.Clear();
        shot={};
        physicalContacts=0;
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
    world.Clear();
    std::cout<<"PASS: live collision components, corpse attack in both pair orders, physical impulse, living damage, contact counters\n";
}
