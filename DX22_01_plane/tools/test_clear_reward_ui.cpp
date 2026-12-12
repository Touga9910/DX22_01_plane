// 実際のImGui入力で製品版の報酬画面・Canvas・GoldUiを実行する.
// GPUへの画像転送と詳細カード描画は、以下の境界スタブで置き換える.
#include "../ClearRewardPresentation.h"
#include "../GameRewardState.h"
#include "../GameTypes.h"
#include "../IllustratedUi.h"
#include "../BallCardPresentation.h"
#include "../PlayerBallData.h"
#include "../PlayerBallDataLoader.h"
#include "../PlayerBallText.h"
#include "../BattleViewportLayout.h"
#include "../TableVisualMesh.h"
#include "../imgui/imgui_internal.h"
#include <cassert>
#include <iostream>
#include <filesystem>
#include <algorithm>
#include <vector>
#include <cstdlib>

#undef assert
#define assert(condition) do { if (!(condition)) { std::cerr << "Assertion failed: " #condition << " line " << __LINE__ << std::endl; std::exit(1); } } while (false)

namespace
{
    int grayRegions=0,grayIcons=0,details=0,detailHovered=0;
    bool checkFieldBounds=false;
    struct CardCall { const PlayerBallData* ball; int attack; ImVec2 position,size; float font; bool selected=false,grayscale=false; };
    std::vector<CardCall> offerCards,previewCards;
    ImVec2 detailTermCenter;
    ClearRewardPresentationModel model;
    int pending=-1;
    ClearRewardUi::DeckState deck;
    std::array<RewardFieldLayout::Point,4> FieldQuad(ImVec2 screen,bool oblique,float inset)
    {
        const auto camera=BattleViewportLayout::Calculate(screen.x,screen.y,oblique);
        const float projection=screen.y/(2*std::tan(BattleViewportLayout::VerticalFieldOfViewDegrees*3.14159265359f/360));
        std::array<RewardFieldLayout::Point,4> cloth{};
        int i=0;
        // 承認済みの布のオフセットは、カメラの物理的なテーブル平面から-2.4.
        const float x=TableConfig::GetFieldWidth()*.5f-inset,z=TableConfig::GetFieldDepth()*.5f-inset;
        for(const auto corner:{ImVec2(-x,z),ImVec2(x,z),ImVec2(x,-z),ImVec2(-x,-z)})
        {
            const float depth=camera.cameraDistance+2.4f*camera.cameraElevationSin+corner.y*camera.cameraElevationCos;
            const float vertical=-2.4f*camera.cameraElevationCos+corner.y*camera.cameraElevationSin-camera.cameraCenterOffset;
            cloth[i++]={screen.x*.5f+corner.x*projection/depth,screen.y*.5f-vertical*projection/depth};
        }
        return cloth;
    }
    RewardFieldLayout::Bounds FieldBounds(ImVec2 screen,bool oblique,float canvasHeight)
    {
        return RewardFieldLayout::Fit(FieldQuad(screen,oblique,RewardFieldLayout::ClothInset),RewardFieldLayout::CanvasWidth,canvasHeight);
    }
    void CheckPanelInCloth(ImVec2 screen,bool oblique)
    {
        const auto quad=FieldQuad(screen,oblique,RewardFieldLayout::ClothInset);
        const auto* window=ImGui::FindWindowByName("clear_reward_art");assert(window);
        // Canvasの暗幕だけは全viewportを覆う。実パネル・影・文字・Hit装飾はクロス内。
        for(int index=4;index<window->DrawList->VtxBuffer.Size;++index)
        {
            const auto p=window->DrawList->VtxBuffer[index].pos;
            const bool inside = model.midBossRelicSelectionActive ? RewardFieldLayout::Inside(quad,{p.x,p.y}) :
                p.x >= 0 && p.y >= 0 && p.x <= screen.x && p.y <= screen.y;
            if(!inside)
                std::cerr<<"Reward panel escaped cloth at "<<p.x<<','<<p.y<<" screen="<<screen.x<<'x'<<screen.y<<" oblique="<<oblique<<'\n';
            assert(inside);
        }
    }
    /// <summary>
    /// 指定したマウス入力で報酬画面を一フレーム進め、描画時に返された操作をモデルに反映する。
    /// </summary>
    ClearRewardPresentationIntent Frame(float x=-100, float y=-100, bool down=false, int button=0)
    {
        auto& io=ImGui::GetIO();
        io.AddMousePosEvent(x,y);
        io.AddMouseButtonEvent(button,down);
        grayRegions=grayIcons=0;
        offerCards.clear();previewCards.clear();
        ImGui::NewFrame();
        const auto intent=ClearRewardUi::Draw(model,pending,deck);
        ImGui::Render();
        // 製品版DX11バックエンドの動的フォントテクスチャ境界に合わせる.
        for(auto* texture:ImGui::GetPlatformIO().Textures)
        {
            if(texture->Status==ImTextureStatus_WantCreate || texture->Status==ImTextureStatus_WantUpdates)
            {
                texture->SetTexID(static_cast<ImTextureID>(texture->UniqueID));
                texture->SetStatus(ImTextureStatus_OK);
            }
            else if(texture->Status==ImTextureStatus_WantDestroy)
            {
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
            }
        }
        model.selectedRewardIndex=intent.selectedRewardIndex;
        model.selectedRewardBallIndex=intent.selectedRewardBallIndex;
        model.selectedRelicOfferIndex=intent.selectedRelicOfferIndex;
        return intent;
    }
    /// <summary>
    /// マウスを押して離す一連の入力を報酬画面に送る。
    /// </summary>
    ClearRewardPresentationIntent Click(float x, float y, int button=0)
    {
        Frame(x,y,false,button);
        Frame(x,y,true,button);
        return Frame(x,y,false,button);
    }
    ClearRewardPresentationIntent Key(ImGuiKey key)
    {
        auto& io = ImGui::GetIO();
        io.AddKeyEvent(key, true);
        const auto intent = Frame();
        io.AddKeyEvent(key, false);
        Frame();
        return intent;
    }
    /// <summary>
    /// 指定した確認画面の表示位置を確定し、左右いずれかのボタンをクリックする。
    /// </summary>
    ClearRewardPresentationIntent PopupButton(const char* name, bool right)
    {
        Frame(); Frame(); // 自動サイズと位置を安定させる.
        auto* window=ImGui::FindWindowByName(name);
        assert(window && window->Active);
        const float x=window->Pos.x+window->WindowPadding.x+(right?310.0f:100.0f);
        const float y=window->DC.CursorPosPrevLine.y+21;
        return Click(x,y);
    }
    /// <summary>
    /// 開いている球の詳細画面を閉じるボタンをクリックする。
    /// </summary>
    ClearRewardPresentationIntent CloseDetails()
    {
        Frame(); Frame();
        auto* window=ImGui::FindWindowByName("ボール詳細###reward_ball_details");
        assert(window && window->Active);
        return Click(window->Pos.x+window->WindowPadding.x+50,window->DC.CursorPosPrevLine.y+19);
    }

