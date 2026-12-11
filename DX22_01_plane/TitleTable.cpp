#pragma execution_character_set("utf-8")

#include "TitleTable.h"
#include "GameObject.h"
#include "Ground.h"
#include "GroundRenderComponent.h"
#include "TableFrameRenderComponent.h"
#include "BallRenderComponent.h"
#include "TagComponent.h"
#include "TransformComponent.h"
#include "RenderViewOverride.h"
#include "Renderer.h"
#include "Camera.h"
#include "GameSceneCommands.h"
#include "PlayerBallDataLoader.h"
#include "StageDataLoader.h"
#include "TableVisualPlacement.h"
#include "TitleCameraMotion.h"
#include "TitleBreakShot.h"
#include "TitleBallLighting.h"
#include "imgui/imgui.h"
#include <cmath>
#include <utility>

using namespace DirectX::SimpleMath;
namespace
{
    constexpr double TitleTickSeconds=1.0/60.0;

    // UIとの境界と画面端に余白を取り、球の半径まで含めて収まりを調べる。
    bool FitsBreakFrame(const TitlePhysicsWorld& physics,const Vector3& eye,const Vector3& target,float aspect)
    {
        auto forward=target-eye;forward.Normalize();
        auto right=Vector3::UnitY.Cross(forward);right.Normalize();
        const auto up=forward.Cross(right);
        constexpr float TanHalfFov=.41421356237f;
        for(std::size_t i=0;i<physics.balls.size();++i)
        {
            if(!physics.active[i])continue;
            const auto& ball=physics.balls[i];
            const float radius=ball.status.radius;
            auto center=ball.position;center.y=TableVisualPlacement::FeltHeight+radius;
            const auto relative=center-eye;
            const float nearDepth=relative.Dot(forward)-radius;
            if(nearDepth<=1)return false;
            const float x=relative.Dot(right),y=relative.Dot(up);
            const float halfHeight=nearDepth*TanHalfFov,halfWidth=halfHeight*aspect;
            if(x-radius<-.96f*halfWidth||x+radius>.96f*halfWidth||
                y-radius<-.92f*halfHeight||y+radius>.94f*halfHeight)return false;
        }
        return true;
    }
}

TitleTable::TitleTable()=default;
TitleTable::~TitleTable(){Release();}

void TitleTable::Release()
{
    m_Ready=false;
    m_Trial.Leave();
    m_ShowingTrial=m_TrialShotPlaying=false;
    m_Physics.impact={};
    for(auto& visual:m_Visual)visual.reset();
    m_Table.reset();m_Frame.reset();m_Lighting.reset();m_Vfx.ClearActive();m_ProjectionValid=false;
}

