// 本番カード描画・ImGui DX11 backend・ソフトウェアGPUを実行する。
// ゲームのウィンドウ、セーブ、MCP、通常ランは作らない。
#include "../BallCardPresentation.h"
#include "../CombatOverlayDrawing.h"
#include "../Camera.h"
#include "../ClearRewardPresentation.h"
#include "../LoungeServicePresentation.h"
#include "../GameTypes.h"
#include "../IllustratedUi.h"
#include "../PlayerBallDataLoader.h"
#include "../PlayerBallText.h"
#include "../Renderer.h"
#include "../imgui/imgui.h"
#include "../imgui/imgui_impl_dx11.h"
#include "../stb_image.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <crtdbg.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <iostream>
#include <stdexcept>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;
ID3D11Device* Renderer::m_pDevice{};
ID3D11DeviceContext* Renderer::m_pDeviceContext{};
HRESULT Renderer::Init()
{
    return D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &m_pDevice, nullptr, &m_pDeviceContext);
}
void Renderer::Uninit()
{
    if (m_pDeviceContext) m_pDeviceContext->ClearState();
    SAFE_RELEASE(m_pDeviceContext);
    SAFE_RELEASE(m_pDevice);
}
// 2Dカード検証から3Dのカメラ投影へ到達した場合は失敗させる。
Camera::Camera() = default;
Camera::~Camera() = default;
bool Camera::TryProjectToViewport(const DirectX::SimpleMath::Vector3&,
    DirectX::SimpleMath::Vector2&) const { std::abort(); }

namespace
{
    void Check(HRESULT result)
    {
        if (FAILED(result)) throw std::runtime_error("Direct3D/WIC failure: " + std::to_string(result));
    }
    void SavePng(const std::filesystem::path& path, const std::vector<unsigned char>& pixels,
        unsigned width, unsigned height)
    {
        ComPtr<IWICImagingFactory> factory;
        Check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(factory.GetAddressOf())));
        ComPtr<IWICStream> stream;
        Check(factory->CreateStream(stream.GetAddressOf()));
        Check(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
        ComPtr<IWICBitmapEncoder> encoder;
        Check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()));
        Check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        ComPtr<IWICBitmapFrameEncode> frame;
        Check(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr));
        Check(frame->Initialize(nullptr));
        Check(frame->SetSize(width, height));
        // WICのPNG encoderが対応するBGRAへ明示変換する。SetPixelFormatは
        // 要求したRGBAをBGRAへ置き換える場合があり、返却形式の無視はR/B反転を生む。
        auto format = GUID_WICPixelFormat32bppBGRA;
        Check(frame->SetPixelFormat(&format));
        assert(IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA));
        auto bgra = pixels;
        for (std::size_t offset = 0; offset < bgra.size(); offset += 4)
            std::swap(bgra[offset], bgra[offset + 2]);
        Check(frame->WritePixels(height, width * 4, static_cast<UINT>(bgra.size()), bgra.data()));
        Check(frame->Commit());
        Check(encoder->Commit());
    }
    std::vector<unsigned char> Render(unsigned width, unsigned height,
        const std::function<void()>& draw, ImVec2 mouse = {-100, -100})
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width; desc.Height = height; desc.MipLevels = 1; desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> target;
        Check(Renderer::GetDevice()->CreateTexture2D(&desc, nullptr, target.GetAddressOf()));
        ComPtr<ID3D11RenderTargetView> view;
        Check(Renderer::GetDevice()->CreateRenderTargetView(target.Get(), nullptr, view.GetAddressOf()));
        auto* context = Renderer::GetDeviceContext();
        auto* targetView = view.Get();
        context->OMSetRenderTargets(1, &targetView, nullptr);
        const float clear[]{.04f, .04f, .04f, 1};
        context->ClearRenderTargetView(view.Get(), clear);
        auto& io = ImGui::GetIO();
        io.DisplaySize = {static_cast<float>(width), static_cast<float>(height)};
        io.DeltaTime = 1.0f / 60;
        io.AddMousePosEvent(mouse.x, mouse.y);
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::Begin("GPU capture", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
        draw();
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> readback;
        Check(Renderer::GetDevice()->CreateTexture2D(&desc, nullptr, readback.GetAddressOf()));
        context->CopyResource(readback.Get(), target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped));
        std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
        for (unsigned row = 0; row < height; ++row)
            std::copy_n(static_cast<const unsigned char*>(mapped.pData) + row * mapped.RowPitch,
                width * 4, pixels.data() + static_cast<std::size_t>(row) * width * 4);
        context->Unmap(readback.Get(), 0);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        return pixels;
    }
}

