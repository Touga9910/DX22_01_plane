#pragma execution_character_set("utf-8")

#include "TitleTrial.h"
#include "ShotPowerRules.h"
#include "TableFrameCollisionComponent.h"
#include "TableGeometry.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    using Vector3 = TitleTrial::Vector3;
    constexpr float IdleSeconds = 30.0f;
    constexpr float DemoAimSeconds = 1.0f;
    constexpr float FadeSeconds = 0.24f;
    constexpr float TicksPerSecond = 60.0f;

    struct Site { float x, z; };
    struct Layout
    {
        const char* ballId;
        Site cue;
        std::array<Site, 6> enemies;
        int enemyHp;
    };

    // 先頭の敵がデモの照準。手動で選んだ場合も同じ盤面を使う。
    constexpr std::array<Layout, TitleTrial::AxisCount> Layouts{{
        { "player_chain_impact", {-42, 0}, {{{4, 0}, {9, 7}, {10, -7}, {15, 1}, {34, 13}, {37, -13}}}, 22 },
        { "player_ricochet_finisher", {-43, 14}, {{{0, -10}, {23, -22}, {38, -25}, {51, -29}, {62, -18}, {58, 6}}}, 42 },
        { "player_minion_finisher", {-48, 0}, {{{3, 0}, {14, 0}, {27, 0}, {14, -16}, {14, 16}, {32, 14}}}, 18 },
        { "player_anchor_finisher", {-42, 0}, {{{5, 0}, {9, 6}, {9, -6}, {20, 0}, {38, 13}, {38, -13}}}, 430 },
    }};

    Vector3 Position(Site site) { return {site.x, TableConfig::FIELD_HEIGHT, site.z}; }

    int Stacks(const BallShotPrediction::StandaloneBoard& board, std::size_t axis)
    {
        switch (axis)
        {
        case 0: return board.heavyStacks;
        case 1: return board.reflectionStacks;
        case 2: return board.pierce.stackCount;
        default: return board.anchorStacks;
        }
    }

    int Stacks(const BallShotPrediction::Result& result, std::size_t axis)
    {
        switch (axis)
        {
        case 0: return result.heavyCollisions.stackCount;
        case 1: return result.cushionCharges.stackCount;
        case 2: return result.pierceTraces.stackCount;
        default: return result.playerAnchorStacks;
        }
    }

    void SeedPierceTraces(BallShotPrediction::StandaloneBoard& board, std::mt19937& random)
    {
        // 射出位置を離しておき、各レーンの前方にある敵の中心を通る方向にする。
        constexpr std::array<float, PierceTraceRules::MaxTraceCount> Lanes{-16.0f, 0.0f, 16.0f};
        auto lanes = Lanes;
        std::shuffle(lanes.begin(), lanes.end(), random);
        std::uniform_real_distribution<float> startX(-34.0f, -23.0f);
        std::uniform_real_distribution<float> offsetZ(-2.5f, 2.5f);
        for (float lane : lanes)
        {
            const Vector3 start = Position({startX(random), lane + offsetZ(random)});
            std::vector<Vector3> targets;
            for (const auto& ball : board.balls)
                if (ball.physics.enemy && std::abs(ball.physics.position.z - lane) < 4.0f)
                    targets.push_back(ball.physics.position);
            if (targets.empty()) continue;
            std::uniform_int_distribution<std::size_t> pick(0, targets.size() - 1);
            PierceTraceRules::AddTrace(board.pierce, start, targets[pick(random)]);
        }
    }
}

void TitleTrial::Initialize(const std::vector<PlayerBallData>& catalog, const BallStatus& enemyStatus)
{
    for (std::size_t axis = 0; axis < Layouts.size(); ++axis)
    {
        const auto found = std::find_if(catalog.begin(), catalog.end(), [axis](const auto& ball) {
            return ball.definitionId == Layouts[axis].ballId;
        });
        m_Offers[axis] = found == catalog.end() ? PlayerBallData{} : *found;
        if (found == catalog.end()) m_Offers[axis].definitionId.clear();
    }
    m_EnemyStatus = enemyStatus;
    Leave();
}

