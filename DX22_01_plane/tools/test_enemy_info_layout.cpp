#include "EnemyInfoLayout.h"
#include "BattleHandLayout.h"
#include "BattleHudReservations.h"
#include "CombatOverlayDrawing.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
    /// <summary>
    /// 配置の検査に失敗したとき、説明を表示してテストを終了する。
    /// </summary>
    void Check(bool value, const char* message)
    {
        if (!value) { std::cerr << message << '\n'; std::exit(1); }
    }

    /// <summary>
    /// 二つの座標のx成分とy成分が一致するかを返す。
    /// </summary>
    bool Equal(const ImVec2& a, const ImVec2& b)
    {
        return a.x == b.x && a.y == b.y;
    }

    bool Overlaps(const ImVec4& a, const ImVec4& b)
    {
        return a.x < b.z && a.z > b.x && a.y < b.w && a.w > b.y;
    }

    void CheckResourcePlacement()
    {
        using namespace CombatOverlayDrawing;
        const float fullRowWidth = 4 * kResourceBadgeWidth + 24.0f + 3 * kCombatIconSpacing;
        for (const auto screen : {ImVec2(1280, 720), ImVec2(1920, 1080), ImVec2(1000, 600)})
        for (const auto origin : {ImVec2(0, 0), ImVec2(211, 87)})
        for (float hidden : {0.0f, 0.5f, 1.0f})
        {
            const float safeTop = origin.y + BattleViewportLayout::Calculate(screen.x, screen.y).stageTop;
            // A measured caller-supplied ready panel is authoritative; both
            // enemy information and resource placement reserve this exact box.
            std::optional<ImVec4> ready;
            if (hidden == 1.0f) ready = ImVec4(origin.x + screen.x * 0.3f, origin.y + screen.y - 82,
                origin.x + screen.x * 0.7f, origin.y + screen.y - 16);
            const auto reserved = BattleHudReservations::Calculate(origin, screen, 7, hidden, ready);
            if (ready) Check(reserved.back().x == ready->x && reserved.back().y == ready->y &&
                reserved.back().z == ready->z && reserved.back().w == ready->w,
                "Ready panel reservation must preserve the caller's measured rectangle");
            const ImVec2 railPoints[] = {
                {origin.x + 3, origin.y + screen.y * 0.5f},
                {origin.x + screen.x - 3, origin.y + screen.y * 0.5f},
                {origin.x + screen.x * 0.5f, safeTop + 3},
                {origin.x + screen.x * 0.5f, origin.y + screen.y - 3},
            };
            for (const ImVec2 row : {ImVec2(kResourceBadgeWidth,kResourceBadgeHeight),
                ImVec2(kCombatIconSize+24.0f,kResourceBadgeHeight),ImVec2(fullRowWidth,kResourceBadgeHeight),
                ImVec2((std::max)(190.0f,fullRowWidth),kResourceBadgeHeight+23.0f),ImVec2(190,20)})
            for (const ImVec2& ball : railPoints)
            {
                const auto placement = BattleHudReservations::PlacePlayerResources(origin, screen,
                    safeTop, ball, 14, row, reserved);
                Check(!placement.hidden,
                    "One-axis and four-axis resources must remain visible beside every rail");
                const ImVec4 frame{placement.position.x - 4, placement.position.y - 4,
                    placement.position.x + row.x + 4, placement.position.y + row.y + 4};
                Check(frame.x >= origin.x + 2 && frame.y >= safeTop &&
                    frame.z <= origin.x + screen.x - 2 && frame.w <= origin.y + screen.y - 2,
                    "Resource rows must fit completely inside the viewport and below the top HUD");
                for (const ImVec4& region : reserved)
                    Check(!Overlaps(frame, region),
                        "Resource rows must not overlap the hand, piles, or ready panel");
                Check(!Overlaps(frame, {ball.x - 14, ball.y - 14, ball.x + 14, ball.y + 14}),
                    "A resource row moved from a rail must not cover the player ball");
                const auto repeated = BattleHudReservations::PlacePlayerResources(origin, screen,
                    safeTop, ball, 14, row, reserved);
                Check(Equal(placement.position, repeated.position),
                    "Resource relocation must remain deterministic");
            }
        }
        Check(BattleHudReservations::PlacePlayerResources({0, 0}, {800, 600}, 40,
            {400, 300}, 14, {fullRowWidth, kResourceBadgeHeight}, {{0, 0, 800, 600}}).hidden,
            "A fully covered viewport must not draw resources through another UI");
    }

    void CheckSummaryPlacement()
    {
        using namespace CombatOverlayDrawing;
        const EnemyInfoLayout::BodyRegions empty;
        const auto original=BattleHudReservations::PlaceShotSummary({0,0},{1280,720},54,{350,62},{},empty);
        Check(!original.hidden && Equal(original.position,{904,270}),
            "An unobstructed shot result must retain its familiar right-side position");
        for (const ImVec2 screen:{ImVec2(1280,720),ImVec2(1920,1080),ImVec2(1000,600)})
        for (const ImVec2 origin:{ImVec2(0,0),ImVec2(211,87)})
        for (float hidden:{0.0f,1.0f})
        for (const ImVec2 size:{ImVec2(250,40),ImVec2(398,84),ImVec2(520,106),ImVec2(640,158)})
        {
            const float safeTop=origin.y+BattleViewportLayout::Calculate(screen.x,screen.y).stageTop;
            std::optional<ImVec4> ready;
            if (hidden==1) ready=ImVec4(origin.x+screen.x*.3f,origin.y+screen.y-82,
                origin.x+screen.x*.7f,origin.y+screen.y-16);
            const auto hud=BattleHudReservations::Calculate(origin,screen,7,hidden,ready);
            const ImVec4 tank{origin.x+screen.x-180,origin.y+270,origin.x+screen.x-100,origin.y+330};
            const ImVec2 player{origin.x+screen.x*.55f,origin.y+screen.y*.72f};
            const EnemyInfoLayout::BodyRegions bodies{
                {1,tank},
                {2,{origin.x+screen.x*.3f-20,origin.y+screen.y*.52f-20,
                    origin.x+screen.x*.3f+20,origin.y+screen.y*.52f+20}},
                {3,{player.x-18,player.y-18,player.x+18,player.y+18}},
            };
            const auto summary=BattleHudReservations::PlaceShotSummary(origin,screen,safeTop,size,hud,bodies);
            Check(!summary.hidden && summary.moved,
                "A shot result covering the right-side tank must move to visible free space");
            const ImVec4 box{summary.position.x,summary.position.y,
                summary.position.x+size.x,summary.position.y+size.y};
            Check(box.x>=origin.x && box.y>=safeTop && box.z<=origin.x+screen.x && box.w<=origin.y+screen.y,
                "Every shot-result size must remain inside the safe viewport");
            for (const auto& [key,body]:bodies)
                Check(!Overlaps(box,body),"Shot results must not cover a projected enemy or player body");
            for (const auto& region:hud)
                Check(!Overlaps(box,region),"Shot results must avoid the hand, piles and measured ready panel");

            auto withSummary=hud;
            withSummary.push_back(box); // The identical box is shared with both overlay callers.
            EnemyInfoLayout enemyLayout(origin,screen,safeTop,bodies,withSummary);
            const ImVec2 tankCenter{(tank.x+tank.z)*.5f,(tank.y+tank.w)*.5f};
            const auto intent=enemyLayout.Resolve({tankCenter.x-kCombatIconSize*.5f,tank.y-kCombatIconSize-7},
                kCombatIconSize,kCombatIconSize,true,1,tankCenter,40);
            Check(!intent.hidden,"The tank's next-action icon must remain readable beside the relocated result");
            Check(!Overlaps({intent.position.x,intent.position.y,
                intent.position.x+kCombatIconSize,intent.position.y+kCombatIconSize},box),
                "Enemy intent must respect the exact rectangle used to draw the shot result");
            const auto resources=BattleHudReservations::PlacePlayerResources(origin,screen,safeTop,
                player,14,{4*kResourceBadgeWidth+24+3*kCombatIconSpacing,kResourceBadgeHeight},withSummary);
            Check(!resources.hidden && !Overlaps({resources.position.x,resources.position.y,
                resources.position.x+4*kResourceBadgeWidth+24+3*kCombatIconSpacing,
                resources.position.y+kResourceBadgeHeight},box),
                "Player resources must use the same shot-result reservation");
        }
        EnemyInfoLayout::BodyRegions dense;
        for (int row=0;row<3;++row) for (int column=0;column<4;++column)
        {
            const float x=260.0f+column*240.0f,y=190.0f+row*95.0f;
            dense.push_back({static_cast<std::uintptr_t>(1+row*4+column),{x-25,y-25,x+25,y+25}});
        }
        const auto denseHud=BattleHudReservations::Calculate({0,0},{1280,720},5,0);
        const auto denseSummary=BattleHudReservations::PlaceShotSummary({0,0},{1280,720},54,{398,84},denseHud,dense);
        Check(!denseSummary.hidden,"A dense twelve-ball board must still show results when a safe area remains");
        const ImVec4 denseBox{denseSummary.position.x,denseSummary.position.y,
            denseSummary.position.x+398,denseSummary.position.y+84};
        for (const auto& [key,body]:dense)
            Check(!Overlaps(denseBox,body),"Dense-board results must preserve every target body");
        Check(BattleHudReservations::PlaceShotSummary({0,0},{800,600},54,{350,62},{{0,0,800,600}},empty).hidden,
            "If no safe area remains, shot results must not hide a target or another UI");
    }

    void CheckMultiDefeatBannerPlacement()
    {
        const EnemyInfoLayout::BodyRegions empty;
        // Sizes include the measured frame, pop growth, side strokes and line thickness.
        for (const ImVec2 screen:{ImVec2(1280,720),ImVec2(1600,900),ImVec2(1920,1080),ImVec2(1000,600)})
        for (const ImVec2 origin:{ImVec2(0,0),ImVec2(211,87)})
        for (float hidden:{0.0f,1.0f})
        for (const ImVec2 size:{ImVec2(324,50),ImVec2(460,66)})
        for (bool debugPosition:{false,true})
        {
            const float safeTop=origin.y+BattleViewportLayout::Calculate(screen.x,screen.y).stageTop;
            const ImVec2 center(origin.x+screen.x*(debugPosition?.7f:.5f),origin.y+(debugPosition?250.0f:94.0f));
            const ImVec2 preferred(center.x-size.x*.5f,center.y-size.y*.5f);
            std::optional<ImVec4> ready;
            if(hidden==1) ready=ImVec4(origin.x+screen.x*.3f,origin.y+screen.y-82,
                origin.x+screen.x*.7f,origin.y+screen.y-16);
            auto reserved=BattleHudReservations::Calculate(origin,screen,7,hidden,ready);
            const ImVec4 summary(origin.x+(screen.x-640)*.5f,center.y-24,
                origin.x+(screen.x+640)*.5f,center.y+134);
            Check(Overlaps({preferred.x,preferred.y,preferred.x+size.x,preferred.y+size.y},summary),
                "The multi-break regression must actually begin behind the long shot result");
            reserved.push_back(summary);
            EnemyInfoLayout layout(origin,screen,safeTop,empty,reserved);
            const auto placed=layout.Resolve(preferred,size.x,size.y,false,0,center,0);
            Check(!placed.hidden,"A multi-break banner must move into an exposed safe region when one exists");
            const ImVec4 bounds(placed.position.x,placed.position.y,
                placed.position.x+size.x,placed.position.y+size.y);
            for(const auto& region:reserved)
                Check(!Overlaps(bounds,region),"The whole multi-break visual must avoid shot result and fixed HUD");
            Check(bounds.x>=origin.x && bounds.z<=origin.x+screen.x && bounds.y>=safeTop && bounds.w<=origin.y+screen.y,
                "Multi-break side decorations must remain inside the safe viewport");
        }
        EnemyInfoLayout clear({0,0},{1280,720},54,empty);
        Check(Equal(clear.Resolve({478,69},324,50,false,0,{640,94},0).position,{478,69}),
            "Without an obstruction the multi-break banner must retain its familiar centre");
        EnemyInfoLayout covered({0,0},{1280,720},54,empty,{{0,0,1280,720}});
        Check(covered.Resolve({478,69},324,50,false,0,{640,94},0).hidden,
            "When no safe region exists, only the low-priority banner drawing should yield");
    }

    void CheckTutorialMessagePlacement()
    {
        using namespace CombatOverlayDrawing;
        for (const ImVec2 screen : {ImVec2(1280,720), ImVec2(1920,1080), ImVec2(1000,600)})
        for (const ImVec2 origin : {ImVec2(0,0), ImVec2(211,87)})
        for (float hidden : {0.0f,0.5f,1.0f})
        // Single-line WatchShot, wrapped completion text, and a larger-font completion panel.
        for (const ImVec2 messageSize : {ImVec2(310,34), ImVec2(444,114), ImVec2(444,174)})
        {
            const float safeTop = origin.y + BattleViewportLayout::Calculate(screen.x,screen.y).stageTop;
            std::optional<ImVec4> ready;
            if (hidden == 1)
                ready = ImVec4(origin.x+screen.x*.3f,origin.y+screen.y-82,
                    origin.x+screen.x*.7f,origin.y+screen.y-16);
            auto reserved = BattleHudReservations::Calculate(origin,screen,7,hidden,ready);
            // The left rail tank lies beneath the previous fixed guide rectangle.
            const ImVec4 tank{origin.x+18,safeTop+12,origin.x+180,safeTop+104};
            const ImVec2 player{origin.x+screen.x*.56f,origin.y+screen.y*.58f};
            const EnemyInfoLayout::BodyRegions bodies{
                {1,tank}, {2,{player.x-20,player.y-20,player.x+20,player.y+20}}};
            const auto summary = BattleHudReservations::PlaceShotSummary(origin,screen,safeTop,
                {398,84},reserved,bodies);
            Check(!summary.hidden,"The tutorial must retain the shot result when both panels can fit");
            const ImVec4 summaryBox{summary.position.x,summary.position.y,
                summary.position.x+398,summary.position.y+84};
            reserved.push_back(summaryBox);
            const auto guide = BattleHudReservations::PlaceTutorialMessage(origin,screen,safeTop,
                messageSize,reserved,bodies);
            Check(!guide.hidden && guide.moved,
                "WatchShot and completion guides must move away from the left-rail tank");
            const ImVec4 box{guide.position.x,guide.position.y,
                guide.position.x+messageSize.x,guide.position.y+messageSize.y};
            Check(box.x>=origin.x && box.y>=safeTop && box.z<=origin.x+screen.x && box.w<=origin.y+screen.y,
                "Measured tutorial messages must stay inside the safe viewport");
            for (const auto& region : reserved)
                Check(!Overlaps(box,region),"Tutorial messages must avoid hand, ready panel, piles and shot result");
            for (const auto& [key,body] : bodies)
                Check(!Overlaps(box,body),"Tutorial messages must not cover projected enemy or player bodies");
            const auto repeated = BattleHudReservations::PlaceTutorialMessage(origin,screen,safeTop,
                messageSize,reserved,bodies);
            Check(Equal(guide.position,repeated.position),"Tutorial placement must be deterministic within a frame");

            reserved.push_back(box); // The drawing rectangle is authoritative for all later overlays.
            EnemyInfoLayout enemyLayout(origin,screen,safeTop,bodies,reserved);
            const ImVec2 tankCenter{(tank.x+tank.z)*.5f,(tank.y+tank.w)*.5f};
            const auto intent = enemyLayout.Resolve({tankCenter.x-kCombatIconSize*.5f,tank.y-kCombatIconSize-7},
                kCombatIconSize,kCombatIconSize,true,1,tankCenter,46);
            Check(!intent.hidden && !Overlaps(box,{intent.position.x,intent.position.y,
                intent.position.x+kCombatIconSize,intent.position.y+kCombatIconSize}),
                "The tank's sword intent must remain visible outside the exact tutorial rectangle");
            const auto resources = BattleHudReservations::PlacePlayerResources(origin,screen,safeTop,
                player,20,{4*kResourceBadgeWidth+24+3*kCombatIconSpacing,kResourceBadgeHeight},reserved);
            Check(!resources.hidden && !Overlaps(box,{resources.position.x,resources.position.y,
                resources.position.x+4*kResourceBadgeWidth+24+3*kCombatIconSpacing,
                resources.position.y+kResourceBadgeHeight}),
                "Player resources must reserve the same tutorial message rectangle");
        }
        const EnemyInfoLayout::BodyRegions empty;
        Check(BattleHudReservations::PlaceTutorialMessage({0,0},{800,600},54,{444,174},
            {{0,0,800,600}},empty).hidden,
            "Without safe space, the tutorial message must yield instead of covering a target or control");
    }

    void CheckFloatingFeedbackPlacement()
    {
        const ImVec2 size{190,24}; // An Anchor event with its collision-reason suffix.
        const auto plain = BattleHudReservations::PlaceFloatingFeedback({0,0},{1280,720},
            {400,240},size,false,{},{});
        Check(!plain.hidden && Equal(plain.position,{400,240}),
            "An unobstructed floating event must keep its original position");
        const auto topHud = BattleHudReservations::Calculate({0,0},{1280,720},0,1);
        const float topBarBottom = BattleViewportLayout::Calculate(1280,720).hudHeight;
        const auto belowBar = BattleHudReservations::PlaceFloatingFeedback({0,0},{1280,720},
            {400,28},{100,20},false,topHud,{});
        Check(!belowBar.hidden && belowBar.bounds.y >= topBarBottom,
            "Floating text near the upper clamp must move below the actual shared top-bar height");
        for (bool followsTarget : {false,true})
        {
            const std::vector<ImVec4> lowerScreen{{0,300,1000,600}};
            const auto escaped = BattleHudReservations::PlaceFloatingFeedback({0,0},{1000,600},
                {400,520},size,followsTarget,lowerScreen,{});
            Check(!escaped.hidden && !Overlaps(escaped.bounds,lowerScreen[0]),
                "When every original local offset lies under the hand, floating text must escape above its edge");
        }
        for (const ImVec2 screen : {ImVec2(1280,720),ImVec2(1000,600)})
        for (const ImVec2 origin : {ImVec2(0,0),ImVec2(211,87)})
        for (int count : {5,7})
        for (float hidden : {0.0f,0.5f,0.95f,1.0f})
        {
            std::optional<ImVec4> ready;
            if (hidden == 1)
                ready = ImVec4(origin.x+screen.x*.3f,origin.y+screen.y-82,
                    origin.x+screen.x*.7f,origin.y+screen.y-16);
            auto hud = BattleHudReservations::Calculate(origin,screen,count,hidden,ready);
            // Both shared results and the guide are fixed UI for floating text.
            hud.emplace_back(origin.x+screen.x-360,origin.y+270,
                origin.x+screen.x-26,origin.y+354);
            hud.emplace_back(origin.x+12,origin.y+58,origin.x+456,origin.y+172);
            std::vector<ImVec4> occupied;
            const ImVec2 preferred{origin.x+screen.x*.5f-size.x*.5f,origin.y+screen.y-32};
            for (const ImVec2 textSize : {size,ImVec2(144,24)})
            {
                const auto event = BattleHudReservations::PlaceFloatingFeedback(origin,screen,
                    preferred,textSize,false,hud,occupied);
                Check(!event.hidden,"Two Anchor events must remain visible while the hand returns");
                for (const auto& region : hud)
                    Check(!Overlaps(event.bounds,region),
                        "Floating event backgrounds must avoid hand hover, piles, ready, guide and shot result");
                const auto repeated = BattleHudReservations::PlaceFloatingFeedback(origin,screen,
                    preferred,textSize,false,hud,occupied);
                Check(Equal(event.position,repeated.position),"Floating event placement must be deterministic");
                hud.push_back(event.bounds);
            }
        }
        const auto first = BattleHudReservations::PlaceFloatingFeedback({0,0},{1280,720},
            {400,240},size,false,{},{});
        const auto later = BattleHudReservations::PlaceFloatingFeedback({0,0},{1280,720},
            {400,240},size,false,{first.bounds},{});
        Check(!later.hidden && !Overlaps(first.bounds,later.bounds),
            "Later lower-priority events must respect the earlier damage or defeat label");
        // The replay produces a defeat, damage, two enemy Anchor events and
        // accumulated Anchor while the hand returns. Their local candidates
        // all share the narrow strip above the protected hovered-card bounds.
        for (const ImVec2 screen : {ImVec2(1600,900),ImVec2(1280,720)})
        for (const ImVec2 origin : {ImVec2(0,0),ImVec2(211,87)})
        {
            auto hud = BattleHudReservations::Calculate(origin,screen,5,0);
            const auto hand = BattleHandLayout::Calculate(screen.x,screen.y,5);
            const float handTop = origin.y + hand.cardBottom - hand.cardHeight - hand.hoverTopAllowance;
            const ImVec2 preferred(origin.x + screen.x*.5f - 80,handTop + 8);
            const std::array<ImVec2,5> textSizes = {
                ImVec2(120,29),ImVec2(60,21),ImVec2(190,24),ImVec2(190,24),ImVec2(144,24)};
            std::vector<ImVec4> labels;
            ImVec2 defeatPosition;
            for (std::size_t index = 0; index < textSizes.size(); ++index)
            {
                const auto padding = index == 0 ? ImVec2(7,4) : ImVec2(5,3);
                const auto event = BattleHudReservations::PlaceFloatingFeedback(origin,screen,
                    preferred,textSizes[index],index == 1,hud,{},padding);
                Check(!event.hidden,
                    "The five simultaneous defeat, damage and Anchor labels must all fit above the returning hand");
                Check(event.bounds.w <= handTop,
                    "Clustered labels must escape above the actual hovered-card top edge");
                for (const auto& region : hud)
                    Check(!Overlaps(event.bounds,region),
                        "Every later label must avoid fixed HUD and the earlier higher-priority labels");
                if (index == 0) defeatPosition = event.position;
                labels.push_back(event.bounds);
                hud.push_back(event.bounds);
            }
            const auto defeatAgain = BattleHudReservations::PlaceFloatingFeedback(origin,screen,
                preferred,textSizes[0],false,
                BattleHudReservations::Calculate(origin,screen,5,0),{},{7,4});
            Check(Equal(defeatPosition,defeatAgain.position),
                "Placing lower-priority labels must not move the first defeat label");
            for (std::size_t firstIndex = 0; firstIndex < labels.size(); ++firstIndex)
            for (std::size_t nextIndex = firstIndex + 1; nextIndex < labels.size(); ++nextIndex)
                Check(!Overlaps(labels[firstIndex],labels[nextIndex]),
                    "The whole replay label cluster must remain pairwise disjoint");
        }
        const auto onlySlot = BattleHudReservations::PlaceFloatingFeedback({0,0},{320,160},
            {90,65},{120,24},false,{{0,0,320,60},{0,96,320,160}},{});
        Check(!onlySlot.hidden,"The first priority label must fit in the single exposed strip");
        Check(BattleHudReservations::PlaceFloatingFeedback({0,0},{320,160},
            {90,65},{120,24},false,
            {{0,0,320,60},{0,96,320,160},onlySlot.bounds},{}).hidden,
            "A later label must yield when protecting the earlier label leaves no readable slot");
        Check(!BattleHudReservations::PlaceFloatingFeedback({0,0},{800,600},{300,220},size,false,
            {},{{0,0,800,600}}).hidden,
            "Crowded world annotations must retain the established least-overlap fallback");
        Check(BattleHudReservations::PlaceFloatingFeedback({0,0},{800,600},{300,220},size,false,
            {{0,0,800,600}},{}).hidden,
            "Even a priority label must yield if no position avoids fixed controls");
        Check(BattleHudReservations::PlaceFloatingFeedback({0,0},{100,80},{20,30},size,false,{},{}).hidden,
            "Oversized floating text must not clamp with inverted viewport bounds");
    }
}

