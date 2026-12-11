#pragma once
#include "Component.h"
#include "TitlePhysicsWorld.h"
#include "TitleTrial.h"
#include "CollisionVfxSystem.h"
#include <array>
#include <memory>
class GameObject;
class TitleBallLighting;
class TitleTable final:public Component
{
public:
    TitleTable();
    ~TitleTable() override;
    void Awake() override;
    void OnDestroy() override { Release(); }
    void Release();
    void Draw() override;
    void Step(float dt,bool released,float cameraBlend=0,bool idle=true);
    void BeginStart();
    void StepTrial(float dt);
    TitleTrial& Trial() { return m_Trial; }
    bool TryTrialAimPoint(const ImVec2& screen, DirectX::SimpleMath::Vector3& point) const;
    void RestartPreview();
    void ReturnToIdle();
    float StartApproachSeconds() const;
    void DrawEffects(ImDrawList* draw);
    bool Project(const DirectX::SimpleMath::Vector3& world,ImVec2& screen)const;
    bool RackHit()const{return m_Physics.hit;}
    float Age()const{return m_Age;}
    float CameraYaw()const{return m_Yaw;}
    float CameraBlend()const{return m_CameraBlend;}
    const TitlePhysicsWorld& PhysicsWorld()const{return m_Physics;}
private:
    void ResetRack();
    std::unique_ptr<GameObject> m_Table,m_Frame;
    std::unique_ptr<TitleBallLighting> m_Lighting;
    std::array<std::unique_ptr<GameObject>,16> m_Visual;
    TitlePhysicsWorld m_Physics;
    TitleTrial m_Trial;
    bool m_ShowingTrial = false, m_TrialShotPlaying = false;
    BallStatus m_CueStatus{},m_NumberedStatus{};
    CollisionVfxSystem m_Vfx;
    unsigned long long m_EffectFrame=0;
    DirectX::SimpleMath::Matrix m_View{},m_Projection{};
    std::array<float,4> m_Viewport{};
    float m_RenderWidth=1,m_RenderHeight=1;
    float m_CameraBlend=0,m_StartCameraBlend=0,m_Yaw=0,m_StartYaw=0;
    float m_FramingExtra=0,m_StartFramingExtra=0;
    bool m_ProjectionValid=false,m_Starting=false;
    double m_Accumulator=0;
    float m_Age=0,m_ShakePhase=0,m_ShakeLifetime=0,m_ShakeStrength=0,m_ShakeCooldown=0;
    bool m_Released=false,m_Ready=false;
};
