// 製品版のカード選択更新、手札表示、デッキと実際のImGuiを使用する.
// アプリの生存期間、ワールドの実体とGPUのカード画像をテスト境界とする.
#include "../Game.h"
#include "../GameRuntimeState.h"
#include "../GameBattleState.h"
#include "../GameRunDefaults.h"
#include "../GameRunSession.h"
#include "../GameRewardState.h"
#include "../GameStageOverrideState.h"
#include "../GameBallSelectionState.h"
#include "../GameBattleView.h"
#include "../GameBalanceRuntime.h"
#include "../GameSettingsRuntime.h"
#include "../GamePersistenceRuntime.h"
#include "../GameMcpBridge.h"
#include "../GamePresentation.h"
#include "../GameEncounterBalance.h"
#include "../GameDebugController.h"
#include "../GamePauseState.h"
#include "../BossShotPlanner.h"
#include "../AudioFeedback.h"
#include "../RunController.h"
#include "../PlayerDeck.h"
#include "../PlayerBall.h"
#include "../GameRuntime.h"
#include "../GameObject.h"
#include "../Scene.h"
#include "../GamePresentationPrimitives.h"
#include "../Camera.h"
#include "../BallCardPresentation.h"
#include "../BattleReadyPanel.h"
#include "../BallAbilityReadiness.h"
#include "../AxisFinisherPresentation.h"
#include "../StageSelectScene.h"
#include "../RunRouteView.h"
#include "../RunRouteCommands.h"
#include "../IllustratedUi.h"
#include "../input.h"
#include "../imgui/imgui_internal.h"
#include "../json/json.hpp"
#include <cassert>
#include <crtdbg.h>
#include <iostream>
#include <filesystem>
#include <cmath>

namespace
{
    int triggeredKey = 0;
    int requestedOverlay = 0;
    bool expandedOffer = false;
    ImVec2 cardCenter[7];
    ImVec2 cardPosition[7], cardSize[7];
    bool cardSelected[7]{};
    DirectX::XMFLOAT2 mouseMove{};
    RunMap routeMap;
    std::vector<int> chosenRoutes;
    struct RouteImage { ImDrawList* draw; ImVec2 center; float radius; };
    std::vector<RouteImage> routeImages;
    int drawnDetails = 0;
    BattleState battleState = BattleState::AimingDirection;
    GameWorld emptyWorld;
}

// アプリ初期化、設定、通常セーブ、描画処理、生きた実体は使用しない.
Camera::Camera() = default;
Camera::~Camera() = default;
Game::Game()
    : m_Camera(Camera::GetInstance())
    , m_RunController(std::make_unique<RunController>())
    , m_BallSelectionState(std::make_unique<GameBallSelectionState>())
    , m_GamePresentation(std::make_unique<GamePresentation>())
    , m_DebugController(std::make_unique<GameDebugController>())
{
    PlayerBallData first, second;
    first.definitionId = "player_heavy";
    second.definitionId = "player_pierce";
    m_RunController->Deck().SetDefaultDeck({first, second, first, second, first, second, first});
    m_RunController->Deck().Seed(1127);
    m_RunController->Deck().Reset();
}
Game::~Game() = default;
AudioFeedback::~AudioFeedback() = default;
GameWorld::~GameWorld() = default;
GameObject::~GameObject() = default;
SceneManager::~SceneManager() = default;
Scene::~Scene() = default;
void GameWorld::VisitComponents(ComponentVisitor, void*) const {}
GameWorld& GameRuntime::World() { return emptyWorld; }
void GameRuntime::DestroyObject(GameObject*) { assert(false); }
Scene::Scene() = default;
DirectX::XMFLOAT2 Input::GetMouseMove() { return mouseMove; }
const RunMap& RunRouteView::Map() { return routeMap; }
std::vector<int> RunRouteView::AvailableNodeIds() { return routeMap.Available(); }
StageRouteType RunRouteView::NodeType(int id) { return routeMap.Node(id)->type; }
const char* RunRouteView::LogName(StageRouteType) { return "test route"; }
bool RunRouteCommands::Choose(int id, int index, const std::vector<int>& ids, const std::string& controller)
{
    assert(controller == "human" || controller == "mcp");
    assert(index >= 0 && index < static_cast<int>(ids.size()) && ids[index] == id);
    chosenRoutes.push_back(index);
    return true;
}
bool Game::HasRelic(RelicType type) const { return expandedOffer && type == RelicType::ExpandedBallOffer; }
bool Game::IsPaused() const { return false; }
bool Game::IsClearRewardActive() const { return false; }
void Game::ResetShotRelicState(PlayerBall*) {}
void Game::ApplyPlayerStatusTo(PlayerBall*) { assert(false); }
int Game::GetBallOfferCount() const { return m_RunController->Deck().GetOfferCount(); }
const PlayerBallData* Game::GetBallOffer(int index) const { return m_RunController->Deck().GetOffer(index); }
int Game::GetEffectivePlayerBallAttack(const PlayerBallData* ball) const { return ball->status.attack; }
const BallAcquisitionResult& Game::GetLastBallAcquisition() const { return m_RunController->LastBallAcquisition(); }
int Game::GetHeavyCollisionCount() const { return 0; }
int Game::GetPlayerAnchorStacks() const { return 0; }
const PierceTraceRules::State& Game::GetPierceTraceState() const { static PierceTraceRules::State state; return state; }
const CushionChargeRules::State& Game::GetCushionCharges() const { static CushionChargeRules::State state; return state; }
bool Input::GetKeyTrigger(int key) { return triggeredKey == key; }
BattleState GameBattleView::State() { return battleState; }
void PlayerBall::CancelShotPreparationInput() { assert(false); }