// タイトル内の16球ラックを用意する。待機中は視点だけを動かす。
void TitleTable::Awake()
{
    Release();
    m_Physics=TitlePhysicsWorld{};m_Vfx.Reset();m_Accumulator=0;m_Age=0;m_EffectFrame=0;
    m_CameraBlend=m_StartCameraBlend=m_Yaw=m_StartYaw=0;m_Starting=m_Released=false;
    m_FramingExtra=m_StartFramingExtra=0;
    m_ShakePhase=m_ShakeLifetime=m_ShakeStrength=m_ShakeCooldown=0;
    BallStatus fallback;fallback.radius=2.4f;fallback.mass=2;fallback.restitution=.8f;fallback.friction=.02f;
    const auto data=PlayerBallDataLoader::Load("assets/data/player_status.json",fallback,PlayerRunStatus{});
    m_CueStatus=data.defaultBallStatus;
    for(const auto& ball:data.ballDefinitions)
        if(ball.definitionId=="player_standard")m_CueStatus=ball.status;
    m_NumberedStatus=m_CueStatus;
    for(const auto& enemy:StageDataLoader::LoadEnemyDefinitions("assets/data/enemy_data.json"))
        if(enemy.id=="enemy_normal")m_NumberedStatus=enemy.status;
    // ブレイクの散り方は、先に調整したタイトル専用の値を引き継ぐ。
    m_Trial.Initialize(data.ballDefinitions,m_NumberedStatus);
    m_NumberedStatus.friction*=.65f;m_NumberedStatus.restitution=.9f;
    m_Physics.impact=[this](const CollisionImpactEvent& event)
    {
        GameSceneCommands::PlayTitleCollision(event);
        if(event.collisionKind==CombatCollisionKind::Wall)return;
        if(m_ShakeCooldown<=0&&GameSceneCommands::TitleShakeEnabled())
        {
            const auto shake=CollisionPresentationRules::ImpactShake(
                CollisionPresentationRules::Classify(event.relativeApproachSpeed),
                event.collisionKind==CombatCollisionKind::EnemyEnemy);
            if(shake.lifetime>0)
            {
                m_ShakeLifetime=(std::max)(m_ShakeLifetime,shake.lifetime);
                m_ShakeStrength=(std::max)(m_ShakeStrength,shake.strength);m_ShakeCooldown=.08f;
            }
        }
        if(!GameSceneCommands::TitleEffectsEnabled())return;
        CollisionVfxSystem::SpawnRequest vfx;
        vfx.worldPosition=event.worldPosition;
        vfx.collisionAxis=event.firstTargetPosition-event.secondTargetPosition;
        vfx.strength=CollisionPresentationRules::Classify(event.relativeApproachSpeed);
        vfx.priority=vfx.strength==CollisionPresentationRules::Strength::Strong?2:
            vfx.strength==CollisionPresentationRules::Strength::Medium?1:0;
        vfx.secondaryCollision=event.collisionKind==CombatCollisionKind::EnemyEnemy;
        vfx.frame=m_EffectFrame;vfx.density=GameSceneCommands::TitleEffectDensity();
        m_Vfx.Spawn(vfx);
    };
    m_Table=std::make_unique<GameObject>("TitleTableVisual");
    GroundRenderComponent::AttachTo(*m_Table);
    m_Table->AddComponent<Ground>();
    for(int i=0;i<16;++i)
    {
        m_Visual[i]=std::make_unique<GameObject>("TitleBall");
        if(i)m_Visual[i]->AddComponent<TagComponent>(GameObjectTag::Enemy);
        auto* render=m_Visual[i]->AddComponent<BallRenderComponent>();
        render->LoadModel("assets/model/golfball/golf_ball.obj","assets/model/golfball");
        render->SetSpecularStrength(.42f);render->SetShininess(84);render->SetEnvironmentStrength(.20f);
    }
    m_Lighting=std::make_unique<TitleBallLighting>();m_Lighting->Initialize();
    ResetRack();m_Ready=true;
}

void TitleTable::ResetRack()
{
    auto impact=std::move(m_Physics.impact);
    m_Physics=TitlePhysicsWorld{};m_Physics.impact=std::move(impact);m_Physics.breakFanEnabled=true;
    for(int i=0;i<16;++i)
    {
        auto& ball=m_Physics.balls[i];ball.id=i+1;ball.status=i==0?m_CueStatus:m_NumberedStatus;
        ball.player=i==0;ball.enemy=i!=0;ball.position=Vector3{-44,TableConfig::FIELD_HEIGHT,-12};
    }
    const float spacing=m_NumberedStatus.radius*2+.02f;int slot=1;
    for(int row=0;row<5;++row)for(int col=0;col<=row;++col)
        m_Physics.balls[slot++].position=Vector3{19+row*spacing*.87f,TableConfig::FIELD_HEIGHT,(col-row*.5f)*spacing};
}

float TitleTable::StartApproachSeconds() const
{
    return TitleCameraMotion::ApproachSeconds(m_Yaw);
}

void TitleTable::BeginStart()
{
    if(!m_Ready||m_Starting)return;
    m_Trial.Leave();
    m_ShowingTrial=m_TrialShotPlaying=false;
    m_StartYaw=TitleCameraMotion::NormalizeYaw(m_Yaw);m_Starting=true;
    m_StartCameraBlend=m_CameraBlend;m_Released=false;m_Accumulator=0;
    m_StartFramingExtra=m_FramingExtra;
    m_ShakePhase=m_ShakeLifetime=m_ShakeStrength=m_ShakeCooldown=0;
    m_Vfx.ClearActive();ResetRack();
}

