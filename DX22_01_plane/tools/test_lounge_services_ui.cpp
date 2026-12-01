// Links the production UI and ImGui. Only GPU textures / ball detail artwork
// are boundary stubs; clicks, popups, models, and returned intents are real.
#include "../LoungeServicePresentation.h"
#include "../PlayerBallData.h"
#include "../GameTypes.h"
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
#include <cassert>
#include <crtdbg.h>
#include <iostream>
#include <utility>

namespace
{
    struct GalleryCard
    {
        const PlayerBallData* ball;
        ImVec2 position;
        ImVec2 size;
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
    void DrawBallCardArtwork(const PlayerBallData& ball,int,const ImVec2& position,const ImVec2& size,bool)
    {
        galleryCards.push_back({&ball,position,size});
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
/// <summary>
/// マウス入力を適用した休憩所またはショップの画面を一フレーム描画し、操作結果を返す。
/// </summary>
Intent Frame(float x=-100,float y=-100,bool down=false,int button=0)
{
    galleryCards.clear();
    auto& io=ImGui::GetIO();
    io.AddMousePosEvent(x,y); io.AddMouseButtonEvent(button,down);
    ImGui::NewFrame();
    const auto intent=atRest?DrawRest(rest,state):useLegacyShopPresentation?DrawShop(shop,state):
        DrawShop(shop,state,shopBallCatalogIndices,pendingCatalogIndex);
    ImGui::Render(); return intent;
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

        // A replacement between pointer down/up must never open the new item's popup.
        Frame(370,350); Frame(370,350,true);
        shop.balls[0]=&balls[3];
        shopBallCatalogIndices[0]=13;
        assert(Frame(370,350).action==-1&&!state.modalOpen);

        // A replacement during confirmation must require a new choice.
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
        assert(ClickGalleryCard(ball).action==-1&&state.gallery.selectedIndex==1);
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
        assert(intent.action==1&&intent.index==1&&!state.gallery.open);
        assert(shop.money==shop.removePrice&&static_cast<int>(shop.deck.size())==shop.minimumDeck+1);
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
        ImGui::NewFrame();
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
        // Holding the opening key must never accept the newly opened modal.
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
        SceneFrame(scene); // apply the confirmed UI intent exactly once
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
        // Replace the confirmed instance before the scene applies the intent.
        PlayerBallData replacement=balls[2];
        replacement.instanceId=999;
        shop.deck[2]=&replacement;
        io.AddKeyEvent(ImGuiKey_Enter,false);
        SceneFrame(scene);
        assert(applied.empty()&&!ShopGallery());
        shop.deck[2]=&balls[2];

        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        ScenePress(scene,VK_RETURN,ImGuiKey_Enter);
        assert(applied.empty()&&RemoveConfirmation());
        io.AddKeyEvent(ImGuiKey_Enter,true);
        SceneFrame(scene,VK_RETURN);
        // Move that instance before the scene applies the next intent.
        std::swap(shop.deck[2],shop.deck[3]);
        io.AddKeyEvent(ImGuiKey_Enter,false);
        SceneFrame(scene);
        assert((applied==std::vector<std::pair<int,int>>{{1,3}}));
        assert(shop.money==105&&shop.deck.size()==5&&
            std::find(shop.deck.begin(),shop.deck.end(),&balls[2])==shop.deck.end());
        SceneFrame(scene); SceneFrame(scene);
        assert(applied.size()==1);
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
        // Between confirmation and the next Update, another buyer took that catalog item.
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
    io.IniFilename=nullptr; io.DisplaySize={1672,941}; io.DeltaTime=1.0f/60;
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
    CheckShopStockWithMouse(balls);
    useLegacyShopPresentation=true;
    Frame(); Frame();
    auto intent=Click(370,350); assert(state.modalOpen&&intent.action==-1);
    intent=Popup("購入の確認###lounge_purchase",false); assert(intent.action==-1&&!state.modalOpen);
    Click(370,350); intent=Popup("購入の確認###lounge_purchase",true); assert(intent.action==0&&intent.index==0);
    useLegacyShopPresentation=false;
    // A purchase does not prevent choosing another stocked slot.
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
    intent=Click(1400,860); assert(intent.action==-1); // cannot discard available rest bonus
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
    ImGui::DestroyContext();
    std::cout<<"PASS: shop stock, purchase/removal, shared deck details and upgrades, rest healing and keyboard/gamepad input\n";
}
