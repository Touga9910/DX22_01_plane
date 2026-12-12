#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace RewardFieldLayout
{
    constexpr float CanvasWidth = 1448.0f;
    constexpr float CanvasHeight = 800.0f;
    constexpr float RelicCanvasHeight = 680.0f;
    constexpr float NormalCardTop = 194.0f;
    constexpr float NormalCardWidth = 252.0f;
    constexpr float NormalCardHeight = NormalCardWidth * 4.0f / 3.0f;
    constexpr float MenuLeft = 302.0f;
    constexpr float MenuWidth = 844.0f;
    constexpr float MenuTop = 226.0f;
    constexpr float MenuRowHeight = 112.0f;
    constexpr float MenuRowGap = 20.0f;
    constexpr float NormalHintTop = 644.0f;
    constexpr float NormalSkipTop = 700.0f;
    constexpr float NormalSkipHeight = 64.0f;
    constexpr float NormalOfferFont = 26.5f;
    constexpr float ClothInset = 4.0f; // 中央ポケットの切欠き3.75より内側へ収める。
    constexpr float FrameLeft = 92.0f;
    constexpr float FrameTop = 50.0f;
    constexpr float FrameRight = 1356.0f;
    constexpr float FrameBottomInset = 2.0f;
    struct Point { float x=0,y=0; };
    struct Bounds { float left=0,top=0,width=0,height=0; bool valid=false; };
    /// <summary>
    /// 辺ごとの外積の向きを比較して、点が四角形の内側にあるかを判定する。
    /// </summary>
    inline bool Inside(const std::array<Point,4>& quad, Point p)
    {
        bool positive=false,negative=false;
        for (int i=0;i<4;++i)
        {
            const auto a=quad[i],b=quad[(i+1)%4];
            const float cross=(b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
            positive|=cross>0.01f; negative|=cross<-0.01f;
        }
        return !(positive&&negative);
    }
    /// <summary>
    /// 四角形の中心と辺を基準に、指定した縦横比の矩形を収める。
    /// </summary>
    inline Bounds FitRectangle(const std::array<Point,4>& quad, float width, float height)
    {
        Point center{};
        float minX=quad[0].x,maxX=minX,minY=quad[0].y,maxY=minY;
        for (const auto p:quad)
        {
            if (!std::isfinite(p.x)||!std::isfinite(p.y)) return {};
            center.x+=p.x*0.25f; center.y+=p.y*0.25f;
            minX=(std::min)(minX,p.x);maxX=(std::max)(maxX,p.x);
            minY=(std::min)(minY,p.y);maxY=(std::max)(maxY,p.y);
        }
        float low=0,high=(std::min)((maxX-minX)/width,(maxY-minY)/height);
        for (int i=0;i<28;++i)
        {
            const float scale=(low+high)*0.5f;
            bool inside=true;
            for(float x:{-1.0f,1.0f}) for(float y:{-1.0f,1.0f})
                inside&=Inside(quad,{center.x+x*width*scale*.5f,center.y+y*height*scale*.5f});
            if(inside)low=scale;else high=scale;
        }
        low*=0.98f; // 投影されたラシャの内側に少し余白を残す
        return {center.x-width*low*.5f,center.y-height*low*.5f,width*low,height*low,low>0.001f};
    }
    /// <summary>
    /// 影・枠線・AAを含む実描画範囲をクロス内へ収め、既存のCanvas座標へ戻す。
    /// </summary>
    inline Bounds Fit(const std::array<Point,4>& quad, float width=CanvasWidth, float height=CanvasHeight)
    {
        if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=FrameTop+FrameBottomInset)return {};
        const float horizontalScale=width/CanvasWidth;
        const float contentLeft=FrameLeft*horizontalScale;
        const float contentWidth=(FrameRight-FrameLeft)*horizontalScale;
        const auto frame=FitRectangle(quad,contentWidth,height-FrameTop-FrameBottomInset);
        if(!frame.valid)return {};
        const float scale=frame.width/contentWidth;
        return {frame.left-contentLeft*scale,frame.top-FrameTop*scale,
            width*scale,height*scale,true};
    }
}
