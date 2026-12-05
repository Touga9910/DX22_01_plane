#pragma once

#include <algorithm>

/// @brief 実行時とショット予測で共有する、ボスの装甲・ブレイク・入球効果の値ルール。
/// @details 状態参照は呼び出し中だけ更新し保持しない。HPへの適用、球の破棄、衝突の成立判定は呼び出し側が担う。
/// @note 通常は各ショットの開始にState::BeginShot()、終了にState::EndShot()を1回ずつ呼ぶ。後者はCompleteShotから呼ばれる場合もある。
/// @pre 公開状態は各ルールの有効範囲で管理し、整数の加減算がintの表現範囲に収まる値を渡すこと。
namespace BossCombatRules
{
    constexpr int MaxArmor = 2/**< @brief 初期状態とブレイク終了時に設定する装甲値（2）。 */;
    constexpr int BreakShots = 2/**< @brief ブレイク開始ショットを除き、終了処理で数えるブレイク持続ショット数（2）。 */;
    constexpr int BreakBallDamage = 4/**< @brief Break球・護衛のボス接触で呼び出し側が適用する固定ダメージの基準（4）。 */;
    constexpr int PocketDamagePercent = 25/**< @brief ブレイク中の入球ダメージを最大HPから求める割合（百分率25）。 */;
    /// @brief 装甲値、ブレイク残数とショット内の処理記録を持つ状態。
    /// @note 通常はarmorを0からMaxArmor、shotsRemainingを0からBreakShotsで管理する。直接代入した不正値の包括的な補正は行わない。
    struct State
    {
        int armor = MaxArmor/**< @brief 現在の装甲値。非ブレイク中のBreak球効果で1減らし、ブレイク終了時にMaxArmorへ戻す。 */;
        int shotsRemaining = 0/**< @brief ブレイクの残りショット終了回数。正ならIsBroken()はtrue。開始ショットの終了時は減らさない。 */;
        bool startedThisShot = false/**< @brief 現在のショットでブレイクを開始したか。BeginShotでfalseに戻し、開始ショットの残数減算を抑制する。 */;
        bool pocketResolvedThisShot = false/**< @brief 現在のショットで入球効果を受理したか。BeginShotでfalseに戻す。 */;
        /// @brief ブレイクの残りショット数が正かを調べる。
        /// @retval true shotsRemainingが正。
        /// @retval false shotsRemainingが0以下。
        /// @note 装甲値を使った判定や状態の補正は行わない。
        bool IsBroken() const { return shotsRemaining > 0; }
        /// @brief 新しいショットのブレイク開始記録と入球受理記録をリセットする。
        /// @note startedThisShotとpocketResolvedThisShotだけをfalseへ戻す。装甲値とブレイク残数は維持する。
        void BeginShot() { startedThisShot = false; pocketResolvedThisShot = false; }
        /// @brief 非ブレイク中の装甲を1減らして0以上へ補正し、0ならブレイクを開始する。
        /// @retval true 減算後の装甲が0となり、shotsRemainingをBreakShots、startedThisShotをtrueにした。
        /// @retval false 既にブレイク中、または装甲が残った。後者では装甲の減算は適用済み。
        /// @note ブレイク中は状態を変更せず、残数を延長しない。この関数はHPへの固定ダメージを適用しない。
        bool HitBreakBall()
        {
            if (IsBroken()) return false; // ブレイク中は残数を維持する。固定ダメージの適用は呼び出し側。
            armor = (std::max)(0, armor - 1);
            if (armor != 0) return false;
            shotsRemaining = BreakShots;
            startedThisShot = true;
            return true;
        }
        /// @brief 開始ショットを除いてブレイク残数を減らし、0になれば装甲を回復する。
        /// @retval true 残数が0となり、armorをMaxArmorへ戻した。
        /// @retval false 非ブレイク中、開始ショット中、または残数がまだ正。残数の減算後もfalseになり得る。
        /// @note ブレイク開始記録はここでは消さない。同じショットへの反復呼び出しを防ぐ仕組みはない。
        bool EndShot()
        {
            if (!IsBroken() || startedThisShot) return false;
            if (--shotsRemaining != 0) return false;
            armor = MaxArmor;
            return true;
        }
    };

