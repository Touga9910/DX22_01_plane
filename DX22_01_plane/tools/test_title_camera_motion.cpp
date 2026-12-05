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
    std::cout<<"PASS: shortest yaw, variable approach duration at 30/60/144fps, exact yaw-zero landing, 0.2s settle before break, periodic angles and finite fallbacks\n";
}
