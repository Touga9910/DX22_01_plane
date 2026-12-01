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
#include "../input.h"
#include "../imgui/imgui_internal.h"
#include "../json/json.hpp"
#include <cassert>
#include <crtdbg.h>
#include <iostream>

namespace
{
    int triggeredKey = 0;
    int requestedOverlay = 0;
    bool expandedOffer = false;
    ImVec2 cardCenter[7];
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
    unsigned char* pixels; int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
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
