#pragma once
#include "SceneTransitionTiming.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

/// @brief 表示時間で進むフェード段階と、暗転中に呼ぶ確定処理を管理する。
/// @details 初期状態はIdle。画面の描画やシーンの所有は行わず、確定時の動作は登録した関数へ委ねる。
/// @note Active()中のゲーム進行の停止と、Alpha()に応じた描画は呼び出し側が行う。
/// 実際の表示完了を確認する機構ではなく、黒いフレームを表示するには呼び出し・描画の順序を呼び出し側で保つ。
class SceneTransition
{
public:
    /// @brief フェード遷移の現在段階。
    enum class Phase { Idle/**< @brief 待機状態。Active()はfalse、Alpha()は0。 */, FadeOut/**< @brief 黒い覆いの不透明度を増やす段階。 */, Black/**< @brief 全面暗転相当のAlpha()を返し、保持後に確定処理を呼ぶ段階。 */, FadeIn/**< @brief 黒い覆いの不透明度を減らして待機へ戻る段階。 */ };
    /// @brief 待機中なら、正規化したフェード時間を保持する。
    /// @param[in] timing 秒単位の設定値。値渡しのコピーを正規化し、呼び出し元の値は変更しない。
    /// @note Active()がtrueの間は何もしない。現在の段階や経過時間は変更しない。
    void Configure(SceneTransitionTiming timing)
    {
        if (Active()) return;
        timing.Normalize();
        m_Timing = timing;
    }