    // 候補は共通カードへ同じ球・攻撃値を渡し、価格を画像の外に置く。
    void CheckOfferCards()
    {
        assert(offerCards.size()==3 && grayRegions==0 && grayIcons==0);
        const auto* list=ImGui::FindWindowByName("clear_reward_art")->DrawList;
        const auto white=ImGui::GetDrawListSharedData()->TexUvWhitePixel;
        for(std::size_t card=0;card<offerCards.size();++card)
        {
            const auto& call=offerCards[card];
            assert(call.ball==model.newBallOffers[card]&&call.attack==call.ball->status.attack);
            assert(std::abs(call.size.x*4-call.size.y*3)<.01f);
            const float readable=(std::max)(.78f,call.size.x/252.0f);
            assert(1.12f*call.font*readable<=call.size.y*.072f+.01f);
            const float scale=call.size.y/RewardFieldLayout::NormalCardHeight;
            int priceGlyphs=0;
            for(const auto& command:list->CmdBuffer)
                for(unsigned int offset=0;offset+2<command.ElemCount;offset+=3)
                {
                    float left=FLT_MAX,right=-FLT_MAX,top=FLT_MAX,bottom=-FLT_MAX;bool glyph=false;
                    for(int k=0;k<3;++k)
                    {
                        const auto& v=list->VtxBuffer[list->IdxBuffer[command.IdxOffset+offset+k]+command.VtxOffset];
                        glyph|=v.uv.x!=white.x||v.uv.y!=white.y;
                        left=(std::min)(left,v.pos.x);right=(std::max)(right,v.pos.x);
                        top=(std::min)(top,v.pos.y);bottom=(std::max)(bottom,v.pos.y);
                    }
                    if(!glyph||(left+right)*.5f<call.position.x||(left+right)*.5f>call.position.x+call.size.x||
                        top<call.position.y+call.size.y||top>call.position.y+(RewardFieldLayout::NormalCardHeight+34)*scale)continue;
                    assert(left>=call.position.x&&right<=call.position.x+call.size.x);
                    assert(bottom<=call.position.y+(RewardFieldLayout::NormalCardHeight+34)*scale+.01f);++priceGlyphs;
                }
            assert(priceGlyphs>0);
        }
    }
    void CheckHoverCard(const PlayerBallData* expected)
    {
        assert(previewCards.size()==1);
        const auto& preview=previewCards.front();
        assert(preview.ball==expected&&preview.attack==expected->status.attack);
        assert(std::abs(preview.size.x*4-preview.size.y*3)<.01f&&preview.size.y>=360);
        const auto* vp=ImGui::GetMainViewport();
        assert(preview.position.x>=vp->WorkPos.x&&preview.position.y>=vp->WorkPos.y);
        assert(preview.position.x+preview.size.x<=vp->WorkPos.x+vp->WorkSize.x);
        assert(preview.position.y+preview.size.y<=vp->WorkPos.y+vp->WorkSize.y);
        const float readable=(std::max)(.78f,preview.size.x/252.0f);
        assert(1.12f*preview.font*readable<=preview.size.y*.072f+.01f);
    }
}

