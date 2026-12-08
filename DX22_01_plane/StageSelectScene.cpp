#pragma execution_character_set("utf-8")
#include "StageSelectScene.h"
#include "GameRuntime.h"
#include "IllustratedUi.h"
#include "RouteVisualPath.h"
#include "Input.h"
#include "RunRouteCommands.h"
#include "RunRouteView.h"
#include "UiText.h"
#include "imgui/imgui.h"

#include <algorithm>
#include <cstdio>

namespace
{
	/// <summary>
	/// UTF-8の文字列をUIに渡せる文字ポインターとして扱う。
	/// </summary>
	const char* UiUtf8(const char8_t* text) noexcept
	{
		return reinterpret_cast<const char*>(text);
	}

	/// <summary>
	/// ルートの種別に対応する日本語の表示名を返す。
	/// </summary>
	const char* GetLocalizedRouteName(StageRouteType routeType)
	{
		switch (routeType)
		{
		case StageRouteType::NormalBattle: return "通常戦闘";
		case StageRouteType::BossPreparation: return "ボス前休憩";
		case StageRouteType::MidBoss:
			return UiUtf8(u8"\u4e2d\u30dc\u30b9");
		case StageRouteType::Shop: return UiText::RouteShop;
		case StageRouteType::RestSite: return UiText::RouteRest;
		case StageRouteType::Event: return "イベント";
		case StageRouteType::FinalBoss:
			return UiUtf8(u8"\u6700\u7d42\u30dc\u30b9");
		default: return "Unknown";
		}
	}

    /// <summary>
    /// ルートの種別に対応する行き先のヒントを返す。
    /// </summary>
    const char* RouteHint(StageRouteType type)
    {
        switch (type)
        {
        case StageRouteType::MidBoss: return "強敵との戦闘。撃破するとレリックを選べます。";
        case StageRouteType::Shop: return "Moneyでボールやレリックを購入し、デッキを調整できます。";
        case StageRouteType::RestSite: return "HP回復かボール強化を選べます。";
        case StageRouteType::Event: return "球の強化・交換や資源の取引。HPやMoneyが必要な場合があります。";
        case StageRouteType::BossPreparation: return "15エリアの後に必ず立ち寄る休憩所です。";
        case StageRouteType::FinalBoss: return "最終戦。撃破すればランをクリアします。";
        default: return "通常の戦闘。Moneyとクリア報酬を獲得できます。";
        }
    }

    /// <summary>
    /// ルートの種別に対応するノードの画像パスを返す。
    /// </summary>
    const char* RouteArt(StageRouteType type)
    {
        switch (type)
        {
        case StageRouteType::MidBoss:
        case StageRouteType::FinalBoss: return "assets/UI/Lounge/node_midboss.png";
        case StageRouteType::Shop: return "assets/UI/Lounge/node_shop.png";
        case StageRouteType::RestSite:
        case StageRouteType::BossPreparation: return "assets/UI/Lounge/node_rest.png";
        case StageRouteType::Event: return "assets/UI/Lounge/node_event.png";
        default: return "assets/UI/Lounge/node_battle.png";
        }
    }

}

/// <summary>
/// ステージ選択画面を初期化する。
/// </summary>
StageSelectScene::StageSelectScene()
{
	Init();
}

/// <summary>
/// ステージ選択画面のオブジェクトを削除する。
/// </summary>
StageSelectScene::~StageSelectScene()
{
	Uninit();
}

/// <summary>
/// 選択可能な経路を取得し、選択位置を先頭に設定する。
/// </summary>
void StageSelectScene::Init()
{
	m_SelectedNode = 0;
	m_RouteNodes = RunRouteView::AvailableNodeIds();

}