void TitleTrial::ResetBoard()
{
    const auto& layout = Layouts[m_Axis];
    const auto& status = m_Offers[m_Axis].status;
    m_Board = {};
    m_Board.ballId = layout.ballId;
    m_Board.walls = TableFrameCollisionComponent::BuildLocalWalls();
    for (const auto& center : TableConfig::GetPocketCenters())
        m_Board.pockets.push_back({center, TableConfig::POCKET_RADIUS});

    // 重量・反射に固定の保有上限はなく、初回の効果を最大にする消費数を補充する。
    if (m_Axis == 0) m_Board.heavyStacks = status.heavyCollisionConsumeAmount;
    if (m_Axis == 1) m_Board.reflectionStacks = status.ricochetStackConsume;
    if (m_Axis == 2) m_Board.pierce.stackCount = PierceTraceRules::MaxStackCount;
    if (m_Axis == 3) m_Board.anchorStacks = status.anchorStackMax;

    BallShotPrediction::Ball cue;
    cue.physics.id = 1;
    cue.physics.player = true;
    cue.physics.status = status;
    cue.physics.position = Position(layout.cue);
    cue.attack = status.attack;
    cue.hp = cue.maxHp = 100;
    m_Board.balls.push_back(std::move(cue));
    for (std::size_t i = 0; i < layout.enemies.size(); ++i)
    {
        BallShotPrediction::Ball enemy;
        enemy.physics.id = i + 2;
        enemy.physics.position = Position(layout.enemies[i]);
        enemy.physics.status = m_EnemyStatus;
        enemy.physics.enemy = true;
        enemy.attack = m_EnemyStatus.attack;
        enemy.defense = m_EnemyStatus.defense;
        enemy.hp = enemy.maxHp = layout.enemyHp;
        enemy.enemyId = "enemy_normal";
        if (m_Axis == 3 && i == 0) enemy.anchorStacks = status.anchorStackMax;
        m_Board.balls.push_back(std::move(enemy));
    }
    if (m_Axis == 2) SeedPierceTraces(m_Board, m_Random);

    m_Frame = CaptureFrame(m_Board.balls, Stacks(m_Board, m_Axis));
    m_Direction = Position(layout.enemies.front()) - Position(layout.cue);
    m_Direction.Normalize();
    m_Power = ShotPowerRules::Maximum;
    m_Replay.clear();
}

TitleTrial::Frame TitleTrial::CaptureFrame(const std::vector<BallShotPrediction::Ball>& balls, int stacks) const
{
    Frame frame;
    frame.stacks = stacks;
    for (std::size_t i = 0; i < balls.size() && i < frame.balls.size(); ++i)
    {
        const auto& ball = balls[i];
        frame.balls[i] = {ball.physics.position, ball.physics.status.radius,
            ball.hp, ball.maxHp, ball.anchorStacks, ball.active, ball.physics.minion};
    }
    return frame;
}

void TitleTrial::Fire()
{
    BallShotPrediction::SimulateBoard(m_Board, m_Direction * m_Power,
        [this](const BallShotPrediction::Result& tick) {
            auto frame = CaptureFrame(tick.balls, Stacks(tick, m_Axis));
            switch (m_Axis)
            {
            case 0: frame.effectCount = tick.heavyFinisherConsumed ? tick.chainImpactHits : 0; break;
            case 1: frame.effectCount = tick.cushionCharges.pinballCollisionCount; break;
            case 2: frame.effectCount = static_cast<int>(tick.balls.size() - m_Board.balls.size()); break;
            case 3: frame.effectCount = tick.anchorFinisherTriggered ? m_Board.balls[1].anchorStacks : 0; break;
            }
            m_Replay.push_back(std::move(frame));
        });
    if (m_Replay.empty()) return;
    m_Phase = Phase::Shot;
    m_Time = 0.0f;
    m_Frame = m_Replay.front();
}

void TitleTrial::Select(std::size_t axis)
{
    if (!Available(axis)) return;
    m_Auto = false;
    CancelPreparation();
    // 物理とフェードの途中は現在のショットを完了させる。
    if (m_Phase != Phase::Ready) return;
    m_Axis = axis;
    m_Selected = true;
    ResetBoard();
}

void TitleTrial::Leave()
{
    CancelPreparation();
    m_Auto = m_Selected = false;
    m_Phase = Phase::Ready;
    m_Replay.clear();
    m_Time = m_DemoDelay = 0.0f;
}

