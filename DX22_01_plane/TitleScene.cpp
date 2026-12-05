#pragma execution_character_set("utf-8")

#include "TitleScene.h"
#include "GameRuntime.h"
#include "GameSceneCommands.h"
#include "GameView.h"
#include "GameUi.h"
#include "Input.h"
#include "TitleTable.h"
#include "GameObject.h"
#include "GameWorld.h"
#include "IllustratedUi.h"
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <Windows.h>
#include "UiText.h"
#include "ProgressionProfile.h"
#include "imgui/imgui.h"

namespace
{
#if defined(NDEBUG) && !defined(_DEBUG)
    constexpr int PracticeMenuIndex = 3;
    constexpr int QuitMenuIndex = 4;
    constexpr float MenuRowSpacing = 72.0f;
    constexpr float MenuRowHeight = 64.0f;
#else
    constexpr int QuitMenuIndex = 3;
    constexpr float MenuRowSpacing = 88.0f;
    constexpr float MenuRowHeight = 72.0f;
#endif
    constexpr int TitleMenuCount = QuitMenuIndex + 1;
}

/// <summary>
/// タイトル画面を初期化する。
/// </summary>
TitleScene::TitleScene()
{
	Init();
}

/// <summary>
/// タイトル画面の終了処理を行う。
/// </summary>
TitleScene::~TitleScene()
{
	Uninit();
}

/// <summary>
/// セーブとロゴの情報を取得し、タイトル画面に表示するビリヤード台を生成する。
/// </summary>
void TitleScene::Init()
{
	m_CanContinue = GameView::CaptureTitle().validRunSave;
	m_SaveSummary = GameView::RunSaveSummary();
    auto* object=GameRuntime::CreateObject("TitleTable");
    m_Table=object->AddComponent<TitleTable>();
    m_SceneGameObjects.push_back(object);
    m_Logo=std::filesystem::exists("assets/UI/Title/logo.png");
}

void TitleScene::BeginBreakPreview()
{
    const int selection=m_Menu.GetIndex();m_Menu=MenuSelection{};m_Menu.SetIndex(selection,TitleMenuCount);
    m_ConfirmNewRun=false;m_Message.clear();
    m_Sequence.RestartPreview(m_Table->StartApproachSeconds());
    m_Table->RestartPreview();
    GameSceneCommands::PlayTitleCue(false,1);
}

