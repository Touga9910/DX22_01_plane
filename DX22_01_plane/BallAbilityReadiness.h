#pragma once

#include "PlayerBallData.h"
#include "AnchorStackRules.h"
#include "AxisSupportRules.h"
#include "imgui/imgui.h"
#include <cfloat>
#include <string>
#include <vector>

/// @brief 球の能力準備を表示用に評価し、ヒントとバッジ配置の値を提供する。
/// @details 消費を試す重量状態は局所コピーを使い、貫通状態は読み取り専用で参照する。資源・対象・ショット選択は変更しない。
/// @note readyやoverchargedは表示上の条件であり、実際の発射許可、命中や効果成立を保証しない。
/// LayoutBadge()だけはImGuiの現在フォントへ依存し、値評価の関数とは利用条件を分ける。
namespace BallAbilityReadiness
{
    /// @brief 能力準備の表示へ渡す資源数と、借用する貫通状態。
    /// @note 数値と敵錨一覧は自身の値。pierceの参照先は所有・延命しない。
    struct Context
    {
        int heavyStacks = 0;///< @brief 表示評価へ渡す重量スタック数。重量の局所計算では0以上へ制限する。
        const PierceTraceRules::State* pierce = nullptr;///< @brief ミニオン評価で読む貫通状態への借用ポインター。nullptrなら空の状態として評価する。
        int reflectionStacks = 0;///< @brief 跳弾準備の必要数と比較する反射スタック数。
        int playerAnchorStacks = 0;///< @brief アンカーの追加ダメージ段階を求める消費前の自錨数。
        std::vector<int> livingEnemyMarks;///< @brief 呼び出し側が生存敵について収集した敵錨数。敵の実在や生存状態はここでは再確認しない。
    };
    /// @brief 表示用ヒント文字列と準備判定の結果。
    /// @note 文字列は自身で所有する。フラグはゲーム操作の許可や実行結果ではない。
    struct Result
    {
        std::string hint;///< @brief 能力準備の表示用テキスト。未対応IDでは空。
        bool ready = false;///< @brief 該当能力の表示用準備条件を満たすか。実際のショット許可ではない。
        bool overcharged = false;///< @brief 一部のフィニッシャーで追加の準備条件を満たすか。すべての能力に共通する強化保証ではない。
    };
    /// @brief UTF-8のchar8_t列のアドレスを、同じバイト列のconst charポインターとして返す。
    /// @param[in] value 読み替えるアドレス。nullptrなら戻り値もnullptr。
    /// @return 元と同じバイト列への借用ポインター。文字コード変換やコピーは行わない。
    /// @note 所有権と寿命は入力に従い、文字列として使う間は参照先を有効に保つ。
    inline const char* Text(const char8_t* value) { return reinterpret_cast<const char*>(value); }

    /// @brief アンカーフィニッシャーの範囲攻撃準備を、指定した錨数と調整値から評価する。
    /// @param[in] ball 判定する球の定義IDと調整値。
    /// @param[in] marks 想定する相手の敵錨数。0以下ならfalse。
    /// @param[in] playerStacks 消費前の自錨数。共有計算では負値を0として扱う。
    /// @retval true 対応IDで、消費数がしきい値以上、追加ダメージの半分が正、範囲半径が正となる。
    /// @retval false 表示用条件を満たさない。
    /// @pre 調整値とスタック数は共有ルールが扱える範囲にし、整数の積がintで表せること。
    /// @note 正規化や消費は行わない。敵の実在・位置・命中可能性、ショットの許可状態は検証しない。
    inline bool AnchorAreaAvailable(const PlayerBallData& ball, int marks, int playerStacks)
    {
        if (ball.definitionId != "player_anchor_finisher" || marks <= 0) return false;
        const auto& status = ball.status;
        const int consumed = status.anchorFinisherStackConsume <= 0 ? marks
            : (std::min)(marks, status.anchorFinisherStackConsume);
        const int bonus = consumed * AnchorStackRules::FinisherDamagePerEnemyStack(playerStacks);
        return consumed >= status.anchorFinisherAoeThreshold && bonus / 2 > 0 &&
            status.anchorFinisherAoeRadius > 0.0f;
    }

