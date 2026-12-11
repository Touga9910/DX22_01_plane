#pragma once

#include "BallShotPrediction.h"
#include <array>
#include <random>

class TitleTrial
{
public:
    static constexpr std::size_t AxisCount = 4;
    static constexpr std::size_t MaximumBalls = 16;
    using Vector3 = DirectX::SimpleMath::Vector3;

    struct BallPose
    {
        Vector3 position;
        float radius = 0.0f;
        int hp = 0;
        int maxHp = 0;
        int anchors = 0;
        bool active = false;
        bool minion = false;
    };

    struct Frame
    {
        std::array<BallPose, MaximumBalls> balls{};
        int stacks = 0;
        int effectCount = 0;
    };

    void Initialize(const std::vector<PlayerBallData>& catalog, const BallStatus& enemyStatus);
    void Update(float elapsed, bool activity, bool suspended);
    void Select(std::size_t axis);
    void Leave();
    void AimAt(const Vector3& point);
    void BeginDrag(float x, float y);
    void Drag(float x, float y);
    bool ReleaseShot();
    void CancelPreparation();
    void Suspend();

    bool Active() const { return m_Selected; }
    bool AutoPlaying() const { return m_Auto; }
    bool Preparing() const { return m_Aiming || m_Dragging; }
    bool ShotPlaying() const { return m_Phase == Phase::Shot; }
    bool Ready() const { return m_Phase == Phase::Ready; }
    bool Dragging() const { return m_Dragging; }
    bool CanAim() const { return m_Selected && m_Phase == Phase::Ready && !m_Auto; }
    bool Available(std::size_t axis) const { return !m_Offers[axis].definitionId.empty(); }
    std::size_t Axis() const { return m_Axis; }
    const PlayerBallData& Offer(std::size_t axis) const { return m_Offers[axis]; }
    const Frame& CurrentFrame() const { return m_Frame; }
    const std::vector<PierceTraceRules::Trace>& Traces() const;
    Vector3 Direction() const { return m_Direction; }
    float Power() const { return m_Power; }
    float Fade() const;
    const char* StatusText() const;

private:
    enum class Phase { Ready, Shot, FadeOut, FadeIn };
    void ResetBoard();
    void Fire();
    Frame CaptureFrame(const std::vector<BallShotPrediction::Ball>& balls, int stacks) const;

    std::array<PlayerBallData, AxisCount> m_Offers{};
    BallStatus m_EnemyStatus{};
    BallShotPrediction::StandaloneBoard m_Board;
    std::mt19937 m_Random{std::random_device{}()};
    std::vector<Frame> m_Replay;
    Frame m_Frame;
    Vector3 m_Direction = Vector3::UnitX;
    float m_Power = 0.0f;
    float m_DragX = 0.0f, m_DragY = 0.0f;
    float m_Idle = 0.0f, m_Time = 0.0f, m_DemoDelay = 0.0f;
    std::size_t m_Axis = 0, m_NextAxis = 0;
    bool m_Selected = false, m_Auto = false, m_Aiming = false, m_Dragging = false;
    Phase m_Phase = Phase::Ready;
};