/// <summary>
/// 入力に応じて経路の選択を切り替え、確定後の移動演出が終わったらその経路に進む。
/// </summary>
void StageSelectScene::Update()
{
	if (m_RouteFlight >= 0.0f)
    {
        m_MouseConfirmed = false;
        m_RouteFlight += std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
        if (m_RouteFlight >= 0.53f)
        {
            const int route = m_FlyingRoute;
            m_RouteFlight = -1.0f;
            ChooseRoute(route, "human");
        }
        return;
    }
    const int nodeCount = GetRouteNodeCount();
	const bool mouseConfirmed = m_MouseConfirmed;
	m_MouseConfirmed = false;
	if (nodeCount == 0) return;
	if (Input::GetKeyTrigger(VK_S) || Input::GetKeyTrigger(VK_DOWN) ||
        Input::GetKeyTrigger(VK_D) || Input::GetKeyTrigger(VK_RIGHT))
	{
		m_SelectedNode = (m_SelectedNode + 1) % nodeCount;
	}
	if (Input::GetKeyTrigger(VK_W) || Input::GetKeyTrigger(VK_UP) ||
        Input::GetKeyTrigger(VK_A) || Input::GetKeyTrigger(VK_LEFT))
	{
		m_SelectedNode = (m_SelectedNode + nodeCount - 1) % nodeCount;
	}

	if (mouseConfirmed || Input::GetKeyTrigger(VK_RETURN) || Input::GetKeyTrigger(VK_SPACE))
	{
		m_FlyingRoute = m_SelectedNode;
        m_RouteFlight = 0.0f;
	}
}

/// <summary>
/// 現在の選択候補に含まれるルートノードの数を返す。
/// </summary>
int StageSelectScene::GetRouteNodeCount() const
{
    return static_cast<int>(m_RouteNodes.size());
}

/// <summary>
/// 選択候補の位置からマップのノード識別子を取得する。
/// </summary>
int StageSelectScene::GetMapNodeIdAt(int routeIndex) const
{
    return routeIndex >= 0 && routeIndex < GetRouteNodeCount() ? m_RouteNodes[routeIndex] : -1;
}

/// <summary>
/// 選択候補の位置からルート種別を求め、その識別子を返す。
/// </summary>
const char* StageSelectScene::GetRouteIdAt(int routeIndex) const
{
	if (routeIndex < 0 || routeIndex >= GetRouteNodeCount())
	{
		return "unknown";
	}
	return RunMapRouteId(RunRouteView::NodeType(m_RouteNodes[routeIndex]));
}

/// <summary>
/// 選択候補の位置に対応するルート種別のログ用表示名を返す。
/// </summary>
const char* StageSelectScene::GetRouteDisplayNameAt(int routeIndex) const
{
	if (routeIndex < 0 || routeIndex >= GetRouteNodeCount())
	{
		return "Unknown";
	}
	return RunRouteView::LogName(RunRouteView::NodeType(m_RouteNodes[routeIndex]));
}

/// <summary>
/// 選択候補の位置を検証し、指定された入力元でルートを確定する。
/// </summary>
bool StageSelectScene::ChooseRoute(
	int routeIndex,
	const std::string& controllerType)
{
	if (routeIndex < 0 || routeIndex >= GetRouteNodeCount())
	{
		return false;
	}

	return RunRouteCommands::Choose(
		m_RouteNodes[routeIndex],
		routeIndex,
		m_RouteNodes,
		controllerType);
}

