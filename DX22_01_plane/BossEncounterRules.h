#pragma once
#include "BossCombatRules.h"
#include <algorithm>
#include <vector>

/// @brief ボス戦の行動周期、護衛補給、攻撃担当と被害量を値だけで扱うルール。
/// @details ボスや護衛の実体を保持せず、生成・HP適用・退場・描画・ログ出力は行わない。実行時は実状態、予測ではそのコピーへ同じ処理を適用できる。
/// @note 通常はショット開始時に装甲側のBeginShotと中断フラグの初期化、終了時にCompleteShot、敵攻撃判定、EndEnemyTurnの順で扱う。
/// @pre 行動列挙値とカウンターを有効範囲で管理し、整数の加減算がintの表現範囲に収まる値を渡すこと。
namespace BossEncounterRules
{
    constexpr const char* MinionId = "enemy_boss_minion"/**< @brief ボス護衛の定義ID。文字列リテラルを指し、呼び出し側で解放しない。 */;
    constexpr int InitialMinions = 3/**< @brief 初期配置で要求する護衛数（3）。実際の配置成功数を保証しない。 */, MaximumMinions = 4/**< @brief 通常補給と実生成側が使う、生存護衛数の上限（4）。 */, SummonCount = 2/**< @brief 通常の召集行動で要求できる護衛数の上限（2）。 */;
    constexpr int MinionHp = 3/**< @brief 生成する護衛へ設定する最大HP（3）。 */, MinionAttack = 1/**< @brief 生成する護衛へ設定する基本攻撃値（1）。 */, MaximumMinionAttackers = 2/**< @brief 1回の攻撃担当選出で返す護衛番号の最大件数（2）。 */;
    constexpr float MinionRadius = 2.4f/**< @brief 護衛の物理半径と配置判定に使う半径（ワールド単位）。 */, MinionMass = 1.0f/**< @brief 護衛の物理状態へ設定する質量値（ゲーム内の相対値）。 */;
    /// @brief 護衛の希望配置を表すXZ座標（ワールド単位）。
    /// @note 位置の安全性や高さをこの型だけで決めることはない。
    struct SpawnPoint { float x,/**< @brief 希望位置のX座標。 */ z;/**< @brief 希望位置のZ座標。 */ };
    // 進入角度を分け、コアの横に弾薬を一列に並べない.
    constexpr SpawnPoint InitialMinionPositions[InitialMinions] = {{-32,-18},{32,-10},{-44,22}}/**< @brief 初期配置用の希望XZ座標3組。高さ・安全な配置の確定は呼び出し側で扱う。 */;
    constexpr SpawnPoint AdvanceMinionPositions[2] = {{-24,-8},{24,12}}/**< @brief 前倒し補給用の希望XZ座標2組。実際の生成や空き位置の確定は行わない。 */;
    /// @brief 中断もブレイクもない敵ターン終了で順に進む、ボスの行動予定。
    /// @note Normal、Prepare、Strong、Summonの順に循環する。ブレイク回復時はStrongへ上書きする。
    enum class Intent { Normal/**< @brief 通常攻撃。BossDamageの基準値は2。 */, Prepare/**< @brief 強攻撃の準備。BossDamageは0。 */, Strong/**< @brief 強攻撃。BossDamageの基準値は4。 */, Summon/**< @brief 護衛の召集。BossDamageは0。 */ };
    /// @brief 本体または護衛が存在する遭遇戦で、生存本体がなくなったかを判定する。
    /// @param[in] hasCoreOrEscort ボス本体または護衛が存在する遭遇戦として扱うか。
    /// @param[in] hasLivingCore 生存しているボス本体があるか。
    /// @retval true hasCoreOrEscortがtrueかつhasLivingCoreがfalse。
    /// @retval false 上記以外。
    /// @note 護衛の退場や球の破棄は行わない。後続フェーズ・通常敵を含む戦闘全体の勝利判定は別に行う。
    constexpr bool EncounterCleared(bool hasCoreOrEscort, bool hasLivingCore)
    {
        return hasCoreOrEscort && !hasLivingCore;
    }
    /// @brief ボスの行動予定、経過ターンと補給周期の保存状態。
    /// @note 球や番号割り当て先を所有しない。公開値への直接代入を正規化する型ではない。
    struct TurnState
    {
        Intent intent = Intent::Normal/**< @brief 現在の行動予定。通常の敵ターン終了で循環し、ブレイク回復時はStrongになる。 */;
        int turn = 0/**< @brief EndEnemyTurnの呼び出し回数。中断中も増え、護衛の攻撃担当を回す起点に使う。 */, nextMinionSerial = 0/**< @brief 実生成側が次の護衛へ割り当てる通し番号。この名前空間の関数は増やさない。 */;
        bool interruptedThisShot = false/**< @brief CompleteShotが装甲回復前のブレイク状態を記録する攻撃中断フラグ。EndEnemyTurnで読み取ってfalseへ戻す。 */;
        bool advanceSummonConsumed = false/**< @brief 現在の召集周期で前倒し補給権を使ったか。要求数0でもtrueになり、通常のSummon終了時にfalseへ戻る。 */;
        int summonCycle = 0/**< @brief 中断せずSummonの敵ターン終了を処理した回数。生成要求数0でも増える。 */;
    };
    /// @brief 行動予定をログ等で使う固定の識別文字列へ変換する。
    /// @param[in] intent 変換する行動予定。
    /// @return Normalはnormal_attack、Prepareはprepare_strong_attack、Strongはstrong_attack。それ以外はsummon_minions。
    /// @note 文字列リテラルへの借用ポインターを返す。解放は不要で、無効な列挙値も既定分岐で召集文字列になる。
    inline const char* Name(Intent intent)
    {
        switch (intent) {
        case Intent::Normal: return "normal_attack";
        case Intent::Prepare: return "prepare_strong_attack";
        case Intent::Strong: return "strong_attack";
        default: return "summon_minions";
        }
    }
    /// @brief 装甲と中断状態を考慮して、ボス本体の攻撃量を求める。
    /// @param[in] turn 現在の予定と攻撃中断フラグ。変更しない。
    /// @param[in] armor ブレイク状態を調べる装甲値。変更しない。
    /// @return ブレイク中または中断なら0。それ以外はNormalで2、Strongで4、その他で0。
    /// @note HP、シールド、攻撃担当の割当や本体の生存はここでは判定しない。
    inline int BossDamage(const TurnState& turn, const BossCombatRules::State& armor)
    {
        if (armor.IsBroken() || turn.interruptedThisShot) return 0;
        return turn.intent == Intent::Normal ? 2 : turn.intent == Intent::Strong ? 4 : 0;
    }
    /// @brief 回復前のブレイク状態を中断へ保存してから、装甲のショット終了処理を進める。
    /// @param[in,out] turn interruptedThisShotを更新し、装甲回復時だけintentをStrongへ上書きする状態。
    /// @param[in,out] armor EndShotで残数の減算と、必要なら装甲回復を行う状態。
    /// @retval true この呼び出しでブレイクが終了して装甲が回復した。
    /// @retval false 装甲は回復しなかった。中断フラグや残数は変更されている場合がある。
    /// @note 回復した呼び出しでも中断はtrueのままなので、その敵攻撃を止め、次の予定としてStrongを保持する。冪等な通知ではなくショットごとに1回呼ぶ。
    inline bool CompleteShot(TurnState& turn, BossCombatRules::State& armor)
    {
        turn.interruptedThisShot = armor.IsBroken();
        const bool restored = armor.EndShot();
        // 回復ショットの中断は維持する。次のプレイヤーショットには強攻撃を予告し、.
        // ブレイクや撃破を狙う機会を十分に残す.
        if (restored) turn.intent = Intent::Strong;
        return restored;
    }
    /// @brief 敵ターン終了を記録し、次の行動予定と護衛の生成要求数を求める。
    /// @param[in,out] turn 経過ターン、中断、予定、前倒し補給権と召集周期を更新する状態。
    /// @param[in] armor 終了処理済みのブレイク状態。ここでは残数や装甲を更新しない。
    /// @param[in] livingMinions 呼び出し側で数えた非負の生存護衛数。
    /// @return 前倒し補給ならmax(0, 2-livingMinions)、通常召集なら最大2かつ生存上限4までの不足数、その他は0。
    /// @details 最初にturnを1増やし、中断フラグを読んでfalseへ戻す。中断中またはブレイク中は行動予定を維持する。
    /// @note ブレイク残数1で前倒し未消費なら、要求数が0でも補給権を消費する。通常経路のSummonでは前倒し済みなら要求0とし、権利をfalseへ戻して要求数によらず召集周期を進める。
    /// @note 通常はNormal、Prepare、Strong、Summonの順に循環する。返すのは要求数だけであり、空き位置の探索や球の実生成は行わない。
    inline int EndEnemyTurn(TurnState& turn, const BossCombatRules::State& armor, int livingMinions)
    {
        ++turn.turn;
        const bool interrupted = turn.interruptedThisShot;
        turn.interruptedThisShot = false;
        if (interrupted || armor.IsBroken())
        {
            // 最初の完全なブレイク中のショット後、最後の完全なショット前に
            // 補給を見せる。再ブレイクしても、この周期の補給権はリセットしない.
            if (armor.IsBroken() && armor.shotsRemaining == 1 && !turn.advanceSummonConsumed)
            {
                turn.advanceSummonConsumed = true;
                return (std::max)(0, 2-livingMinions);
            }
            return 0;
        }
        const int spawn = turn.intent == Intent::Summon
            && !turn.advanceSummonConsumed
            ? (std::min)(SummonCount, (std::max)(0, MaximumMinions-livingMinions)) : 0;
        if (turn.intent == Intent::Summon)
        {
            turn.advanceSummonConsumed = false;
            ++turn.summonCycle;
        }
        turn.intent = static_cast<Intent>((static_cast<int>(turn.intent)+1)%4);
        return spawn;
    }
    /// @brief 護衛番号のコピーを昇順に並べ、ターンで巡回する最大2件の攻撃担当を選ぶ。
    /// @param[in] livingSerials 呼び出し側で生存・行動可能な対象へ絞った番号一覧。値渡しで、元の一覧は変更しない。
    /// @param[in] turn 昇順一覧の選出開始位置に使う非負のターン番号。
    /// @return 昇順一覧の(turn+i)を件数で割った余りの位置から選ぶ番号列。空入力なら空、件数は最大MaximumMinionAttackers。
    /// @pre 件数がintで表現でき、turn+iの計算がintの範囲に収まること。
    /// @note 番号の重複除去や実体の生存・気絶判定は行わない。入力に重複があれば出力にも含まれ得る。
    inline std::vector<int> Attackers(std::vector<int> livingSerials, int turn)
    {
        std::sort(livingSerials.begin(), livingSerials.end());
        std::vector<int> selected;
        if (livingSerials.empty()) return selected;
        for (int i=0;i<(std::min)(MaximumMinionAttackers, static_cast<int>(livingSerials.size()));++i)
            selected.push_back(livingSerials[(turn+i)%livingSerials.size()]);
        return selected;
    }
    /// @brief 護衛のボス接触について、装甲減少と最大4の固定ダメージを求める。
    /// @param[in,out] armor HPが正ならHitBreakBallを適用する装甲状態。
    /// @param[in] hp ボスの現在HP。値渡しで、ここではHPを減らさない。
    /// @return HPが0以下なら未受理の既定値。正なら受理し、装甲差分・開始結果とmin(hp, BreakBallDamage)を返す。
    /// @note ブレイク中でも固定ダメージは返すが、持続回数は延長しない。入球受理フラグによる同一ショット内の回数制限は使わない。護衛の消費・退場は呼び出し側が担う。
    inline BossCombatRules::PocketResult MinionImpact(BossCombatRules::State& armor, int hp)
    {
        if (hp<=0) return {};
        BossCombatRules::PocketResult result;
        result.applied = true;
        const int before = armor.armor;
        result.breakStarted = armor.HitBreakBall();
        result.armorRemoved = before-armor.armor;
        result.damage = (std::min)(hp, BossCombatRules::BreakBallDamage);
        return result;
    }
    /// @brief 本体と割当済み護衛の攻撃量を合計し、シールドを差し引いた被害量を求める。
    /// @param[in] turn 本体攻撃の予定と中断状態。変更しない。
    /// @param[in] armor 本体のブレイク状態。変更しない。
    /// @param[in] bossAlive 本体が生存しているか。falseなら護衛分も含めて0を返す。
    /// @param[in] assignedMinionDamage 呼び出し側で選んだ護衛の攻撃量合計。個別の下限補正はしない。
    /// @param[in] shield 差し引くシールド量。負値の補正はしない。
    /// @param[in] bossAttackAssigned 本体攻撃も合計へ含めるか。falseなら本体の寄与は0。
    /// @return 本体生存時はmax(0, 本体の寄与 + assignedMinionDamage - shield)、それ以外は0。
    /// @pre 合計と差分がintの表現範囲に収まること。
    /// @note シールドの消費やHPへの適用は行わない。負のシールドを渡すと差し引き量は被害の加算方向になる。
    inline int IncomingDamage(const TurnState& turn, const BossCombatRules::State& armor,
                              bool bossAlive, int assignedMinionDamage, int shield, bool bossAttackAssigned = true)
    {
        return bossAlive ? (std::max)(0, (bossAttackAssigned ? BossDamage(turn,armor) : 0)+assignedMinionDamage-shield) : 0;
    }
}