    /// @brief 最大HPの25パーセントを切り上げ、最低1の入球ダメージ基準を求める。
    /// @param[in] maximumHp ボスの最大HP。負なら0として扱う。
    /// @return ceil(max(0, maximumHp) * PocketDamagePercent / 100)と1の大きい方。
    /// @note 最大HPが0以下でも1。現在HPによる制限やHPの変更は行わない。
    inline int PocketDamage(int maximumHp)
    {
        // 中間積をオーバーフローさせずに ceil(maxHp * percent / 100) を計算する.
        const int hp = (std::max)(0, maximumHp);
        return (std::max)(1, hp / 100 * PocketDamagePercent +
            (hp % 100 * PocketDamagePercent + 99) / 100);
    }

    /// @brief 入球または護衛接触の受理結果と、呼び出し側が反映するダメージ。
    /// @note 同じ型を使っても受理回数の制限は呼び出したルールごとに異なる。
    struct PocketResult
    {
        bool applied = false/**< @brief 効果を受理したか。HPが正か等の受理条件を満たしたことを示し、HPを直接更新したことは意味しない。 */;
        int armorRemoved = 0/**< @brief 効果適用前の装甲値から適用後の装甲値を引いた差。 */;
        int damage = 0/**< @brief 呼び出し側がHPへ適用するダメージ量。結果を返す処理自体はHPを変更しない。 */;
        bool breakStarted = false/**< @brief この効果によって新たにブレイクを開始したか。既にブレイク中ならfalse。 */;
    };

    /// @brief ショット内で入球効果を一度受理し、ブレイク中はダメージ、それ以外は装甲減少を求める。
    /// @param[in,out] state 入球受理フラグと、必要なら装甲・ブレイク残数を更新する状態。
    /// @param[in] hp ボスの現在HP。0以下なら受理しない。値渡しで、ここではHPを変更しない。
    /// @param[in] maximumHp ブレイク中の入球ダメージを計算する最大HP。
    /// @return 受理可否、装甲減少、HP以下のダメージとブレイク開始の結果。未受理なら全既定値。
    /// @details HPが正かつ未受理なら、先にpocketResolvedThisShotをtrueにする。既にブレイク中ならmin(hp, PocketDamage(maximumHp))を返し、残数を延長しない。
    /// @note 非ブレイク中はHitBreakBallで装甲を処理し、この入球によるダメージは0。HP0以下・同一ショットの再受理では状態も変更しない。
    inline PocketResult ResolvePocket(State& state, int hp, int maximumHp)
    {
        if (hp <= 0 || state.pocketResolvedThisShot) return {};
        state.pocketResolvedThisShot = true;
        PocketResult result;
        result.applied = true;
        if (state.IsBroken())
            result.damage = (std::min)(hp, PocketDamage(maximumHp));
        else
        {
            const int before = state.armor;
            result.breakStarted = state.HitBreakBall();
            result.armorRemoved = before - state.armor;
        }
        return result;
    }

    /// @brief 防御を差し引いて最低1にし、非ブレイク中だけ4分の1を切り上げる。
    /// @param[in] incoming 防御適用前のダメージ値。0以下でもこの関数の結果は最低1。
    /// @param[in] defense 差し引く防御値。負値の補正は行わない。
    /// @param[in] state IsBroken()だけを参照する状態。変更しない。
    /// @return ブレイク中ならmax(1, incoming-defense)、それ以外はその4分の1の切り上げ。
    /// @pre incoming-defenseがintの表現範囲に収まること。
    /// @note 現在HPによる上限や保護効果は適用しない。装甲値そのものに応じて軽減率を変える処理ではない。
    inline int DirectDamage(int incoming, int defense, const State& state)
    {
        const int afterDefense = (std::max)(1, incoming - defense);
        // 防御 → ダメージを四分の一にして切り上げ → 最低 1。ブレイクは装甲を無視する.
        return state.IsBroken() ? afterDefense : afterDefense / 4 + (afterDefense % 4 != 0);
    }
}