/// <summary>
/// タイトルの演出を更新し、メニュー入力に応じてランの開始・再開、設定、終了確認を処理する。
/// </summary>
void TitleScene::Update()
{
    if(!GameRuntime::World().Contains(m_Table))return;
    const auto now=std::chrono::steady_clock::now();
    const float dt=std::clamp(std::chrono::duration<float>(now-m_LastTick).count(),0.0f,.1f);
    m_LastTick=now;
    m_HoverFlash=(std::max)(0.0f,m_HoverFlash-dt);
    if(m_QuitFade>=0) { m_QuitFade+=dt; if(m_QuitFade>.45f) PostQuitMessage(0); return; }
    if(m_Sequence.IsPreview())
    {
        if(Input::GetKeyTrigger(VK_ESCAPE))
        {m_Sequence.CancelPreview();m_Table->ReturnToIdle();return;}
        if(!ImGui::GetIO().WantTextInput&&Input::GetKeyTrigger('R'))BeginBreakPreview();
        m_Sequence.Advance(dt,m_Table->RackHit());
        m_Table->Step(dt,m_Sequence.phase==TitleSequence::Phase::Break,m_Sequence.CameraBlend(),false);
        return;
    }
    if(m_Sequence.Active())
    {
        if(Input::GetKeyTrigger(VK_SPACE)||Input::GetKeyTrigger(VK_ESCAPE)||Input::GetKeyTrigger(VK_RETURN))m_Sequence.Skip();
        m_Sequence.Advance(dt,m_Table->RackHit());
        m_Table->Step(dt,m_Sequence.phase==TitleSequence::Phase::Break||m_Sequence.phase==TitleSequence::Phase::Fade,m_Sequence.CameraBlend(),false);
        if(m_Sequence.ConsumeStart())
        {
            m_Table->Release();
            GameSceneCommands::StartNewRun();
            GameSceneCommands::ChangeScene(SceneType::Select);
        }
        return;
    }
    m_Table->Step(dt,false);
    if(m_ShowProgression||m_ShowQuit||ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId))return;
    const bool confirmed=m_Menu.UpdateVertical(TitleMenuCount,false);
    if(m_Menu.WasMoved()){m_ConfirmNewRun=false;m_HoverFlash=.35f;GameSceneCommands::PlayTitleCue(false,.3f);}
    if(!ImGui::GetIO().WantTextInput&&Input::GetKeyTrigger('R')){BeginBreakPreview();return;}
    if(!confirmed)return;
    switch(m_Menu.GetIndex())
    {
    case 0:
        if(m_CanContinue&&!m_ConfirmNewRun){m_ConfirmNewRun=true;m_Message=UiText::OverwriteConfirm;return;}
        if(m_Sequence.Begin(GameView::CaptureTitle().transitionTiming.fadeOutSeconds,m_Table->StartApproachSeconds()))
        {m_Table->BeginStart();GameSceneCommands::PlayTitleCue(false,1);}
        return;
    case 1:
        if(m_CanContinue)
        {
            const auto* previousScene=this;
            const bool loaded=GameSceneCommands::LoadSavedRun();
            if(!loaded&&GameSceneCommands::IsCurrentScene(previousScene))
            {m_Table->Awake();m_Message=GameView::SaveLoadMessage();}
        }
        return;
    case 2: GameSceneCommands::OpenTitleSettings();return;
#if defined(NDEBUG) && !defined(_DEBUG)
    case PracticeMenuIndex: GameSceneCommands::OpenStagePractice();return;
#endif
    case QuitMenuIndex: m_ShowQuit=true;return;
    }
}

