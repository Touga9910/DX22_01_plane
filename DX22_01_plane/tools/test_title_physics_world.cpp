#include "../TitlePhysicsWorld.h"
#include "../ShotPowerRules.h"
#include "../TitleBreakShot.h"
#include <cassert>
#include <cmath>
#include <iostream>
/// <summary>
/// 一球だけ有効で、各球がテスト用の物理特性を持つタイトル用盤面を作る。
/// </summary>
TitlePhysicsWorld OneBall()
{
    TitlePhysicsWorld w;w.active.fill(false);w.active[0]=true;
    for(int i=0;i<16;++i)
    {
        auto& b=w.balls[i];b.id=i+1;b.status.radius=2.4f;b.status.mass=2;b.status.restitution=.8f;b.status.friction=.02f;
        b.position={-44,TableConfig::FIELD_HEIGHT,0};b.player=i==0;b.enemy=i!=0;
    }
    return w;
}

TitlePhysicsWorld BreakRack()
{
    auto world=OneBall();world.active.fill(true);world.breakFanEnabled=true;
    const float spacing=4.82f;int slot=1;
    for(int row=0;row<5;++row)for(int col=0;col<=row;++col)
    {
        auto& b=world.balls[slot++];b.status.mass=1;b.status.friction=.013f;b.status.restitution=.9f;
        b.position={19+row*spacing*.87f,TableConfig::FIELD_HEIGHT,(col-row*.5f)*spacing};
    }
    world.balls[0].position.z=-12.0f;
    return world;
}

