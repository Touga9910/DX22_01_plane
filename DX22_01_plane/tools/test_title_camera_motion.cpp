#include "../TitleCameraMotion.h"
#include "../TitleSequence.h"
#include "test_checks.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

namespace Motion=TitleCameraMotion;
static bool Near(float a,float b,float tolerance=.00001f)
{return std::abs(a-b)<=tolerance;}

static void AssertPreviewCannotStart(TitleSequence& sequence)
{
    assert(sequence.IsPreview()&&sequence.Active());
    const auto phase=sequence.phase;
    const float time=sequence.time;
    sequence.Skip();
    assert(sequence.phase==phase&&sequence.time==time);
    assert(!sequence.ConsumeStart()&&sequence.phase==phase);
}

static float AdvanceTo(TitleSequence& sequence,TitleSequence::Phase target,float dt,int maximumFrames,bool rackHit=false)
{
    float elapsed=0;
    for(int frame=0;sequence.phase!=target;++frame)
    {
        assert(frame<maximumFrames);
        sequence.Advance(dt,rackHit);elapsed+=dt;
        if(sequence.IsPreview())AssertPreviewCannotStart(sequence);
    }
    return elapsed;
}

static void TestPreviewSequence()
{
    using Phase=TitleSequence::Phase;
    for(int fps:{30,60,144})
    {
        const float dt=1.0f/fps;
        TitleSequence sequence;
        // 接近・静止・ブレイクの途中から、何度でも独立した確認を開始し直せる。
        for(auto interrupted:{Phase::Approach,Phase::Settle,Phase::Break})
        {
            sequence.RestartPreview(1.8f);
            assert(sequence.phase==Phase::Approach&&sequence.time==0);
            assert(Near(sequence.approachDuration,1.8f)&&sequence.CameraBlend()==0);
            AdvanceTo(sequence,interrupted,dt,fps*4);
            sequence.Advance(dt);
            assert(sequence.phase==interrupted&&sequence.time>0);
            AssertPreviewCannotStart(sequence);

            sequence.RestartPreview(.8f);
            assert(sequence.phase==Phase::Approach&&sequence.time==0);
            assert(Near(sequence.approachDuration,.8f));
            AssertPreviewCannotStart(sequence);
            const float approachElapsed=AdvanceTo(sequence,Phase::Settle,dt,fps*2);
            assert(approachElapsed>=.8f-.0001f&&approachElapsed<=.8f+dt+.0001f);
            assert(sequence.CameraBlend()==1);
            const float settleElapsed=AdvanceTo(sequence,Phase::Break,dt,fps);
            assert(settleElapsed>=.2f-.0001f&&settleElapsed<=.2f+dt+.0001f);

            // Esc相当の取消は全段階で待機へ戻し、次の確認を妨げない。
            sequence.RestartPreview();
            AdvanceTo(sequence,interrupted,dt,fps*3);
            sequence.CancelPreview();
            assert(sequence.phase==Phase::Idle&&!sequence.Active()&&!sequence.IsPreview());
            assert(sequence.time==0&&sequence.CameraBlend()==0&&!sequence.ConsumeStart());
        }

        sequence.RestartPreview();
        AdvanceTo(sequence,Phase::Break,dt,fps*3);
        for(int frame=0;frame<fps*60;++frame)
        {
            sequence.Advance(dt,frame%2==0);
            assert(sequence.phase==Phase::Break&&sequence.CameraBlend()==1);
            AssertPreviewCannotStart(sequence);
        }
        assert(sequence.time>59);
        sequence.CancelPreview();

        // プレビューを取り消した後も通常の開始と一度だけの確定を維持する。
        for(bool rackHit:{false,true})
        {
            assert(sequence.Begin(.4f,1.8f)&&!sequence.IsPreview());
            assert(!sequence.Begin(.1f,.8f));
            sequence.CancelPreview();
            assert(sequence.phase==Phase::Approach&&Near(sequence.approachDuration,1.8f));
            AdvanceTo(sequence,Phase::Break,dt,fps*4);
            const float breakSeconds=rackHit?3.0f:5.0f;
            const float breakElapsed=AdvanceTo(sequence,Phase::Fade,dt,fps*6,rackHit);
            assert(breakElapsed>=breakSeconds-.0001f&&breakElapsed<=breakSeconds+dt+.0001f);
            assert(!sequence.ConsumeStart());
            const float fadeElapsed=AdvanceTo(sequence,Phase::Ready,dt,fps);
            assert(fadeElapsed>=.4f-.0001f&&fadeElapsed<=.4f+dt+.0001f);
            assert(sequence.ConsumeStart()&&sequence.phase==Phase::Committed);
            assert(!sequence.ConsumeStart());
            sequence=TitleSequence{};
        }
        for(auto skipped:{Phase::Approach,Phase::Settle,Phase::Break,Phase::Fade})
        {
            assert(sequence.Begin(.4f));
            AdvanceTo(sequence,skipped,dt,fps*8);
            sequence.Skip();
            assert(sequence.phase==Phase::Ready&&!sequence.IsPreview());
            assert(sequence.ConsumeStart()&&!sequence.ConsumeStart());
            sequence=TitleSequence{};
        }
    }
}