    /// @brief 定義IDに応じ、能力準備の表示用ヒントとフラグを値として求める。
    /// @param[in] ball 判定対象の定義IDと調整値。正規化や選択状態の変更はしない。
    /// @param[in] context 共有資源数と敵錨数の入力。pierceが非nullなら参照先も呼び出し中有効に保つ。
    /// @return 所有するヒント文字列と表示用フラグ。対応しないIDなら空文字列とfalseのフラグ。
    /// @pre 調整値・資源数は共有ルールが扱える範囲にし、整数演算結果を表現可能にすること。
    /// @details 重量の消費・準備判定は局所状態へコピーして試し、貫通状態は読み取り専用で使う。入力資源や実ワールドを更新しない。
    /// 対応するのは重量連鎖、衝突強化、ミニオン・跳弾・アンカーのフィニッシャー、停止シールドの6定義ID。
    /// @note readyは通常ショットや能力の使用許可ではなく、falseでも弱い効果などが発生し得る。命中や全戦闘結果は予測しない。
    /// アンカーフィニッシャーは単体追撃候補があるだけでもreadyとなり、範囲攻撃準備とは一致しない。
    /// @note ImGuiの状態を使う配置はLayoutBadge()が別に扱い、この評価関数は現在フォントを参照しない。
    inline Result Evaluate(const PlayerBallData& ball, const Context& context)
    {
        Result result;
        const auto& status = ball.status;
        const auto number = [](int value) { return std::to_string((std::max)(0, value)); };
        if (ball.definitionId == "player_chain_impact")
        {
            HeavyCollisionRules::State state;
            state.stackCount = (std::max)(0, context.heavyStacks);
            const auto consume = HeavyCollisionRules::ConsumeForFinisher(state,
                status.heavyFinisherDamagePerCollision, status.heavyCollisionConsumeAmount);
            result.ready = consume.bonusDamage > 0 && status.chainImpactRadius > 0;
            result.overcharged = result.ready && status.heavyCollisionConsumeAmount > 1 &&
                consume.consumed >= status.heavyCollisionConsumeAmount;
            result.hint = Text(u8"\u91cd\u91cf") + number(context.heavyStacks) + "/" +
                number(status.heavyCollisionConsumeAmount) +
                Text(result.ready ? u8" \u547d\u4e2d+\u5468\u56f2\u6575" : u8" \u84c4\u7a4d\u5f85\u3061");
        }
        else if (ball.definitionId == "player_collision_boost")
        {
            HeavyCollisionRules::State state;
            state.stackCount = (std::max)(0, context.heavyStacks);
            result.ready = AxisSupportRules::PrepareEnemyCollisionBoost(state, status) > 0;
            result.hint = Text(u8"\u91cd\u91cf") + number(context.heavyStacks) + "/" +
                number(status.heavySetupStackConsume) +
                Text(result.ready ? u8" \u6b21\u7403\u5f37\u5316" : u8" \u4e0d\u8db3\u6642\u306f\u5f31\u5f37\u5316");
        }
        else if (ball.definitionId == "player_minion_finisher")
        {
            const PierceTraceRules::State empty;
            const auto& state = context.pierce ? *context.pierce : empty;
            const int consumed = PierceTraceRules::CalculateEffectiveMinionStackConsume(
                state, PierceTraceRules::MaxStackCount, true);
            const int launches = static_cast<int>(
                PierceTraceRules::BuildMinionLaunches(state, consumed, true).size());
            result.ready = launches > 0;
            result.overcharged = launches > static_cast<int>(PierceTraceRules::MaxTraceCount);
            result.hint = result.ready
                ? Text(u8"\u5c04\u51fa") + number(launches) + Text(u8"\u4f53 \u75d5") + number(static_cast<int>(state.traces.size())) +
                    Text(u8"/\u84c4") + number(state.stackCount)
                : state.traces.empty() ? Text(u8"\u5c04\u51fa\u306b\u306f\u75d51+\u84c41")
                : Text(u8"\u5c04\u51fa\u306b\u306f\u84c4\u7a4d1\u4ee5\u4e0a");
        }
        else if (ball.definitionId == "player_ricochet_finisher")
        {
            result.ready = status.ricochetStackConsume > 0 &&
                context.reflectionStacks >= status.ricochetStackConsume && status.pinballCollisionsPerStage > 0;
            result.hint = Text(u8"\u53cd\u5c04") + number(context.reflectionStacks) + "/" +
                number(status.ricochetStackConsume) +
                Text(result.ready ? u8" \u547d\u4e2d\u2192\u8df3\u5f3e" : u8" \u84c4\u7a4d\u5f85\u3061");
        }
        else if (ball.definitionId == "player_anchor_finisher")
        {
            int maximum = 0;
            for (int marks : context.livingEnemyMarks)
            {
                maximum = (std::max)(maximum, marks);
                result.ready |= AnchorAreaAvailable(ball, marks, context.playerAnchorStacks);
            }
            result.overcharged = result.ready &&
                AnchorStackRules::FinisherDamagePerEnemyStack(context.playerAnchorStacks) >
                    AnchorStackRules::FinisherDamagePerEnemyStack(0);
            const bool areaReady = result.ready;
            result.ready |= maximum > 0;
            result.hint = areaReady
                ? Text(u8"\u5370") + number(status.anchorFinisherAoeThreshold) + Text(u8"+\u6575 \u547d\u4e2d\u2192\u7bc4\u56f2")
                : maximum > 0
                ? Text(u8"\u5370") + number(maximum) + Text(u8" \u5358\u4f53\u8ffd\u6483\u53ef/\u7bc4\u56f2") + number(status.anchorFinisherAoeThreshold)
                : Text(u8"\u6575\u53700 \u5148\u306b\u5370\u3092\u4ed8\u4e0e");
        }
        else if (ball.definitionId == "player_stop_shield")
        {
            int maximum = 0;
            for (int marks : context.livingEnemyMarks) maximum = (std::max)(maximum, marks);
            const int consumed = status.anchorEnemyConsumeLimit <= 0 ? maximum
                : (std::min)(maximum, status.anchorEnemyConsumeLimit);
            result.ready = consumed > 0 && status.stopShieldPerStack > 0 && status.stopShieldCapacity > 0;
            result.hint = Text(u8"\u6575\u5370") + number(maximum) +
                Text(result.ready ? u8" \u547d\u4e2d\u2192\u76fe\u5909\u63db" : u8" \u5909\u63db\u5f85\u3061");
        }
        return result;
    }