namespace IllustratedUi
{
    /// <summary>
    /// 画像の代わりに色付きの矩形を描画し、必要なら配置範囲を検査する。
    /// </summary>
    void Image(ImDrawList* draw,const char*,ImVec2 lo,ImVec2 hi,ImU32 tint,bool,bool)
    {
        if(checkFieldBounds) assert(lo.x>=200 && lo.y>=150 && hi.x<=1100.01f && hi.y<=825.01f);
        draw->AddRectFilled(lo,hi,tint);
    }
    /// <summary>
    /// 部分画像の描画範囲を検査し、グレー表示の回数を数えて代替の矩形を描画する。
    /// </summary>
    void ImageRegion(ImDrawList* draw,const char*,ImVec2 lo,ImVec2 hi,ImVec2,ImVec2,bool gray)
    {
        if(checkFieldBounds) assert(lo.x>=200 && lo.y>=150 && hi.x<=1100.01f && hi.y<=825.01f);
        grayRegions+=gray; draw->AddRectFilled(lo,hi,IM_COL32(100,100,100,255));
    }
}
namespace BallCardPresentation
{
    /// <summary>
    /// グレー表示として要求された球アイコンを数える。
    /// </summary>
    void DrawBallIcon(const PlayerBallData&,const ImVec2& position,const ImVec2& size,bool gray)
    { grayIcons+=gray; }
    void DrawBallCardArtwork(const PlayerBallData& ball,int attack,const ImVec2& position,const ImVec2& size,bool selected)
    {
        auto* window=ImGui::GetCurrentWindow();
        const CardCall call{&ball,attack,position,size,ImGui::GetFontSize(),selected};
        if(window->Flags&ImGuiWindowFlags_Tooltip)previewCards.push_back(call);
        else if(window->Name&&std::string(window->Name)=="clear_reward_art")offerCards.push_back(call);
        if(checkFieldBounds&&!(window->Flags&ImGuiWindowFlags_Tooltip))
            assert(position.x>=200&&position.y>=150&&position.x+size.x<=1100.01f&&position.y+size.y<=825.01f);
        ImGui::GetWindowDrawList()->AddRectFilled(position,ImVec2(position.x+size.x,position.y+size.y),IM_COL32(30,40,50,255));
    }
    void DrawBallCardArtwork(const PlayerBallData& ball,int attack,const ImVec2& position,const ImVec2& size,bool selected,bool grayscale)
    {
        DrawBallCardArtwork(ball,attack,position,size,selected);
        if(!offerCards.empty()&&offerCards.back().ball==&ball) offerCards.back().grayscale=grayscale;
    }
    /// <summary>
    /// 球の詳細画面のテスト表示を描画し、説明項目を操作できる位置を記録する。
    /// </summary>
    void DrawBallDetailPopup(const PlayerBallData&,int)
    {
        ++details;
        ImGui::TextUnformatted("detail card");
        const auto start=ImGui::GetCursorScreenPos();
        detailTermCenter=ImVec2(start.x+60,start.y+12);
        ImGui::InvisibleButton("detail_term",ImVec2(150,24));
        if (ImGui::IsItemHovered()) ++detailHovered;
        // 実際の詳細描画は、次の閉じるボタンの位置にカーソルを残す.
        // 呼び出し側はウィンドウを終了する前に、そこへ項目を配置する必要がある.
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 12.0f);
    }
}