int main()
{
    assert(Motion::NormalizeYaw(0)==0);
    assert(Near(Motion::NormalizeYaw(Motion::FullTurn),0));
    assert(Near(Motion::NormalizeYaw(Motion::Pi*1.5f),-Motion::Pi*.5f));
    assert(Near(Motion::NormalizeYaw(-Motion::Pi*1.5f),Motion::Pi*.5f));
    assert(Near(Motion::ApproachSeconds(0),.8f));
    assert(Near(Motion::ApproachSeconds(Motion::ShortReturnAngle),.8f));
    assert(Near(Motion::ApproachSeconds(Motion::Pi),1.8f));
    assert(Near(Motion::ApproachSeconds(-Motion::Pi),1.8f));
    assert(Near(Motion::ApproachSeconds(Motion::FullTurn),.8f));
    float previousDuration=.8f;
    for(int degrees=0;degrees<=180;++degrees)
    {
        const float yaw=degrees*Motion::Pi/180;
        const float duration=Motion::ApproachSeconds(yaw);
        assert(duration>=.8f&&duration<=1.8f&&duration>=previousDuration);
        assert(Near(duration,Motion::ApproachSeconds(-yaw)));
        if(degrees<=30)assert(Near(duration,.8f));
        previousDuration=duration;
    }

    // 正負の開始角・周回をまたぐ開始角でも、反転や一周分の遠回りを起こさない。
    for(float raw:{0.0f,.1f,-.1f,Motion::Pi*.5f,-Motion::Pi*.5f,
        Motion::Pi,-Motion::Pi,Motion::Pi*1.5f,-Motion::Pi*1.5f,Motion::FullTurn*20+.2f})
    {
        const float start=Motion::NormalizeYaw(raw);
        assert(std::abs(start)<=Motion::Pi);
        assert(Near(Motion::YawAtBlend(raw,0),start));
        assert(Motion::YawAtBlend(raw,1)==0);
        assert(Near(Motion::YawAtBlend(raw,-1),start));
        assert(Motion::YawAtBlend(raw,2)==0);
        float previous=start;
        for(int frame=0;frame<=144;++frame)
        {
            const float t=frame/144.0f;
            const float remaining=1-t;
            const float blend=1-remaining*remaining*remaining;
            const float yaw=Motion::YawAtBlend(raw,blend);
            assert(std::isfinite(yaw)&&std::abs(yaw)<=std::abs(previous)+.000001f);
            assert(start==0||yaw*start>=0);
            assert(Near(yaw,start*(1-blend)));
            previous=yaw;
        }
    }
    // 本番シーケンスでも開始角に応じた時間を使い、復帰完了後の0.2秒を静止させる。
    for(int fps:{30,60,144})
        for(float start:{0.0f,Motion::ShortReturnAngle,Motion::Pi*.5f,-Motion::Pi*.5f,Motion::Pi,-Motion::Pi})
        {
            const float duration=Motion::ApproachSeconds(start);
            TitleSequence sequence;assert(sequence.Begin(.4f,duration));
            assert(Near(sequence.approachDuration,duration)&&Near(sequence.fadeDuration,.4f));
            const float dt=1.0f/fps;float elapsed=0,previousBlend=0;
            int frames=0;
            while(sequence.phase==TitleSequence::Phase::Approach)
            {
                assert(++frames<fps*3);
                sequence.Advance(dt);elapsed+=dt;
                const float blend=sequence.CameraBlend();
                assert(blend>=previousBlend&&blend<=1);
                assert(std::isfinite(Motion::YawAtBlend(start,blend)));
                previousBlend=blend;
            }
            assert(elapsed>=duration-.0001f&&elapsed<=duration+dt+.0001f);
            assert(sequence.phase==TitleSequence::Phase::Settle&&sequence.CameraBlend()==1);
            assert(Motion::YawAtBlend(start,sequence.CameraBlend())==0);
            sequence.Advance(.1f);
            assert(sequence.phase==TitleSequence::Phase::Settle&&sequence.CameraBlend()==1);
            sequence.Advance(.1f);
            assert(sequence.phase==TitleSequence::Phase::Break&&sequence.CameraBlend()==1);
            assert(Motion::YawAtBlend(start,sequence.CameraBlend())==0);
        }
    // 有効な角度を非有限の進行値で破棄せず、異常角度は安全な初期視点へ戻す。
    const float nan=(std::numeric_limits<float>::quiet_NaN)();
    const float infinity=(std::numeric_limits<float>::infinity)();
    for(float invalid:{nan,infinity,-infinity})
    {
        assert(Motion::NormalizeYaw(invalid)==0);
        assert(Motion::ApproachSeconds(invalid)==.8f);
        assert(Motion::YawAtBlend(invalid,.5f)==0);
        assert(Motion::YawAtBlend(.2f,invalid)==.2f);
    }
    TestPreviewSequence();
    std::cout<<"PASS: shortest yaw, variable approach at 30/60/144fps, exact yaw-zero landing, settle timing, preview restart/cancel and long hold without run commit, normal start/skip regression, finite fallbacks\n";
}