void TitleTable::RestartPreview()
{
    if(!m_Ready)return;
    m_Starting=false;BeginStart();
}

void TitleTable::ReturnToIdle()
{
    if(!m_Ready)return;
    m_Starting=m_Released=false;m_Accumulator=0;
    m_CameraBlend=m_StartCameraBlend=0;
    m_FramingExtra=m_StartFramingExtra=0;
    m_ShakePhase=m_ShakeLifetime=m_ShakeStrength=m_ShakeCooldown=0;
    m_Vfx.ClearActive();ResetRack();
}

// START後の接近で初期角度へ戻し、静止して狙いを見せた後にだけ発射する。
void TitleTable::Step(float dt,bool released,float cameraBlend,bool idle)
{
    if(!m_Ready)return;
    dt=std::isfinite(dt)?std::clamp(dt,0.0f,.1f):0.0f;
    if(released&&!m_Starting)BeginStart();
    if(idle&&!m_Starting&&!released)
    {
        constexpr float IdleYawPerSecond=DirectX::XM_2PI/240.0f;
        m_Yaw=TitleCameraMotion::NormalizeYaw(m_Yaw+dt*IdleYawPerSecond);
        m_CameraBlend=0;
    }
    else
    {
        const float blend=std::isfinite(cameraBlend)?std::clamp(cameraBlend,0.0f,1.0f):0.0f;
        m_CameraBlend=m_StartCameraBlend+(1-m_StartCameraBlend)*blend;
        m_Yaw=TitleCameraMotion::YawAtBlend(m_StartYaw,blend);
        if(!released)m_FramingExtra=m_StartFramingExtra*(1-blend);
    }
    m_Age+=dt;++m_EffectFrame;
    m_ShakeCooldown=(std::max)(0.0f,m_ShakeCooldown-dt);
    m_ShakeLifetime=GameSceneCommands::TitleShakeEnabled()?(std::max)(0.0f,m_ShakeLifetime-dt):0;
    if(m_ShakeLifetime>0)m_ShakePhase+=1.65f*dt*60;
    m_Vfx.Update(dt,GameSceneCommands::TitleEffectsEnabled());
    if(!released)return;
    if(!m_Released)
    {
        m_Released=true;
        // 発射時にだけ抽選し、タイトルへの入り直しでも乱数列を巻き戻さない。
        // 本編の乱数や物理ルールには影響させない。
        static std::mt19937 breakRandom{std::random_device{}()};
        auto& cue=m_Physics.balls[0];
        cue.velocity=TitleBreakShot::Velocity(cue.position,m_Physics.balls[1].position,breakRandom);
        GameSceneCommands::PlayTitleCue(true,cue.velocity.Length());
    }
    m_Accumulator+=dt;
    while(m_Accumulator+1e-9>=TitleTickSeconds)
    {
        m_Accumulator=(std::max)(0.0,m_Accumulator-TitleTickSeconds);
        m_Physics.Tick();
    }
}

void TitleTable::StepTrial(float dt)
{
    if (!m_Ready || !m_Trial.Active()) return;
    if (!m_ShowingTrial)
    {
        m_ShowingTrial = true;
        m_ProjectionValid = false;
        m_Vfx.ClearActive();
    }
    m_Age += dt;
    m_Yaw = m_CameraBlend = m_ShakeLifetime = 0.0f;
    m_FramingExtra = 0.0f;
    const bool playing = m_Trial.ShotPlaying();
    if (playing && !m_TrialShotPlaying)
        GameSceneCommands::PlayTitleCue(true, m_Trial.Power());
    m_TrialShotPlaying = playing;

    const auto& frame = m_Trial.CurrentFrame();
    for (std::size_t i = 0; i < frame.balls.size(); ++i)
    {
        const auto& pose = frame.balls[i];
        auto& ball = m_Physics.balls[i];
        Vector3 movement = pose.position - ball.position;
        movement.y = 0.0f;
        if (m_Trial.Ready() || !m_Physics.active[i]) m_Physics.rotation[i] = Quaternion::Identity;
        const float distance = movement.Length();
        if (playing && m_Physics.active[i] && pose.active && pose.radius > 0.0f &&
            distance > 0.0001f)
        {
            auto axis = Vector3::UnitY.Cross(movement / distance);
            axis.Normalize();
            m_Physics.rotation[i] = m_Physics.rotation[i] *
                Quaternion::CreateFromAxisAngle(axis, distance / pose.radius);
        }
        ball.position = pose.position;
        ball.status.radius = pose.radius;
        m_Physics.active[i] = pose.active;
    }
}