int main(int argc, char** argv)
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    // 実行元によらず、チェックアウト内の本番素材だけを読み込む。
    const auto source = std::filesystem::u8path(__FILE__).parent_path().parent_path();
    const auto output = argc > 1 ? std::filesystem::absolute(std::filesystem::u8path(argv[1])) :
        source.parent_path() / "logs/ui_review_1212/card_captures";
    std::filesystem::create_directories(output);
    std::filesystem::current_path(source);
    Check(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    Check(Renderer::Init());
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.FontDefault = io.Fonts->AddFontFromFileTTF("assets/fonts/BIZUDPGothic-Regular.ttf", 18,
        nullptr, io.Fonts->GetGlyphRangesJapanese());
    assert(io.FontDefault);
    assert(ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetDeviceContext()));
    BallCardPresentation::LoadResources();
    CombatOverlayDrawing::LoadIcons();
    const auto loaded = PlayerBallDataLoader::Load("assets/data/player_status.json", {}, {});
    assert(loaded.ballDefinitions.size() == 22);
    std::vector<PlayerBallData> balls;
    for (const auto& base : loaded.ballDefinitions)
        for (int level = 0; level <= PlayerBallData::MaxUpgradeLevel; ++level)
        {
            auto ball = base;
            ball.upgradeLevel = level;
            if (level) ball.status = ball.upgradeTable[level - 1];
            balls.push_back(ball);
        }
    constexpr unsigned gap = 24, cardWidth = 252, cardHeight = 336;
    constexpr unsigned stepX = cardWidth + gap, stepY = cardHeight + 40;
    const auto gallery = Render(stepX * 6 + gap, stepY * 11 + gap, [&] {
        for (std::size_t index = 0; index < balls.size(); ++index)
        {
            const auto& ball = balls[index];
            const ImVec2 position(static_cast<float>(gap + (index % 6) * stepX),
                static_cast<float>(gap + (index / 6) * stepY + 18));
            const auto label = std::to_string(index + 1) + "  " + PlayerBallText::GetName(ball.definitionId) +
                " +" + std::to_string(ball.upgradeLevel);
            ImGui::GetWindowDrawList()->AddText({position.x, position.y - 20},
                IM_COL32_WHITE, label.c_str());
            BallCardPresentation::DrawBallCardArtwork(ball, ball.status.attack,
                position, {cardWidth, cardHeight});
        }
    });
    const auto galleryPath = output / "all_22_balls_3_levels.png";
    SavePng(galleryPath, gallery, stepX * 6 + gap, stepY * 11 + gap);
    // 保存形式の色順まで確認する。GPU比較だけではPNGのR/B反転を検出できない。
    std::ifstream pngInput(galleryPath, std::ios::binary);
    const std::vector<unsigned char> pngBytes{std::istreambuf_iterator<char>(pngInput),
        std::istreambuf_iterator<char>()};
    int decodedWidth = 0, decodedHeight = 0, decodedChannels = 0;
    auto* decoded = stbi_load_from_memory(pngBytes.data(), static_cast<int>(pngBytes.size()),
        &decodedWidth, &decodedHeight, &decodedChannels, 4);
    assert(decoded && decodedWidth == stepX * 6 + gap && decodedHeight == stepY * 11 + gap);
    assert(std::equal(gallery.begin(), gallery.end(), decoded));
    stbi_image_free(decoded);

    // 同じdraw list上で通常→灰色→通常を描き、backendのシェーダー復元を確認。
    std::size_t checked = 0;
    for (const auto& ball : balls)
    {
        constexpr unsigned width = stepX * 3 + gap, height = cardHeight + 64;
        const auto drawComparison = [&](bool grayscale) {
            for (unsigned column = 0; column < 3; ++column)
            {
                const ImVec2 position(static_cast<float>(gap + column * stepX), 40);
                ImGui::GetWindowDrawList()->AddText({position.x, 12}, IM_COL32_WHITE,
                    column == 1 ? "grayscale" : column == 0 ? "normal" : "normal after grayscale");
                BallCardPresentation::DrawBallCardArtwork(ball, ball.status.attack,
                    position, {cardWidth, cardHeight}, false, grayscale && column == 1);
            }
        };
        const auto baseline = Render(width, height, [&] { drawComparison(false); });
        const auto pixels = Render(width, height, [&] { drawComparison(true); });
        std::size_t colored = 0, grayPixels = 0, different = 0;
        int restorationDelta = 0;
        for (unsigned y = 8; y < cardHeight - 8; ++y)
            for (unsigned x = 8; x < cardWidth - 8; ++x)
            {
                const auto first = (static_cast<std::size_t>(y + 40) * width + gap + x) * 4;
                const auto gray = first + stepX * 4;
                const auto restored = first + stepX * 8;
                if (std::abs(int(pixels[first]) - pixels[first + 1]) > 5 ||
                    std::abs(int(pixels[first + 1]) - pixels[first + 2]) > 5) ++colored;
                if (std::abs(int(pixels[gray]) - pixels[gray + 1]) <= 1 &&
                    std::abs(int(pixels[gray + 1]) - pixels[gray + 2]) <= 1) ++grayPixels;
                for (unsigned channel = 0; channel < 3; ++channel)
                {
                    restorationDelta = (std::max)(restorationDelta,
                        std::abs(int(baseline[restored + channel]) - pixels[restored + channel]));
                    if (std::abs(int(pixels[first + channel]) - pixels[gray + channel]) > 5) ++different;
                }
            }
        const auto sampleCount = (cardWidth - 16) * (cardHeight - 16);
        std::cout << ball.definitionId << " +" << ball.upgradeLevel << " colored=" << colored <<
            " gray=" << grayPixels << "/" << sampleCount << " difference=" << different <<
            " restore_max_delta=" << restorationDelta << std::endl;
        // 同じ画面座標に描いた通常のみの基準画像と比較する。
        // 横に並べた別座標同士の比較では、補間の丸め差が生じてしまう。
        constexpr int restorationTolerance = 1;
        if (restorationDelta > restorationTolerance || grayPixels < sampleCount * .98)
            SavePng(output / "failed_normal_gray_restored.png", pixels, width, height);
        assert(colored > 500 && different > 500);
        assert(grayPixels >= sampleCount * .98);
        assert(restorationDelta <= restorationTolerance);
        if (ball.upgradeLevel == 2)
            SavePng(output / (ball.definitionId + "_normal_gray_restored.png"), pixels, width, height);
        ++checked;
    }

    // 本番の画面レイアウトと本番カード描画を一緒に確認する。
    // 描画modelのためのfixtureだけを構築し、購入や強化は実行しない。
    std::vector<PlayerBallData> deckBalls;
    for (int index = 0; index < 13; ++index)
    {
        auto ball = loaded.ballDefinitions[index];
        ball.instanceId = index + 1;
        ball.upgradeLevel = index % 3;
        if (ball.upgradeLevel) ball.status = ball.upgradeTable[ball.upgradeLevel - 1];
        deckBalls.push_back(ball);
    }
    std::vector<const PlayerBallData*> deck;
    for (const auto& ball : deckBalls) deck.push_back(&ball);
    const auto definition = [&](const char* id) -> const PlayerBallData* {
        for (const auto& ball : loaded.ballDefinitions)
            if (ball.definitionId == id) return &ball;
        throw std::runtime_error("Missing card capture fixture definition");
    };
    const std::vector<const PlayerBallData*> offers{
        definition("player_chain_impact"), definition("player_ricochet_finisher"),
        definition("player_anchor_finisher")};
    for (const auto screen : {ImVec2(1280, 720), ImVec2(1920, 1080)})
    {
        const auto width = static_cast<unsigned>(screen.x), height = static_cast<unsigned>(screen.y);
        const auto suffix = "_" + std::to_string(width) + "x" + std::to_string(height) + ".png";
        const auto capture = [&](const char* name, const std::function<void()>& draw,
            ImVec2 mouse = {-100, -100}) {
            // 新しいウィンドウのhoverとフォントatlas更新を落ち着かせる。
            Render(width, height, draw, mouse);
            Render(width, height, draw, mouse);
            SavePng(output / (name + suffix), Render(width, height, draw, mouse), width, height);
        };
        ClearRewardPresentationModel reward;
        reward.playerMoney = 120; reward.playerCurrentHp = 62; reward.playerMaxHp = 100;
        reward.stageRewardMoney = 15; reward.extraMoneyAmount = 15;
        reward.newBallOffers = offers;
        for (const auto* ball : deck)
            reward.upgradeTargets.push_back({ball, ball->CanUpgrade() ? ball->upgradeLevel == 0 ? 15 : 30 : -1});
        int pendingPurchase = -1;
        ClearRewardUi::DeckState rewardDeck;
        const auto drawReward = [&] {
            const auto intent = ClearRewardUi::Draw(reward, pendingPurchase, rewardDeck);
            assert(!intent.confirm && !intent.skip);
        };
        capture("reward_menu", drawReward);
        rewardDeck.cardOffersOpen = true;
        capture("reward_unfocused", drawReward);
        const float rewardScale = (std::min)(screen.x / RewardFieldLayout::CanvasWidth,
            screen.y / RewardFieldLayout::CanvasHeight);
        const ImVec2 rewardOrigin((screen.x - RewardFieldLayout::CanvasWidth * rewardScale) * .5f,
            (screen.y - RewardFieldLayout::CanvasHeight * rewardScale) * .5f);
        capture("reward_hover", drawReward,
            {rewardOrigin.x + 722 * rewardScale,
             rewardOrigin.y + (RewardFieldLayout::NormalCardTop + 75) * rewardScale});
        capture("reward_hover_cleared", drawReward);

        LoungeServiceUi::ShopModel shop;
        shop.money = 120; shop.balls = offers; shop.deck = deck;
        shop.relics = {&RelicCatalog[0], &RelicCatalog[5], &RelicCatalog[7]};
        shop.relicOwned = {false, false, false};
        LoungeServiceUi::State shopState;
        capture("shop", [&] { assert(LoungeServiceUi::DrawShop(shop, shopState).action == -1); });

        LoungeServiceUi::RestModel rest;
        rest.hp = 62; rest.maxHp = 100; rest.money = 120; rest.healAmount = 25;
        rest.healPercent = 25; rest.canHeal = true; rest.availableBenefit = true; rest.deck = deck;
        LoungeServiceUi::State restState;
        capture("rest", [&] { assert(LoungeServiceUi::DrawRest(rest, restState).action == -1); });
        restState.gallery.open = true;
        restState.gallery.focusedIndex = 7;
        capture("rest_upgrade_gallery", [&] {
            assert(LoungeServiceUi::DrawRest(rest, restState).action == -1);
        });
        restState.gallery.selectedIndex = 7;
        restState.gallery.selectedInstanceId = deck[7]->instanceId;
        capture("rest_upgrade_comparison", [&] {
            assert(LoungeServiceUi::DrawRest(rest, restState).action == -1);
        });
        std::vector<DeckGalleryPresentation::Entry> sortEntries;
        for (const auto* ball : deck) sortEntries.push_back({ball});
        for (const auto order : {DeckGalleryPresentation::SortOrder::Original,
            DeckGalleryPresentation::SortOrder::Category, DeckGalleryPresentation::SortOrder::Upgrade,
            DeckGalleryPresentation::SortOrder::Attack})
        {
            DeckGalleryPresentation::State sortState;
            sortState.open = true;
            sortState.sortOrder = order;
            const std::string name = "deck_sort_" + std::to_string(static_cast<int>(order));
            capture(name.c_str(), [&] {
                const auto intent = DeckGalleryPresentation::Draw("gpu_deck_sort",
                    DeckGalleryPresentation::Mode::Inspect, sortEntries, sortState);
                assert(intent.confirmedIndex == -1 && !intent.closed);
            });
        }
        assert(pendingPurchase == -1 && reward.playerMoney == 120 && shop.money == 120);
        std::cout << "Production reward/shop/rest/upgrade GPU screen captures passed: " <<
            width << 'x' << height << std::endl;
    }
    BallCardPresentation::ResetResources();
    IllustratedUi::ResetResources();
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext();
    Renderer::Uninit();
    CoUninitialize();
    std::cout << "Actual ImGui DX11/WARP card captures and shader restoration passed for " << checked <<
        " cards. Output: " << output.string() << '\n';
}