    /// @brief ヒント用バッジの画面座標の矩形と文字サイズ。
    struct BadgeLayout { ImVec2 minimum{}/**< @brief 矩形の左上画面座標（px）。 */, maximum{}/**< @brief 矩形の右下画面座標（px）。 */; float fontSize = 0/**< @brief 文字計測と描画に使うサイズ（px）。LayoutBadge()が現在フォントから計算する。 */; };
    /// @brief カード内のヒント用矩形と、現在フォントで幅に収まるよう縮めた文字サイズを計算する。
    /// @param[in] cardPosition カード左上の画面座標（px）。
    /// @param[in] cardSize カードの幅と高さ（px）。
    /// @param[in] hint 現在フォントで計測する、呼び出し中有効な終端NUL付き文字列。
    /// @return 画面座標の矩形と文字サイズを持つ値。描画やクリック判定は行わない。
    /// @pre ImGuiの現在コンテキストとフォントが利用可能で、文字列が非nullであること。
    /// @details 基準文字サイズ13から、矩形幅の内側8pxを除いた幅（最低1px）と文字幅を比較して縮小する。
    /// @note 上下方向の収まりや最小文字サイズは保証せず、矩形の正規化や入力全体の有限性検査も行わない。
    /// 現在フォントへ依存するUI用の計算であり、Evaluate()とは利用条件が異なる。
    inline BadgeLayout LayoutBadge(ImVec2 cardPosition, ImVec2 cardSize, const char* hint)
    {
        BadgeLayout result;
        // 説明欄は高さ39.5%から始まるため、ヒントはその上のイラスト側へ置く。
        result.minimum = {cardPosition.x + cardSize.x * .10f, cardPosition.y + cardSize.y * .375f - 20};
        result.maximum = {cardPosition.x + cardSize.x * .90f, cardPosition.y + cardSize.y * .375f - 2};
        result.fontSize = 13;
        const float width = (std::max)(1.0f, result.maximum.x - result.minimum.x - 8);
        const float measured = ImGui::GetFont()->CalcTextSizeA(result.fontSize, FLT_MAX, 0, hint).x;
        if (measured > width) result.fontSize *= width / measured;
        return result;
    }
}