// リンクした製品版ブリッジの翻訳単位にある、無関係な一時停止・報酬・自動操作の
// 入口には、これらの手札選択ケースから到達してはならない.
bool Game::SaveAndReturnToTitle() { assert(false); return false; }
bool Game::IsDebugMode() const { assert(false); return false; }
SceneType Game::GetCurrentSceneType() const { assert(false); return SceneType::Battle; }
int Game::GetClearRewardBallOfferCount() const { assert(false); return 0; }
const PlayerBallData* Game::GetClearRewardBallOffer(int) const { assert(false); return nullptr; }
bool Game::IsClearRewardBallAcquired() const { assert(false); return false; }
int Game::GetClearRewardUpgradeCost(int) const { assert(false); return 0; }
int Game::GetDeckBallCount() const { assert(false); return 0; }
const PlayerBallData* Game::GetDeckBall(int) const { assert(false); return nullptr; }
int Game::GetMidBossRelicOfferCount() const { assert(false); return 0; }
const RelicDefinition* Game::GetMidBossRelicOffer(int) const { assert(false); return nullptr; }
ClearRewardPresentationIntent ClearRewardUi::Draw(
    const ClearRewardPresentationModel&, int&, DeckState&)
{ assert(false); return {}; }
PausePresentationIntent GamePresentation::DrawPause(const PausePresentationModel&)
{ assert(false); return {}; }
bool GamePresentationPrimitives::TryProjectToScreen(const DirectX::SimpleMath::Vector3&, ImVec2&)
{ assert(false); return false; }
void GameSettingsRuntime::SaveIfDirty() { assert(false); }
const GameSettings& GameSettingsRuntime::Current() const { assert(false); static GameSettings value; return value; }
bool GameSettingsRuntime::Replace(const GameSettings&) { assert(false); return false; }
void Input::SetVibration(int, float) { assert(false); }
void Game::PublishGameEvent(const GameEvent&) { assert(false); }
bool GameWorld::Contains(const Component*) const { assert(false); return false; }
bool BalanceAutoPlayer::IsBallAdjustmentCandidate(std::uint64_t) const { assert(false); return false; }
bool BalanceAutoPlayer::HasAvailableRestBenefit(const Game&) const { assert(false); return false; }
void BalanceAutoPlayer::RemovePendingBall(std::uint64_t) { assert(false); }
void BalanceAutoPlayer::PrunePendingBalls(const Game&) { assert(false); }
RunStatisticsTracker& GamePersistenceRuntime::Statistics() { assert(false); return m_Statistics; }

