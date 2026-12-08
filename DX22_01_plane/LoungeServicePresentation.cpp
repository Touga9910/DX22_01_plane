#include "LoungeServicePresentation.h"
#include "IllustratedUi.h"
#include "GoldUi.h"
#include "BallCardPresentation.h"
#include "PlayerBallData.h"
#include "PlayerBallText.h"
#include "GameTypes.h"
#include "RelicSymbolPresentation.h"
#include <algorithm>
#include <string>
#include <utility>
#pragma execution_character_set("utf-8")

namespace
{
    using namespace IllustratedUi;
    constexpr const char* Purchase = "購入の確認###lounge_purchase";
    constexpr const char* Details = "ボール詳細###lounge_details";
    constexpr const char* Heal = "休息の確認###lounge_heal";
    constexpr ImU32 Paper = IM_COL32(235, 222, 187, 255);
    constexpr ImU32 Brown = IM_COL32(61, 39, 25, 255);
    constexpr ImU32 Insufficient = IM_COL32(100, 24, 20, 255);

    /// <summary>
    /// ラウンジの背景、見出し、説明、所持金を表示する。
    /// </summary>
    void Background(const Canvas& ui, const char* title, const char* subtitle, int money)
    {
        ui.Art("assets/UI/Lounge/services_background.png", 0, 0, 1672, 941, IM_COL32_WHITE, false);
        ui.Text(title, 420, 90, 832, 70, 48);
        if (subtitle) ui.Text(subtitle, 320, 164, 1032, 38, 24);
        ui.Text("所持金", 1285, 104, 114, 38, 26, Gold);
        GoldUi::Draw(ImGui::GetWindowDrawList(), ui.At(1400, 102), money, 38*ui.scale, 30*ui.scale);
    }
    /// <summary>
    /// 影と枠を付けたラウンジのパネルを指定位置に描く。
    /// </summary>
    void Plate(const Canvas& ui, float x, float y, float w, float h, bool gray=false)
    {
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(ui.At(x+4,y+6),ui.At(x+w+4,y+h+6),IM_COL32(0,0,0,75),12*ui.scale);
        draw->AddRectFilled(ui.At(x,y),ui.At(x+w,y+h),gray?IM_COL32(155,153,143,255):Paper,12*ui.scale);
        draw->AddRect(ui.At(x,y),ui.At(x+w,y+h),gray?IM_COL32(102,101,94,255):IM_COL32(161,134,82,255),12*ui.scale,0,2*ui.scale);
    }

    void SoldOut(const Canvas& ui, float x)
    {
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(ui.At(x+61,324),ui.At(x+383,412),IM_COL32(0,0,0,100),7*ui.scale);
        draw->AddRectFilled(ui.At(x+58,320),ui.At(x+380,408),IM_COL32(112,36,33,255),7*ui.scale);
        draw->AddRect(ui.At(x+58,320),ui.At(x+380,408),Gold,7*ui.scale,0,2*ui.scale);
        ui.Text("SOLD OUT",x+67,326,304,76,44);
    }