/// <summary>
/// ルートマップと進行状況を描画し、選択された行き先を処理する。
/// </summary>
void StageSelectScene::DrawUI()
{
    using namespace IllustratedUi;
    Canvas ui("run_map_art", 1672, 941);
    ui.Art("assets/UI/Lounge/map_background.png", 0, 0, 1672, 941, IM_COL32_WHITE, false);
    ui.Text("ルートマップ", 100, 77, 340, 58, 36, Cream, false);
    ui.Text("選んだボールへ、次の一打。", 520, 91, 660, 35, 23);
    ui.Text("マスの種類", 110, 219, 260, 42, 25);
    const StageRouteType types[] = {StageRouteType::NormalBattle, StageRouteType::RestSite,
        StageRouteType::Shop, StageRouteType::Event, StageRouteType::MidBoss};
    float legendY = 270.0f;
    for (const auto type : types)
    {
        ui.Art(RouteArt(type), 110, legendY, 64, 64);
        ui.Text(GetLocalizedRouteName(type), 183, legendY + 9, 192, 42, 23, Cream, false);
        legendY += 65.0f;
    }
    ui.Text("白球が現在地です。", 100, 664, 290, 35, 21);
    ui.Text("ホイール：先の道を見る", 100, 711, 290, 35, 18);
    ui.Text("矢印：選択  Enter：出発", 100, 750, 290, 35, 18);
    if (ui.Hit("whole_map", 102, 807, 270, 43) && m_RouteFlight<0)
    { m_ShowWholeMap=!m_ShowWholeMap; m_FocusCurrent=true; }
    ui.Text(m_ShowWholeMap ? "現在地へ戻る" : "全体を見る", 102, 807, 270, 43, 21, Gold);

    const RunMap& map=RunRouteView::Map();
    const int rows=map.AreaCount()+2;
    const float rowHeight=m_ShowWholeMap ? 610.0f/(rows+1) : 115.0f;
    const float diameter=m_ShowWholeMap ? 30.0f : 78.0f;
    ImGui::SetCursorScreenPos(ui.At(440,155));
    ImGui::BeginChild("map_canvas",ui.Size(1130,700),ImGuiChildFlags_None,
        m_RouteFlight>=0 ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None);
    const auto origin=ImGui::GetCursorScreenPos();
    const auto local=ImGui::GetCursorPos();
    const float laneWidth=350.0f/map.CenterLane();
    auto position=[&](const RunMapNode& node)
    { return ImVec2(origin.x+(180+laneWidth*node.lane)*ui.scale,
        origin.y+(45+(rows-1-(node.floor-map.StartArea()))*rowHeight)*ui.scale); };
    // 標準のマップ座標で生成してから、スクロールやズームに応じて変換する。
    auto curveFor=[&](const RunMapNode& from,const RunMapNode& to)
    {
        auto curve=RouteVisualPath::MapCurve(map.Seed(),from.floor,
            {laneWidth*from.lane,-115.0f*(from.floor-map.StartArea())},
            {laneWidth*to.lane,-115.0f*(to.floor-map.StartArea())});
        return RouteVisualPath::Transform(curve,
            {origin.x + 180 * ui.scale, origin.y + (45 + (rows - 1) * rowHeight) * ui.scale},
            {ui.scale, rowHeight / 115.0f * ui.scale});
    };
    auto* draw=ImGui::GetWindowDrawList();
    const auto drawCurve = [&](const RunMapNode& from, const RunMapNode& to, ImU32 color, float thickness)
    {
        const auto curve = curveFor(from, to);
        std::array<ImVec2,65> points;
        ImVec2 minimum(curve[0].x, curve[0].y), maximum = minimum;
        for (std::size_t i = 0; i < curve.size(); ++i)
        {
            points[i] = ImVec2(curve[i].x, curve[i].y);
            minimum.x = (std::min)(minimum.x, curve[i].x); minimum.y = (std::min)(minimum.y, curve[i].y);
            maximum.x = (std::max)(maximum.x, curve[i].x); maximum.y = (std::max)(maximum.y, curve[i].y);
        }
        const auto clipMin = draw->GetClipRectMin(), clipMax = draw->GetClipRectMax();
        const float margin = thickness * 0.5f + 2.0f;
        if (maximum.x + margin < clipMin.x || minimum.x - margin > clipMax.x ||
            maximum.y + margin < clipMin.y || minimum.y - margin > clipMax.y) return;
        draw->AddPolyline(points.data(), static_cast<int>(points.size()), color, ImDrawFlags_None, thickness);
    };
    std::vector<bool> reachable(map.Nodes().size());
    for (const auto& node:map.Nodes()) reachable[node.id]=map.Reachable(node.id);
    for (const auto& node:map.Nodes()) for (int id:node.next)
    {
        const auto* next=map.Node(id); if (!next) continue;
        const bool used=map.Visited(node.id)&&map.Visited(id);
        const bool nextChoice=!map.Path().empty() && node.id==map.Path().back() &&
            std::find(m_RouteNodes.begin(),m_RouteNodes.end(),id)!=m_RouteNodes.end();
        const ImU32 color=used || nextChoice ? Gold : reachable[node.id] ? IM_COL32(220,218,193,170) : IM_COL32(120,125,118,65);
        drawCurve(node,*next,color,
            (std::max)(1.5f,ui.scale*(used || nextChoice ? 5.0f : 3.0f)));
    }
    RunMapNode start;
    start.floor=m_RouteNodes.empty()?map.StartArea()-1:map.Node(m_RouteNodes.front())->floor-1;
    start.lane=map.CenterLane();
    const auto* current=map.Path().empty()?nullptr:map.Node(map.Path().back());
    const ImVec2 cueStart=position(current?*current:start);
    if (!current)
        for (int id : m_RouteNodes)
            drawCurve(start,*map.Node(id),Gold,(std::max)(1.5f,4.0f*ui.scale));
    for (const auto& node:map.Nodes())
    {
        const auto center=position(node);
        if (current && current->id==node.id) continue;
        const auto found=std::find(m_RouteNodes.begin(),m_RouteNodes.end(),node.id);
        const bool available=found!=m_RouteNodes.end();
        const bool selected=available && static_cast<int>(found-m_RouteNodes.begin())==m_SelectedNode;
        const float r=diameter*ui.scale*0.5f;
        ImGui::SetCursorScreenPos(ImVec2(center.x-r,center.y-r));
        ImGui::PushID(node.id);
        if (ImGui::InvisibleButton("node",ImVec2(r*2,r*2)) && available && m_RouteFlight<0)
        { m_SelectedNode=static_cast<int>(found-m_RouteNodes.begin()); m_MouseConfirmed=true; }
        const bool hovered=ImGui::IsItemHovered();
        Image(draw,RouteArt(node.type),ImVec2(center.x-r,center.y-r),ImVec2(center.x+r,center.y+r),
            available || map.Visited(node.id) ? IM_COL32_WHITE : IM_COL32(130,140,130,150));
        if (selected || (available&&hovered))
            draw->AddCircle(center,r+4*ui.scale,Gold,48,2*ui.scale);
        if (hovered)
        { ImGui::BeginTooltip(); ImGui::TextUnformatted(GetLocalizedRouteName(node.type));
          ImGui::TextUnformatted(RouteHint(node.type)); ImGui::EndTooltip(); }
        ImGui::PopID();
    }
    const auto* active=map.Node(map.Active());
    ImVec2 cue=active?position(*active):cueStart;
    if (m_RouteFlight>=0 && m_FlyingRoute>=0 && m_FlyingRoute<GetRouteNodeCount())
    {
        const auto target=position(*map.Node(m_RouteNodes[m_FlyingRoute]));
        const float t=std::clamp(m_RouteFlight/0.45f,0.0f,1.0f);
        const float ease=t*t*(3-2*t);
        const auto curve=curveFor(current?*current:start,*map.Node(m_RouteNodes[m_FlyingRoute]));
        const auto point = RouteVisualPath::Sample(curve, ease);
        cue=ImVec2(point.x, point.y);
        if(t>=1) draw->AddCircle(target,diameter*ui.scale*(0.5f+(m_RouteFlight-0.45f)*3),Gold,48,2*ui.scale);
    }
    const float r=diameter*ui.scale*0.5f;
    Image(draw,"assets/UI/Lounge/cue.png",ImVec2(cue.x-r,cue.y-r),ImVec2(cue.x+r,cue.y+r));
    if (m_RouteFlight<0) draw->AddText(ImVec2(cue.x-24*ui.scale,cue.y+r),Cream,"現在地");
    ImGui::SetCursorPos(local);
    ImGui::Dummy(ui.Size(1100,150+rows*rowHeight));
    if (m_FocusCurrent && !m_RouteNodes.empty())
    { const float y=position(*map.Node(m_RouteNodes.front())).y-origin.y;
      ImGui::SetScrollY(m_ShowWholeMap?0:(std::max)(0.0f,y-450*ui.scale)); m_FocusCurrent=false; }
    ImGui::EndChild();
}

/// <summary>
/// 登録したステージ選択画面のオブジェクトをゲームから削除し、一覧を空にする。
/// </summary>
void StageSelectScene::Uninit()
{
	// このシーンのオブジェクトを削除する
	for (GameObject* gameObject : m_SceneGameObjects) {
		GameRuntime::DestroyObject(gameObject);
	}
	m_SceneGameObjects.clear();
}
