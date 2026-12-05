#pragma once
#include <algorithm>
#include <cmath>
#include "SceneTransitionTiming.h"
// Game、描画、物理、セーブに依存しない。開始の確定は一度だけ行う。
class TitleSequence
{
public:
    enum class Phase { Idle, Approach, Settle, Break, Fade, Ready, Committed };
    static constexpr float ApproachDuration = .8f;
    static constexpr float SettleDuration = .2f;
    float approachDuration=ApproachDuration;
    float fadeDuration = SceneTransitionTiming{}.fadeOutSeconds;
    Phase phase=Phase::Idle;
    float time=0;
    /// <summary>
    /// フェード時間を設定し、待機中のタイトル演出を開始する。
    /// </summary>
    bool Begin(float fadeSeconds = SceneTransitionTiming{}.fadeOutSeconds,float approachSeconds=ApproachDuration)
    {
        if(phase!=Phase::Idle)return false;
        m_Preview=false;
        fadeDuration=SceneTransitionTiming::ClampSeconds(fadeSeconds, SceneTransitionTiming{}.fadeOutSeconds);
        approachDuration=std::isfinite(approachSeconds)?std::clamp(approachSeconds,ApproachDuration,1.8f):ApproachDuration;
        phase=Phase::Approach;time=0;return true;
    }
    /// @brief タイトル内だけの確認を開始し直す。途中の再試行も受け付ける。
    void RestartPreview(float approachSeconds=ApproachDuration)
    {
        phase=Phase::Idle;
        Begin(SceneTransitionTiming{}.fadeOutSeconds,approachSeconds);
        m_Preview=true;
    }
    void CancelPreview(){if(m_Preview)*this=TitleSequence{};}
    bool IsPreview()const{return m_Preview;}
    /// <summary>
    /// 経過時間とフェード時間から現在のフェード率を求める。
    /// </summary>
    float FadeAlpha()const { return fadeDuration>0?std::clamp(time/fadeDuration,0.0f,1.0f):1.0f; }
    /// <summary>
    /// タイトル演出の段階と経過時間からカメラの補間率を求める。
    /// </summary>
    float CameraBlend()const
    {
        if(phase==Phase::Idle)return 0;
        if(phase!=Phase::Approach)return 1;
        const float remaining=1-std::clamp(time/approachDuration,0.0f,1.0f);
        return 1-remaining*remaining*remaining;
    }
    /// <summary>
    /// 経過時間とラックへの衝突に応じてタイトル演出を次の段階に進める。
    /// </summary>
    void Advance(float dt,bool rackHit=false)
    {
        if(phase==Phase::Idle||phase==Phase::Ready||phase==Phase::Committed)return;
        time+=std::clamp(dt,0.0f,.1f);
        if(phase==Phase::Approach&&time>=approachDuration){phase=Phase::Settle;time=0;}
        else if(phase==Phase::Settle&&time>=SettleDuration){phase=Phase::Break;time=0;}
        else if(phase==Phase::Break&&!m_Preview&&((rackHit&&time>=3.0f)||time>=5.0f)){phase=Phase::Fade;time=0;}
        else if(phase==Phase::Fade&&time>=fadeDuration){phase=Phase::Ready;time=0;}
    }
    /// <summary>
    /// 進行中のタイトル演出をスキップし、開始を確定できる状態にする。
    /// </summary>
    void Skip(){if(!m_Preview&&(phase==Phase::Approach||phase==Phase::Settle||phase==Phase::Break||phase==Phase::Fade))phase=Phase::Ready;}
    /// <summary>
    /// 開始可能な状態を確定済みに変更し、開始が受理されたかを返す。
    /// </summary>
    bool ConsumeStart(){if(m_Preview||phase!=Phase::Ready)return false;phase=Phase::Committed;return true;}
    /// <summary>
    /// タイトル演出が待機状態から進んでいるかを返す。
    /// </summary>
    bool Active()const{return phase!=Phase::Idle;}
private:
    bool m_Preview=false;
};
