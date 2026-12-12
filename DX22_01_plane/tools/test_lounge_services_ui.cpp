// 製品版UIとImGuiをリンクする。GPUテクスチャと球の詳細画像だけを
// 境界スタブとし、クリック、ポップアップ、モデル、返される意図は実物を使う.
#include "../LoungeServicePresentation.h"
#include "../PlayerBallData.h"
#include "../PlayerBallDataLoader.h"
#include "../PlayerBallText.h"
#include "../GameTypes.h"
#include "../RelicSymbolPresentation.h"
#include "../BallCardPresentation.h"
#include "../IllustratedUi.h"
#include "../ShopScene.h"
#include "../RestSiteScene.h"
#include "../GameView.h"
#include "../GameSceneCommands.h"
#include "../GameRuntime.h"
#include "../input.h"
#include "../imgui/imgui_internal.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <crtdbg.h>
#include <cstdio>
#include <cfloat>
#include <filesystem>
#include <iostream>
#include <set>
#include <utility>

namespace
{
    struct GalleryCard
    {
        const PlayerBallData* ball;
        ImVec2 position;
        ImVec2 size;
        int attack;
    };
    std::vector<GalleryCard> galleryCards;
}

namespace IllustratedUi
{
    /// <summary>
    /// テスト画面で画像の表示領域を単色の矩形として描画する。
    /// </summary>
    void Image(ImDrawList* d,const char*,ImVec2 a,ImVec2 b,ImU32 color,bool,bool) { d->AddRectFilled(a,b,color); }
}
namespace BallCardPresentation
{
    /// <summary>
    /// テスト画面で球アイコン描画の空のスタブを提供する。
    /// </summary>
    void DrawBallIcon(const PlayerBallData&,const ImVec2&,const ImVec2&,bool) {}
    void DrawBallCardArtwork(const PlayerBallData& ball,int attack,const ImVec2& position,const ImVec2& size,bool)
    {
        galleryCards.push_back({&ball,position,size,attack});
    }
    void DrawBallCardArtwork(const PlayerBallData& ball,int attack,const ImVec2& position,const ImVec2& size,bool selected,bool)
    {
        DrawBallCardArtwork(ball,attack,position,size,selected);
    }
    /// <summary>
    /// テスト用の球詳細画面に固定のラベルを描画する。
    /// </summary>
    void DrawBallDetailPopup(const PlayerBallData&,int) { ImGui::TextUnformatted("Detail"); }
}
using namespace LoungeServiceUi;
ShopModel shop;
RestModel rest;
State state;
bool atRest=false;
float screenScale=1;
namespace
{
    int keyTrigger=0;
    WORD buttonTrigger=0;
    std::vector<std::pair<int,int>> applied;
    std::vector<int> shopBallCatalogIndices;
    int pendingCatalogIndex=-1;
    bool useLegacyShopPresentation=false;
    const PlayerBallData* replacementBall=nullptr;
    int replacementCatalogIndex=-1;
}
bool Input::GetKeyTrigger(int key) { return key==keyTrigger; }
bool Input::GetButtonTrigger(WORD button) { return (buttonTrigger&button)!=0; }
ShopViewSnapshot GameView::CaptureShop()
{
    ShopViewSnapshot view;
    view.playerMoney=shop.money;
    view.deckBallCount=static_cast<int>(shop.deck.size());
    view.shopBallOfferCount=static_cast<int>(shop.balls.size());
    view.shopRelicOfferCount=static_cast<int>(shop.relics.size());
    view.minimumDeckSize=shop.minimumDeck;
    return view;
}
RestSiteViewSnapshot GameView::CaptureRestSite()
{
    return {rest.hp,rest.maxHp,static_cast<int>(rest.deck.size()),rest.healAmount,
        rest.healPercent,rest.bossPreparation,rest.canHeal,rest.availableBenefit};
}
const PlayerBallData* GameView::ShopBallOffer(int index) { return shop.balls.at(index); }
int GameView::ShopBallOfferCatalogIndex(int index) { return shopBallCatalogIndices.at(index); }
const PlayerBallData* GameView::DeckBall(int index) { return shop.deck.at(index); }
const RelicDefinition* GameView::ShopRelicOffer(int index) { return shop.relics.at(index); }
bool GameView::IsShopRelicOfferOwned(int index) { return shop.relicOwned.at(index); }
void GameSceneCommands::RollShopBallOffers() {}
void GameSceneCommands::RollShopRelicOffers() {}
bool GameSceneCommands::BuyShopBallOffer(int index,int cost,int expectedCatalogIndex)
{
    assert(cost==20);
    if(index<0||index>=static_cast<int>(shop.balls.size())||!shop.balls[index]||
        shopBallCatalogIndices[index]!=expectedCatalogIndex||shop.money<cost) return false;
    shop.money-=cost;
    shop.balls[index]=std::exchange(replacementBall,nullptr);
    shopBallCatalogIndices[index]=std::exchange(replacementCatalogIndex,-1);
    applied.emplace_back(0,index);
    return true;
}
bool GameSceneCommands::RemoveShopBall(int index,int cost)
{
    assert(cost==15);
    if (shop.money<cost||static_cast<int>(shop.deck.size())<=shop.minimumDeck||
        index<0||index>=static_cast<int>(shop.deck.size())||!shop.deck[index]) return false;
    shop.money-=cost;
    shop.deck.erase(shop.deck.begin()+index);
    applied.emplace_back(1,index);
    return true;
}
bool GameSceneCommands::BuyShopRelicOffer(int index) { applied.emplace_back(2,index); return true; }
void GameSceneCommands::LeaveShop() { applied.emplace_back(3,-1); }
bool GameSceneCommands::RestHeal()
{
    if(!rest.canHeal) return false;
    rest.hp=(std::min)(rest.hp+rest.healAmount,rest.maxHp);
    rest.canHeal=rest.hp<rest.maxHp;
    applied.emplace_back(4,rest.hp);
    return true;
}
bool GameSceneCommands::RestUpgradeBall(int index) { applied.emplace_back(5,index); return true; }
void GameSceneCommands::LeaveRestSite() { applied.emplace_back(6,-1); }
void GameRuntime::DestroyObject(GameObject*) {}
void StartFrame()
{
    // 製品版DX11バックエンドは、ImGui 1.92の動的なサイズとグリフに対応する.
    ImGui::NewFrame();
}
/// <summary>
/// マウス入力を適用した休憩所またはショップの画面を一フレーム描画し、操作結果を返す。
/// </summary>
Intent Frame(float x=-100,float y=-100,bool down=false,int button=0)
{
    galleryCards.clear();
    auto& io=ImGui::GetIO();
    io.AddMousePosEvent(x,y); io.AddMouseButtonEvent(button,down);
    StartFrame();
    const auto intent=atRest?DrawRest(rest,state):useLegacyShopPresentation?DrawShop(shop,state):
        DrawShop(shop,state,shopBallCatalogIndices,pendingCatalogIndex);
    ImGui::Render();
    // テクスチャ転送はGPU境界のスタブとし、実際のグリフ形状は実物を使う.
    for (auto* texture:ImGui::GetPlatformIO().Textures)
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
    return intent;
}
/// <summary>
/// 基準画面の位置を実画面の座標に変換し、クリック操作を送る。
/// </summary>
Intent Click(float x,float y,int button=0)
{
    x*=screenScale; y*=screenScale;
    Frame(x,y,false,button); Frame(x,y,true,button); return Frame(x,y,false,button);
}
Intent Press(ImGuiKey key)
{
    Frame();
    ImGui::GetIO().AddKeyEvent(key,true);
    const auto intent=Frame();
    ImGui::GetIO().AddKeyEvent(key,false);
    Frame();
    return intent;
}
/// <summary>
/// 確認画面の配置を確定し、肯定またはキャンセルのボタンをクリックする。
/// </summary>
Intent Popup(const char* name,bool confirm)
{
    Frame(); Frame();
    auto* window=ImGui::FindWindowByName(name); assert(window&&window->Active);
    const float x=window->Pos.x+window->WindowPadding.x+(confirm?85:280);
    const float y=window->DC.CursorPosPrevLine.y+20;
    Frame(x,y); Frame(x,y,true); return Frame(x,y);
}
namespace
{
    void CheckRelicSymbolGeometry()
    {
        for(float side:{32.0f,48.0f,84.0f,132.0f})
        {
            std::set<std::vector<std::pair<int,int>>> fingerprints;
            for(const auto& relic:RelicCatalog)
            for(bool muted:{false,true})
            {
                StartFrame();
                ImGui::SetNextWindowPos({0,0}); ImGui::SetNextWindowSize({220,240});
                ImGui::Begin("##relic_geometry",nullptr,ImGuiWindowFlags_NoDecoration|
                    ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
                auto* draw=ImGui::GetWindowDrawList();
                const int first=draw->VtxBuffer.Size;
                const ImGuiID previousItem=GImGui->LastItemData.ID;
                const ImVec2 origin{17,19},size{side,side*1.3f};
                RelicSymbolPresentation::Draw(draw,relic.type,origin,size,muted);
                assert(GImGui->LastItemData.ID==previousItem); // 画像は入力項目を追加しない.
                assert(draw->VtxBuffer.Size>first);
                std::vector<std::pair<int,int>> fingerprint;
                for(int i=first;i<draw->VtxBuffer.Size;++i)
                {
                    const auto p=draw->VtxBuffer[i].pos;
                    assert(std::isfinite(p.x)&&std::isfinite(p.y));
                    assert(p.x>=origin.x-.01f&&p.x<=origin.x+size.x+.01f);
                    assert(p.y>=origin.y-.01f&&p.y<=origin.y+size.y+.01f);
                    fingerprint.emplace_back(static_cast<int>(std::round((p.x-origin.x)/side*1000)),
                        static_cast<int>(std::round((p.y-origin.y)/side*1000)));
                }
                if(!muted) assert(fingerprints.insert(std::move(fingerprint)).second);
                ImGui::End(); ImGui::Render();
            }
            assert(fingerprints.size()==RelicCatalog.size());
        }
        std::cout<<"Relic symbols: all 12 distinct; 32/48/84/132px, muted/normal inside artwork bounds; no input IDs\n";
    }

    void CheckShopCardOffers()
    {
        const auto dataPath=std::filesystem::u8path(__FILE__).parent_path().parent_path()/
            "assets/data/player_status.json";
        assert(std::filesystem::is_regular_file(dataPath));
        const auto loaded=PlayerBallDataLoader::Load(
            dataPath.string(),BallStatus{},PlayerRunStatus{});
        assert(!loaded.ballDefinitions.empty());
        for(const char* id:{"player_healing","player_vampire","player_ultimate_standard","player_ultimate_guard"})
            assert(std::any_of(loaded.ballDefinitions.begin(),loaded.ballDefinitions.end(),
                [id](const auto& ball){return ball.definitionId==id;}));
        const auto oldShop=shop;
        const auto oldState=state;
        const auto oldDisplay=ImGui::GetIO().DisplaySize;
        const bool oldAtRest=atRest;
        atRest=false;
        int cases=0;
        for(const ImVec2 display:{ImVec2(1280,720),ImVec2(1672,941),ImVec2(1920,1080)})
        {
            ImGui::GetIO().DisplaySize=display;
            const float scale=(std::min)(display.x/1672.0f,display.y/941.0f);
            const ImVec2 origin{(display.x-1672*scale)*.5f,(display.y-941*scale)*.5f};
            for(const auto& definition:loaded.ballDefinitions)
            for(int level=0;level<=PlayerBallData::MaxUpgradeLevel;++level)
            {
                auto offer=definition;
                offer.upgradeLevel=level;
                if(level>0) offer.status=offer.upgradeTable[level-1];
                shop.balls={&offer,&offer,&offer};
                shop.money=120;state={};
                const auto first=Frame();const auto second=Frame();
                assert(first.action==-1&&second.action==-1&&!state.modalOpen);
                assert(galleryCards.size()==3);
                for(int slot=0;slot<3;++slot)
                {
                    const auto& card=galleryCards[slot];
                    assert(card.ball==&offer&&card.attack==offer.status.attack);
                    assert(card.size.x>0&&card.size.y>0);
                    const float left=origin.x+(146+468.0f*slot)*scale;
                    const float top=origin.y+208*scale;
                    assert(card.position.x>=left&&card.position.y>=top);
                    assert(card.position.x+card.size.x<=left+440*scale+.01f);
                    assert(card.position.y+card.size.y<=top+360*scale+.01f);
                    assert(std::abs(card.size.x*4-card.size.y*3)<.01f);
                    ++cases;
                }
            }
        }
        shop=oldShop;state=oldState;atRest=oldAtRest;
        ImGui::GetIO().DisplaySize=oldDisplay;
        Frame();Frame();
        std::cout<<"Shop card offers: "<<loaded.ballDefinitions.size()
            <<" definitions, all upgrade levels/3 slots/3 resolutions; "<<cases
            <<" card bounds passed\n";
    }

    void CheckShopAffordabilityDisplay()
    {
        const auto oldShop=shop;
        const auto oldState=state;
        const auto oldDisplay=ImGui::GetIO().DisplaySize;
        const auto oldScale=screenScale;
        const bool oldAtRest=atRest;
        atRest=false;
        for (const ImVec2 display : {ImVec2{1280,720},ImVec2{1600,900},ImVec2{1920,1080}})
        {
            ImGui::GetIO().DisplaySize=display;
            shop.money=5; shop.relicOwned={false,false,false}; state={};
            Frame(); Frame();
            const float scale=(std::min)(display.x/1672.0f,display.y/941.0f);
            const ImVec2 origin{(display.x-1672*scale)*.5f,(display.y-941*scale)*.5f};
            const auto countWarning=[&](int slot,bool relic,bool labelOnly)
            {
                int count=0;
                for (const auto* list:ImGui::GetDrawData()->CmdLists)
                for (const auto& vertex:list->VtxBuffer)
                {
                    if (vertex.col!=IM_COL32(100,24,20,255)) continue;
                    const float x=(vertex.pos.x-origin.x)/scale,y=(vertex.pos.y-origin.y)/scale;
                    const float left=146+slot*468.0f,top=relic?612.0f:208.0f;
                    if (x<left || x>left+440 || y<top || y>top+(relic?132:360)) continue;
                    if (!labelOnly || (relic ? y>=681&&y<711 : y>=500&&y<530)) ++count;
                }
                return count;
            };
            for (int slot=0;slot<3;++slot)
            {
                assert(countWarning(slot,false,true)>0);
                assert(countWarning(slot,true,true)>0);
            }
            // 価格と所持金が一致する境界で、在庫を隠さず警告を消す.
            shop.money=shop.ballPrice;
            Frame(); Frame();
            for(int slot=0;slot<3;++slot) assert(countWarning(slot,false,false)==0);
            std::cout<<"Shop affordability actual glyphs: "<<display.x<<"x"<<display.y
                <<" money5 warning inside all plates; money20 ball warning absent\n";
        }
        shop=oldShop; state=oldState; screenScale=oldScale;
        atRest=oldAtRest;
        ImGui::GetIO().DisplaySize=oldDisplay;
        Frame(); Frame();
    }

    void CheckShopCardHover()
    {
        const auto oldShop=shop;
        const auto oldState=state;
        const auto oldDisplay=ImGui::GetIO().DisplaySize;
        const auto oldScale=screenScale;
        const auto oldApplied=applied.size();
        for(const ImVec2 display:{ImVec2(1280,720),ImVec2(1672,941),ImVec2(1920,1080)})
        {
            ImGui::GetIO().DisplaySize=display;
            screenScale=(std::min)(display.x/1672.0f,display.y/941.0f);
            shop.money=120;state={};
            Frame();Frame();
            assert(galleryCards.size()==3);
            const auto cards=galleryCards;
            for(const auto& source:cards)
            {
                assert(std::abs(source.size.x*4-source.size.y*3)<.01f);
                const float x=source.position.x+source.size.x*.5f;
                const float y=source.position.y+source.size.y*.5f;
                Frame(x,y);const auto intent=Frame(x,y);
                assert(intent.action==-1&&!state.modalOpen&&galleryCards.size()==4);
                const auto match=std::find_if(galleryCards.begin(),galleryCards.end(),
                    [&](const GalleryCard& card){return card.ball==source.ball&&
                        card.size.x>source.size.x&&card.size.y>source.size.y;});
                assert(match!=galleryCards.end());
                const auto preview=*match;
                assert(std::abs(preview.size.x*4-preview.size.y*3)<.01f);
                const auto* viewport=ImGui::GetMainViewport();
                assert(preview.position.x>=viewport->WorkPos.x&&preview.position.y>=viewport->WorkPos.y);
                assert(preview.position.x+preview.size.x<=viewport->WorkPos.x+viewport->WorkSize.x+.01f);
                assert(preview.position.y+preview.size.y<=viewport->WorkPos.y+viewport->WorkSize.y+.01f);
                assert(shop.money==120&&applied.size()==oldApplied);
                Frame();assert(galleryCards.size()==3); // マウスを離せば拡大カードだけ消える。
            }
            const auto& card=cards.front();
            const auto clicked=Click((card.position.x+card.size.x*.5f)/screenScale,
                (card.position.y+card.size.y*.5f)/screenScale);
            assert(clicked.action==-1&&state.modalOpen&&applied.size()==oldApplied);
            assert(Popup("購入の確認###lounge_purchase",false).action==-1&&!state.modalOpen);
        }
        shop=oldShop;state=oldState;screenScale=oldScale;
        ImGui::GetIO().DisplaySize=oldDisplay;
        Frame();Frame();
    }

    void CheckRestModalFontBounds()
    {
        const RestModel previousRest=rest;
        const State previousState=state;
        const bool previousAtRest=atRest;
        const ImVec2 previousDisplay=ImGui::GetIO().DisplaySize;
        atRest=true;
        // 現在の設定候補は1280/1600/1920。小さいケースでは既存の
        // 0.6倍UIの確認範囲を維持し、狭いビューポートで負荷をかける.
        for (const ImVec2 screen:{ImVec2(1280,720),ImVec2(1600,900),ImVec2(1920,1080),
            ImVec2(1003.2f,564.6f),ImVec2(540,480)})
        {
            ImGui::GetIO().DisplaySize=screen;
            rest={}; state={};
            rest.hp=40; rest.maxHp=45; rest.healAmount=12; rest.healPercent=25;
            rest.canHeal=true; rest.availableBenefit=true; rest.bossPreparation=true;
            state.requestedAction=0;
            Frame(); Frame(); Frame();
            const auto* window=ImGui::FindWindowByName("休息の確認###lounge_heal");
            assert(window&&window->Active&&state.modalOpen);
            char amount[128],limit[128];
            std::snprintf(amount,sizeof(amount),"HPを%d回復します（%d → %d / %d）。",
                ActualRestHealAmount(rest),rest.hp,rest.hp+ActualRestHealAmount(rest),rest.maxHp);
            std::snprintf(limit,sizeof(limit),"回復上限：最大HPの%d%%（最大%d HP）。",rest.healPercent,rest.healAmount);
            const char* cost="この休憩所では、ボール強化を選べなくなります。";
            const float textWidth=(std::max)({ImGui::CalcTextSize(amount).x,
                ImGui::CalcTextSize(limit).x,ImGui::CalcTextSize(cost).x});
            const float contentWidth=window->WorkRect.GetWidth();
            const float buttonRight=window->DC.CursorPosPrevLine.x;
            const float buttonBottom=window->DC.CursorPosPrevLine.y+window->DC.PrevLineSize.y;
            std::cout<<"Rest modal font18: screen="<<screen.x<<'x'<<screen.y
                <<", window="<<window->Size.x<<'x'<<window->Size.y
                <<", text="<<textWidth<<", content="<<contentWidth
                <<", button_right="<<buttonRight<<"/"<<window->InnerClipRect.Max.x
                <<", button_bottom="<<buttonBottom<<"/"<<window->InnerClipRect.Max.y<<std::endl;
            assert(textWidth<=contentWidth+0.01f);
            assert(buttonRight<=window->InnerClipRect.Max.x+0.01f);
            assert(buttonBottom<=window->InnerClipRect.Max.y+0.01f);
            assert(window->DC.CursorStartPos.x>=window->InnerClipRect.Min.x);
            assert(window->ScrollMax.y<=0.01f);
            assert(Popup("休息の確認###lounge_heal",false).action==-1&&!state.modalOpen);
        }
        rest=previousRest; state=previousState; atRest=previousAtRest;
        ImGui::GetIO().DisplaySize=previousDisplay;
    }

    void CheckRestHealingDisplay()
    {
        const RestModel previousRest=rest;
        const State previousState=state;
        const bool previousAtRest=atRest;
        const float previousScale=screenScale;
        const ImVec2 previousDisplay=ImGui::GetIO().DisplaySize;
        atRest=true; screenScale=1; state={}; rest={};
        ImGui::GetIO().DisplaySize={1672,941};
        rest.hp=40; rest.maxHp=45; rest.healAmount=12; rest.healPercent=25;
        rest.canHeal=true; rest.availableBenefit=true;
        assert(ActualRestHealAmount(rest)==5);
        Frame(); Frame();
        assert(Click(500,685).action==0);
        rest.bossPreparation=true;
        assert(ActualRestHealAmount(rest)==5);
        Frame(); Frame();
        assert(Click(500,685).action==-1 && state.modalOpen);
        Frame(); Frame();
        StartFrame();
        ImGui::LogToBuffer();
        const auto idle=DrawRest(rest,state);
        const std::string confirmation=GImGui->LogBuffer.c_str();
        ImGui::LogFinish();
        ImGui::Render();
        assert(idle.action==-1);
        assert(confirmation.find("HPを5回復します（40 → 45 / 45）")!=std::string::npos);
        assert(confirmation.find("最大12 HP")!=std::string::npos);
        assert(Popup("休息の確認###lounge_heal",true).action==0);
        rest.hp=45; rest.canHeal=false;
        assert(ActualRestHealAmount(rest)==0);
        assert(Click(500,685).action==-1 && !state.modalOpen);
        rest.hp=20;
        assert(ActualRestHealAmount(rest)==12);
        rest=previousRest; state=previousState; atRest=previousAtRest; screenScale=previousScale;
        ImGui::GetIO().DisplaySize=previousDisplay;
    }

    void CheckShopStockWithMouse(PlayerBallData* balls)
    {
        const auto countThirdSlotVertices=[]()
        {
            int count=0;
            for(const auto* list:ImGui::GetDrawData()->CmdLists)
                for(const auto& vertex:list->VtxBuffer)
                    if(vertex.pos.x>1082&&vertex.pos.x<1522&&vertex.pos.y>265&&vertex.pos.y<465) ++count;
            return count;
        };

        shop.balls={&balls[0],nullptr};
        shopBallCatalogIndices={10,-1};
        Frame(); Frame();
        const int emptySlot=countThirdSlotVertices();
        assert(Click(1300,350).action==-1&&!state.modalOpen);
        shop.balls.push_back(nullptr);
        shopBallCatalogIndices.push_back(-1);
        Frame();
        assert(countThirdSlotVertices()>emptySlot);
        assert(Click(1300,350).action==-1&&!state.modalOpen);
        assert(Click(1300,350,1).action==-1&&!state.modalOpen);
        assert(Click(830,350).action==-1&&!state.modalOpen);

        // 押下から解放までの間に置き換わっても、新しい項目のポップアップを開いてはならない.
        Frame(370,350); Frame(370,350,true);
        shop.balls[0]=&balls[3];
        shopBallCatalogIndices[0]=13;
        assert(Frame(370,350).action==-1&&!state.modalOpen);

        // 確認中に置き換わった場合は、再選択を必要とする.
        Click(370,350);
        assert(state.modalOpen&&pendingCatalogIndex==13);
        shop.balls[0]=&balls[4];
        shopBallCatalogIndices[0]=14;
        assert(Popup("購入の確認###lounge_purchase",true).action==-1&&state.modalOpen);
        Popup("購入の確認###lounge_purchase",false);
        assert(!state.modalOpen);
        Click(370,350);
        const auto intent=Popup("購入の確認###lounge_purchase",true);
        assert(intent.action==0&&intent.index==0&&pendingCatalogIndex==14);

        shop.balls={&balls[0],&balls[1],&balls[2]};
        shopBallCatalogIndices={10,11,12};
    }

    ImGuiWindow* ShopGallery()
    {
        auto* window=ImGui::FindWindowByName("shop_deck_gallery");
        return window&&window->Active?window:nullptr;
    }
    ImGuiWindow* GalleryChild(ImGuiWindow* parent,const char* name)
    {
        if (!parent) return nullptr;
        const auto id=parent->GetID(name);
        for (auto* child : parent->DC.ChildWindows)
            if (child->Active&&child->ChildId==id) return child;
        return nullptr;
    }
    ImGuiWindow* RemoveConfirmation()
    {
        return GalleryChild(GalleryChild(ShopGallery(),"##comparison_shade"),"##remove_confirm");
    }
    Intent ClickGalleryCard(const PlayerBallData* ball)
    {
        Frame(); Frame();
        const auto match=std::find_if(galleryCards.begin(),galleryCards.end(),
            [ball](const GalleryCard& card){return card.ball==ball;});
        assert(match!=galleryCards.end());
        return Click((match->position.x+match->size.x*.5f)/screenScale,
            (match->position.y+match->size.y*.5f)/screenScale);
    }
    float GalleryScale()
    {
        const auto size=ImGui::GetMainViewport()->WorkSize;
        return (std::min)({size.x/1440.0f,size.y/900.0f,1.4f});
    }
    Intent ClickRemoveConfirmation(bool confirm)
    {
        Frame(); Frame();
        const auto* panel=RemoveConfirmation();
        assert(panel);
        const float scale=GalleryScale();
        const float x=panel->Pos.x+(confirm?panel->Size.x-95*scale:65*scale);
        const float y=panel->Pos.y+panel->Size.y-31*scale;
        return Click(x/screenScale,y/screenScale);
    }

    void CheckShopRemovalWithMouse()
    {
        shop.money=shop.removePrice-1;
        assert(Click(450,820).action==-1&&!state.gallery.open);
        shop.money=shop.removePrice;
        assert(Click(450,820).action==-1&&state.gallery.open);
        Frame(); Frame();
        const auto* gallery=ShopGallery();
        const auto* view=ImGui::GetMainViewport();
        assert(gallery&&gallery->Pos.x==view->WorkPos.x&&gallery->Pos.y==view->WorkPos.y);
        assert(gallery->Size.x==view->WorkSize.x&&gallery->Size.y==view->WorkSize.y);
        const auto* ball=shop.deck[1];
        assert(state.gallery.keepOpenAfterRemove&&state.gallery.showCardHoverPreview);
        const auto source=std::find_if(galleryCards.begin(),galleryCards.end(),
            [ball](const GalleryCard& card){return card.ball==ball;});
        assert(source!=galleryCards.end());
        const auto sourceCard=*source;
        const float hoverX=sourceCard.position.x+sourceCard.size.x*.5f;
        const float hoverY=sourceCard.position.y+sourceCard.size.y*.5f;
        Frame(hoverX,hoverY);assert(Frame(hoverX,hoverY).action==-1);
        assert(state.gallery.selectedIndex==-1);
        assert(std::any_of(galleryCards.begin(),galleryCards.end(),[&](const GalleryCard& card)
            {return card.ball==ball&&card.size.x>sourceCard.size.x&&card.size.y>sourceCard.size.y;}));
        Frame();
        assert(ClickGalleryCard(ball).action==-1&&state.gallery.selectedIndex==1);
        assert(std::none_of(galleryCards.begin(),galleryCards.end(),
            [](const GalleryCard& card){return card.size.y>=360.0f;})); // 確認画面にhover拡大を重ねない。
        shop.money=shop.removePrice-1;
        assert(Press(ImGuiKey_Enter).action==-1&&state.gallery.open);
        shop.money=shop.removePrice;
        const auto* lastBall=shop.deck.back();
        shop.deck.pop_back();
        assert(static_cast<int>(shop.deck.size())==shop.minimumDeck);
        assert(Press(ImGuiKey_Enter).action==-1&&state.gallery.open);
        shop.deck.push_back(lastBall);
        assert(ClickRemoveConfirmation(false).action==-1&&state.gallery.selectedIndex==-1);
        const float scale=GalleryScale();
        assert(Click((gallery->Pos.x+gallery->Size.x-86*scale)/screenScale,
            (gallery->Pos.y+47*scale)/screenScale).action==-1&&!state.gallery.open);

        assert(Click(450,820).action==-1&&state.gallery.open);
        assert(ClickGalleryCard(ball).action==-1&&state.gallery.selectedIndex==1);
        const auto intent=ClickRemoveConfirmation(true);
        assert(intent.action==1&&intent.index==1&&state.gallery.open);
        assert(state.gallery.selectedIndex==-1&&state.gallery.selectedInstanceId==0);
        assert(shop.money==shop.removePrice&&static_cast<int>(shop.deck.size())==shop.minimumDeck+1);
        assert(Press(ImGuiKey_Escape).action==-1&&!state.gallery.open);
        shop.deck.pop_back();
        assert(Click(450,820).action==-1&&!state.gallery.open);
        shop.money=120;
    }

    void SceneFrame(Scene& scene,int key=0,WORD button=0,float x=-100,float y=-100,bool down=false)
    {
        galleryCards.clear();
        keyTrigger=key;
        buttonTrigger=button;
        auto& io=ImGui::GetIO();
        io.AddMousePosEvent(x,y);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left,down);
        StartFrame();
        scene.Update();
        scene.DrawUI();
        ImGui::Render();
        keyTrigger=0;
        buttonTrigger=0;
    }
    void ScenePress(Scene& scene,int key,ImGuiKey guiKey,WORD button=0)
    {
        auto& io=ImGui::GetIO();
        SceneFrame(scene);
        io.AddKeyEvent(guiKey,true);
        SceneFrame(scene,key,button);
        // 開くキーを押し続けても、新しく開いたモーダルを承認してはならない.
        SceneFrame(scene);
        io.AddKeyEvent(guiKey,false);
        SceneFrame(scene);
    }
    void ScenePopup(Scene& scene,const char* name,bool confirm)
    {
        SceneFrame(scene); SceneFrame(scene);
        auto* window=ImGui::FindWindowByName(name);
        assert(window&&window->Active);
        const float x=window->Pos.x+window->WindowPadding.x+(confirm?85:280);
        const float y=window->DC.CursorPosPrevLine.y+20;
        SceneFrame(scene,0,0,x,y);
        SceneFrame(scene,0,0,x,y,true);
        SceneFrame(scene,0,0,x,y);
        SceneFrame(scene); // 確定したUIの意図を正確に一度だけ適用する.
    }
    void ScenePopupKey(Scene& scene,const char* name,const char* label,bool gamepad=false)
    {
        SceneFrame(scene); SceneFrame(scene);
        auto* window=ImGui::FindWindowByName(name);
        assert(window&&window->Active);
        const auto target=window->GetID(label);
        if(gamepad) ScenePress(scene,0,ImGuiKey_GamepadDpadLeft);
        for(int attempt=0;GImGui->NavId!=target&&attempt<8;++attempt)
            ScenePress(scene,0,gamepad?ImGuiKey_GamepadDpadRight:ImGuiKey_Tab);
        assert(GImGui->NavId==target);
        ScenePress(scene,gamepad?0:VK_RETURN,
            gamepad?ImGuiKey_GamepadFaceDown:ImGuiKey_Enter,gamepad?XINPUT_A:0);
        SceneFrame(scene);
        assert(!window->Active);
    }
    void CheckSceneConfirmation(PlayerBallData* balls)
    {
        auto& io=ImGui::GetIO();
        io.DisplaySize={1672,941};
        io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_NavEnableGamepad;
        io.BackendFlags|=ImGuiBackendFlags_HasGamepad;
        shop.money=120; shop.deck.clear(); shop.relicOwned={false,false,false};
        for(int i=0;i<6;++i) { balls[i].upgradeLevel=0; balls[i].instanceId=i+1; shop.deck.push_back(&balls[i]); }
        rest.deck=shop.deck; rest.hp=28; rest.maxHp=45; rest.canHeal=true; rest.availableBenefit=true;
        applied.clear();
        ShopScene scene;
        SceneFrame(scene); SceneFrame(scene);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.empty());
        ScenePopupKey(scene,"購入の確認###lounge_purchase","戻る");
        assert(applied.empty());
        SceneFrame(scene,VK_DOWN);
        SceneFrame(scene,VK_RIGHT); SceneFrame(scene,VK_RIGHT);
        ScenePress(scene,VK_SPACE,ImGuiKey_Space);
        assert(applied.empty()&&ShopGallery()&&!RemoveConfirmation());
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.empty()&&RemoveConfirmation());
        ScenePress(scene,0,ImGuiKey_Escape);
        assert(applied.empty()&&ShopGallery()&&!RemoveConfirmation());
        ScenePress(scene,0,ImGuiKey_Escape);
        assert(applied.empty()&&!ShopGallery());

        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.empty()&&RemoveConfirmation());
        io.AddKeyEvent(ImGuiKey_Enter,true);
        SceneFrame(scene,VK_RETURN);
        // シーンが意図を適用する前に、確定したインスタンスを置き換える.
        PlayerBallData replacement=balls[2];
        replacement.instanceId=999;
        shop.deck[2]=&replacement;
        io.AddKeyEvent(ImGuiKey_Enter,false);
        SceneFrame(scene);
        assert(applied.empty()&&ShopGallery()&&!RemoveConfirmation());
        ScenePress(scene,0,ImGuiKey_Escape);
        assert(!ShopGallery());
        shop.deck[2]=&balls[2];

        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.empty()&&RemoveConfirmation());
        io.AddKeyEvent(ImGuiKey_Enter,true);
        SceneFrame(scene,VK_RETURN);
        // シーンが次の意図を適用する前に、そのインスタンスを移動する.
        std::swap(shop.deck[2],shop.deck[3]);
        io.AddKeyEvent(ImGuiKey_Enter,false);
        SceneFrame(scene);
        assert((applied==std::vector<std::pair<int,int>>{{1,3}}));
        assert(shop.money==105&&shop.deck.size()==5&&
            std::find(shop.deck.begin(),shop.deck.end(),&balls[2])==shop.deck.end());
        SceneFrame(scene); SceneFrame(scene);
        assert(applied.size()==1&&ShopGallery()&&!RemoveConfirmation());
        ScenePress(scene,0,ImGuiKey_Escape);
        assert(!ShopGallery());
        SceneFrame(scene,VK_UP);
        SceneFrame(scene,0,XINPUT_RIGHT);
        ScenePress(scene,0,ImGuiKey_GamepadFaceDown,XINPUT_A);
        assert(applied.size()==1);
        ScenePopupKey(scene,"購入の確認###lounge_purchase","購入する",true);
        assert((applied.back()==std::pair<int,int>{0,1})&&applied.size()==2);
        SceneFrame(scene,VK_DOWN); SceneFrame(scene,VK_DOWN);
        ScenePress(scene,VK_SPACE,ImGuiKey_Space);
        assert(applied.size()==2);
        ScenePopup(scene,"購入の確認###lounge_purchase",false);
        assert(applied.size()==2);

        rest.deck=shop.deck;
        RestSiteScene restScene;
        SceneFrame(restScene); SceneFrame(restScene);
        SceneFrame(restScene,VK_DOWN);
        SceneFrame(restScene,VK_RIGHT); SceneFrame(restScene,VK_RIGHT);
        ScenePress(restScene,VK_SPACE,ImGuiKey_Space);
        assert(applied.size()==2);
        ScenePress(restScene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.size()==2&&!restScene.HasUsedAction());
        ScenePress(restScene,VK_RETURN,ImGuiKey_Enter);
        assert((applied.back()==std::pair<int,int>{5,2})&&applied.size()==3&&restScene.HasUsedAction());
        SceneFrame(restScene); SceneFrame(restScene);
        assert(applied.size()==3);

        rest.hp=40;
        RestSiteScene healScene;
        SceneFrame(healScene); SceneFrame(healScene);
        ScenePress(healScene,0,ImGuiKey_GamepadFaceDown,XINPUT_A);
        assert((applied.back()==std::pair<int,int>{4,45})&&applied.size()==4&&healScene.HasUsedAction());
        const auto* healWindow=ImGui::FindWindowByName("休息の確認###lounge_heal");
        assert(!healWindow||!healWindow->Active);
        SceneFrame(healScene); SceneFrame(healScene);
        assert(applied.size()==4);
        ScenePress(healScene,VK_RETURN,ImGuiKey_Enter);
        assert((applied.back()==std::pair<int,int>{6,-1})&&applied.size()==5);

        ShopScene keyboardShop;
        SceneFrame(keyboardShop); SceneFrame(keyboardShop);
        SceneFrame(keyboardShop,VK_UP);
        ScenePress(keyboardShop,VK_RETURN,ImGuiKey_Enter);
        assert(applied.size()==5);
        ScenePress(keyboardShop,0,ImGuiKey_Escape);
        SceneFrame(keyboardShop,VK_DOWN);
        ScenePress(keyboardShop,VK_RETURN,ImGuiKey_Enter);
        assert(applied.size()==5);
        ScenePopupKey(keyboardShop,"購入の確認###lounge_purchase","購入する");
        assert((applied.back()==std::pair<int,int>{0,0})&&applied.size()==6);
    }

    void CheckShopStockWithScene(PlayerBallData* balls)
    {
        shop.money=120;
        shop.balls={nullptr,&balls[1],&balls[2]};
        shopBallCatalogIndices={-1,11,12};
        applied.clear();
        ShopScene scene;
        SceneFrame(scene); SceneFrame(scene);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        const char* purchasePopup="購入の確認###lounge_purchase";
        const auto* window=ImGui::FindWindowByName(purchasePopup);
        assert(window&&window->Active);
        const float x=window->Pos.x+window->WindowPadding.x+85;
        const float y=window->DC.CursorPosPrevLine.y+20;
        SceneFrame(scene,0,0,x,y);
        SceneFrame(scene,0,0,x,y,true);
        SceneFrame(scene,0,0,x,y);
        // 確定から次のUpdateまでの間に、別の購入者がそのカタログ商品を取得した.
        shop.balls[1]=&balls[3];
        shopBallCatalogIndices[1]=13;
        SceneFrame(scene);
        assert(applied.empty()&&shop.money==120&&shop.balls[1]==&balls[3]);

        replacementBall=&balls[4];
        replacementCatalogIndex=14;
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePopupKey(scene,purchasePopup,"購入する");
        assert((applied==std::vector<std::pair<int,int>>{{0,1}}));
        assert(shop.money==100&&shop.balls[0]==nullptr&&shop.balls[1]==&balls[4]&&shop.balls[2]==&balls[2]);

        ScenePress(scene,0,ImGuiKey_GamepadFaceDown,XINPUT_A);
        ScenePopupKey(scene,purchasePopup,"購入する",true);
        assert((applied==std::vector<std::pair<int,int>>{{0,1},{0,1}}));
        assert(shop.money==80&&shop.balls[1]==nullptr);

        SceneFrame(scene,VK_LEFT);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePopupKey(scene,purchasePopup,"購入する");
        assert((applied.back()==std::pair<int,int>{0,2})&&applied.size()==3);
        assert(shop.money==60&&shop.balls==std::vector<const PlayerBallData*>(3,nullptr));
        ScenePress(scene,0,ImGuiKey_GamepadFaceDown,XINPUT_A);
        assert(applied.size()==3&&(!window||!window->Active));
    }

    void CheckDeckSorting()
    {
        using namespace DeckGalleryPresentation;
        auto& io=ImGui::GetIO();
        const auto oldSize=io.DisplaySize;
        io.DisplaySize={1280,720};
        std::array<PlayerBallData,5> balls;
        const char* ids[]={"player_bounce","player_heavy","player_standard","player_heavy","player_anchor"};
        const BallCategory categories[]={BallCategory::Bounce,BallCategory::Heavy,BallCategory::Standard,
            BallCategory::Heavy,BallCategory::Anchor};
        const int levels[]={0,1,2,1,2},attacks[]={4,2,8,2,1};
        for(int i=0;i<5;++i)
        {
            balls[i].definitionId=ids[i];balls[i].category=categories[i];
            balls[i].upgradeLevel=levels[i];balls[i].status.attack=attacks[i];balls[i].instanceId=501+i;
        }
        const std::vector<Entry> entries{{&balls[0]}, {}, {&balls[1]}, {&balls[2]}, {&balls[3]}, {&balls[4]}};
        DeckGalleryPresentation::State gallery{true};
        Mode mode=Mode::Inspect;
        const auto frame=[&](ImVec2 mouse=ImVec2(-100,-100),bool down=false)
        {
            galleryCards.clear();
            io.AddMousePosEvent(mouse.x,mouse.y);io.AddMouseButtonEvent(ImGuiMouseButton_Left,down);
            StartFrame();
            const auto intent=mode==Mode::SelectMaterials
                ?DrawSelection("sort_deck_test",entries,gallery,{"素材の球を選ぶ","",2})
                :Draw("sort_deck_test",mode,entries,gallery);
            ImGui::Render();return intent;
        };
        const auto click=[&](ImVec2 point)
        {frame(point);frame(point,true);return frame(point);};
        const auto press=[&](ImGuiKey key)
        {
            frame();io.AddKeyEvent(key,true);const auto result=frame();
            io.AddKeyEvent(key,false);frame();return result;
        };
        const auto expect=[&](std::initializer_list<int> indices)
        {
            frame();assert(galleryCards.size()>=indices.size());
            int slot=0;for(int index:indices) assert(galleryCards[slot++].ball==entries[index].ball);
        };
        const auto chooseSort=[&](int index)
        {
            const auto* viewport=ImGui::GetMainViewport();
            const float scale=(std::min)({viewport->WorkSize.x/1440,viewport->WorkSize.y/900,1.4f});
            click({viewport->WorkPos.x+viewport->WorkSize.x-(35+480)*scale+(72+index*102+48)*scale,
                viewport->WorkPos.y+80*scale});
            assert(gallery.sortOrder==static_cast<SortOrder>(index));
        };
        frame();frame();
        expect({0,2,3,4,5});
        chooseSort(1);expect({3,2,4,0,5}); // 同種・同じ値の球は元の順を維持する。
        chooseSort(2);expect({3,5,2,4,0});
        chooseSort(3);expect({3,0,2,4,5});
        const auto sortedCard=galleryCards.front();
        click({sortedCard.position.x+sortedCard.size.x*.5f,sortedCard.position.y+sortedCard.size.y*.5f});
        assert(gallery.selectedIndex==3&&gallery.selectedInstanceId==503);
        chooseSort(0);expect({0,2,3,4,5});
        press(ImGuiKey_Q);assert(gallery.sortOrder==SortOrder::Category);
        press(ImGuiKey_GamepadFaceLeft);assert(gallery.sortOrder==SortOrder::Upgrade);

        gallery.sortOrder=SortOrder::Attack;gallery.focusedIndex=3;
        press(ImGuiKey_RightArrow);assert(gallery.focusedIndex==0);
        press(ImGuiKey_Enter);assert(gallery.selectedIndex==0&&gallery.selectedInstanceId==501);
        chooseSort(1);assert(gallery.selectedIndex==0&&gallery.selectedInstanceId==501);

        // 並び替えた強化・削除・素材選択も、画面上のslotではなく元のindexを返す。
        for(const auto action:{Mode::Upgrade,Mode::Remove,Mode::SelectMaterials})
        {
            const int originalIndex=action==Mode::Upgrade?0:3;
            gallery={true};gallery.sortOrder=SortOrder::Attack;gallery.focusedIndex=originalIndex;mode=action;
            frame();frame();
            const auto selected=press(ImGuiKey_Enter);
            if(action==Mode::SelectMaterials) assert(selected.toggledIndex==3);
            else
            {
                assert(gallery.selectedIndex==originalIndex&&gallery.selectedInstanceId==
                    entries[originalIndex].ball->instanceId);
                const auto confirmed=press(ImGuiKey_Enter);
                assert(confirmed.confirmedIndex==originalIndex&&confirmed.closed);
            }
        }
        for(int i=0;i<5;++i) assert(balls[i].instanceId==501+i&&balls[i].definitionId==ids[i]&&
            balls[i].upgradeLevel==levels[i]&&balls[i].status.attack==attacks[i]);
        assert(entries[0].ball==&balls[0]&&entries[2].ball==&balls[1]&&entries[4].ball==&balls[3]);
        io.DisplaySize=oldSize;
    }

    void CheckDefaultRemovalCloses(const PlayerBallData& ball)
    {
        DeckGalleryPresentation::State gallery{true};
        assert(!gallery.keepOpenAfterRemove&&!gallery.showCardHoverPreview);
        const std::vector<DeckGalleryPresentation::Entry> entries{{&ball,true,-1}};
        const auto frame=[&]()
        {
            auto& io=ImGui::GetIO();
            io.AddMousePosEvent(-100,-100);io.AddMouseButtonEvent(ImGuiMouseButton_Left,false);
            StartFrame();
            const auto intent=DeckGalleryPresentation::Draw("default_event_remove_gallery",
                DeckGalleryPresentation::Mode::Remove,entries,gallery);
            ImGui::Render();return intent;
        };
        frame();frame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter,true);frame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter,false);frame();
        assert(gallery.open&&gallery.selectedIndex==0);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter,true);
        const auto confirmed=frame();
        assert(confirmed.closed&&confirmed.confirmedIndex==0&&!gallery.open);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter,false);frame();
    }

    void CheckContinuousShopRemoval()
    {
        const auto oldShop=shop;
        std::array<PlayerBallData,8> balls;
        shop.deck.clear();shop.money=60;shop.minimumDeck=5;applied.clear();
        for(int i=0;i<static_cast<int>(balls.size());++i)
        {
            balls[i].definitionId="player_standard";balls[i].instanceId=100+i;
            shop.deck.push_back(&balls[i]);
        }
        ShopScene scene;
        SceneFrame(scene);SceneFrame(scene);
        SceneFrame(scene,VK_DOWN);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(ShopGallery()&&!RemoveConfirmation());
        const auto clickCard=[&](const PlayerBallData* ball)
        {
            SceneFrame(scene);SceneFrame(scene);
            const auto card=std::find_if(galleryCards.begin(),galleryCards.end(),
                [ball](const GalleryCard& entry){return entry.ball==ball;});
            assert(card!=galleryCards.end());
            const float x=card->position.x+card->size.x*.5f,y=card->position.y+card->size.y*.5f;
            SceneFrame(scene,0,0,x,y);SceneFrame(scene,0,0,x,y,true);SceneFrame(scene,0,0,x,y);
        };
        clickCard(&balls.back());
        assert(RemoveConfirmation());
        auto& io=ImGui::GetIO();
        io.AddKeyEvent(ImGuiKey_Enter,true);SceneFrame(scene,VK_RETURN);
        assert(applied.empty());
        SceneFrame(scene);SceneFrame(scene);SceneFrame(scene);
        assert((applied==std::vector<std::pair<int,int>>{{1,7}}));
        assert(shop.deck.size()==7&&shop.money==45&&ShopGallery()&&!RemoveConfirmation());
        io.AddKeyEvent(ImGuiKey_Enter,false);SceneFrame(scene);SceneFrame(scene);

        // 最後の球を削除した後は、隣の残った球へフォーカスだけ移す。
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(RemoveConfirmation()&&galleryCards.back().ball==&balls[6]);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.size()==2&&shop.deck.size()==6&&shop.money==30&&ShopGallery());
        ScenePress(scene,0,ImGuiKey_GamepadFaceDown,XINPUT_A);
        assert(RemoveConfirmation()&&galleryCards.back().ball==&balls[5]);
        ScenePress(scene,0,ImGuiKey_GamepadFaceDown,XINPUT_A);
        assert(applied.size()==3&&shop.deck.size()==5&&shop.money==15&&ShopGallery());
        SceneFrame(scene);SceneFrame(scene);assert(applied.size()==3);

        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.size()==3&&RemoveConfirmation()); // 最低枚数では確定できない。
        ScenePress(scene,0,ImGuiKey_Escape);assert(ShopGallery()&&!RemoveConfirmation());
        ScenePress(scene,0,ImGuiKey_Escape);assert(!ShopGallery());

        // 確認した後、適用直前に金不足になっても消費・連続再試行をしない。
        shop.deck.push_back(&balls.back());shop.money=15;
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);assert(RemoveConfirmation());
        io.AddKeyEvent(ImGuiKey_Enter,true);SceneFrame(scene,VK_RETURN);
        shop.money=14;
        io.AddKeyEvent(ImGuiKey_Enter,false);SceneFrame(scene);
        SceneFrame(scene);SceneFrame(scene);
        assert(applied.size()==3&&shop.deck.size()==6&&shop.money==14&&ShopGallery()&&!RemoveConfirmation());
        shop.money=15;
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.size()==4&&shop.deck.size()==5&&shop.money==0&&ShopGallery());
        ScenePress(scene,0,ImGuiKey_Escape);assert(!ShopGallery());
        shop=oldShop;
    }
}
/// <summary>
/// ショップの販売制約、詳細表示、休憩所の選択制限と拡大表示時の入力を検証する。
/// </summary>
int main()
{
    _CrtSetReportMode(_CRT_ASSERT,_CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
    ImGui::CreateContext(); auto& io=ImGui::GetIO();
    io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;
    io.IniFilename=nullptr; io.DisplaySize={1672,941}; io.DeltaTime=1.0f/60;
    const auto fontPath=std::filesystem::u8path(__FILE__).parent_path().parent_path()/
        "assets/fonts/BIZUDPGothic-Regular.ttf";
    assert(std::filesystem::is_regular_file(fontPath));
    const auto fontPathUtf8=fontPath.u8string();
    io.FontDefault=io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(fontPathUtf8.c_str()),18,
        nullptr,io.Fonts->GetGlyphRangesJapanese());
    assert(io.FontDefault);
    unsigned char* pixels; int w,h; io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    PlayerBallData balls[6];
    for(int i=0;i<6;++i)
    {
        balls[i].definitionId="player_standard";
        balls[i].instanceId=i+1;
    }
    shop.money=120; shop.minimumDeck=5; shop.balls={&balls[0],&balls[1],&balls[2]};
    shopBallCatalogIndices={10,11,12};
    for(auto& b:balls) shop.deck.push_back(&b);
    shop.relics={&RelicCatalog[0],&RelicCatalog[1],&RelicCatalog[2]}; shop.relicOwned={false,false,false};
    CheckRelicSymbolGeometry();
    // 商品は共通カードで表示する。旧プレート用の非表示説明文の幅は検査しない。
    CheckShopCardOffers();
    CheckRestModalFontBounds();
    CheckRestHealingDisplay();
    CheckShopAffordabilityDisplay();
    CheckShopCardHover();
    CheckShopStockWithMouse(balls);
    useLegacyShopPresentation=true;
    Frame(); Frame();
    auto intent=Click(370,350); assert(state.modalOpen&&intent.action==-1);
    intent=Popup("購入の確認###lounge_purchase",false); assert(intent.action==-1&&!state.modalOpen);
    Click(370,350); intent=Popup("購入の確認###lounge_purchase",true); assert(intent.action==0&&intent.index==0);
    useLegacyShopPresentation=false;
    // 購入後も、別の在庫枠を選択できる.
    shop.money-=shop.ballPrice;
    Click(830,350); intent=Popup("購入の確認###lounge_purchase",true); assert(intent.action==0&&intent.index==1);
    Click(1300,620); intent=Popup("購入の確認###lounge_purchase",true); assert(intent.action==2&&intent.index==2);
    shop.relicOwned[2]=true; intent=Click(1300,620); assert(intent.action==-1&&!state.modalOpen);
    shop.money=0; Click(370,350); intent=Popup("購入の確認###lounge_purchase",true); assert(intent.action==-1&&state.modalOpen);
    Popup("購入の確認###lounge_purchase",false);
    CheckShopRemovalWithMouse();
    intent=Click(835,820); assert(intent.action==-1&&state.gallery.open);
    Press(ImGuiKey_Enter); assert(state.gallery.open&&state.gallery.selectedIndex==0);
    Press(ImGuiKey_Escape); assert(state.gallery.open&&state.gallery.selectedIndex==-1);
    Press(ImGuiKey_Escape); assert(!state.gallery.open);
    intent=Click(1350,820); assert(intent.action==3);
    Click(370,350,1); assert(state.modalOpen);
    Frame(); Frame();
    auto* detail=ImGui::FindWindowByName("ボール詳細###lounge_details"); assert(detail&&detail->Active);
    float x=detail->Pos.x+detail->WindowPadding.x+80, y=detail->DC.CursorPosPrevLine.y+20;
    Frame(x,y); Frame(x,y,true); Frame(x,y); assert(!state.modalOpen);
    atRest=true; state={}; rest.hp=28; rest.maxHp=45; rest.canHeal=true; rest.availableBenefit=true;
    rest.healAmount=12; rest.healPercent=25; rest.deck=shop.deck;
    Frame(); Frame();
    intent=Click(1400,860); assert(intent.action==-1); // 取得可能な休憩ボーナスは捨てられない.
    intent=Click(500,685); assert(intent.action==0&&!state.modalOpen);
    rest.used=true;
    intent=Click(500,685); assert(intent.action==-1&&!state.modalOpen);
    intent=Click(1130,685); assert(intent.action==-1&&!state.modalOpen);
    intent=Click(1400,860); assert(intent.action==2);
    rest.used=false; rest.hp=45; rest.canHeal=false;
    intent=Click(500,685); assert(intent.action==-1&&!state.modalOpen);
    intent=Click(1130,685); assert(intent.action==-1&&state.gallery.open);
    intent=Press(ImGuiKey_Enter); assert(intent.action==-1&&state.gallery.selectedIndex==0);
    intent=Press(ImGuiKey_Enter); assert(intent.action==1&&intent.index==0&&!state.gallery.open);
    rest.availableBenefit=false; for(auto& b:balls) b.upgradeLevel=PlayerBallData::MaxUpgradeLevel;
    intent=Click(1130,685); assert(intent.action==-1&&!state.modalOpen);
    intent=Click(1400,860); assert(intent.action==2);
    rest.bossPreparation=true; rest.hp=28; rest.canHeal=true; rest.availableBenefit=true;
    Click(500,685); intent=Popup("休息の確認###lounge_heal",false); assert(intent.action==-1&&!state.modalOpen);
    Click(500,685); intent=Popup("休息の確認###lounge_heal",true); assert(intent.action==0);
    rest.bossPreparation=false;
    atRest=false; io.DisplaySize={1003.2f,564.6f}; screenScale=.6f; Frame(); Frame();
    Click(370,350); intent=Popup("購入の確認###lounge_purchase",true); assert(intent.action==0);
    CheckSceneConfirmation(balls);
    CheckShopStockWithScene(balls);
    CheckDefaultRemovalCloses(balls[0]);
    CheckContinuousShopRemoval();
    CheckDeckSorting();
    ImGui::DestroyContext();
    std::cout<<"PASS: shop stock, purchase/removal, shared deck details and upgrades, rest healing and keyboard/gamepad input\n";
}