    /// @brief 待機中に確定処理を保持し、フェードアウトまたは暗転の段階から遷移を始める。
    /// @param[in] action 暗転保持後に同期実行する処理。値として保持し、その内部の借用先は呼び出し側が有効に保つ。
    /// @param[in] alreadyBlack trueならFadeOutを省略してBlackから始める。実際に画面が黒いかは検査しない。
    /// @retval true 処理を保持し、経過時間を0にして遷移を開始した。
    /// @retval false すでにActive()、またはactionが空で、内部状態は変更しなかった。
    /// @note プレビュー指定は解除する。描画やシーン変更をここで実行する関数ではない。
    bool Request(std::function<void()> action, bool alreadyBlack = false)
    {
        if (Active() || !action) return false;
        m_Preview = false;
        m_Action = std::move(action);
        m_Phase = alreadyBlack ? Phase::Black : Phase::FadeOut;
        m_Time = 0;
        return true;
    }
    /// @brief 待機中に時間設定を反映し、確定処理が空動作のフェードプレビューを始める。
    /// @param[in] timing 正規化して使う秒単位の時間設定。
    /// @retval true フェードアウトからプレビューを開始した。
    /// @retval false すでに遷移中で開始しなかった。
    /// @note 設定する確定処理ではシーンを変更しない。描画は呼び出し側が行う。
    bool RequestPreview(SceneTransitionTiming timing)
    {
        if (Active()) return false;
        Configure(timing);
        if (!Request([] {})) return false;
        m_Preview = true;
        return true;
    }
    /// @brief プレビュー指定があり、現在も遷移段階にあるかを取得する。
    /// @return プレビューのフラグとActive()が両方trueの場合にtrue。画面の描画状態は調べない。
    bool IsPreviewing() const { return m_Preview && Active(); }
    /// @brief 進行中のプレビューなら取り消し、待機状態へ戻す。
    /// @retval true プレビューをReset()で解除した。
    /// @retval false プレビュー中ではなく、何も変更しなかった。
    /// @note 通常の遷移を取り消す操作ではない。時間設定は維持する。
    bool CancelPreview()
    {
        if (!IsPreviewing()) return false;
        Reset();
        return true;
    }
    /// @brief フェードイン段階へ切り替え、その段階の経過時間を0にする。
    /// @note 現在段階の検証はせず、確定処理・時間設定・プレビュー指定・確定中フラグは変更しない。
    void BeginFadeIn() { m_Phase = Phase::FadeIn; m_Time = 0; }
    /// @brief 保持する確定処理を解除し、段階・経過時間・確定中とプレビューのフラグを初期化する。
    /// @note 時間設定は維持する。実行中の確定処理は中断せず、すでに実行した副作用も巻き戻さない。画面も描き換えない。
    void Reset() { m_Action = {}; m_Phase = Phase::Idle; m_Time = 0; m_Committing = false; m_Preview = false; }
    /// @brief 現在の段階が待機状態以外かを取得する。
    /// @retval true FadeOut、Black、FadeInのいずれか。
    /// @retval false Idle。
    /// @note 確定処理の有無や画面の描画状態は調べない。
    bool Active() const { return m_Phase != Phase::Idle; }
    /// @brief 確定処理中を表す保存フラグを取得する。
    /// @return 確定中フラグの現在値。Advance()が確定処理の前後で設定し、Reset()でも解除する。
    /// @note 状態操作を禁止するロックや、再入を保護する仕組みではない。
    bool IsCommitting() const { return m_Committing; }
    /// @brief 現在の遷移段階を取得する。
    /// @return 保持しているPhaseの値。
    Phase GetPhase() const { return m_Phase; }
    /// @brief 現在の段階と経過時間から、黒い覆いの不透明度を計算する。
    /// @return Idleでは0、Blackでは1、フェード段階では時間割合へsmoothstepを適用した0～1の値。
    /// @details 対応するフェード時間が0なら終了側の値を使う。Alpha()自体は段階を進めない。
    /// @note 得た値を使って画面を覆う描画は呼び出し側が行う。
    float Alpha() const
    {
        if (m_Phase == Phase::Idle) return 0;
        if (m_Phase == Phase::Black) return 1;
        const float duration = m_Phase == Phase::FadeOut ? m_Timing.fadeOutSeconds : m_Timing.fadeInSeconds;
        const float t = duration > 0 ? std::clamp(m_Time / duration, 0.0f, 1.0f) : 1;
        const float eased = t * t * (3 - 2 * t);
        return m_Phase == Phase::FadeOut ? eased : 1 - eased;
    }
    /// @brief 経過秒数を反映し、フェードと暗転中の確定処理を進める。
    /// @param[in] seconds 表示時間の経過秒数。有限なら0～0.1秒へ制限し、非有限なら0秒として扱う。
    /// @retval true 呼び出し開始時にActive()で、遷移を処理した。FadeInからIdleへ移る完了の呼び出しでもtrue。
    /// @retval false 呼び出し開始時にIdleで、何も処理しなかった。
    /// @details FadeOut終了でBlackへ移り、次以降の呼び出しで暗転保持時間を数える。
    /// Blackの保持時間を満たしたら保持処理を移動して同期実行し、FadeInへ進む。段階を越えた余剰時間は持ち越さない。
    /// @note 確定処理が例外を投げた場合は確定中フラグを解除し、FadeInへ移って同じ例外を再送出する。
    /// 確定処理内の状態操作を保護せず、正常復帰後にもBeginFadeIn()を適用する。
    /// @note 黒画面の実表示は確認しない。各段階の描画、入力・物理の停止、完了回の進行抑制は呼び出し側の責任。
    bool Advance(double seconds)
    {
        if (!Active()) return false;
        const float dt = std::isfinite(seconds) ? static_cast<float>(std::clamp(seconds, 0.0, .1)) : 0;
        if (m_Phase == Phase::Black)
        {
            m_Time += dt;
            if (m_Time < m_Timing.blackHoldSeconds) return true;
            auto action = std::move(m_Action);
            m_Committing = true;
            try { if (action) action(); }
            catch (...) { m_Committing = false; BeginFadeIn(); throw; }
            m_Committing = false;
            BeginFadeIn();
            return true;
        }
        m_Time += dt;
        if (m_Phase == Phase::FadeOut && m_Time >= m_Timing.fadeOutSeconds)
        {
            m_Phase = Phase::Black; m_Time = 0;
        }
        else if (m_Phase == Phase::FadeIn && m_Time >= m_Timing.fadeInSeconds)
        {
            m_Phase = Phase::Idle; m_Time = 0; m_Preview = false;
        }
        return true;
    }
private:
    SceneTransitionTiming m_Timing;
    Phase m_Phase = Phase::Idle;
    float m_Time = 0;
    bool m_Committing = false;
    bool m_Preview = false;
    std::function<void()> m_Action;
};