/// <summary>
/// 敵の情報表示が盤面上の予約領域や球を避けて配置され、再現性を保つことを検証する。
/// </summary>
int main()
{
    const EnemyInfoLayout::BodyRegions empty;
    EnemyInfoLayout layout({0, 0}, {800, 600}, 40, empty);
    const ImVec2 base(300, 200);
    const ImVec2 ball(310, 140);
    const auto first = layout.Resolve(base, 20, 20, true, 1, ball, 14);
    Check(!first.hidden && !first.moved && Equal(first.position, base),
        "An unobstructed panel must stay at its base position");

    const auto second = layout.Resolve(base, 20, 20, true, 2, ball, 14);
    Check(!second.hidden && second.moved && second.position.y < base.y,
        "A reserved panel must move the next panel upward first");
    Check(second.position.y + 20 + 4 + 2 <= first.position.y - 4,
        "Panel frames must keep the original padding and gap");

    EnemyInfoLayout nextFrame({0, 0}, {800, 600}, 40, empty);
    Check(Equal(nextFrame.Resolve(base, 20, 20, true, 1, ball, 14).position, base),
        "Placement reservations must not leak into the next frame");

    const EnemyInfoLayout::BodyRegions bodies{{1, {290, 190, 330, 230}}};
    EnemyInfoLayout ownBody({0, 0}, {800, 600}, 40, bodies);
    Check(!ownBody.Resolve(base, 20, 20, true, 1, ball, 14).hidden,
        "An enemy's own body is excluded from obstruction tests");
    EnemyInfoLayout otherBody({0, 0}, {800, 600}, 40, bodies);
    const auto obstructed = otherBody.Resolve(base, 20, 20, true, 2, ball, 14);
    Check(obstructed.hidden || obstructed.moved,
        "Another enemy's body must prevent use of the overlapping base position");

    EnemyInfoLayout offsetViewport({100, 50}, {640, 480}, 120, empty);
    Check(Equal(offsetViewport.ClampHoverPosition({-1000, -1000}, 20, 30), {106, 124}),
        "Hover panels must respect viewport origin and the safe top edge");
    Check(Equal(offsetViewport.ClampHoverPosition({10000, 10000}, 20, 30), {714, 494}),
        "Hover panels must respect the right and bottom edges");

    EnemyInfoLayout smallViewport({0, 0}, {80, 80}, 20, empty);
    Check(smallViewport.Resolve({30, 30}, 1000, 1000, false, 1, {40, 40}, 14).hidden,
        "When no candidate fits, preserve the hidden-info fallback");

    // The lower information starts behind the hand. Its old downward-only
    // search could never reveal it, even though the area above the hand is free.
    const std::vector<ImVec4> handRegion{{200, 350, 600, 595}};
    EnemyInfoLayout behindHand({0, 0}, {800, 600}, 40, empty, handRegion);
    const auto raised = behindHand.Resolve({354, 470}, 92, 45, false, 1, {400, 440}, 14);
    Check(!raised.hidden && raised.moved && raised.position.y + 45 + 4 + 2 <= 350,
        "A lower enemy panel must move above the hand rather than hide behind it");
    Check(raised.link.start.x != raised.link.end.x || raised.link.start.y != raised.link.end.y,
        "A panel moved to a protected boundary must retain its enemy connector");
    Check(raised.link.end.y == raised.position.y + 45 + 4,
        "A lower panel moved above the enemy must connect to its near edge, not cross its own contents");
    const auto hover = behindHand.ClampHoverPosition({354, 470}, 92, 45);
    Check(hover.y + 45 + 4 + 2 <= 350,
        "Hovered enemy details must also avoid the hand");

    const std::vector<ImVec4> lowerCorner{{0, 400, 85, 600}};
    EnemyInfoLayout besidePile({0, 0}, {800, 600}, 40, empty, lowerCorner);
    const auto pileAvoided = besidePile.Resolve({10, 550}, 92, 18, false, 1, {56, 520}, 14);
    Check(!pileAvoided.hidden && pileAvoided.position.x - 4 - 2 >= 85,
        "A nearby side boundary must keep enemy information outside a pile button");

    EnemyInfoLayout covered({0, 0}, {800, 600}, 40, empty, {{0, 40, 800, 600}});
    Check(covered.Resolve({350, 450}, 92, 45, false, 1, {400, 420}, 14).hidden,
        "A viewport with no exposed area must preserve the hidden-info fallback");

    EnemyInfoLayout shiftedHud({100, 50}, {640, 480}, 120, empty, {{200, 350, 700, 530}});
    const auto shifted = shiftedHud.ClampHoverPosition({300, 440}, 92, 45);
    Check(shifted.y + 45 + 4 + 2 <= 350 && shifted.x >= 106,
        "Protected boundaries must use screen coordinates with an offset viewport");

    for (const auto screen : {ImVec2(1280, 720), ImVec2(1920, 1080), ImVec2(1000, 600)})
    {
        for (int count : {3, 5, 7})
        {
            const auto shown = BattleHandLayout::Calculate(screen.x, screen.y, count);
            const auto hiding = BattleHandLayout::Calculate(screen.x, screen.y, count, 0.5f);
            const auto hidden = BattleHandLayout::Calculate(screen.x, screen.y, count, 1.0f);
            Check(shown.cardWidth > 0 && shown.cardsStartX >= 0 &&
                shown.cardsStartX + shown.cardsWidth <= screen.x &&
                shown.HasVisibleCards(screen.y, 0),
                "Shared hand geometry must contain every displayed offer");
            Check(hiding.cardBottom > shown.cardBottom &&
                !hidden.HasVisibleCards(screen.y, 1),
                "Protected card bounds must follow the hiding animation and disappear with the hand");
            const float enlargedTop = shown.cardBottom -
                shown.cardHeight * BattleHandLayout::HoverScale - BattleHandLayout::HoverLift;
            Check(shown.cardBottom - shown.cardHeight - shown.hoverTopAllowance <= enlargedTop,
                "Hand protection must include the top of an enlarged hovered card");
        }
    }

    CheckResourcePlacement();
    CheckSummaryPlacement();
    CheckMultiDefeatBannerPlacement();
    CheckTutorialMessagePlacement();
    CheckFloatingFeedbackPlacement();

    EnemyInfoLayout replayA({0, 0}, {800, 600}, 40, bodies);
    EnemyInfoLayout replayB({0, 0}, {800, 600}, 40, bodies);
    for (int index = 0; index < 20; ++index)
    {
        const ImVec2 position(280.0f + index * 4.0f, 180.0f + (index % 3) * 12.0f);
        const auto a = replayA.Resolve(position, 24, 20, index % 2 == 0, index + 1, ball, 14);
        const auto b = replayB.Resolve(position, 24, 20, index % 2 == 0, index + 1, ball, 14);
        Check(a.hidden == b.hidden && a.moved == b.moved && Equal(a.position, b.position)
            && Equal(a.link.start, b.link.start) && Equal(a.link.end, b.link.end),
            "Identical inputs and reservation order must produce identical placements");
        Check(std::isfinite(a.position.x) && std::isfinite(a.position.y),
            "Placement must remain finite even in dense arrangements");
    }
    std::cout << "EnemyInfoLayout: placement, reservations, body exclusion, bounds, fallback, determinism passed\n";
}
