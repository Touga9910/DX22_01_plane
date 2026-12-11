// 実Scene・ImGui・デッキ図鑑に入力し、ゲーム境界から実イベントRuntimeへ委譲する。
// GPU画像、アプリ初期化、通常セーブは使用しない。
#include "../RunEventScene.h"
#include "../RunEventRuntime.h"
#include "../RunController.h"
#include "../RunProgressController.h"
#include "../PlayerDeck.h"
#include "../PlayerRunStatus.h"
#include "../GameView.h"
#include "../GameSceneCommands.h"
#include "../BallCardPresentation.h"
#include "../IllustratedUi.h"
#include "../input.h"
#include "../imgui/imgui_internal.h"
#include <algorithm>
#include <cassert>
#include <crtdbg.h>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace
{
    struct CardCall
    {
        std::uint64_t instance;
        ImVec2 position, size;
        bool selected, grayscale;
        std::string window;
    };
    struct Command
    {
        int choice, target;
        std::uint64_t instance;
        bool applied;
    };
    std::vector<CardCall> cards;
    std::vector<Command> commands;
    std::unique_ptr<RunController> run;
    RunMapNode node;
    RunEventResult result;
    std::string eventId;
    int actions = 0, continueCalls = 0;
    int keyTrigger = 0, keyHeld = 0;
    WORD buttonTrigger = 0, buttonHeld = 0;

    PlayerBallData Ball(const char* id)
    {
        PlayerBallData ball;
        ball.definitionId = id;
        ball.status.attack = 2;
        ball.upgradeTable[0].attack = 3;
        ball.upgradeTable[1].attack = 4;
        return ball;
    }

    RunEventViewSnapshot Capture()
    {
        const auto& map = run->Progress().GetMap();
        auto offer = RunEvents::Build(map, node, run->Status(), run->Deck(), actions,
            eventId, run->HasRelic(RelicType::PortableGrindstone));
        RunEventViewSnapshot view{offer.title, run->Status().currentHp,
            run->Status().maxHp, run->Status().money, {}, eventId};
        view.result = result;
        view.deck = RunEvents::CaptureDeck(run->Deck());
        view.selectionChoice = map.EventSelectionChoice();
        view.selectedInstances = map.EventSelectedInstances();
        if (!result.pending)
            for (auto& option : offer.options) view.choices.push_back(std::move(option.choice));
        return view;
    }

    void Configure(const char* event, int count = 8)
    {
        run = std::make_unique<RunController>();
        std::vector<PlayerBallData> deck;
        const char* ids[] = {"player_heavy", "player_standard", "player_ultimate_standard",
            "player_guard", "player_standard", "player_guard", "player_pierce", "player_anchor"};
        for (int i = 0; i < count; ++i) deck.push_back(Ball(ids[i % 8]));
        run->Deck().SetDefaultDeck(deck);
        run->Deck().SetCatalog({Ball("player_standard"), Ball("player_heavy")});
        run->Deck().SetEventDefinitions({Ball("player_vampire"), Ball("player_healing"),
            Ball("player_ultimate_standard"), Ball("player_ultimate_guard")});
        run->Deck().Seed(1211);
        run->Deck().ResetToDefault();
        run->Progress().Reset(1211);
        run->Status().currentHp = 45;
        run->Status().maxHp = 61;
        run->Status().money = 100;
        node = {};
        node.id = 17;
        node.floor = 3;
        node.type = StageRouteType::Event;
        eventId = event;
        actions = continueCalls = 0;
        result = {};
        commands.clear();
        RunEvents::PrepareTargets(*run, node, actions, eventId);
    }

    auto Fingerprint()
    {
        std::vector<std::tuple<std::uint64_t, std::string, int, int>> balls;
        for (int i = 0; i < run->Deck().GetRewardTargetCount(); ++i)
        {
            const auto& b = *run->Deck().GetRewardTarget(i);
            balls.emplace_back(b.instanceId, b.definitionId, b.upgradeLevel, b.status.attack);
        }
        std::sort(balls.begin(), balls.end());
        return std::tuple{run->Status().currentHp, run->Status().maxHp,
            run->Status().money, balls};
    }

    void Frame(Scene& scene, int trigger = 0, int held = 0, WORD padTrigger = 0,
        WORD padHeld = 0, ImVec2 mouse = {-100, -100}, bool down = false)
    {
        keyTrigger = trigger;
        keyHeld = held;
        buttonTrigger = padTrigger;
        buttonHeld = padHeld;
        cards.clear();
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
        ImGui::NewFrame();
        scene.Update();
        scene.DrawUI();
        ImGui::Render();
        for (auto* texture : ImGui::GetPlatformIO().Textures)
        {
            if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates)
            {
                texture->SetTexID(static_cast<ImTextureID>(texture->UniqueID));
                texture->SetStatus(ImTextureStatus_OK);
            }
        }
        keyTrigger = keyHeld = 0;
        buttonTrigger = buttonHeld = 0;
    }

    void Press(Scene& scene, int key, ImGuiKey guiKey, WORD pad = 0)
    {
        Frame(scene);
        auto& io = ImGui::GetIO();
        io.AddKeyEvent(guiKey, true);
        Frame(scene, key, key, pad, pad);
        Frame(scene, 0, key, 0, pad); // 開くキーの押し続けで次の画面まで確定しない。
        io.AddKeyEvent(guiKey, false);
        Frame(scene);
        Frame(scene);
    }

    void OpenChoice(Scene& scene, const char* effect, int occurrence = 0)
    {
        const auto view = Capture();
        int index = -1;
        for (int i = 0; i < static_cast<int>(view.choices.size()); ++i)
            if (view.choices[i].effectId == effect && occurrence-- == 0) { index = i; break; }
        assert(index >= 0);
        Frame(scene); Frame(scene);
        for (int i = 0; i < index; ++i) Frame(scene, VK_DOWN);
        Press(scene, VK_RETURN, ImGuiKey_Enter);
    }

    std::vector<CardCall> GridCards()
    {
        std::vector<CardCall> found;
        for (const auto& card : cards)
            if (card.window.find("deck_grid") != std::string::npos) found.push_back(card);
        return found;
    }

    std::vector<CardCall> AllGridCards(Scene& scene)
    {
        Frame(scene);
        const auto first = GridCards();
        assert(!first.empty());
        auto* window = ImGui::FindWindowByName(first.front().window.c_str());
        assert(window && window->Active);
        std::map<std::uint64_t, CardCall> all;
        for (const auto& card : first) all.emplace(card.instance, card);
        ImGui::SetScrollY(window, window->ScrollMax.y);
        Frame(scene); Frame(scene);
        for (const auto& card : GridCards()) all.emplace(card.instance, card);
        ImGui::SetScrollY(window, 0);
        Frame(scene); Frame(scene);
        std::vector<CardCall> found;
        for (const auto& [instance, card] : all) found.push_back(card);
        return found;
    }

    void ClickReview(Scene& scene)
    {
        const auto* viewport = ImGui::GetMainViewport();
        const float scale = (std::min)({viewport->WorkSize.x / 1440,
            viewport->WorkSize.y / 900, 1.4f});
        const ImVec2 center{viewport->WorkPos.x + viewport->WorkSize.x - 290 * scale,
            viewport->WorkPos.y + 47 * scale};
        Frame(scene, 0, 0, 0, 0, center);
        Frame(scene, 0, 0, 0, 0, center, true);
        Frame(scene, 0, 0, 0, 0, center);
        Frame(scene); Frame(scene);
    }

    void ClickCard(Scene& scene, std::uint64_t instance)
    {
        Frame(scene);
        const auto grid = GridCards();
        const auto found = std::find_if(grid.begin(), grid.end(),
            [instance](const auto& c) { return c.instance == instance; });
        assert(found != grid.end());
        const ImVec2 center{found->position.x + found->size.x * .5f,
            found->position.y + found->size.y * .5f};
        Frame(scene, 0, 0, 0, 0, center);
        Frame(scene, 0, 0, 0, 0, center, true);
        Frame(scene, 0, 0, 0, 0, center);
        Frame(scene); Frame(scene);
    }

    void ConfirmComparison(Scene& scene)
    {
        // 既存比較画面は取消が初期選択。明示的に確定側へ移動する。
        Frame(scene, VK_UP);
        Press(scene, VK_RETURN, ImGuiKey_Enter);
    }

    void CheckImmediateFixedRemoval()
    {
        for (const char* id : {"crumbling_bridge", "kind_spirit"})
        {
            Configure(id);
            RunEventScene scene;
            const auto view = Capture();
            const auto c = std::find_if(view.choices.begin(), view.choices.end(),
                [](const auto& choice) { return choice.effectId == "remove"; });
            assert(c != view.choices.end() && c->enabled && c->targets.size() == 1);
            const auto expected = c->targets.front();
            OpenChoice(scene, "remove");
            assert(commands.size() == 1 && commands.front().applied);
            assert(commands.front().target == expected.index && commands.front().instance == expected.instanceId);
            assert(run->Deck().GetRewardTargetCount() == 7 && result.pending);
            assert(GridCards().empty() && continueCalls == 0);
            Frame(scene); Frame(scene);
            assert(commands.size() == 1 && continueCalls == 0);
        }
    }

    void CheckImmediateChosenRemoval()
    {
        for (int payment = 0; payment < 2; ++payment)
        {
            Configure("ball_recycler");
            RunEventScene scene;
            const auto before = Fingerprint();
            OpenChoice(scene, "remove", payment);
            assert(commands.empty() && Fingerprint() == before);
            const auto grid = GridCards();
            assert(!grid.empty());
            const auto expected = grid.back().instance;
            ClickCard(scene, expected);
            assert(commands.size() == 1 && commands.back().applied && commands.back().instance == expected);
            assert(run->Deck().GetRewardTargetCount() == 7 && result.pending);
            assert(run->Status().money == (payment ? 100 : 90));
            assert(run->Status().currentHp == (payment ? 38 : 45));
        }
    }

    void CheckBloodCards()
    {
        Configure("blood_pact");
        RunEventScene scene;
        const auto before = Fingerprint();
        OpenChoice(scene, "blood_pact");
        assert(AllGridCards(scene).size() == 8);
        auto grid = GridCards();
        assert(grid.size() >= 5);
        std::vector<std::uint64_t> chosen;
        for (int i = 0; i < 5; ++i) chosen.push_back(grid[i].instance);
        for (int i = 0; i < 4; ++i) ClickCard(scene, chosen[i]);
        assert(Capture().selectedInstances.size() == 4 && Fingerprint() == before);
        Press(scene, VK_C, ImGuiKey_C);
        assert(!result.pending && Fingerprint() == before);
        ClickCard(scene, chosen[4]);
        assert(Capture().selectedInstances.size() == 5);
        const auto fullCount = commands.size();
        for (const auto& card : GridCards())
            if (std::find(chosen.begin(), chosen.end(), card.instance) == chosen.end())
            {
                ClickCard(scene, card.instance);
                assert(commands.size() == fullCount && Capture().selectedInstances.size() == 5);
                break;
            }
        Frame(scene);
        grid = GridCards();
        for (const auto id : chosen)
            assert(std::any_of(grid.begin(), grid.end(), [id](const auto& c) { return c.instance == id && c.selected; }));
        ClickCard(scene, chosen[0]);
        assert(Capture().selectedInstances.size() == 4); // 同じカードは追加ではなく解除。
        ClickCard(scene, chosen[0]);
        ClickReview(scene);
        assert(Fingerprint() == before && !result.pending);
        Press(scene, VK_BACK, ImGuiKey_Backspace);
        assert(Fingerprint() == before && !result.pending);
        Press(scene, VK_ESCAPE, ImGuiKey_Escape);
        assert(Capture().selectedInstances.empty() && Fingerprint() == before);
        OpenChoice(scene, "blood_pact");
        for (const auto id : chosen) ClickCard(scene, id);
        Press(scene, 0, ImGuiKey_GamepadFaceUp, XINPUT_Y);
        assert(!result.pending && Fingerprint() == before);
        ConfirmComparison(scene);
        assert(result.pending && run->Deck().GetRewardTargetCount() == 8);
        assert(run->Status().maxHp == 30 && run->Status().currentHp == 30 && run->Status().money == 100);
        int vampires = 0;
        for (int i = 0; i < run->Deck().GetRewardTargetCount(); ++i)
        {
            const auto* ball = run->Deck().GetRewardTarget(i);
            if (ball->definitionId == "player_vampire") { ++vampires; assert(ball->upgradeLevel == 0); }
        }
        assert(vampires == 5);
        const auto committed = commands.size();
        Frame(scene); Frame(scene);
        assert(commands.size() == committed);
    }

    void CheckForgeCards()
    {
        Configure("ultimate_forge");
        run->GrantRelic(static_cast<int>(RelicType::PortableGrindstone));
        RunEventScene scene;
        const auto before = Fingerprint();
        const auto view = Capture();
        const auto& attack = view.choices.front();
        assert(attack.effectId == "forge" && attack.targets.size() == 2);
        std::vector<std::uint64_t> expected;
        for (const auto& target : attack.targets) expected.push_back(target.instanceId);
        OpenChoice(scene, "forge");
        const auto grid = GridCards();
        assert(grid.size() >= 3 && grid[0].instance == expected[0] && grid[1].instance == expected[1]);
        assert(!grid[0].grayscale && !grid[1].grayscale);
        assert(std::all_of(grid.begin() + 2, grid.end(), [](const auto& card) { return card.grayscale; }));
        const auto all = AllGridCards(scene);
        assert(all.size() == 8);
        for (const auto& card : all)
            assert(card.grayscale == (std::find(expected.begin(), expected.end(), card.instance) == expected.end()));
        Press(scene, VK_RIGHT, ImGuiKey_RightArrow);
        Press(scene, VK_RIGHT, ImGuiKey_RightArrow);
        Press(scene, VK_RETURN, ImGuiKey_Enter);
        assert(Capture().selectedInstances.empty() && commands.empty());
        const auto unavailable = grid[2].instance;
        ClickCard(scene, unavailable);
        assert(Capture().selectedInstances.empty() && commands.empty() && Fingerprint() == before);
        for (const auto id : expected) ClickCard(scene, id);
        assert(Capture().selectedInstances == expected && Fingerprint() == before);
        Press(scene, VK_C, ImGuiKey_C);
        Press(scene, VK_BACK, ImGuiKey_Backspace);
        assert(!result.pending && Fingerprint() == before);
        Press(scene, VK_C, ImGuiKey_C);
        ConfirmComparison(scene);
        assert(result.pending && run->Deck().GetRewardTargetCount() == 7);
        assert(run->Status().currentHp == 45 && run->Status().maxHp == 61 && run->Status().money == 100);
        assert(!result.acquisition.acquired && !result.acquisition.autoUpgradeTriggered);
        int created = 0;
        for (int i = 0; i < run->Deck().GetRewardTargetCount(); ++i)
        {
            const auto* ball = run->Deck().GetRewardTarget(i);
            if (std::none_of(view.deck.begin(), view.deck.end(),
                [ball](const auto& old) { return old.instanceId == ball->instanceId; }))
            {
                ++created;
                assert(ball->definitionId == "player_ultimate_standard" && ball->upgradeLevel == 0);
            }
        }
        assert(created == 1);
        for (const auto id : expected)
            for (int i = 0; i < run->Deck().GetRewardTargetCount(); ++i)
                assert(run->Deck().GetRewardTarget(i)->instanceId != id);
        Configure("ultimate_forge", 5);
        RunEventScene disabled;
        const auto minimum = Fingerprint();
        assert(!Capture().choices.front().enabled);
        OpenChoice(disabled, "forge");
        assert(commands.empty() && GridCards().empty() && Fingerprint() == minimum);
    }

    void CheckRestoredMaterialSelection()
    {
        for (const char* id : {"blood_pact", "ultimate_forge"})
        {
            Configure(id);
            const auto before = Fingerprint();
            const auto choice = Capture().choices.front();
            for (int i = 0; i < 2; ++i)
                assert(run->Progress().ToggleEventTarget(0, choice.targets[i].instanceId, choice.requiredTargets));
            auto progress = run->Progress().Capture();
            run->Progress().ClearEventSelection();
            run->Progress().Restore(std::move(progress));
            const auto expected = Capture().selectedInstances;
            auto scene = RunEventScene::Create();
            Frame(*scene); Frame(*scene); Frame(*scene);
            assert(commands.empty() && Capture().selectedInstances == expected && Fingerprint() == before);
            const auto all = AllGridCards(*scene);
            for (const auto instance : expected)
                assert(std::any_of(all.begin(), all.end(),
                    [instance](const auto& card) { return card.instance == instance && card.selected; }));
            Press(*scene, 0, ImGuiKey_GamepadFaceRight, XINPUT_B);
            assert(Capture().selectedInstances.empty() && commands.size() == 1 &&
                commands.front().target == -2 && Fingerprint() == before);
        }
    }
}