    int CatalogIndex(const std::vector<int>& indices, int slot)
    {
        if (slot < 0) return -1;
        if (indices.empty()) return slot;
        return slot < static_cast<int>(indices.size()) ? indices[slot] : -1;
    }
    /// <summary>
    /// ラウンジのボタンを状態に合わせて描き、有効なクリックを返す。
    /// </summary>
    bool Button(const Canvas& ui,const char* id,const char* text,float x,float y,float w,float h,bool enabled=true,bool selected=false)
    {
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(ui.At(x,y),ui.At(x+w,y+h),Brown,8*ui.scale);
        draw->AddRect(ui.At(x,y),ui.At(x+w,y+h),Gold,8*ui.scale,0,1.5f*ui.scale);
        const bool clicked=ui.Hit(id,x,y,w,h);
        ui.Highlight(x,y,w,h,enabled&&selected,enabled&&ImGui::IsItemHovered(),enabled);
        ui.Text(text,x+8,y+6,w-16,h-12,26,enabled?Cream:IM_COL32(150,145,130,255));
        return enabled&&clicked;
    }
    /// <summary>
    /// ラウンジのモーダルに共通の配色とスタイルを設定する。
    /// </summary>
    void ModalStyle()
    {
        ImGui::PushStyleColor(ImGuiCol_PopupBg,ImVec4(.08f,.14f,.115f,1));
        ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(.65f,.52f,.31f,1));
        ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.25f,.16f,.10f,1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(.40f,.28f,.15f,1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(.50f,.35f,.20f,1));
        ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(1,.94f,.78f,1));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(20,18));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,10);
    }
    /// <summary>
    /// モーダルをビューポート内に収め、表示時に中央に配置する。
    /// </summary>
    void ModalSize(float width,float height)
    {
        const auto* vp=ImGui::GetMainViewport();
        ImGui::SetNextWindowSize(ImVec2((std::min)(width,vp->WorkSize.x-32),(std::min)(height,vp->WorkSize.y-32)),ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+vp->WorkSize.y*.5f),ImGuiCond_Appearing,ImVec2(.5f,.5f));
    }
    void OpenKeyboardPopup(const char* id)
    {
        ImGui::OpenPopup(id);
        ImGui::SetNavCursorVisible(true);
    }
    /// <summary>
    /// モーダルのボタンを状態に応じて描き、有効なクリックを返す。
    /// </summary>
    bool ModalButton(const char* label,bool enabled=true)
    {
        ImGui::BeginDisabled(!enabled);
        const bool clicked=ImGui::Button(label,ImVec2(180,40));
        ImGui::EndDisabled();
        return enabled&&clicked;
    }
    /// <summary>
    /// 指定されたボールの詳細をモーダルで表示する。
    /// </summary>
    void DetailModal(const PlayerBallData* ball)
    {
        ModalSize(780,470);
        if(ImGui::BeginPopupModal(Details,nullptr,ImGuiWindowFlags_NoSavedSettings))
        {
            if(ball)
            {
                BallCardPresentation::DrawBallDetailPopup(*ball,ball->status.attack);
                // 共通の描画処理が設定したカーソル位置に項目を登録する。
                ImGui::Dummy(ImVec2(1,1));
            }
            else ImGui::TextUnformatted("この商品は現在販売されていません。");
            if(ModalButton("閉じる")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    /// <summary>
    /// 現在の選択が利用できる場合は維持し、条件を満たす項目を先頭から探す。
    /// </summary>
    template<class Predicate>
    int FirstEligible(const std::vector<const PlayerBallData*>& deck,int current,Predicate allowed)
    {
        if(current>=0&&current<static_cast<int>(deck.size())&&deck[current]&&allowed(*deck[current])) return current;
        for(int i=0;i<static_cast<int>(deck.size());++i) if(deck[i]&&allowed(*deck[i])) return i;
        return -1;
    }
    DeckGalleryPresentation::Intent DrawServiceDeck(
        const char* id, const std::vector<const PlayerBallData*>& deck,
        DeckGalleryPresentation::Mode mode, DeckGalleryPresentation::State& state,
        bool available = true, int price = -1, int money = -1)
    {
        using namespace DeckGalleryPresentation;
        std::vector<Entry> entries;
        entries.reserve(deck.size());
        for (const auto* ball : deck)
        {
            const bool eligible = available && ball != nullptr &&
                (mode != Mode::Upgrade || ball->CanUpgrade());
            entries.push_back({ball, eligible, price});
        }
        return DeckGalleryPresentation::Draw(id, mode, entries, state, money);
    }
    /// <summary>
    /// モーダルの開閉状態を保存し、適用したスタイルを戻す。
    /// </summary>
    void FinishModals(LoungeServiceUi::State& state)
    {
        state.modalOpen=ImGui::IsPopupOpen(Purchase)||ImGui::IsPopupOpen(Details)||ImGui::IsPopupOpen(Heal);
        ImGui::PopStyleVar(2); ImGui::PopStyleColor(6);
    }
}

/// <summary>
/// ショップでボールやレリックの購入、ボールの削除を選ぶ画面を描き、操作内容を返す。
/// </summary>
LoungeServiceUi::Intent LoungeServiceUi::DrawShop(const ShopModel& m,State& state)
{
    int pendingBallCatalogIndex = -1;
    return DrawShop(m, state, {}, pendingBallCatalogIndex);
}

LoungeServiceUi::Intent LoungeServiceUi::DrawShop(const ShopModel& m, State& state,
    const std::vector<int>& ballCatalogIndices, int& pendingBallCatalogIndex)
{
    using DeckGalleryPresentation::Mode;
    const bool canRemove = m.money >= m.removePrice && static_cast<int>(m.deck.size()) > m.minimumDeck;
    if (state.gallery.open)
    {
        const bool removing = state.galleryMode == Mode::Remove;
        const auto gallery = DrawServiceDeck("shop_deck_gallery", m.deck, state.galleryMode,
            state.gallery, !removing || canRemove, removing ? m.removePrice : -1,
            removing ? m.money : -1);
        return removing && canRemove && gallery.confirmedIndex >= 0
            ? Intent{1, gallery.confirmedIndex} : Intent{};
    }

    const auto openDeck = [&](Mode mode, int focusedIndex = -1)
    {
        state.galleryMode = mode;
        state.gallery = {true};
        state.gallery.keepOpenAfterRemove = mode == Mode::Remove;
        state.gallery.showCardHoverPreview = true;
        state.gallery.focusedIndex = focusedIndex;
    };
    Canvas ui("lounge_shop",1672,941,IM_COL32(20,24,22,255));
    Intent intent;
    Background(ui,"ショップ","所持金の範囲で、自由に購入できます。",m.money);
    const int requestedAction=std::exchange(state.requestedAction,-1);
    const int requestedIndex=std::exchange(state.requestedIndex,-1);
    if(!state.modalOpen)
    {
        const bool validBall=requestedAction==0&&requestedIndex>=0&&requestedIndex<static_cast<int>(m.balls.size())&&m.balls[requestedIndex];
        const bool validRelic=requestedAction==2&&requestedIndex>=0&&requestedIndex<static_cast<int>(m.relics.size())&&m.relics[requestedIndex];
        if(validBall||validRelic)
        {
            state.pendingAction=requestedAction;
            state.pendingIndex=requestedIndex;
            pendingBallCatalogIndex = validBall ? CatalogIndex(ballCatalogIndices, requestedIndex) : -1;
            OpenKeyboardPopup(Purchase);
        }
        else if(requestedAction==1&&canRemove)
        {
            openDeck(Mode::Remove, requestedIndex);
        }
        else if(requestedAction==ShopInspectDeck&&!m.deck.empty()) openDeck(Mode::Inspect);
    }
    // 画面を開いた際のEnter/Space/A入力が、直前にフォーカスされていたカードを作動させる場合がある。
    // その入力によって、要求された確認が別の確認に置き換わることを防ぐ。
    ImGui::BeginDisabled(requestedAction>=0);
    ui.Text("ボール購入",138,213,400,42,30,Cream,false);
    ui.Text("レリック購入",138,482,400,42,30,Cream,false);
    for(int i=0;i<3;++i)
    {
        const float x=146+i*468.0f;
        const bool stockedSlot = i < static_cast<int>(m.balls.size());
        const auto* ball = stockedSlot ? m.balls[i] : nullptr;
        const bool ballAffordable = m.money >= m.ballPrice;
        Plate(ui,x,265,440,200,!ball || !ballAffordable);
        if(ball)
        {
            const ImVec2 cardPosition = ui.At(x+12,265);
            const ImVec2 cardSize = ui.Size(150,200);
            const bool selected = m.selectedAction==0&&m.selectedBall==i;
            const float readableScale = (std::max)(0.78f,cardSize.x/252.0f);
            ImGui::PushFont(nullptr,14*ui.scale/readableScale);
            BallCardPresentation::DrawBallCardArtwork(*ball,ball->status.attack,
                cardPosition,cardSize,selected);
            ImGui::PopFont();
            ui.Text("価格",x+174,282,242,30,23,Brown);
            GoldUi::Draw(ImGui::GetWindowDrawList(),ui.At(x+243,317),m.ballPrice,38*ui.scale,30*ui.scale,
                ballAffordable ? Brown : Insufficient, !ballAffordable);
            if(ballAffordable) ui.Text("カードに重ねて拡大",x+168,432,260,24,19,Brown);
            else ui.Text("所持金不足",x+162,429,260,27,22,Insufficient);
            const int catalogIndex = CatalogIndex(ballCatalogIndices, i);
            ImGui::PushID(i);
            ImGui::PushID(catalogIndex);
            const bool clicked=ui.Hit("ball_offer",x,265,440,200);
            const bool hovered=ImGui::IsItemHovered();
            ui.Highlight(x,265,440,200,selected,hovered);
            ImGui::PopID();
            ImGui::PopID();
            if(hovered&&ImGui::IsMouseClicked(ImGuiMouseButton_Right))
            { state.detailIndex=catalogIndex; ImGui::OpenPopup(Details); }
            else if(clicked)
            {
                state.pendingAction=0;
                state.pendingIndex=i;
                pendingBallCatalogIndex=catalogIndex;
                ImGui::OpenPopup(Purchase);
            }
            if(hovered&&!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)&&ImGui::IsMouseHoveringRect(cardPosition,
                ImVec2(cardPosition.x+cardSize.x,cardPosition.y+cardSize.y)))
                IllustratedUi::DrawBallCardHoverPreview(*ball,ball->status.attack,cardPosition,cardSize);
        }
        else if(stockedSlot) SoldOut(ui,x);
        else ui.Text("入荷なし",x+30,318,380,50,28,Brown);
        const auto* relic=i<static_cast<int>(m.relics.size())?m.relics[i]:nullptr;
        const bool owned=i<static_cast<int>(m.relicOwned.size())&&m.relicOwned[i];
        const bool relicAffordable = !relic || m.money >= relic->price;
        Plate(ui,x,535,440,200,owned || !relicAffordable);
        if(relic)
        {
            RelicSymbolPresentation::Draw(ImGui::GetWindowDrawList(),relic->type,
                ui.At(x+20,551),ui.Size(138,167),owned);
            ui.Text(relic->name,x+165,548,255,64,27,Brown);
            GoldUi::Draw(ImGui::GetWindowDrawList(),ui.At(x+257,657),relic->price,38*ui.scale,30*ui.scale,
                !owned && !relicAffordable ? Insufficient : Brown, owned || !relicAffordable);
            if(owned) ui.Text("所持済み",x+165,611,255,36,23,Brown);
            else if (!relicAffordable) ui.Text("所持金不足",x+165,617,255,30,22,Insufficient);
        }
        else ui.Text("入荷なし",x+30,588,380,50,28,Brown);
        ImGui::PushID(10+i);
        const bool relicClicked=ui.Hit("relic_offer",x,535,440,200);
        const bool relicHovered=ImGui::IsItemHovered();
        if(!owned) ui.Highlight(x,535,440,200,m.selectedAction==2&&m.selectedRelic==i,relicHovered,relic!=nullptr);
        if(relicHovered&&relic) ImGui::SetTooltip("%s\n%s",relic->name,relic->description);
        ImGui::PopID();
        if(relicClicked&&relic&&!owned)
        {
            state.pendingAction=2;
            state.pendingIndex=i;
            pendingBallCatalogIndex=-1;
            ImGui::OpenPopup(Purchase);
        }
    }
    ui.Art("assets/UI/Lounge/service_remove.png",110,765,165,115);
    if(Button(ui,"remove_ball","",292,790,320,60,canRemove,m.selectedAction==1))
        openDeck(Mode::Remove);
    ui.Text("ボール削除",300,800,195,38,26);
    GoldUi::Draw(ImGui::GetWindowDrawList(),ui.At(500,803),m.removePrice,32*ui.scale,26*ui.scale);
    if(ImGui::IsItemHovered()&&!canRemove) ImGui::SetTooltip("所持金が不足しているか、デッキが最低枚数です（最低%d個）。",m.minimumDeck);
    if(Button(ui,"inspect_deck","デッキ詳細",704,790,265,60,!m.deck.empty(),m.selectedAction==ShopInspectDeck))
        openDeck(Mode::Inspect);
    ui.Text(m.message.empty()?"購入後も、続けて別の商品を選べます。":m.message.c_str(),480,858,712,38,23);
    if(Button(ui,"leave_shop","マップへ戻る",1190,790,330,60,true,m.selectedAction==3)) intent.action=3;
    ui.Text("上下：行動 / 左右：商品 / Enter/Space/A・クリック：確認 / 右クリック：球詳細",350,750,972,30,22);
    ImGui::EndDisabled();

    ModalStyle();
    ModalSize(560,300);
    if(ImGui::BeginPopupModal(Purchase,nullptr,ImGuiWindowFlags_NoSavedSettings))
    {
        const int i=state.pendingIndex;
        const bool buyingBall = state.pendingAction == 0;
        const auto* currentBall = buyingBall && i >= 0 && i < static_cast<int>(m.balls.size()) ? m.balls[i] : nullptr;
        const bool changed = buyingBall && (!currentBall || (!ballCatalogIndices.empty() &&
            CatalogIndex(ballCatalogIndices, i) != pendingBallCatalogIndex));
        const auto* ball = changed ? nullptr : currentBall;
        const auto* relic=state.pendingAction==2&&i>=0&&i<static_cast<int>(m.relics.size())?m.relics[i]:nullptr;
        const bool owned=relic&&i<static_cast<int>(m.relicOwned.size())&&m.relicOwned[i];
        const int cost=relic?relic->price:m.ballPrice;
        if(changed)
        {
            ImGui::TextUnformatted(currentBall ? "商品が入れ替わりました。" : "この商品は売約済みです。");
            ImGui::TextUnformatted("商品を選び直してください。");
        }
        else
        {
            ImGui::TextWrapped("%s",ball?PlayerBallText::GetDisplayName(*ball).c_str():relic?relic->name:"候補がありません");
            if(relic) ImGui::TextWrapped("%s",relic->description);
            ImGui::Text("購入費用：%d ゴールド / 所持金：%d",cost,m.money);
            ImGui::TextUnformatted("この商品を購入しますか？");
            if(m.money<cost) ImGui::TextUnformatted("所持金が不足しています。");
        }
        if(ModalButton("購入する",(ball||relic)&&!owned&&m.money>=cost))
        { intent={state.pendingAction,i}; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if(ModalButton("戻る"))
        {
            pendingBallCatalogIndex=-1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    const PlayerBallData* detail = nullptr;
    for (int i=0; state.detailIndex>=0&&i<static_cast<int>(m.balls.size()); ++i)
    {
        if(CatalogIndex(ballCatalogIndices,i)==state.detailIndex)
        {
            detail=m.balls[i];
            break;
        }
    }
    DetailModal(detail);
    FinishModals(state);
    return intent;
}

/// <summary>
/// 設定された回復量を現在の不足HPで制限し、実際に回復する量を返す。
/// </summary>
int LoungeServiceUi::ActualRestHealAmount(const RestModel& model) noexcept
{
    return (std::min)((std::max)(0, model.healAmount), (std::max)(0, model.maxHp - model.hp));
}

/// <summary>
/// 休憩所で回復やボールの強化を選ぶ画面を描き、操作内容を返す。
/// </summary>
LoungeServiceUi::Intent LoungeServiceUi::DrawRest(const RestModel& m,State& state)
{
    if (state.gallery.open && !m.used)
    {
        const auto gallery = DrawServiceDeck("rest_deck_gallery", m.deck,
            DeckGalleryPresentation::Mode::Upgrade, state.gallery);
        return gallery.confirmedIndex < 0 ? Intent{} : Intent{1, gallery.confirmedIndex};
    }
    if (m.used) state.gallery = {};

    Canvas ui("lounge_rest",1672,941,IM_COL32(20,24,22,255));
    Intent intent;
    Background(ui,m.bossPreparation?"最終準備":"休憩所",m.bossPreparation?"この休憩の後、最終ボスへ。":nullptr,m.money);
    ui.Text(("HP "+std::to_string(m.hp)+" / "+std::to_string(m.maxHp)).c_str(),125,106,270,42,30,Cream,false);
    auto* draw=ImGui::GetWindowDrawList();
    draw->AddRectFilled(ui.At(125,161),ui.At(395,177),Brown,5*ui.scale);
    const float ratio=m.maxHp>0?std::clamp(static_cast<float>(m.hp)/m.maxHp,0.0f,1.0f):0.0f;
    draw->AddRectFilled(ui.At(125,161),ui.At(125+270*ratio,177),IM_COL32(164,57,54,255),5*ui.scale);
    if (m.used && !m.bossPreparation)
    {
        ui.Art("assets/UI/Lounge/service_coffee.png",646,245,380,255);
        ui.Text(m.message.empty()?"休憩を終えました。":m.message.c_str(),278,542,1116,120,42);
        if (Button(ui,"leave_rest","焚火を離れる",1300,820,260,56,true,true)) intent.action=2;
        return intent;
    }

    ui.Art("assets/UI/Lounge/service_coffee.png",340,238,340,210);
    ui.Art("assets/UI/Lounge/service_anvil.png",1000,238,310,210);
    for(int i=0;i<2;++i)
    {
        const float x=i==0?265.0f:907.0f;
        Plate(ui,x,455,500,278,m.used);
        if(!m.used) ui.Highlight(x,455,500,278,m.selectedAction==i,false);
    }
    ui.Text("休息",290,470,450,58,43,Brown);
    ui.Text("HPを回復する",290,537,450,40,27,Brown);
    const int healAmount = ActualRestHealAmount(m);
    ui.Text(("+"+std::to_string(healAmount)+" HP").c_str(),290,584,450,52,42,IM_COL32(25,93,60,255));
    ui.Text("ボール強化",932,470,450,58,40,Brown);
    ui.Text("所持ボールを1個強化する",932,537,450,40,27,Brown);
    ui.Text("UP",932,584,450,52,37,IM_COL32(145,107,44,255));
    ui.Text("OR",783,543,106,70,44,Gold);
    draw->AddLine(ui.At(836,420),ui.At(836,525),Gold,ui.scale);
    draw->AddLine(ui.At(836,630),ui.At(836,727),Gold,ui.scale);
    const bool canUpgrade=!m.used&&std::any_of(m.deck.begin(),m.deck.end(),[](const auto* b){return b&&b->CanUpgrade();});
    const bool canHeal=!m.used&&m.canHeal;
    const int requestedAction=std::exchange(state.requestedAction,-1);
    const int requestedIndex=std::exchange(state.requestedIndex,-1);
    if(!state.modalOpen)
    {
        if(requestedAction==0&&m.bossPreparation&&canHeal) OpenKeyboardPopup(Heal);
        else if(requestedAction==1&&canUpgrade)
        {
            state.gallery={true};
            state.gallery.focusedIndex=FirstEligible(m.deck,requestedIndex,[](const auto& b){return b.CanUpgrade();});
        }
    }
    ImGui::BeginDisabled(requestedAction>=0);
    if(Button(ui,"rest_heal",m.used?"利用済み":m.bossPreparation?"選択する":"休む",350,658,330,54,canHeal))
    {
        if(m.bossPreparation) ImGui::OpenPopup(Heal);
        else intent.action=0;
    }
    if(Button(ui,"rest_upgrade",m.used?"利用済み":"選択する",992,658,330,54,canUpgrade))
    {
        state.gallery={true};
        state.gallery.focusedIndex=FirstEligible(m.deck,0,[](const auto& b){return b.CanUpgrade();});
    }
    ui.Text(m.used?"休憩は利用済みです。次へ進めます。":"どちらか1つだけ選べます",320,765,1032,43,32);
    ui.Text(m.message.empty()?(m.used?"回復・強化は、これ以上利用できません。":"選択すると、もう一方は利用できません。"):m.message.c_str(),400,815,790,42,23);
    const bool canLeave=m.used||!m.availableBenefit;
    if(Button(ui,"leave_rest",m.bossPreparation?"次へ進む":"焚火を離れる",1300,820,260,56,canLeave,m.selectedAction==2)) intent.action=2;
    if(ImGui::IsItemHovered()&&!canLeave) ImGui::SetTooltip("回復か強化を1つ選んでから進みます。");
    ui.Text(m.bossPreparation?"上下：選択 / Enter/Space/A・クリック：内容を確認":"上下：選択 / Enter/Space/A・クリック：決定",125,848,600,32,22,Cream,false);
    ImGui::EndDisabled();
    ModalStyle();
    if(m.bossPreparation)
    {
        ModalSize(540,250);
        if(ImGui::BeginPopupModal(Heal,nullptr,ImGuiWindowFlags_NoSavedSettings))
        {
            ImGui::Text("HPを%d回復します（%d → %d / %d）。",healAmount,m.hp,m.hp+healAmount,m.maxHp);
            ImGui::Text("回復上限：最大HPの%d%%（最大%d HP）。",m.healPercent,m.healAmount);
            ImGui::TextUnformatted("この休憩所では、ボール強化を選べなくなります。");
            if(ModalButton("休息する",canHeal)) { intent.action=0; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine(); if(ModalButton("戻る")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    FinishModals(state);
    return intent;
}