// 既存HUDのどの一覧を開いたかを再現する。内容自体はテスト対象外.
void GamePresentation::Draw(Game&)
{
    m_DeckListOpen = requestedOverlay == 1;
    m_RelicListOpen = requestedOverlay == 2;
    m_DashboardOpen = requestedOverlay == 3;
}
void GamePresentation::DrawTutorialBallChoice(ImVec2) {}
namespace BallCardPresentation
{
    BallCardInteraction DrawBallSelectionCard(const PlayerBallData&, int index, int,
        const ImVec2& position, const ImVec2& size, bool selected, bool)
    {
        cardSelected[index] = selected;
        cardCenter[index] = {position.x + size.x * .5f, position.y + size.y * .5f};
        cardPosition[index] = position;
        cardSize[index] = size;
        ImGui::PushID(index);
        ImGui::SetCursorScreenPos(position);
        ImGui::InvisibleButton("ball_card_select", size);
        const BallCardInteraction result{ImGui::IsItemClicked(ImGuiMouseButton_Left),
            ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)};
        ImGui::PopID();
        return result;
    }
    void DrawBallDetailPopup(const PlayerBallData&, int)
    {
        ++drawnDetails;
        ImGui::TextUnformatted("Read the ball effect and upgrade level here.");
    }
}

// 実キャンバス/ノードの入力と描画は使用し、GPU画像の取得だけを置き換える。
namespace IllustratedUi
{
    void Image(ImDrawList* draw, const char* path, ImVec2 a, ImVec2 b, ImU32 tint, bool, bool)
    {
        if (std::string(path).find("/node_") != std::string::npos &&
            std::string(ImGui::GetCurrentWindow()->Name).find("map_canvas") != std::string::npos)
            routeImages.push_back({draw, {(a.x + b.x) * .5f, (a.y + b.y) * .5f}, (b.x - a.x) * .5f});
        draw->AddRectFilled(a, b, tint);
    }
}

namespace
{
    void RouteFrame(StageSelectScene& scene, int key = 0, ImVec2 mouse = {-100, -100}, bool down = false)
    {
        auto& io = ImGui::GetIO();
        const ImVec2 previous = io.MousePos;
        mouseMove = {mouse.x - previous.x, mouse.y - previous.y};
        triggeredKey = key;
        routeImages.clear();
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        scene.Update();
        scene.DrawUI();
        ImGui::Render();
        triggeredKey = 0;
        mouseMove = {};
    }

    int RingVertices(int index)
    {
        const auto& image = routeImages.at(index);
        int count = 0;
        for (const auto& vertex : image.draw->VtxBuffer)
        {
            const float x = vertex.pos.x - image.center.x, y = vertex.pos.y - image.center.y;
            const float distance = std::sqrt(x*x + y*y);
            if (vertex.col == IllustratedUi::Gold && distance > image.radius + 1 && distance < image.radius + 7)
                ++count;
        }
        return count;
    }

    void TestRouteSelection()
    {
        routeMap.Generate(1214, 0, 15, 6);
        chosenRoutes.clear();
        StageSelectScene scene;
        assert(scene.GetRouteNodeCount() >= 2);
        RouteFrame(scene); RouteFrame(scene); RouteFrame(scene);
        const int firstBaseline = RingVertices(0), secondBaseline = RingVertices(1);
        const ImVec2 firstCenter = routeImages[0].center, secondCenter = routeImages[1].center;
        assert(chosenRoutes.empty());
        RouteFrame(scene, VK_RETURN);
        assert(chosenRoutes.empty() && RingVertices(0) > firstBaseline); // 最初のEnterでは見せるだけ。
        RouteFrame(scene, VK_RETURN);
        assert(chosenRoutes.size() == 1 && chosenRoutes.back() == 0);

        RouteFrame(scene, 0, firstCenter); RouteFrame(scene, 0, firstCenter);
        assert(RingVertices(0) > firstBaseline && RingVertices(1) == secondBaseline); // マウスhover。
        RouteFrame(scene, VK_RIGHT, firstCenter);
        assert(RingVertices(1) > secondBaseline);
        RouteFrame(scene, 0, firstCenter); // 静止hoverがキーfocusを奪わない。
        assert(RingVertices(1) > secondBaseline);
        RouteFrame(scene, VK_SPACE, firstCenter);
        assert(chosenRoutes.size() == 2 && chosenRoutes.back() == 1);

        RouteFrame(scene, 0, {firstCenter.x + 4, firstCenter.y});
        assert(RingVertices(1) == secondBaseline); // 実際の移動でキー枠だけ消す。
        RouteFrame(scene, VK_SPACE, {firstCenter.x + 4, firstCenter.y});
        assert(chosenRoutes.size() == 2 && RingVertices(1) > secondBaseline);
        RouteFrame(scene, 0, secondCenter);
        RouteFrame(scene, 0, secondCenter, true);
        RouteFrame(scene, 0, secondCenter);
        RouteFrame(scene, 0, secondCenter);
        assert(chosenRoutes.size() == 3 && chosenRoutes.back() == 1); // マウスは1クリックで出発。
        assert(scene.ChooseRoute(0, "mcp") && chosenRoutes.back() == 0); // MCPはUI表示に依存しない。
        assert(!scene.ChooseRoute(-1, "mcp"));

        StageSelectScene fresh;
        RouteFrame(fresh); RouteFrame(fresh);
        assert(RingVertices(0) == firstBaseline && RingVertices(1) == secondBaseline);
        std::cout << "Route focus: hidden initial cursor, first confirm reveal, hover, keyboard retention, mouse reset and direct route API passed.\n";
    }
}

