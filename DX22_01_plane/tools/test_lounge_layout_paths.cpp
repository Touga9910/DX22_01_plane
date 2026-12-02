#include "../RewardFieldLayout.h"
#include "../RouteVisualPath.h"
#include "../RunMap.h"
#include <cassert>
#include <iostream>

namespace
{
    float PointPathDistanceSquared(RouteVisualPath::Point p, const std::array<RouteVisualPath::Point,65>& curve)
    {
        float best=1.0e20f;
        for (std::size_t i=1;i<curve.size();++i)
        {
            const auto a=curve[i-1],b=curve[i];
            const float dx=b.x-a.x,dy=b.y-a.y,denom=dx*dx+dy*dy;
            const float t=denom>0 ? std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/denom,0.0f,1.0f) : 0.0f;
            const float x=p.x-a.x-t*dx,y=p.y-a.y-t*dy;
            best=(std::min)(best,x*x+y*y);
        }
        return best;
    }

    bool Crosses(RouteVisualPath::Point a,RouteVisualPath::Point b,
        RouteVisualPath::Point c,RouteVisualPath::Point d)
    {
        const auto side=[](auto p,auto q,auto r) { return (q.x-p.x)*(r.y-p.y)-(q.y-p.y)*(r.x-p.x); };
        return side(a,b,c)*side(a,b,d)<-0.0001f && side(c,d,a)*side(c,d,b)<-0.0001f;
    }

    void CheckMapCurves()
    {
        using namespace RouteVisualPath;
        for (unsigned seed=0;seed<100;++seed)
        {
            RunMap map; map.Generate(seed);
            struct Edge { int from,to,floor; std::array<Point,65> curve; };
            std::vector<Edge> edges;
            const float laneWidth=350.0f/map.CenterLane();
            for (const auto& node:map.Nodes()) for (int target:node.next)
            {
                const auto* next=map.Node(target);
                edges.push_back({node.id,target,node.floor,MapCurve(seed,node.floor,
                    {laneWidth*node.lane,-115.0f*(node.floor-map.StartArea())},
                    {laneWidth*next->lane,-115.0f*(next->floor-map.StartArea())})});
            }
            for (const auto& edge:edges)
            {
                for (std::size_t i=1;i<edge.curve.size();++i)
                    assert(edge.curve[i].y<=edge.curve[i-1].y);
                for (float rowHeight:{115.0f,610.0f/(map.AreaCount()+3)})
                for (const Point origin:{Point{0,0},Point{230,95}})
                {
                    const float scale=0.75f;
                    const Point offset{origin.x+180*scale,
                        origin.y+(45+(map.AreaCount()+1)*rowHeight)*scale};
                    const auto screen=Transform(edge.curve,offset,{scale,rowHeight/115.0f*scale});
                    const auto begin=Sample(screen,0),end=Sample(screen,1);
                    assert(std::hypot(begin.x-screen.front().x,begin.y-screen.front().y)<0.001f);
                    assert(std::hypot(end.x-screen.back().x,end.y-screen.back().y)<0.001f);
                    for (int frame=0;frame<=90;++frame)
                    {
                        const float t=frame/90.0f,ease=t*t*(3-2*t);
                        assert(PointPathDistanceSquared(Sample(screen,ease),screen)<0.0001f);
                    }
                }
            }
            // Distinct neighbouring routes must remain distinguishable. Shared
            // node endpoints deliberately merge beneath their node artwork.
            for (std::size_t a=0;a<edges.size();++a) for (std::size_t b=a+1;b<edges.size();++b)
            {
                const auto& first=edges[a]; const auto& second=edges[b];
                if (first.floor!=second.floor) continue;
                const bool left=first.curve.front().x<=second.curve.front().x &&
                    first.curve.back().x<=second.curve.back().x;
                const bool right=first.curve.front().x>=second.curve.front().x &&
                    first.curve.back().x>=second.curve.back().x;
                assert(left || right);
                for (std::size_t i=0;i<first.curve.size();++i)
                {
                    assert(first.curve[i].y==second.curve[i].y);
                    if (left) assert(first.curve[i].x<=second.curve[i].x+0.001f);
                    if (right) assert(first.curve[i].x+0.001f>=second.curve[i].x);
                }
                if (first.from==second.from || first.to==second.to) continue;
                for (std::size_t i=1;i<first.curve.size();++i)
                for (std::size_t j=1;j<second.curve.size();++j)
                    assert(!Crosses(first.curve[i-1],first.curve[i],second.curve[j-1],second.curve[j]));
            }
        }
    }
}
/// <summary>
/// 斜めから見たフィールドへの収まりと、シードから再現可能なルート線を検証する。
/// </summary>
int main()
{
    using namespace RewardFieldLayout;
    for (const auto quad : {std::array<Point,4>{{{80,120},{1500,120},{1500,820},{80,820}}},
        std::array<Point,4>{{{200,180},{1400,120},{1500,800},{100,860}}}})
    {
        const auto b=Fit(quad);
        assert(b.valid && b.width>0 && b.height>0);
        const auto old=Fit(quad,1448,1086);
        assert(b.width/CanvasWidth > old.width/1448.0f * 1.10f);
        for(float x:{b.left,b.left+b.width})for(float y:{b.top,b.top+b.height})assert(Inside(quad,{x,y}));
        // Entire logical canvas includes every reward item from header to skip.
        assert(std::abs(b.width/b.height-CanvasWidth/CanvasHeight)<0.0001f);
    }
    assert(!Fit({}).valid);
    auto first=RouteVisualPath::Curve(123,4,7,{0,0},{0,115});
    bool changed=false;
    for(unsigned seed=0;seed<100;++seed)
    {
        const auto a=RouteVisualPath::Curve(seed,4,7,{0,0},{350,115});
        const auto b=RouteVisualPath::Curve(seed,4,7,{0,0},{350,115});
        const auto other=RouteVisualPath::Curve(seed+1,4,7,{0,0},{350,115});
        assert(a.front().x==0 && a.back().x==350 && a.back().y==115);
        for(int i=0;i<65;++i){assert(a[i].x==b[i].x && a[i].y==b[i].y);changed|=a[i].x!=other[i].x;}
        assert(std::abs(a[32].x*115-a[32].y*350)>1); // non-straight
        const auto dashes=RouteVisualPath::Dashes(a,1);
        assert(!dashes.empty());
        bool gap=false;
        for(std::size_t i=0;i<dashes.size();++i)
        {
            const auto d=dashes[i];
            assert(std::hypot(d.to.x-d.from.x,d.to.y-d.from.y)<=11.001f);
            if(i)gap|=std::hypot(d.from.x-dashes[i-1].to.x,d.from.y-dashes[i-1].to.y)>1;
        }
        assert(gap);
    }
    assert(changed && std::abs(first[32].x)>1);
    RunMap map;
    map.Generate(87123);
    const auto restored=RunMap::Restore(map.Save());
    assert(map.Seed()==restored.Seed());
    const auto& node=map.Nodes().front();
    for(int target:node.next)
    {
        const auto a=RouteVisualPath::Curve(map.Seed(),node.id,target,{0,0},{350,115});
        const auto b=RouteVisualPath::Curve(restored.Seed(),node.id,target,{0,0},{350,115});
        for(int i=0;i<65;++i)assert(a[i].x==b[i].x && a[i].y==b[i].y);
        const auto mapBefore=RouteVisualPath::MapCurve(map.Seed(),node.floor,{0,0},{350,115});
        const auto mapAfter=RouteVisualPath::MapCurve(restored.Seed(),node.floor,{0,0},{350,115});
        for(int i=0;i<65;++i)assert(mapBefore[i].x==mapAfter[i].x && mapBefore[i].y==mapAfter[i].y);
    }
    CheckMapCurves();
    std::cout<<"Projected field fit, deterministic seeded curves and dashed segments passed\n";
}