bool Input::GetKeyTrigger(int key) { return keyTrigger == key; }
bool Input::GetKeyPress(int key) { return keyHeld == key; }
bool Input::GetButtonTrigger(WORD button) { return (buttonTrigger & button) != 0; }
bool Input::GetButtonPress(WORD button) { return (buttonHeld & button) != 0; }

RunEventViewSnapshot GameView::CaptureRunEvent() { return Capture(); }
const PlayerBallData* GameView::DeckBall(int index) { return run->Deck().GetRewardTarget(index); }
const PlayerBallData* GameView::RunEventBallOffer(int index) { return run->Deck().GetCatalogBall(index); }

bool GameSceneCommands::ChooseRunEvent(int choiceIndex, int targetIndex)
{
    if (result.pending) return false;
    const auto view = Capture();
    if (choiceIndex < 0 || choiceIndex >= static_cast<int>(view.choices.size()) || !view.choices[choiceIndex].enabled) return false;
    const auto& choice = view.choices[choiceIndex];
    const auto* target = targetIndex < 0 ? nullptr : run->Deck().GetRewardTarget(targetIndex);
    const auto instance = target ? target->instanceId : 0;
    bool applied = false;
    if (choice.requiredTargets > 0 && targetIndex >= 0)
    {
        if (std::none_of(choice.targets.begin(), choice.targets.end(),
            [=](const auto& candidate) { return candidate.index == targetIndex && candidate.instanceId == instance; })) return false;
        applied = run->Progress().ToggleEventTarget(choiceIndex, instance, choice.requiredTargets);
    }
    else if (choice.requiredTargets > 0 && targetIndex == -2)
    {
        run->Progress().ClearEventSelection();
        applied = true;
    }
    else
    {
        RunEvents::Application application;
        applied = RunEvents::Apply(run->Progress().GetMap(), node, eventId, *run, actions,
            result, choiceIndex, targetIndex, application, view.selectedInstances);
        if (applied) run->Progress().ClearEventSelection();
    }
    commands.push_back({choiceIndex, targetIndex, instance, applied});
    return applied;
}
bool GameSceneCommands::ContinueRunEvent(bool) { ++continueCalls; return true; }