/// <summary>
/// 報酬の終了状態、選択順、球の詳細、購入とスキップの画面操作を検証する。
/// </summary>
int main()
{
    // サイドポケットの最内z=32.25および角切欠きより内側の安全矩形を使う。
    assert(RewardFieldLayout::ClothInset>TableConfig::SIDE_POCKET_MOUTH_HALF_WIDTH);
    assert(RewardFieldLayout::ClothInset>TableConfig::CORNER_POCKET_MOUTH_HALF_WIDTH);
    for(float canvasHeight:{RewardFieldLayout::CanvasHeight,RewardFieldLayout::RelicCanvasHeight})
    for(const auto screen:{ImVec2(1280,720),ImVec2(1920,1080),ImVec2(1024,768),ImVec2(3840,2160)})
    for(bool oblique:{false,true})
    {
        const auto before=RewardFieldLayout::FitRectangle(FieldQuad(screen,oblique,5),RewardFieldLayout::CanvasWidth,canvasHeight);
        const auto after=FieldBounds(screen,oblique,canvasHeight);
        assert(before.valid&&after.valid);
        const float gain=after.width/before.width;
        assert(gain>=1.09f&&gain<=1.13f);
        const float scale=after.width/RewardFieldLayout::CanvasWidth;
        const auto quad=FieldQuad(screen,oblique,RewardFieldLayout::ClothInset);
        for(float x:{RewardFieldLayout::FrameLeft,RewardFieldLayout::FrameRight})
        for(float y:{RewardFieldLayout::FrameTop,canvasHeight-RewardFieldLayout::FrameBottomInset})
            assert(RewardFieldLayout::Inside(quad,{after.left+x*scale,after.top+y*scale}));
        std::cout<<"Reward frame gain "<<screen.x<<'x'<<screen.y<<" oblique="<<oblique<<" height="<<canvasHeight<<" scale="<<gain<<'\n';
    }
    GameRewardState state;
    state.Prepare("reward"); state.Activate();
    state.RequestConfirmation(); state.RequestSkip(); state.SetModalOpen(true);
    state.Exit();
    assert(!state.IsActive() && !state.ConsumeConfirmationRequest() && !state.ConsumeSkipRequest() && !state.IsModalOpen());
    state.Prepare("next"); state.Activate();
    state.MarkBallAcquired();
    assert(state.IsBallAcquired() && !state.IsChosen());
    state.RequestSkip(); assert(state.ConsumeSkipRequest() && !state.ConsumeSkipRequest());
    state.RequestConfirmation(); assert(state.ConsumeConfirmationRequest() && !state.ConsumeConfirmationRequest());
    state.MarkChosen(); assert(state.IsChosen());
    assert(state.IsReadyToContinue()); // 球を選んでからボーナス.
    state.Prepare("next"); assert(!state.IsChosen() && !state.IsBallAcquired());
    state.MarkChosen();
    assert(!state.IsReadyToContinue()); // ボーナスだけでは画面を閉じない.
    state.MarkBallAcquired();
    assert(state.IsReadyToContinue()); // ボーナスを選んでから球.
    state.Prepare("next");
    state.MarkChosen(2,0,"gold");
    assert(state.IsChosen() && !state.IsReadyToContinue());
    state.RequestConfirmation();
    state.MarkChosen(0,1,"ball");
    assert(state.IsChosen() && state.IsReadyToContinue()); // MCP経由の順番でもボーナスを保持する.
    assert(!state.ConsumeConfirmationRequest()); // 外部からの選択は未処理のクリックに優先する.
    state.StartMidBossRelicSelection(true);
    state.RequestConfirmation();
    state.FinishMidBossRelicSelection();
    assert(!state.ConsumeConfirmationRequest());

    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;
    io.BackendFlags|=ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableGamepad;
    io.IniFilename=nullptr; io.DisplaySize=ImVec2(RewardFieldLayout::CanvasWidth,RewardFieldLayout::CanvasHeight); io.DeltaTime=1.0f/60;
    const auto fontPath=std::filesystem::u8path(__FILE__).parent_path().parent_path()/"assets/fonts/BIZUDPGothic-Regular.ttf";
    const auto fontPathUtf8=fontPath.u8string();
    io.FontDefault=io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(fontPathUtf8.c_str()),18,
        nullptr,io.Fonts->GetGlyphRangesJapanese());
    assert(io.FontDefault);
    unsigned char* pixels=nullptr; int width=0,height=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    PlayerBallData balls[3];
    model.playerMoney=60; model.extraMoneyAmount=10;
    model.newBallOffers={&balls[0],&balls[1],&balls[2]};
    balls[0].definitionId = "player_heavy";
    balls[0].instanceId = 1;
    balls[0].status.mass = 4.0f;
    balls[0].upgradeTable[0] = balls[0].status;
    balls[0].upgradeTable[0].mass = 5.0f;
    balls[1].definitionId="player_anchor_finisher"; balls[1].status.anchorFinisherAoeThreshold=5;
    balls[2].definitionId="player_minion_finisher";
    model.upgradeTargets={{&balls[0],15}};
    for (int i=0;i<3;++i) Frame();
    assert(offerCards.empty() && !deck.cardOffersOpen); // 最初は報酬ボタンだけを並べる.
    auto intent=Key(ImGuiKey_Enter);
    assert(deck.cardOffersOpen && intent.modalOpen && !intent.confirm && pending==-1);
    Frame(); CheckOfferCards(); // Enterの1入力で候補購入まで進まない.
    assert(std::none_of(offerCards.begin(),offerCards.end(),[](const auto& card){return card.selected||card.grayscale;}));
    Frame(320,320);const auto hoveredIntent=Frame(320,320);
    assert(details==0&&hoveredIntent.modalOpen&&!hoveredIntent.confirm&&pending==-1);
    assert(offerCards[0].selected&&!offerCards[0].grayscale&&offerCards[1].grayscale&&offerCards[2].grayscale);
    CheckHoverCard(&balls[0]);
    Frame();Frame();
    assert(std::none_of(offerCards.begin(),offerCards.end(),[](const auto& card){return card.selected||card.grayscale;}));
    Frame(1070,320);Frame(1070,320);CheckHoverCard(&balls[2]);
    intent=Click(1070,320,1);
    assert(intent.modalOpen && !intent.confirm && !intent.skip && pending==2);
    Frame(); Frame();
    auto* detailWindow=ImGui::FindWindowByName("ボール詳細###reward_ball_details");
    assert(detailWindow && detailWindow->Active && !(detailWindow->Flags&ImGuiWindowFlags_NoMouseInputs));
    const ImVec2 fixedPosition=detailWindow->Pos;
    const int previousDetails=details;
    intent=Frame(20,20);
    assert(intent.modalOpen && details>previousDetails);
    assert(offerCards[2].selected&&!offerCards[2].grayscale&&offerCards[0].grayscale&&offerCards[1].grayscale);
    assert(detailWindow->Pos.x==fixedPosition.x && detailWindow->Pos.y==fixedPosition.y);
    Frame(detailTermCenter.x,detailTermCenter.y); Frame(detailTermCenter.x,detailTermCenter.y);
    assert(detailHovered>0);
    intent=CloseDetails();
    assert(intent.modalOpen && !intent.confirm && !intent.skip && deck.cardOffersOpen);
    intent=Click(480,698);
    assert(!deck.cardOffersOpen && !intent.modalOpen && !intent.confirm && !intent.skip);
    Frame(); assert(offerCards.empty()); // 候補から戻っても報酬は取得しない.
    intent=Click(724,282);
    assert(deck.cardOffersOpen && !intent.confirm);
    intent=Click(320,320);
    assert(intent.modalOpen && !intent.confirm && pending==0);
    intent=PopupButton("ボールの購入###reward_purchase_confirm",true);
    assert(!intent.confirm && intent.modalOpen);
    intent=Click(1070,320);
    assert(intent.modalOpen && pending==2);
    intent=PopupButton("ボールの購入###reward_purchase_confirm",false);
    assert(intent.confirm && intent.selectedRewardIndex==0 && intent.selectedRewardBallIndex==2);
    model.rewardBallAcquired=true;
    Frame(); assert(!deck.cardOffersOpen && offerCards.empty());
    intent=Click(724,282);
    assert(!intent.confirm && !intent.modalOpen && !deck.cardOffersOpen); // 重複購入を阻止.
    intent=Click(724,546);
    assert(intent.confirm && intent.selectedRewardIndex==2);

    intent=Click(1150,100);
    assert(intent.modalOpen && !intent.confirm && deck.mode == DeckGalleryPresentation::Mode::Inspect);
    intent=Key(ImGuiKey_Enter);
    assert(intent.modalOpen && !intent.confirm && deck.gallery.selectedIndex == 0);
    assert(!Key(ImGuiKey_Backspace).confirm);
    intent=Key(ImGuiKey_Backspace);
    assert(!intent.modalOpen && !intent.confirm);

    intent=Click(724,414);
    assert(intent.modalOpen && !intent.confirm && deck.mode == DeckGalleryPresentation::Mode::Upgrade);
    intent=Key(ImGuiKey_Enter);
    assert(intent.modalOpen && !intent.confirm && deck.gallery.selectedIndex == 0);
    intent=Key(ImGuiKey_Backspace);
    assert(intent.modalOpen && !intent.confirm && deck.gallery.selectedIndex == -1);
    intent=Key(ImGuiKey_Backspace);
    assert(!intent.confirm && !intent.modalOpen);
    intent=Click(724,414);
    assert(intent.modalOpen);
    assert(!Key(ImGuiKey_Enter).confirm);
    intent=Key(ImGuiKey_Enter);
    assert(intent.confirm && intent.selectedRewardIndex==1 && intent.selectedRewardBallIndex==0);

    intent=Click(724,414);
    assert(intent.modalOpen && !Key(ImGuiKey_Enter).confirm);
    model.playerMoney=14;
    intent=Key(ImGuiKey_Enter);
    assert(intent.modalOpen && !intent.confirm);
    Key(ImGuiKey_Backspace);
    assert(!Key(ImGuiKey_Backspace).modalOpen);

    model.playerMoney=60; model.rewardBallAcquired=false; model.clearRewardChosen=false;
    intent=Click(724,546);
    assert(intent.confirm && intent.selectedRewardIndex==2);
    model.clearRewardChosen=true;
    assert(!Click(724,546).confirm);
    intent=Click(724,414);
    assert(!intent.modalOpen && !intent.confirm);
    intent=Click(724,282);
    assert(deck.cardOffersOpen && intent.modalOpen);
    intent=Click(320,320);
    assert(intent.modalOpen);
    intent=PopupButton("ボールの購入###reward_purchase_confirm",true);
    assert(!intent.confirm && model.clearRewardChosen && !model.rewardBallAcquired);
    intent=Click(320,320,1);
    assert(intent.modalOpen && !intent.confirm);
    CloseDetails();
    intent=Click(320,320);
    assert(intent.modalOpen);
    intent=PopupButton("ボールの購入###reward_purchase_confirm",false);
    assert(intent.confirm && intent.selectedRewardIndex==0);
    model.rewardBallAcquired=true; Frame();

    model.clearRewardChosen=false; model.rewardBallAcquired=false;
    intent=Click(724,414);
    assert(intent.modalOpen && !intent.confirm);
    assert(!Key(ImGuiKey_Enter).confirm);
    intent=Key(ImGuiKey_Enter);
    assert(intent.confirm && intent.selectedRewardIndex==1);
    model.clearRewardChosen=true;
    assert(!Click(724,546).confirm);
    Click(724,282); intent=Click(320,320);
    assert(intent.modalOpen);
    intent=PopupButton("ボールの購入###reward_purchase_confirm",false);
    assert(intent.confirm && intent.selectedRewardIndex==0);
    model.rewardBallAcquired=true; Frame();

    model.playerMoney=0; model.rewardBallAcquired=false;
    Click(724,282); intent=Click(320,320);
    assert(intent.modalOpen);
    intent=PopupButton("ボールの購入###reward_purchase_confirm",false);
    assert(!intent.confirm && intent.modalOpen);
    PopupButton("ボールの購入###reward_purchase_confirm",true);
    assert(!Key(ImGuiKey_GamepadFaceRight).modalOpen && !deck.cardOffersOpen);
    assert(!Click(724,414).confirm);
    intent=Click(720,732);
    assert(intent.skip && !intent.confirm && model.clearRewardChosen);

    model.playerMoney=60; model.clearRewardChosen=false; model.selectedRewardIndex=0;
    intent=Key(ImGuiKey_GamepadDpadDown);
    assert(intent.selectedRewardIndex==1 && !intent.confirm);
    intent=Key(ImGuiKey_GamepadDpadDown);
    assert(intent.selectedRewardIndex==2 && !intent.confirm);
    intent=Key(ImGuiKey_GamepadDpadUp);
    assert(intent.selectedRewardIndex==1 && !intent.confirm);
    model.selectedRewardIndex=0;
    intent=Key(ImGuiKey_GamepadFaceDown);
    assert(deck.cardOffersOpen && !intent.confirm && pending>=0);
    const int selectedBefore=model.selectedRewardBallIndex;
    intent=Key(ImGuiKey_D);
    assert(intent.selectedRewardBallIndex==(selectedBefore+1)%3 && !intent.confirm);
    intent=Key(ImGuiKey_A);
    assert(intent.selectedRewardBallIndex==selectedBefore && !intent.confirm);
    intent=Key(ImGuiKey_GamepadDpadRight);
    assert(intent.selectedRewardBallIndex==(selectedBefore+1)%3 && !intent.confirm);
    intent=Key(ImGuiKey_GamepadFaceRight);
    assert(!deck.cardOffersOpen && !intent.modalOpen && !intent.confirm);
    RelicDefinition relic{};
    relic.name="Relic"; relic.description="Description";
    model.midBossRelicSelectionActive=true; model.clearRewardChosen=false;
    model.relicOffers={&relic};
    const auto relicClick=[](float x,float y) {
        const auto screen=ImGui::GetIO().DisplaySize;
        const float scale=(std::min)(screen.x/RewardFieldLayout::CanvasWidth,screen.y/RewardFieldLayout::RelicCanvasHeight);
        return Click((screen.x-RewardFieldLayout::CanvasWidth*scale)*.5f+x*scale,
            (screen.y-RewardFieldLayout::RelicCanvasHeight*scale)*.5f+y*scale);
    };
    intent=relicClick(1150,100);
    assert(intent.modalOpen && !intent.confirm);
    intent=Key(ImGuiKey_Enter);
    assert(intent.modalOpen && !intent.confirm); // カードを調べても、非表示のレリックを受け取らない.
    Key(ImGuiKey_Backspace);
    assert(!Key(ImGuiKey_Backspace).modalOpen);
    intent=relicClick(320,320);
    assert(!intent.confirm && !intent.modalOpen);
    intent=relicClick(720,606);
    assert(intent.confirm && !intent.skip);
    Frame();
    model.midBossRelicSelectionActive=false;
    model.fieldBounds={200,150,900,675,true};
    checkFieldBounds=false;
    Frame(); Frame();
    auto* rewardWindow=ImGui::FindWindowByName("clear_reward_art");
    assert(rewardWindow && rewardWindow->Active);
    // 最初の四角形がビューポートを暗くする。その後の全頂点は
    // パネルまたは報酬操作に属し、収まるよう調整した範囲内に置く必要がある.
    for (int i=4;i<rewardWindow->DrawList->VtxBuffer.Size;++i)
    {
        const auto p=rewardWindow->DrawList->VtxBuffer[i].pos;
        assert(p.x>=0 && p.x<=io.DisplaySize.x && p.y>=0 && p.y<=io.DisplaySize.y);
    }
    const float scale=900.0f/RewardFieldLayout::CanvasWidth;
    auto scaledClick=[&](float x,float y,int button=0) {
        return Click(x,y,button);
    };
    model.playerMoney=60; model.clearRewardChosen=false; model.rewardBallAcquired=false;
    intent=scaledClick(724,282);
    assert(deck.cardOffersOpen && !intent.confirm);
    intent=scaledClick(320,320);
    assert(intent.modalOpen && !intent.confirm && pending==0);
    PopupButton("ボールの購入###reward_purchase_confirm",true);
    assert(!Key(ImGuiKey_Backspace).modalOpen);
    intent=scaledClick(724,546);
    assert(intent.confirm && intent.selectedRewardIndex==2);
    intent=scaledClick(720,732);
    assert(intent.skip && !intent.confirm);
    checkFieldBounds=false; model.clearRewardChosen=false;
    const auto statusPath=std::filesystem::u8path(__FILE__).parent_path().parent_path()/"assets/data/player_status.json";
    const auto definitions=PlayerBallDataLoader::Load(statusPath.string(),{},{}).ballDefinitions;
    assert(definitions.size()==22);
    int ordinaryCardCases=0;
    for(const auto screen:{ImVec2(1280,720),ImVec2(1600,900),ImVec2(1920,1080),ImVec2(3840,2160)})
    for(const bool oblique:{false,true})
    {
        io.DisplaySize=screen;
        model.fieldBounds=FieldBounds(screen,oblique,RewardFieldLayout::CanvasHeight);
        for(const auto& definition:definitions)
        for(int level=0;level<=PlayerBallData::MaxUpgradeLevel;++level)
        {
            PlayerBallData offer=definition;
            offer.upgradeLevel=level;
            if(level) offer.status=offer.upgradeTable[level-1];
            model.newBallOffers={&offer,&offer,&offer};
            deck.cardOffersOpen=true;
            std::cout<<"Checking "<<offer.definitionId<<" +"<<level<<" screen="<<screen.x<<" oblique="<<oblique<<std::endl;
            Frame();Frame();
            CheckOfferCards();
            CheckPanelInCloth(screen,oblique);
            ++ordinaryCardCases;
        }
        std::cout<<"Shared reward card: "<<screen.x<<'x'<<screen.y<<" oblique="<<oblique<<'\n';
    }
    assert(ordinaryCardCases==528);
    std::cout<<"Shared reward card real-data cases="<<ordinaryCardCases<<"; matching data/attack, aspect, font budget and separate price\n";
    model.newBallOffers={&balls[0],&balls[1],&balls[2]};
    model.midBossRelicSelectionActive=true;
    model.clearRewardChosen=false;
    for(const auto screen:{ImVec2(1280,720),ImVec2(1600,900),ImVec2(1920,1080)})
    for(const bool oblique:{false,true})
    {
        io.DisplaySize=screen;
        model.fieldBounds=FieldBounds(screen,oblique,RewardFieldLayout::RelicCanvasHeight);
        const float s=(std::min)(model.fieldBounds.width/RewardFieldLayout::CanvasWidth,
            model.fieldBounds.height/RewardFieldLayout::RelicCanvasHeight);
        for(const auto& choice:RelicCatalog)
        {
            model.relicOffers={&choice,&choice,&choice};
            Frame(); Frame();
            CheckPanelInCloth(screen,oblique);
            assert(offerCards.empty()&&grayRegions==0); // 無料レリックの従来表示は共通球カードへ置換しない.
            auto* window=ImGui::FindWindowByName("clear_reward_art");
            const float bodyFont=22.25f*s;
            const auto measured=io.FontDefault->CalcTextSizeA(bodyFont,FLT_MAX,314*s,choice.description);
            if(bodyFont<12 || measured.y>112*s+.01f)
                std::cerr<<"Relic readability failure: "<<screen.x<<'x'<<screen.y<<" oblique="<<oblique
                    <<" type="<<static_cast<int>(choice.type)<<" font="<<bodyFont<<" height="<<measured.y<<'/'<<112*s<<'\n';
            assert(bodyFont>=12 && measured.y<=112*s+.01f);
            for(int v=4;v<window->DrawList->VtxBuffer.Size;++v)
            {
                const auto p=window->DrawList->VtxBuffer[v].pos;
                assert(p.x>=model.fieldBounds.left-.1f && p.y>=model.fieldBounds.top-.1f);
                assert(p.x<=model.fieldBounds.left+model.fieldBounds.width+.1f &&
                    p.y<=model.fieldBounds.top+model.fieldBounds.height+.1f);
            }
            for(int slot=0;slot<3;++slot)
            {
                int textVertices=0;
                const float left=model.fieldBounds.left+(177+380.f*slot+8)*s;
                const float top=model.fieldBounds.top+405*s;
                for(const auto& vertex:window->DrawList->VtxBuffer)
                    if(vertex.col==IllustratedUi::Ink && vertex.pos.x>=left-.1f && vertex.pos.x<=left+314*s+.1f &&
                        vertex.pos.y>=top-.1f && vertex.pos.y<=top+112*s+.1f) ++textVertices;
                assert(textVertices>20);
            }
            int vertices[3]={};
            for(const auto& vertex:window->DrawList->VtxBuffer)
            {
                if(vertex.col!=IM_COL32(244,207,105,255)&&vertex.col!=IM_COL32(38,53,48,255)) continue;
                const float x=(vertex.pos.x-model.fieldBounds.left)/s;
                const float y=(vertex.pos.y-model.fieldBounds.top)/s;
                bool inside=false;
                for(int slot=0;slot<3;++slot)
                {
                    const float left=177+380.0f*slot+105;
                    if(x>=left-.1f&&x<=left+120.1f&&y>=246.9f&&y<=347.1f)
                    { inside=true; ++vertices[slot]; }
                }
                assert(inside);
            }
            for(int count:vertices) assert(count>20);
            const auto click=[&](float x,float y) { return Click(model.fieldBounds.left+x*s,model.fieldBounds.top+y*s); };
            auto selection=click(177+380+165,320);
            assert(selection.selectedRelicOfferIndex==1 && !selection.confirm);
            assert(!click(1000,670).confirm); // この手順では通常ボーナスを選択できない.
            assert(click(720,606).confirm);
        }
        std::cout<<"Midboss relic symbols: all12 inside unchanged artwork areas at "
            <<screen.x<<"x"<<screen.y<<", oblique="<<oblique<<", body font="<<22.25f*s<<"\n";
    }
    // 携帯研磨台の取得結果を、購入済み・ボーナス受領済みでも画面内に残す。
    io.DisplaySize={1280,720};
    model.midBossRelicSelectionActive=false;
    model.clearRewardChosen=true;
    model.rewardBallAcquired=true;
    model.acquisition={true,true,2,123,"player_standard",PlayerBallText::GetName("player_standard"),0,1};
    model.fieldBounds=FieldBounds(io.DisplaySize,true,RewardFieldLayout::CanvasHeight);
    Frame(); Frame();
    CheckPanelInCloth(io.DisplaySize,true);
    assert(BallAcquisitionMessage(model.acquisition).find("HP -2")!=std::string::npos);
    const float resultScale=(std::min)(io.DisplaySize.x/RewardFieldLayout::CanvasWidth,
        io.DisplaySize.y/RewardFieldLayout::CanvasHeight);
    const auto acknowledged=Click((io.DisplaySize.x-RewardFieldLayout::CanvasWidth*resultScale)*.5f+720*resultScale,
        (io.DisplaySize.y-RewardFieldLayout::CanvasHeight*resultScale)*.5f+732*resultScale);
    assert(acknowledged.skip && !acknowledged.confirm);
    assert(Key(ImGuiKey_Enter).skip); // 両方取得済みの結果確認からキーでも進める.
    ImGui::DestroyContext();
    std::cout << "Reward order, card gallery, upgrade confirmation, purchase, bonus and skip passed\n";
}