void CheckVariedBreaks()
{
    std::mt19937 random(1205),replay(1205);
    std::array<std::array<DirectX::SimpleMath::Vector3,16>,64> results{};
    float minimumTravel=100000,minimumWidth=100000,minimumDifference=100000;
    int minimumMoved=15;
    for(std::size_t shot=0;shot<results.size();++shot)
    {
        auto world=BreakRack();auto& cue=world.balls[0];
        cue.velocity=TitleBreakShot::Velocity(cue.position,world.balls[1].position,random);
        const auto replayVelocity=TitleBreakShot::Velocity(cue.position,world.balls[1].position,replay);
        assert((cue.velocity-replayVelocity).LengthSquared()==0); // 検証時は同じseedで再現可能。
        const float speed=cue.velocity.Length();
        assert(cue.velocity.y==0);
        assert(speed>=ShotPowerRules::AtFraction(.93f)-.0001f&&speed<=ShotPowerRules::Maximum+.0001f);
        std::array<float,16> travel{};float peakWidth=0;
        for(int tick=0;tick<180;++tick)
        {
            const auto before=world.balls;const auto active=world.active;
            const auto advanced=world.Tick();assert(!advanced.limitReached&&advanced.advancedFraction>.99999);
            float left=1000,right=-1000;
            for(int i=0;i<16;++i)
            {
                const auto& b=world.balls[i];
                assert(BallCcdGeometry::Finite(b.position)&&BallCcdGeometry::Finite(b.velocity));
                if(i>0&&active[i])travel[i]+=(b.position-before[i].position).Length();
                if(!world.active[i])continue;
                assert(std::abs(b.position.x)<=TableConfig::GetFieldWidth()*.5f+.01f);
                assert(std::abs(b.position.z)<=TableConfig::GetFieldDepth()*.5f+.01f);
                if(i>0){left=(std::min)(left,b.position.z);right=(std::max)(right,b.position.z);}
            }
            peakWidth=(std::max)(peakWidth,(std::max)(0.0f,right-left));
            if(tick==29)
            {
                int moved=0;float distance=0;
                for(int i=1;i<16;++i){if(travel[i]>=world.balls[i].status.radius)++moved;distance+=travel[i];}
                minimumMoved=(std::min)(minimumMoved,moved);minimumTravel=(std::min)(minimumTravel,distance);
                minimumWidth=(std::min)(minimumWidth,peakWidth);
                for(int i=0;i<16;++i)results[shot][i]=world.balls[i].position;
            }
        }
        assert(world.hit&&world.breakFanApplied); // 擦り抜けや空振りを許さない。
        for(std::size_t previous=0;previous<shot;++previous)
        {
            float difference=0;
            for(int i=0;i<16;++i)difference+=(results[shot][i]-results[previous][i]).LengthSquared();
            minimumDifference=(std::min)(minimumDifference,difference);
            assert(difference>.000001f); // 全64ショットの散らばり結果が互いに異なる。
        }
    }
    std::cout<<"Varied title breaks: 64/64 hit, min moved="<<minimumMoved
        <<", min travel at 30 ticks="<<minimumTravel<<", min peak width="<<minimumWidth
        <<", min result difference="<<minimumDifference<<std::endl;
    assert(minimumMoved>=12&&minimumTravel>300&&minimumWidth>45); // 毎回、大半の球が台の幅へ散る。
}
/// <summary>
/// タイトル画面の盤面で、摩擦や球の衝突、壁反射、ポケットの挙動を検証する。
/// </summary>
int main()
{
    auto movement=OneBall();movement.balls[0].velocity={ShotPowerRules::AtFraction(.8f),0,0};
    assert(!movement.Tick().limitReached);
    assert(std::abs(movement.balls[0].velocity.x-6.38f)<.0001f);
    assert(std::abs(movement.balls[0].position.x-(-44+6.38f))<.0001f); // 秒ではなく、ゲームプレイと同じ単位.
    auto collision=OneBall();collision.active[1]=true;collision.balls[1].position={-30,TableConfig::FIELD_HEIGHT,0};
    collision.balls[0].velocity={80,0,0};
    assert(!collision.Tick().limitReached);
    assert(collision.hit&&collision.balls[1].velocity.x>0);
    auto pocket=OneBall();pocket.balls[0].position=TableConfig::GetPocketCenters()[1];pocket.Tick();assert(!pocket.active[0]);
    auto wall=OneBall();wall.balls[0].position={-25,TableConfig::FIELD_HEIGHT,33.4f};wall.balls[0].velocity={0,0,2};wall.Tick();
    assert(wall.active[0]&&wall.balls[0].velocity.z<0);
    auto spread=BreakRack();
    auto breakDirection=spread.balls[1].position-spread.balls[0].position;
    breakDirection.Normalize();
    spread.balls[0].velocity=breakDirection*ShotPowerRules::AtFraction(.95f);
    bool returnsTowardCue=false;float backwardTravel=0;
    // 発射からフェード開始までの180tickを測定する。1半径以上動いた番号球を数える。
    // 距離は各tickの位置差の合計で比較し、壁反射中の経路を過大評価しない。
    std::array<float,16> travel{};
    float peakWidth=0;
    for(int tick=0;tick<180;++tick)
    {
        const auto before=spread.balls;
        const auto previouslyActive=spread.active;
        const auto result=spread.Tick();
        assert(!result.limitReached);
        assert(result.advancedFraction>0.99999);
        float left=1000,right=-1000;
        for(int i=0;i<16;++i)
        {
            const auto& b=spread.balls[i];
            assert(BallCcdGeometry::Finite(b.position)&&BallCcdGeometry::Finite(b.velocity));
            if(i>0&&previouslyActive[i])travel[i]+=(b.position-before[i].position).Length();
            if(!spread.active[i])continue;
            assert(std::abs(b.position.x)<=TableConfig::GetFieldWidth()*.5f+.01f);
            assert(std::abs(b.position.z)<=TableConfig::GetFieldDepth()*.5f+.01f);
            if(i>0){left=(std::min)(left,b.position.z);right=(std::max)(right,b.position.z);}
        }
        const float width=(std::max)(0.0f,right-left);
        peakWidth=(std::max)(peakWidth,width);
        if(tick==29||tick==59||tick==179)
        {
            int moved=0,moving=0;float distance=0;
            for(int i=1;i<16;++i)
            {
                if(travel[i]>=spread.balls[i].status.radius)++moved;
                if(spread.active[i]&&spread.balls[i].velocity.LengthSquared()>=.03f)++moving;
                distance+=travel[i];
            }
            std::cout<<"Title spread tick "<<tick+1<<": moved="<<moved
                <<", still moving="<<moving<<", cumulative travel="<<distance<<", width="<<width
                <<", peak width="<<peakWidth<<"\n";
            assert(moved==15);
            // 変更前は30tickで距離363.7・幅55.2、60tickで距離612.1だった。
            // 初期の広がりと反射後も続く連鎖を検証し、単一時刻の幅だけでは判定しない。
            if(tick==29){assert(distance>420);assert(width>58);assert(moving>=12);}
            if(tick==59){assert(distance>750);assert(moving>=7);}
            // 変更前の3秒総移動700.7・最大幅64.7から、演出が弱くなる退行を検出する。
            if(tick==179){assert(distance>950);assert(peakWidth>65);}
        }
        for(int flank:{2,3})
        {
            if(spread.balls[flank].velocity.x<-.2f)returnsTowardCue=true;
            backwardTravel+=(std::max)(0.0f,before[flank].position.x-spread.balls[flank].position.x);
        }
    }
    assert(spread.hit&&spread.breakFanApplied&&returnsTowardCue&&backwardTravel>10);
    assert(!collision.breakFanApplied); // アクセントは明示的に有効化し、タイトル内に限定する.
    std::cout<<"Title flank backward travel: "<<backwardTravel<<"\n";
    CheckVariedBreaks();
    std::cout<<"PASS: live tick units/friction, CCD transfer, real cushion walls, pocket removal, visible title break spread\n";
}