/// <summary>
/// タイトル画面のメニューと演出を描き、開始や設定などの操作を受け付ける。
/// </summary>
void TitleScene::DrawUI()
{
    if(!GameRuntime::World().Contains(m_Table))return;
    using namespace IllustratedUi;
    Canvas ui("title_lounge",1600,900,IM_COL32(0,0,0,0));
    auto* d=ImGui::GetWindowDrawList();
    const auto* vp=ImGui::GetMainViewport();
    const float w=vp->WorkSize.x,h=vp->WorkSize.y;
    ui.scale=(std::min)(w*.35f/560.0f,h/900.0f);
    ui.origin=ImVec2(vp->WorkPos.x+(w*.35f-560*ui.scale)*.5f,vp->WorkPos.y+(h-900*ui.scale)*.5f);
    const ImU32 brass=IM_COL32(207,176,112,255),ivory=IM_COL32(242,237,218,255);
    const ImU32 quiet=IM_COL32(150,172,172,255),disabled=IM_COL32(86,108,113,255);
    const float seam=vp->WorkPos.x+w*.35f;
    d->AddRectFilledMultiColor(vp->WorkPos,ImVec2(seam,vp->WorkPos.y+h),
        IM_COL32(11,31,36,255),IM_COL32(8,24,30,255),IM_COL32(5,17,23,255),IM_COL32(7,23,28,255));
    d->AddRectFilledMultiColor(ImVec2(seam,vp->WorkPos.y),ImVec2(vp->WorkPos.x+w*.415f,vp->WorkPos.y+h),
        IM_COL32(8,24,30,238),IM_COL32(8,24,30,0),IM_COL32(5,17,23,0),IM_COL32(5,17,23,238));
    d->AddLine(ui.At(29,69),ui.At(29,839),IM_COL32(189,156,92,38),ui.scale);
    for(int ball=0;ball<3;++ball)
        d->AddCircleFilled(ui.At(49+ball*14.0f,75),3.0f*ui.scale,
            ball==0?brass:IM_COL32(189,156,92,76));
    d->AddLine(ui.At(97,75),ui.At(499,75),IM_COL32(189,156,92,69),ui.scale);
    ui.Text("BILLIARDS LOUNGE",48,92,452,24,13,brass,false);
    if(m_Logo)ui.Art("assets/UI/Title/logo.png",42,136,472,91);
    else
    {
        ui.Text("CAROMINO",49,143,466,83,64,IM_COL32(0,0,0,80),false);
        ui.Text("CAROMINO",47,140,466,83,64,ivory,false);
    }
    ui.Text("BILLIARDS × ROGUELIKE",49,235,452,30,20,brass,false);
    ui.Text("狙いを定め、一球から連鎖を。",49,274,452,30,17,quiet,false);
    d->AddLine(ui.At(49,317),ui.At(499,317),IM_COL32(189,156,92,58),ui.scale);
    const char* names[TitleMenuCount]={
        m_ConfirmNewRun?"START (overwrite)":"START","CONTINUE","SETTINGS",
#if defined(NDEBUG) && !defined(_DEBUG)
        "ステージ練習",
#endif
        "QUIT"
    };
    const char* descriptions[TitleMenuCount]={
        m_ConfirmNewRun?"保存済みランを上書きして始める。":"新しいランを始める。",
        m_CanContinue?"保存したランの続きから。":"保存されたランはありません。",
        "映像・音量・操作を整える。",
#if defined(NDEBUG) && !defined(_DEBUG)
        "台と球の挙動を試す。",
#endif
        "ラウンジを出る。"
    };
    const char* numbers[]{"1","2","3","4","5"};
    if(!m_Sequence.Active()&&m_QuitFade<0)
    {
        for(int i=0;i<TitleMenuCount;++i)
        {
            const float y=340+i*MenuRowSpacing;
            const bool enabled=i!=1||m_CanContinue;
            const bool clicked=ui.Hit(names[i],48,y,452,MenuRowHeight);
            const bool hovered=ImGui::IsItemHovered();
            if(i==1&&hovered)
            {
                if(m_CanContinue)ImGui::SetTooltip("%s\n%s",UiText::ContinueRun,m_SaveSummary.c_str());
                else ImGui::SetTooltip("保存されたランはありません。");
            }
            if(enabled&&hovered&&(ImGui::GetIO().MouseDelta.x!=0||ImGui::GetIO().MouseDelta.y!=0)&&m_Menu.GetIndex()!=i)
            {m_Menu.SetIndex(i,TitleMenuCount);m_HoverFlash=.35f;GameSceneCommands::PlayTitleCue(false,.3f);m_ConfirmNewRun=false;}
            const bool selected=m_Menu.GetIndex()==i;
            const bool lit=enabled&&(selected||hovered);
            if(lit)
            {
                const float pulse=.5f+.5f*std::sin(m_Table->Age()*2.1f);
                const int glow=selected?static_cast<int>(15+5*pulse+18*std::clamp(m_HoverFlash/.35f,0.0f,1.0f)):8;
                d->AddRectFilledMultiColor(ui.At(44,y-2),ui.At(509,y+MenuRowHeight),
                    IM_COL32(207,176,112,glow),IM_COL32(207,176,112,0),
                    IM_COL32(207,176,112,0),IM_COL32(207,176,112,glow));
                d->AddLine(ui.At(99,y+MenuRowHeight-3),ui.At(493,y+MenuRowHeight-3),
                    IM_COL32(207,176,112,selected?62:26),ui.scale);
            }
            if(selected)
            {
                d->AddLine(ui.At(25,y+24),ui.At(48,y+24),enabled?brass:disabled,1.6f*ui.scale);
                d->AddCircleFilled(ui.At(47,y+24),1.8f*ui.scale,enabled?ivory:disabled);
            }
            d->AddCircleFilled(ui.At(70,y+24),11.5f*ui.scale,lit?ivory:IM_COL32(14,34,40,255));
            d->AddCircle(ui.At(70,y+24),11.5f*ui.scale,!enabled?IM_COL32(86,108,113,120):lit?brass:IM_COL32(189,156,92,90),32,ui.scale);
            ui.Text(numbers[i],59,y+12,22,24,12,lit?IM_COL32(12,27,32,255):enabled?quiet:disabled,true);
            const ImU32 label=!enabled?disabled:selected?ivory:IM_COL32(199,207,201,255);
            ui.Text(names[i],102,y+(i==0?0.0f:5.0f),394,i==0?42.0f:36.0f,i==0?38.0f:29.0f,label,false);
            if(selected||!enabled)
                ui.Text(descriptions[i],103,y+43,392,20,13,!enabled?disabled:selected?quiet:brass,false);
            if(enabled&&clicked&&!m_ShowProgression&&!m_ShowQuit)m_Menu.Confirm(i,TitleMenuCount);
        }
        ui.Text(m_Message.c_str(),49,711,450,53,17,m_ConfirmNewRun?brass:quiet,false);
        d->AddLine(ui.At(49,772),ui.At(499,772),IM_COL32(189,156,92,51),ui.scale);
        if(ui.Hit("progression",48,784,240,36)&&!m_ShowQuit)m_ShowProgression=true;
        const bool progressionHover=ImGui::IsItemHovered();
        ui.Text("アセンション・実績",49,790,250,30,18,progressionHover?brass:quiet,false);
#if !defined(NDEBUG) || defined(_DEBUG)
        if(ui.Hit("title_debug",320,784,180,36)&&!m_ShowQuit)GameSceneCommands::OpenDebugMode();
        ui.Text("DEBUG",376,791,124,28,15,ImGui::IsItemHovered()?brass:quiet,false);
#endif
        ui.Text("矢印キーで選択  ENTERで決定  Rでブレイク確認",49,840,450,24,12,IM_COL32(116,143,148,255),false);
    }
    else if(m_Sequence.Active())
    {
        d->AddLine(ui.At(49,364),ui.At(83,364),brass,1.6f*ui.scale);
        ui.Text(m_Sequence.IsPreview()?"BREAK PREVIEW":"START",102,340,394,46,m_Sequence.IsPreview()?28.0f:38.0f,ivory,false);
        ui.Text(m_Sequence.IsPreview()?"ブレイクショットを確認中":"ブレイクショットへ。",103,390,392,28,16,quiet,false);
        if(m_Sequence.IsPreview())
        {
            ui.Text("R  並べ直して再ショット",103,452,392,30,18,brass,false);
            ui.Text("ESC  通常のタイトルへ戻る",103,495,392,30,18,quiet,false);
        }
    }
#if !defined(NDEBUG) || defined(_DEBUG)
    ui.Text("DEVELOPMENT BUILD",49,870,450,20,10,IM_COL32(88,119,125,255),false);
#endif
    m_Table->DrawEffects(d);
    if(m_Sequence.Active()&&!m_Sequence.IsPreview())
    {
        d->AddText(ImGui::GetFont(),16*ui.scale,
            ImVec2(seam+26*ui.scale,vp->WorkPos.y+h-46*ui.scale),
            IM_COL32(150,172,172,220),"SPACE / ESC / ENTER : SKIP");
        ImGui::SetCursorScreenPos(vp->WorkPos);
        if(ImGui::InvisibleButton("skip_title",vp->WorkSize))m_Sequence.Skip();

    }
    const float fade=m_QuitFade>=0?std::clamp(m_QuitFade/.45f,0.0f,1.0f):m_Sequence.phase==TitleSequence::Phase::Fade?m_Sequence.FadeAlpha():(m_Sequence.phase==TitleSequence::Phase::Ready||m_Sequence.phase==TitleSequence::Phase::Committed)?1.0f:0;
    if(fade>0) d->AddRectFilled(vp->WorkPos,ImVec2(vp->WorkPos.x+w,vp->WorkPos.y+h),IM_COL32(0,0,0,static_cast<int>(255*fade)));
    if(m_ShowProgression)DrawProgressionUI();
    if(m_ShowQuit&&!ImGui::IsPopupOpen("終了確認"))ImGui::OpenPopup("終了確認");
    if(ImGui::BeginPopupModal("終了確認",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Carominoを終了しますか？");
        if(ImGui::Button("終了する")){m_QuitFade=0;m_ShowQuit=false;ImGui::CloseCurrentPopup();}
        ImGui::SameLine();if(ImGui::Button("戻る")){m_ShowQuit=false;ImGui::CloseCurrentPopup();}
        ImGui::EndPopup();
    }
}

/// <summary>
/// アセンションの設定、実績、保存済みランの状態を表示する。
/// </summary>
void TitleScene::DrawProgressionUI()
{
	const auto& profile = GameView::Progression();
	const bool hasRunSave = GameView::CaptureTitle().validRunSave;
	GameUi::PrepareWindow("progression", ImVec2(270, 60), ImVec2(740, 610));
	ImGui::Begin("アセンション・実績", nullptr, ImGuiWindowFlags_NoCollapse);
	ImGui::Text("クリア %d回 / 挑戦 %d回 / 最高到達エリア %d", profile.totalClears, profile.totalRuns, profile.highestArea);
	ImGui::SeparatorText("アセンション");
	ImGui::Text("選択中 %d / 解放済み %d", profile.selectedAscension, profile.highestUnlockedAscension);
	ImGui::TextWrapped("現在の累積ルール：");
	for (int level = 1; level <= profile.selectedAscension; ++level) ImGui::BulletText("A%d  %s", level, ProgressionProfile::AscensionRule(level));
	if (profile.selectedAscension == 0) ImGui::BulletText("A0  %s", ProgressionProfile::AscensionRule(0));
	ImGui::BeginDisabled(hasRunSave || profile.selectedAscension <= 0);
	if (ImGui::Button("難易度を下げる", ImVec2(180, 34))) GameSceneCommands::SetSelectedAscension(profile.selectedAscension - 1);
	ImGui::EndDisabled(); ImGui::SameLine();
	ImGui::BeginDisabled(hasRunSave || profile.selectedAscension >= profile.highestUnlockedAscension);
	if (ImGui::Button("難易度を上げる", ImVec2(180, 34))) GameSceneCommands::SetSelectedAscension(profile.selectedAscension + 1);
	ImGui::EndDisabled();
	if (hasRunSave) ImGui::TextDisabled("中断ランがある間は難易度を変更できません。");
	if (profile.highestUnlockedAscension < ProgressionProfile::MaximumAscension)
		ImGui::TextWrapped("A%dをクリアするとA%dを解放します。", profile.highestUnlockedAscension, profile.highestUnlockedAscension + 1);
	else ImGui::TextUnformatted("最高アセンションまで解放済みです。");
	ImGui::SeparatorText("実績と解放");
	ImGui::BeginChild("achievement_list", ImVec2(0, -55), ImGuiChildFlags_Borders);
	for (const auto& achievement : AchievementCatalog)
	{
		const bool done = profile.IsAchievementUnlocked(achievement.id);
		ImGui::TextColored(done ? ImVec4(.35f,.95f,.55f,1) : ImVec4(.72f,.72f,.72f,1), "%s  %s", done ? "達成" : "未達成", achievement.name);
		ImGui::TextWrapped("条件：%s", achievement.condition);
		ImGui::TextWrapped("解放：%s", achievement.reward);
		ImGui::Separator();
	}
	ImGui::EndChild();
	if (ImGui::Button("タイトルへ戻る", ImVec2(-1, 40))) m_ShowProgression = false;
	ImGui::End();
}


/// <summary>
/// ビリヤード台の終了処理を行い、登録したタイトル画面のオブジェクトを削除する。
/// </summary>
void TitleScene::Uninit()
{
    if(GameRuntime::World().Contains(m_Table))m_Table->Release();
    m_Table=nullptr;
	// このシーンのオブジェクトを削除する
	for (GameObject* gameObject : m_SceneGameObjects) {
		GameRuntime::DestroyObject(gameObject);
	}
	m_SceneGameObjects.clear();
}