bool TitleTable::TryTrialAimPoint(const ImVec2& screen, Vector3& point) const
{
    if (!m_ShowingTrial || !m_ProjectionValid) return false;
    const auto* vp = ImGui::GetMainViewport();
    if (vp->Size.x <= 0 || vp->Size.y <= 0) return false;
    const float x = (screen.x - vp->Pos.x) * m_RenderWidth / vp->Size.x;
    const float y = (screen.y - vp->Pos.y) * m_RenderHeight / vp->Size.y;
    const Camera::Viewport viewport{m_Viewport[0], m_Viewport[1], m_Viewport[2], m_Viewport[3]};
    if (x < viewport.x || x >= viewport.x + viewport.width ||
        y < viewport.y || y >= viewport.y + viewport.height) return false;
    const float ballHeight = TableVisualPlacement::FeltHeight + m_Trial.CurrentFrame().balls[0].radius;
    return Camera::TryUnprojectToPlane(x, y, ballHeight, viewport, m_View, m_Projection, point) &&
        std::abs(point.x) <= TableConfig::GetFieldWidth() * .5f &&
        std::abs(point.z) <= TableConfig::GetFieldDepth() * .5f;
}

void TitleTable::Draw()
{
    auto* context=Renderer::GetDeviceContext();
    if(!m_Table)return;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    context->OMGetRenderTargets(1,target.GetAddressOf(),nullptr);
    if(target){const float navy[]={.018f,.028f,.052f,1};context->ClearRenderTargetView(target.Get(),navy);}
    UINT count=1;D3D11_VIEWPORT previous{};context->RSGetViewports(&count,&previous);
    const float w=previous.Width,h=previous.Height;
    m_RenderWidth=w;m_RenderHeight=h;
    const float tableHeight = m_ShowingTrial ? h * .86f : h;
    D3D11_VIEWPORT viewport{w*.35f,0,w*.65f,tableHeight,0,1};context->RSSetViewports(1,&viewport);
    if (viewport.Width <= 0 || viewport.Height <= 0)
    {
        m_ProjectionValid = false;
        context->RSSetViewports(count,&previous);
        return;
    }
    const float aspect=viewport.Width/viewport.Height;
    // ズームに合わせてラックへ寄り、俯瞰を強めて衝突点と散布を大きく見せる。
    const float aspectCorrection=(std::max)(1.0f,1.0f/aspect);
    const float distance=(230.0f-85.0f*m_CameraBlend)*aspectCorrection;
    const float focusX=10.0f*m_CameraBlend;
    const Vector3 focus(focusX,1,0);
    const auto eyeAt=[&](float extra)
    {
        if (m_ShowingTrial) return Vector3(0, 168, -79) * aspectCorrection;
        const float range=distance+extra;
        Vector3 point(range*(-.60f+.15f*m_CameraBlend)+std::sin(m_Age*.08f)*1.3f*(1-m_CameraBlend),
            range*(.62f+.18f*m_CameraBlend),-range*.56f);
        point=Vector3::Transform(point,Matrix::CreateRotationY(m_Yaw));point.x+=focusX;
        return point;
    };
    if(!m_ShowingTrial&&m_Released&&!FitsBreakFrame(m_Physics,eyeAt(m_FramingExtra),focus,aspect))
    {
        // 散布が広がった分だけ引く。球が止まったりポケットへ入っても急に寄り直さない。
        float low=m_FramingExtra,high=(std::max)(low,160.0f*aspectCorrection);
        for(int iteration=0;iteration<12;++iteration)
        {
            const float middle=(low+high)*.5f;
            if(FitsBreakFrame(m_Physics,eyeAt(middle),focus,aspect))high=middle;
            else low=middle;
        }
        m_FramingExtra=high;
    }
    const auto eye=eyeAt(m_FramingExtra);
    const auto shake=CollisionPresentationRules::ShakeOffset(m_ShakePhase,m_ShakeLifetime,m_ShakeStrength);
    const Vector3 targetPoint(focusX+shake.x,1,shake.z);
    RenderViewOverride::View view{DirectX::XMMatrixLookAtLH(eye,targetPoint,Vector3::UnitY),
        DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(45),aspect,1,1000),eye};
    m_View=view.view;m_Projection=view.projection;
    m_Viewport={viewport.TopLeftX,viewport.TopLeftY,viewport.Width,viewport.Height};m_ProjectionValid=true;
    {
        RenderViewOverride::Scope scope(view);m_Table->Draw();
        if(m_Lighting)m_Lighting->DrawShadows(m_Physics);
        if(!m_Frame)
        {
            m_Frame=std::make_unique<GameObject>("TitleFrame");
            m_Frame->GetTransform()->SetPosition(Vector3(0,TableConfig::FIELD_HEIGHT,0));
            m_Frame->AddComponent<TableFrameRenderComponent>()->SetChargeIndicatorsEnabled(false);
        }
        m_Frame->Draw();
        TitleBallLighting::LightScope light(m_Lighting.get());
        for(int i=0;i<16;++i)
        {
            if(!m_Physics.active[i])continue;
            auto* render=m_Visual[i]->GetComponent<BallRenderComponent>();
            const float scale=m_Physics.balls[i].status.radius/(std::max)(.001f,render->GetModelBaseRadius());
            const auto rotation=Matrix::CreateFromQuaternion(m_Physics.rotation[i]);
            auto position=m_Physics.balls[i].position;
            position.y=TableVisualPlacement::FeltHeight+m_Physics.balls[i].status.radius;
            const Matrix world=Matrix::CreateScale(scale)*rotation*Matrix::CreateTranslation(position);
            render->DrawMesh(world);
        }
    }
    context->RSSetViewports(count,&previous);Camera::GetInstance().SetCamera();
}

