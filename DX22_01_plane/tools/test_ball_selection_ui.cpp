// Production card-selection update, hand presentation, deck and real ImGui.
// Application lifetime, world actors and GPU card artwork are test boundaries.
#include "../Game.h"
#include "../GameRuntimeState.h"
#include "../GameBattleState.h"
#include "../GameRunDefaults.h"
#include "../GameRunSession.h"
#include "../GameRewardState.h"
#include "../GameStageOverrideState.h"
#include "../GameBallSelectionState.h"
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
#include "../input.h"
#include "../imgui/imgui_internal.h"
#include "../json/json.hpp"
#include <cassert>
#include <crtdbg.h>
#include <iostream>
#include <filesystem>

namespace
{
    int triggeredKey = 0;
    int requestedOverlay = 0;
    bool expandedOffer = false;
    ImVec2 cardCenter[7];
    ImVec2 cardPosition[7], cardSize[7];
    int drawnDetails = 0;
    GameWorld emptyWorld;
}

// No application initialization, settings, normal save, renderer or live actors.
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
bool Game::HasRelic(RelicType type) const { return expandedOffer && type == RelicType::ExpandedBallOffer; }
bool Game::IsPaused() const { return false; }
bool Game::IsClearRewardActive() const { return false; }
void Game::ResetShotRelicState(PlayerBall*) {}
void Game::ApplyPlayerStatusTo(PlayerBall*) { assert(false); }
int Game::GetBallOfferCount() const { return m_RunController->Deck().GetOfferCount(); }
const PlayerBallData* Game::GetBallOffer(int index) const { return m_RunController->Deck().GetOffer(index); }
int Game::GetEffectivePlayerBallAttack(const PlayerBallData* ball) const { return ball->status.attack; }
int Game::GetHeavyCollisionCount() const { return 0; }
int Game::GetPlayerAnchorStacks() const { return 0; }
const PierceTraceRules::State& Game::GetPierceTraceState() const { static PierceTraceRules::State state; return state; }
const CushionChargeRules::State& Game::GetCushionCharges() const { static CushionChargeRules::State state; return state; }
bool Input::GetKeyTrigger(int key) { return triggeredKey == key; }
void PlayerBall::CancelShotPreparationInput() { assert(false); }

// Unrelated pause/reward/automation entry points in the linked production
// bridge translation units must never be reached by these hand-selection cases.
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

// Simulate which existing HUD list was opened; its contents are not under test.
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
        const ImVec2& position, const ImVec2& size, bool, bool)
    {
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

// Use the existing Game friend boundary only inside this standalone test.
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
    {
        assert(PlayerBallText::GetCardRole("player_pierce_finisher")==reinterpret_cast<const char*>(u8"[生成]"));
        assert(PlayerBallText::GetCardRole("player_ricochet_finisher")==reinterpret_cast<const char*>(u8"[決着]"));
        assert(PlayerBallText::GetCardRole("player_stop_shield")==reinterpret_cast<const char*>(u8"[利用]"));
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
        assert(!BallAbilityReadiness::Evaluate(ball,context).ready); // stacks alone cannot launch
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
        assert(!BallAbilityReadiness::AnchorAreaAvailable(ball,9,0)); // consume limit can prevent AoE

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
        // Exercise the exact production claim/caption pipeline: real launches
        // arrive after ShotFired resets the shared gate and before other hits.
        for (int launches : {1,2,3,5})
        {
            bool presentedThisShot=false;
            event.action=AxisAbilityAction::PierceMinionLaunched;
            event.finisher=true; event.amount=1; event.affectedCount=launches;
            event.consumed=launches==5 ? 15 : 1+(launches-1)*3;
            for (int shot=0;shot<2;++shot)
            {
                presentedThisShot=false; // Production OnShotFired reset.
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

    // Exercise the production badge and the same ImGui card hit item. The
    // custom drawing must neither cover name/description regions nor steal a click.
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
        for(const char* hint:{reinterpret_cast<const char*>(u8"重量5/5 命中+周囲敵"),
            reinterpret_cast<const char*>(u8"反射6/6 命中→跳弾"),reinterpret_cast<const char*>(u8"印5+敵 命中→範囲"),
            reinterpret_cast<const char*>(u8"射出5体 痕3/蓄15"),reinterpret_cast<const char*>(u8"印4 単体追撃可/範囲5")})
        {
            const auto badge=BallAbilityReadiness::LayoutBadge(cardPosition[0],cardSize[0],hint);
            const float measured=io.FontDefault->CalcTextSizeA(badge.fontSize,FLT_MAX,0,hint).x;
            assert(badge.minimum.y>cardPosition[0].y+cardSize[0].y*.28f);
            assert(badge.maximum.y<cardPosition[0].y+cardSize[0].y*.535f);
            assert(measured<=badge.maximum.x-badge.minimum.x-8+.01f && badge.fontSize>=9);
        }
        const auto badge=BallAbilityReadiness::LayoutBadge(cardPosition[0],cardSize[0],model.abilityHints[0].c_str());
        const ImVec2 click((badge.minimum.x+badge.maximum.x)*.5f,(badge.minimum.y+badge.maximum.y)*.5f);
        frame(click);const auto selected=frame(click,true);frame(click);
        assert(selected.confirmSelection && selected.selectionChanged && selected.selectedOfferIndex==0);
        frame();
    }
    // The real Japanese font exposed clipping in the old fixed-width, single
    // line ready panel. Verify all shipped names and the narrow two-line path.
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

        // Existing deck, relic and dashboard lists must also keep their reader's
        // selection. Closing them restores the ordinary numeric shortcut.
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
        assert(game.GetSelectedBallOfferIndex() == 3); // explicit backend selection remains valid
        game.ApplyBalanceAutoBallSelection(0);
        requestedOverlay = 0;
        GameDebugHost::Frame(game, '2');
        assert(game.GetSelectedBallOfferIndex() == 1);
        assert(!GameDebugHost::State(game).IsSelectionInteractive());
        GameDebugHost::Frame(game, 0, {-100,-100}, false, 0, .5f);
        assert(GameDebugHost::State(game).IsShotReady());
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