// 既存のGameのfriend境界は、この単独テスト内だけで使用する.
class GameDebugHost
{
public:
    static void Frame(Game& game, int key = 0, ImVec2 mouse = {-100, -100},
        bool down = false, int button = ImGuiMouseButton_Left, float delta = 1.f/60)
    {
        triggeredKey = key;
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(button, down);
        unsigned char* pixels; int width,height;
        io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
        ImGui::NewFrame();
        game.m_GamePresentation->Draw(game);
        game.UpdateBallSelection(delta);
        game.DrawBallSelectionUI();
        ImGui::Render();
        triggeredKey = 0;
    }
    static GameBallSelectionState& State(Game& game) { return *game.m_BallSelectionState; }
    static bool Begin(Game& game) { return game.BeginBallSelection(); }
};

int main()
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280, 900};
    io.DeltaTime = 1.f/60;
    const auto fontPath = std::filesystem::u8path(__FILE__).parent_path().parent_path() /
        "assets/fonts/BIZUDPGothic-Regular.ttf";
    const auto fontPathUtf8 = fontPath.u8string();
    std::cout << "Japanese font fixture: " << reinterpret_cast<const char*>(fontPathUtf8.c_str()) << std::endl;
    assert(std::filesystem::is_regular_file(fontPath));
    io.FontDefault = io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(fontPathUtf8.c_str()), 18.0f,
        nullptr, io.Fonts->GetGlyphRangesJapanese());
    assert(io.FontDefault != nullptr);
    unsigned char* pixels; int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    TestRouteSelection();
    {
        assert(PlayerBallText::GetCardRole("player_pierce_finisher")==reinterpret_cast<const char*>(u8"生成"));
        assert(PlayerBallText::GetCardRole("player_ricochet_finisher")==reinterpret_cast<const char*>(u8"決着"));
        assert(PlayerBallText::GetCardRole("player_stop_shield")==reinterpret_cast<const char*>(u8"利用"));
        BallAbilityReadiness::Context context;
        PlayerBallData ball;
        ball.definitionId="player_chain_impact";
        ball.status.heavyCollisionConsumeAmount=5;
        ball.status.heavyFinisherDamagePerCollision=1;
        ball.status.chainImpactRadius=12;
        assert(!BallAbilityReadiness::Evaluate(ball,context).ready);
        context.heavyStacks=1;
        assert(BallAbilityReadiness::Evaluate(ball,context).ready);
        assert(!BallAbilityReadiness::Evaluate(ball,context).overcharged);
        context.heavyStacks=5;
        assert(BallAbilityReadiness::Evaluate(ball,context).overcharged && context.heavyStacks==5);
        ball.definitionId="player_collision_boost"; ball.status.heavySetupStackConsume=3;
        context.heavyStacks=2; assert(!BallAbilityReadiness::Evaluate(ball,context).ready);
        context.heavyStacks=3; assert(BallAbilityReadiness::Evaluate(ball,context).ready);

        PierceTraceRules::State pierce;
        context.pierce=&pierce;
        ball.definitionId="player_minion_finisher";
        pierce.stackCount=15;
        assert(!BallAbilityReadiness::Evaluate(ball,context).ready); // スタックだけでは発射できない.
        pierce.traces.resize(3); pierce.stackCount=0;
        assert(!BallAbilityReadiness::Evaluate(ball,context).ready);
        for(const auto [stacks,count]: {std::pair{1,1},std::pair{4,2},std::pair{7,3},std::pair{14,3},std::pair{15,5}})
        {
            pierce.stackCount=stacks;
            const auto ability=BallAbilityReadiness::Evaluate(ball,context);
            assert(ability.ready && ability.hint.find(std::to_string(count))!=std::string::npos);
            assert(ability.overcharged==(stacks==15));
            assert(pierce.stackCount==stacks && pierce.traces.size()==3);
        }
        pierce.traces.resize(2);
        assert(!BallAbilityReadiness::Evaluate(ball,context).overcharged);
        ball.definitionId="player_ricochet_finisher";
        ball.status.ricochetStackConsume=6; ball.status.pinballCollisionsPerStage=3;
        context.reflectionStacks=5; assert(!BallAbilityReadiness::Evaluate(ball,context).ready);
        context.reflectionStacks=6; assert(BallAbilityReadiness::Evaluate(ball,context).ready);
        ball.definitionId="player_anchor_finisher";
        ball.status.anchorFinisherAoeThreshold=5; ball.status.anchorFinisherAoeRadius=8;
        context.livingEnemyMarks={0,4};
        assert(BallAbilityReadiness::Evaluate(ball,context).ready);
        assert(BallAbilityReadiness::Evaluate(ball,context).hint.find(reinterpret_cast<const char*>(u8"単体追撃可"))!=std::string::npos);
        assert(!BallAbilityReadiness::AnchorAreaAvailable(ball,4,0));
        context.livingEnemyMarks={1};
        assert(BallAbilityReadiness::Evaluate(ball,context).ready);
        context.livingEnemyMarks={0};
        assert(!BallAbilityReadiness::Evaluate(ball,context).ready);
        context.livingEnemyMarks={0,5};
        assert(BallAbilityReadiness::Evaluate(ball,context).ready);
        assert(!BallAbilityReadiness::Evaluate(ball,context).overcharged);
        context.playerAnchorStacks=5;
        assert(BallAbilityReadiness::Evaluate(ball,context).overcharged);
        ball.status.anchorFinisherAoeThreshold=4;
        assert(BallAbilityReadiness::AnchorAreaAvailable(ball,4,0));
        assert(!BallAbilityReadiness::AnchorAreaAvailable(ball,3,0));
        ball.status.anchorFinisherStackConsume=3;
        assert(!BallAbilityReadiness::AnchorAreaAvailable(ball,9,0)); // 消費上限により範囲攻撃が阻止される場合がある.

        AxisAbilityResolvedEvent event;
        event.finisher=true; event.action=AxisAbilityAction::AnchorRecovered; event.amount=5;
        assert(AxisFinisherPresentation::Tier(event)==0);
        event.action=AxisAbilityAction::HeavyFinisherImpact; event.finisher=false;
        assert(AxisFinisherPresentation::Tier(event)==0);
        event.finisher=true;
        assert(AxisFinisherPresentation::Tier(event)==1);
        event.enhanced=true; assert(AxisFinisherPresentation::Tier(event)==2);
        event.affectedCount=3; assert(AxisFinisherPresentation::Tier(event)==3);
        event.action=AxisAbilityAction::PierceMinionLaunched; event.consumed=14;
        assert(AxisFinisherPresentation::Tier(event)==2);
        event.consumed=2;
        assert(std::string(AxisFinisherPresentation::MinionLaunchLabel(event))==reinterpret_cast<const char*>(u8"強化ミニオン 発進"));
        event.consumed=PierceTraceRules::FirstOverchargeStack-1;
        assert(std::string(AxisFinisherPresentation::MinionLaunchLabel(event)).find("OVERCHARGE")==std::string::npos);
        event.consumed=PierceTraceRules::FirstOverchargeStack;
        assert(std::string(AxisFinisherPresentation::MinionLaunchLabel(event))=="PIERCE OVERCHARGE");
        event.consumed=15; event.affectedCount=5;
        assert(AxisFinisherPresentation::Tier(event)==3);
        event.amount=event.consumed=event.affectedCount=event.appliedDamage=0;
        assert(AxisFinisherPresentation::Tier(event)==0);
        // 製品版と同じ申請・表示文の処理経路を検証する。実際の発射は、.
        // ShotFiredが共有の制御フラグをリセットした後、他の命中より前に届く.
        for (int launches : {1,2,3,5})
        {
            bool presentedThisShot=false;
            event.action=AxisAbilityAction::PierceMinionLaunched;
            event.finisher=true; event.amount=1; event.affectedCount=launches;
            event.consumed=launches==5 ? 15 : 1+(launches-1)*3;
            for (int shot=0;shot<2;++shot)
            {
                presentedThisShot=false; // 製品版のOnShotFiredによるリセット.
                int captions=0;
                for (int index=0;index<launches;++index)
                {
                    event.tier=index+1;
                    const bool first=AxisFinisherPresentation::ClaimFirstFinisher(event,presentedThisShot);
                    captions+=AxisFinisherPresentation::ShowCaption(event,first) ? 1 : 0;
                }
                assert(captions==1);
                event.action=AxisAbilityAction::AnchorRecovered;
                assert(AxisFinisherPresentation::ShowCaption(event,false));
                event.action=AxisAbilityAction::AnchorFinisherArea;
                assert(AxisFinisherPresentation::ShowCaption(event,false));
                event.action=AxisAbilityAction::PierceFinisherHit;
                assert(AxisFinisherPresentation::ShowCaption(event,false));
                event.action=AxisAbilityAction::PierceMinionLaunched;
            }
        }
        std::cout<<"Minion captions: launch batches 1/2/3/5 -> one, next-shot reset and other ability captions passed.\n";
        std::cout<<"Readiness: partial/full heavy, effective launches 0/1/2/3/5, reflection 5/6, enemy marks 3/4/5 and finisher tiers passed.\n";
    }

    // 製品版のバッジと同じImGuiのカード判定項目を検証する.
    // 独自描画で名前や説明の領域を覆ったり、クリックを奪ったりしてはならない.
    for(const ImVec2 screen:{ImVec2(1280,720),ImVec2(1600,900),ImVec2(1920,1080)})
    for(int count:{5,7})
    {
        io.DisplaySize=screen;
        GamePresentation presentation;
        PlayerBallData ball;
        BallSelectionPresentationModel model;
        model.offers.assign(count,&ball); model.effectiveAttacks.assign(count,2);
        model.abilityHints.assign(count,reinterpret_cast<const char*>(u8"重量5/5 命中+周囲敵"));
        model.abilityReady.assign(count,true); model.abilityOvercharged.assign(count,true);
        model.selectedOfferIndex=1;
        const auto frame=[&](ImVec2 mouse=ImVec2(-100,-100),bool down=false) {
            io.AddMousePosEvent(mouse.x,mouse.y); io.AddMouseButtonEvent(0,down);
            io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
            ImGui::NewFrame(); auto result=presentation.DrawBallSelection(model); ImGui::Render(); return result;
        };
        frame();frame();
        for (int index = 0; index < count; ++index) assert(!cardSelected[index]);
        model.selectionVisible = true;
        frame();
        assert(cardSelected[1] && !cardSelected[0]);
        model.selectionVisible = false;
        frame();
        const ImVec2 normalPosition = cardPosition[0], normalSize = cardSize[0];
        const ImVec2 aboveNormal(normalPosition.x + normalSize.x * .5f, normalPosition.y - 5);
        frame(aboveNormal);
        assert(cardSize[0].x == normalSize.x && !frame(aboveNormal,true).confirmSelection);
        frame();frame(ImVec2(normalPosition.x + normalSize.x * .5f, normalPosition.y + normalSize.y * .5f));
        assert(cardSize[0].x > normalSize.x);
        frame(aboveNormal);
        assert(cardSize[0].x > normalSize.x && frame(aboveNormal,true).confirmSelection);
        frame();frame();
        for(const char* hint:{reinterpret_cast<const char*>(u8"重量5/5 命中+周囲敵"),
            reinterpret_cast<const char*>(u8"反射6/6 命中→跳弾"),reinterpret_cast<const char*>(u8"印5+敵 命中→範囲"),
            reinterpret_cast<const char*>(u8"射出5体 痕3/蓄15"),reinterpret_cast<const char*>(u8"印4 単体追撃可/範囲5")})
        {
            const auto badge=BallAbilityReadiness::LayoutBadge(cardPosition[0],cardSize[0],hint);
            const float measured=io.FontDefault->CalcTextSizeA(badge.fontSize,FLT_MAX,0,hint).x;
            assert(badge.minimum.y>cardPosition[0].y+cardSize[0].y*.16f); // 名称欄より下。
            assert(badge.maximum.y<cardPosition[0].y+cardSize[0].y*.395f); // 説明欄より上。
            assert(measured<=badge.maximum.x-badge.minimum.x-8+.01f && badge.fontSize>=9);
        }
        const auto badge=BallAbilityReadiness::LayoutBadge(cardPosition[0],cardSize[0],model.abilityHints[0].c_str());
        const ImVec2 click((badge.minimum.x+badge.maximum.x)*.5f,(badge.minimum.y+badge.maximum.y)*.5f);
        frame(click);const auto selected=frame(click,true);frame(click);
        assert(selected.confirmSelection && selected.selectionChanged && selected.selectedOfferIndex==0);
        frame();
    }
    // 実際の日本語フォントで、以前の固定幅・1行の準備パネルのはみ出しが判明した.
    // 収録済みの全名称と、幅が狭い場合の2行表示を検証する.
    for (const ImVec2 screen : {ImVec2(1280,720), ImVec2(1600,900),
        ImVec2(1920,1080), ImVec2(540,480)})
    {
        io.DisplaySize = screen;
        ImGui::NewFrame();
        auto* viewport = ImGui::GetMainViewport();
        for (const char* id : {"player_standard", "player_guard", "player_heavy", "player_pierce",
            "player_bounce", "player_anchor", "player_cushion_charge", "player_chain_impact",
            "player_refractive_pierce", "player_stop_shield", "player_pierce_finisher",
            "player_ricochet_finisher", "player_anchor_finisher", "player_collision_boost",
            "player_lightweight", "player_minion_finisher", "player_reflection_setup", "player_origin_anchor"})
        {
            PlayerBallData ball;
            ball.definitionId = id;
            ball.upgradeLevel = 2;
            const auto panel = BattleReadyPanelLayout::Calculate(viewport, &ball);
            const float titleWidth = ImGui::CalcTextSize(panel.title).x;
            const float hintWidth = ImGui::CalcTextSize(BattleReadyPanelLayout::Hint()).x;
            const float contentWidth = panel.size.x - BattleReadyPanelLayout::Padding().x * 2;
            assert(titleWidth <= contentWidth && hintWidth <= contentWidth);
            if (!panel.hintOnNewLine)
                assert(titleWidth + ImGui::GetStyle().ItemSpacing.x + hintWidth <= contentWidth + .01f);
            const float textHeight = ImGui::GetTextLineHeight() * (panel.hintOnNewLine ? 2 : 1) +
                (panel.hintOnNewLine ? ImGui::GetStyle().ItemSpacing.y : 0);
            assert(textHeight + BattleReadyPanelLayout::Padding().y * 2 <= panel.size.y);
            const float pileInset = BattleViewportLayout::CalculatePileHeight(screen.y) + 32;
            assert(panel.position.x >= viewport->WorkPos.x + pileInset);
            assert(panel.position.x + panel.size.x <= viewport->WorkPos.x + screen.x - pileInset);
            assert(panel.position.y + panel.size.y <= viewport->WorkPos.y + screen.y - 16);
            if (screen.x == 540 && ball.definitionId == "player_reflection_setup")
                assert(panel.hintOnNewLine);
        }
        ImGui::Render();
    }
    io.DisplaySize = {1280, 900};
    {
        Game game;
        assert(GameDebugHost::Begin(game));
        for (int i = 0; i < 3; ++i) GameDebugHost::Frame(game);
        assert(game.GetSelectedBallOfferIndex() == 0 && !GameDebugHost::State(game).IsSelectionVisible());
        assert(!cardSelected[0]);
        const auto initialId = game.GetBallOffer(0)->instanceId;
        GameDebugHost::Frame(game, 0, cardCenter[0]);
        GameDebugHost::Frame(game, 0, cardCenter[0], true, ImGuiMouseButton_Right);
        GameDebugHost::Frame(game, 0, cardCenter[0], false, ImGuiMouseButton_Right);
        assert(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
        const int before = drawnDetails;
        GameDebugHost::Frame(game, '2');
        GameDebugHost::Frame(game, 0, {-100,-100}, false, 0, .5f);
        assert(game.GetSelectedBallOfferIndex() == 0);
        assert(game.GetBallOffer(0)->instanceId == initialId);
        assert(GameDebugHost::State(game).IsSelectionInteractive());
        assert(drawnDetails >= before + 2);
        auto* popup = ImGui::FindWindowByName("ボール詳細");
        assert(popup && popup->Active);
        const ImVec2 close{popup->Pos.x + popup->WindowPadding.x + 80,
            popup->DC.CursorPosPrevLine.y + 19};
        GameDebugHost::Frame(game, 0, close);
        GameDebugHost::Frame(game, 0, close, true);
        GameDebugHost::Frame(game, 0, close);
        assert(!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));

        // 既存のデッキ・レリック・ダッシュボード一覧でも、閲覧者の選択を
        // 維持する必要がある。閉じると通常の数字ショートカットへ戻る.
        for (int overlay = 1; overlay <= 3; ++overlay)
        {
            requestedOverlay = overlay;
            GameDebugHost::Frame(game, '2');
            GameDebugHost::Frame(game, 0, cardCenter[2]);
            GameDebugHost::Frame(game, 0, cardCenter[2], true);
            GameDebugHost::Frame(game, 0, cardCenter[2]);
            assert(game.GetSelectedBallOfferIndex() == 0);
            assert(GameDebugHost::State(game).IsSelectionInteractive());
        }
        game.ApplyBalanceAutoBallSelection(3);
        assert(game.GetSelectedBallOfferIndex() == 3); // バックエンドの明示的な選択は引き続き有効.
        assert(GameDebugHost::State(game).IsSelectionVisible());
        game.ApplyBalanceAutoBallSelection(0);
        requestedOverlay = 0;
        GameDebugHost::Frame(game, '2');
        assert(game.GetSelectedBallOfferIndex() == 1);
        assert(!GameDebugHost::State(game).IsSelectionInteractive());
        GameDebugHost::Frame(game, 0, {-100,-100}, false, 0, .5f);
        assert(GameDebugHost::State(game).IsShotReady());
        const auto selectedId = game.GetBallOffer(1)->instanceId;
        // 威力調整中はPlayerBallが角度合わせへのキャンセルを処理する。
        // Gameが同じ右クリックで手札まで戻してはならない。
        battleState = BattleState::AimingPower;
        GameDebugHost::Frame(game, VK_RBUTTON);
        assert(GameDebugHost::State(game).IsShotReady());
        assert(GameDebugHost::State(game).HandHiddenRatio() == 1.0f);
        assert(game.GetSelectedBallOfferIndex() == 1);
        assert(game.GetBallOffer(1)->instanceId == selectedId);
        for (BattleState state : {BattleState::BallsMoving, BattleState::EnemyAttack,
            BattleState::TurnEnd, BattleState::Finished, BattleState::Inactive})
        {
            battleState = state;
            GameDebugHost::Frame(game, VK_RBUTTON);
            assert(GameDebugHost::State(game).IsShotReady());
            assert(game.GetBallOffer(1)->instanceId == selectedId);
        }
        battleState = BattleState::AimingDirection;
        GameDebugHost::Frame(game); // 前の押下とは別のキャンセル操作。
        GameDebugHost::Frame(game, VK_RBUTTON);
        GameDebugHost::Frame(game, 0, {-100,-100}, false, 0, .5f);
        assert(GameDebugHost::State(game).IsSelectionInteractive());
        assert(game.GetSelectedBallOfferIndex() == 1);
        GameDebugHost::Frame(game, 0, cardCenter[2]);
        GameDebugHost::Frame(game, 0, cardCenter[2], true);
        GameDebugHost::Frame(game, 0, cardCenter[2]);
        assert(game.GetSelectedBallOfferIndex() == 2);
        assert(!GameDebugHost::State(game).IsSelectionInteractive());
    }
    expandedOffer = true;
    for (int index = 0; index < 7; ++index)
    {
        Game game;
        assert(GameDebugHost::Begin(game));
        assert(game.GetBallOfferCount() == 7);
        for (int i = 0; i < 3; ++i) GameDebugHost::Frame(game);
        GameDebugHost::Frame(game, '1' + index);
        assert(game.GetSelectedBallOfferIndex() == index);
        GameDebugHost::Frame(game, 0, {-100,-100}, false, 0, .5f);
        assert(GameDebugHost::State(game).IsShotReady());
    }
    expandedOffer = false;
    ImGui::DestroyContext();
    std::cout << "Ball detail and list reading preserve selection; ordinary shortcuts resume.\n";
}
