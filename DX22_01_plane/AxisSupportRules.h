#pragma once

#include "CushionChargeRules.h"
#include "HeavyCollisionRules.h"
#include "PierceTraceRules.h"
#include "PlayerBallData.h"

/// @brief 重量・貫通・反射の他軸支援を、共有予算内で値だけに付与するルール。
/// @details 生成関数は資源が増えた成功ごとに共通のgeneratedを1進める。呼び出し側が同じショットで同じカウンターを共有し、開始時に0へ戻す。
/// @pre カウンターと保有数は非負の有効な値とし、各加減算がintの表現範囲に収まること。負の入力全体を補正する処理ではない。
namespace AxisSupportRules
{
    inline constexpr int LimitPerShot = 2/**< @brief 3カテゴリで共有する、1ショット当たりの支援生成成功回数の上限（2回）。 */;
    inline constexpr float BaselineEnemyCollisionMultiplier = 1.10f/**< @brief 重量セットアップの必要数に届かない場合に予約する敵同士の衝突倍率（無次元）。 */;

    /// @brief デッキに重量・貫通・反射カテゴリが含まれるかの値。
    /// @note Include()で真になった値を保持する。デッキ自体を借用せず、変更も自動追跡しない。
    struct DeckCategories
    {
        bool heavy = false/**< @brief 重量カテゴリが含まれるか。Includeではfalseへ戻さない。 */;
        bool pierce = false/**< @brief 貫通カテゴリが含まれるか。Includeではfalseへ戻さない。 */;
        bool reflection = false/**< @brief 反射（Bounce）カテゴリが含まれるか。Includeではfalseへ戻さない。 */;

        /// @brief 指定カテゴリの存在フラグだけを追加する。
        /// @param[in] category Heavy、Pierce、Bounceなら対応フラグをtrueへするカテゴリ。
        /// @note その他のカテゴリは全フラグを維持する。呼び出し前のtrueをfalseへ戻さない。
        void Include(BallCategory category)
        {
            heavy |= category == BallCategory::Heavy;
            pierce |= category == BallCategory::Pierce;
            reflection |= category == BallCategory::Bounce;
        }
    };

    /// @brief 共通予算が残り対象カテゴリがあれば、反射スタックを1個追加する。
    /// @param[in,out] state 成功時にstackCountを1増やす状態。
    /// @param[in,out] generated 全カテゴリで共有する生成成功回数。成功時だけ1増やす。
    /// @param[in] present 支援先の反射カテゴリが存在するか。
    /// @retval true スタックと共通成功回数を1ずつ増やした。
    /// @retval false presentがfalse、または共通成功回数が2以上で、値を変更しなかった。
    /// @note 保管数の独自上限は設けず、反射回数・ショット内生成数など他の状態値は更新しない。
    inline bool GenerateReflection(
        CushionChargeRules::State& state, int& generated, bool present)
    {
        if (!present || generated >= LimitPerShot) return false;
        ++state.stackCount;
        ++generated;
        return true;
    }

    /// @brief 共通予算と貫通保管上限の範囲内で、貫通スタックを1個追加する。
    /// @param[in,out] state 成功時にstackCountを1増やす状態。
    /// @param[in,out] generated 全カテゴリで共有する生成成功回数。成功時だけ1増やす。
    /// @param[in] present 支援先の貫通カテゴリが存在するか。
    /// @retval true スタックと共通成功回数を1ずつ増やした。
    /// @retval false 対象なし、共通成功回数2以上、または保管数15以上で、値を変更しなかった。
    /// @note 上限はPierceTraceRules::MaxStackCountを使う。既に上限外の保存値を補正しない。
    inline bool GeneratePierce(
        PierceTraceRules::State& state, int& generated, bool present)
    {
        if (!present || generated >= LimitPerShot ||
            state.stackCount >= PierceTraceRules::MaxStackCount) return false;
        ++state.stackCount;
        ++generated;
        return true;
    }

    /// @brief 共通予算が残り対象カテゴリがあれば、重量スタック1個の付与を要求する。
    /// @param[in,out] state ApplyGainで保有数・ターン内取得数を更新する重量状態。
    /// @param[in,out] generated 全カテゴリで共有する生成成功回数。実付与が正のときだけ1増やす。
    /// @param[in] present 支援先の重量カテゴリが存在するか。
    /// @return 実際に付与した数（有効な状態では0または1）。対象なしや予算不足も0。
    /// @note ApplyGainのターン上限と整数の保管上限に従う。負の保有数等を正規化する処理ではない。
    inline int GenerateHeavy(
        HeavyCollisionRules::State& state, int& generated, bool present)
    {
        if (!present || generated >= LimitPerShot) return 0;
        const int amount = HeavyCollisionRules::ApplyGain(state, 1).granted;
        if (amount > 0) ++generated;
        return amount;
    }

    /// @brief 重量セットアップの消費判定を行い、次ショットの敵同士の衝突倍率を予約する。
    /// @param[in,out] state 消費対象の重量スタックと、倍率予約欄を持つ状態。
    /// @param[in] status 必要スタック数heavySetupStackConsumeと、成功時の倍率heavyEnemyCollisionMultiplier。
    /// @return 実消費数。必要数が0以下、または保有数不足なら0。
    /// @details 必要数が正で十分な保有数があれば必要数を消費し、指定倍率を1以上にして予約する。
    /// @note 必要数が正で不足する場合も、消費0のまま基準倍率1.10を予約する。戻り値0は無変更を意味しない。
    /// 必要数が0以下なら予約も変更しない。現在適用中の倍率は変えず、予約の適用は別のショット開始処理に任せる。
    inline int PrepareEnemyCollisionBoost(
        HeavyCollisionRules::State& state, const BallStatus& status)
    {
        if (status.heavySetupStackConsume <= 0) return 0;
        if (state.stackCount >= status.heavySetupStackConsume)
        {
            const int consumed = HeavyCollisionRules::Consume(
                state, status.heavySetupStackConsume);
            HeavyCollisionRules::ArmNextEnemyCollisionMultiplier(
                state, status.heavyEnemyCollisionMultiplier);
            return consumed;
        }
        HeavyCollisionRules::ArmNextEnemyCollisionMultiplier(
            state, BaselineEnemyCollisionMultiplier);
        return 0;
    }
}