void TitleTrial::Suspend()
{
    CancelPreparation();
    if (!m_Auto) return;
    m_Auto = false;
    m_DemoDelay = 0.0f;
    if (m_Phase == Phase::Shot)
    {
        m_Phase = Phase::FadeOut;
        m_Time = 0.0f;
    }
}

void TitleTrial::Update(float elapsed, bool activity, bool suspended)
{
    if (suspended)
    {
        Suspend();
        return;
    }
    if (activity)
    {
        m_Idle = 0.0f;
        if (m_Auto) Suspend();
    }

    const float step = std::clamp(elapsed, 0.0f, .1f);
    if (m_Phase == Phase::Shot)
    {
        m_Time += step;
        const auto frameIndex = (std::min)(static_cast<std::size_t>(m_Time * TicksPerSecond), m_Replay.size() - 1);
        m_Frame = m_Replay[frameIndex];
        if (frameIndex + 1 == m_Replay.size())
        {
            m_Phase = Phase::FadeOut;
            m_Time = 0.0f;
        }
        return;
    }
    if (m_Phase == Phase::FadeOut || m_Phase == Phase::FadeIn)
    {
        m_Time += step;
        if (m_Time < FadeSeconds) return;
        if (m_Phase == Phase::FadeOut)
        {
            if (m_Auto) m_Axis = m_NextAxis;
            ResetBoard();
            m_Phase = Phase::FadeIn;
        }
        else
        {
            m_Phase = Phase::Ready;
            m_DemoDelay = 0.0f;
            m_Idle = 0.0f;
        }
        m_Time = 0.0f;
        return;
    }

    if (m_Auto)
    {
        m_DemoDelay += step;
        if (m_DemoDelay >= DemoAimSeconds)
        {
            m_NextAxis = (m_Axis + 1) % AxisCount;
            Fire();
        }
        return;
    }

    if (activity || Preparing()) return;
    m_Idle += elapsed;
    if (m_Idle < IdleSeconds) return;
    if (!std::all_of(m_Offers.begin(), m_Offers.end(),
        [](const auto& offer) { return !offer.definitionId.empty(); })) return;

    m_Auto = m_Selected = true;
    m_Axis = 0;
    m_DemoDelay = 0.0f;
    ResetBoard();
}

void TitleTrial::AimAt(const Vector3& point)
{
    if (!CanAim() || m_Dragging) return;
    auto direction = point - m_Frame.balls.front().position;
    direction.y = 0.0f;
    if (direction.LengthSquared() <= 0.0001f) return;
    direction.Normalize();
    m_Direction = direction;
    m_Aiming = true;
}

void TitleTrial::BeginDrag(float x, float y)
{
    if (!CanAim() || !m_Aiming) return;
    m_Dragging = true;
    m_DragX = x;
    m_DragY = y;
    m_Power = ShotPowerRules::Minimum;
}

void TitleTrial::Drag(float x, float y)
{
    if (m_Dragging) m_Power = ShotPowerRules::FromMouseDrag(x - m_DragX, y - m_DragY);
}

bool TitleTrial::ReleaseShot()
{
    if (!m_Dragging) return false;
    const float power = m_Power;
    CancelPreparation();
    m_Power = power;
    Fire();
    return m_Phase == Phase::Shot;
}

void TitleTrial::CancelPreparation()
{
    m_Aiming = m_Dragging = false;
    m_Idle = 0.0f;
    m_Power = ShotPowerRules::Maximum;
}

const std::vector<PierceTraceRules::Trace>& TitleTrial::Traces() const
{
    static const std::vector<PierceTraceRules::Trace> empty;
    return m_Phase == Phase::Ready || m_Phase == Phase::FadeIn ? m_Board.pierce.traces : empty;
}

float TitleTrial::Fade() const
{
    const float fraction = std::clamp(m_Time / FadeSeconds, 0.0f, 1.0f);
    if (m_Phase == Phase::FadeOut) return fraction;
    if (m_Phase == Phase::FadeIn) return 1.0f - fraction;
    return 0.0f;
}

const char* TitleTrial::StatusText() const
{
    if (m_Phase == Phase::FadeIn || m_Phase == Phase::FadeOut) return "盤面をリセット中";
    if (m_Phase == Phase::Shot) return "ショット中";
    if (m_Auto) return "デモのショットを準備中";
    if (m_Dragging) return "離して発射／右クリックでキャンセル";
    return "盤面で狙い、クリックしてドラッグ";
}