namespace IllustratedUi
{
    void Image(ImDrawList* draw, const char*, ImVec2 a, ImVec2 b, ImU32 tint, bool, bool)
        { draw->AddRectFilled(a, b, tint); }
}
namespace BallCardPresentation
{
    void DrawBallIcon(const PlayerBallData&, const ImVec2&, const ImVec2&, bool) {}
    void DrawBallCardArtwork(const PlayerBallData& ball, int, const ImVec2& p, const ImVec2& size, bool selected, bool grayscale)
    {
        cards.push_back({ball.instanceId, p, size, selected, grayscale, ImGui::GetCurrentWindow()->Name});
        ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x, p.y + size.y},
            grayscale ? IM_COL32(80, 80, 80, 255) : IM_COL32(30, 90, 60, 255));
    }
    void DrawBallCardArtwork(const PlayerBallData& ball, int attack, const ImVec2& p, const ImVec2& size, bool selected)
        { DrawBallCardArtwork(ball, attack, p, size, selected, false); }
    void DrawBallDetailPopup(const PlayerBallData&, int) { ImGui::TextUnformatted("card detail"); }
}

int main()
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.DisplaySize = {1672, 941};
    io.DeltaTime = 1.f / 60;
    const auto path = std::filesystem::u8path(__FILE__).parent_path().parent_path() /
        "assets/fonts/BIZUDPGothic-Regular.ttf";
    assert(std::filesystem::is_regular_file(path));
    const auto utf8 = path.u8string();
    io.FontDefault = io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(utf8.c_str()), 18,
        nullptr, io.Fonts->GetGlyphRangesJapanese());
    assert(io.FontDefault);
    unsigned char* pixels; int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    for (const auto size : {ImVec2{1672, 941}, ImVec2{960, 540}})
    {
        io.DisplaySize = size;
        CheckImmediateFixedRemoval();
        CheckImmediateChosenRemoval();
        CheckBloodCards();
        CheckForgeCards();
        CheckRestoredMaterialSelection();
    }
    run.reset();
    ImGui::DestroyContext();
    std::cout << "Run event UI: real Scene input, immediate removal, blood/forge card selection, disabled targets, cancellation and atomic runtime commit passed\n";
}