namespace
{
    const TitleTable* activeProjector=nullptr;
    bool ProjectTitle(const Vector3& world,ImVec2& screen)
    {return activeProjector&&activeProjector->Project(world,screen);}
}

bool TitleTable::Project(const Vector3& world,ImVec2& screen)const
{
    if(!m_ProjectionValid)return false;
    const auto projected=DirectX::XMVector3Project(world,m_Viewport[0],m_Viewport[1],m_Viewport[2],m_Viewport[3],0,1,m_Projection,m_View,Matrix::Identity);
    Vector3 point;DirectX::XMStoreFloat3(&point,projected);
    if(!std::isfinite(point.x)||!std::isfinite(point.y)||point.z<0||point.z>1)return false;
    const auto* vp=ImGui::GetMainViewport();
    screen={vp->Pos.x+point.x/m_RenderWidth*vp->Size.x,vp->Pos.y+point.y/m_RenderHeight*vp->Size.y};return true;
}

void TitleTable::DrawEffects(ImDrawList* draw)
{
    if(!m_ProjectionValid)return;
    const auto* previous=activeProjector;activeProjector=this;
    const auto* vp=ImGui::GetMainViewport();
    draw->PushClipRect(ImVec2(vp->Pos.x+vp->Size.x*.35f,vp->Pos.y),ImVec2(vp->Pos.x+vp->Size.x,vp->Pos.y+vp->Size.y),true);
    m_Vfx.Draw(draw,&ProjectTitle,GameSceneCommands::TitleEffectsEnabled());
    draw->PopClipRect();activeProjector=previous;
}
