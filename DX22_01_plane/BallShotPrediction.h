#pragma once

#include "BallPhysicsRules.h"
#include "AxisSupportRules.h"
#include "ShotRelicRules.h"
#include "BossCombatRules.h"
#include "BossEncounterRules.h"
#include "CushionChargeRules.h"
#include "HeavyCollisionRules.h"
#include "PierceTraceRules.h"
#include "EnemyBoardAbilityRules.h"
#include "PlayerBallData.h"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class BallComponent;
class Pocket;
class PlayerBall;
class TableFrame;

/// @brief 実球から取得したコピー上でショットの物理と戦闘効果を予測する。
/// @details 1固定tickを1/60秒とし、速度はワールド距離/tick、接触時刻はtick割合で扱う。
/// Predict()は摩擦・接触・ダメージなどを予測内へ反映し、実ワールドへ書き戻さない。
/// @note 実行時と共有するルールを使うが、予測用アダプターと取得対象の範囲で計算するもので、全ゲーム状態の一致を保証しない。
/// 検証用の2関数は、明示的に有効化した場合にファイル出力の副作用を持つ。
namespace BallShotPrediction
{
    /// @brief 予測が所有して更新する、1球の物理・戦闘状態の値。
    /// @details 実球の取得値に加え、予測中だけの停止・接触履歴を保持する。生成ミニオンも同じ型で扱う。
    /// @note 実体へのポインターは保持せず、physics.idや履歴のIDだけを比較用に使う。公開値への直接代入は正規化しない。
    struct Ball
    {
        BallPhysicsRules::Body physics;/**< @brief 共有ルールへ渡す位置・速度・性能・分類・接触履歴の値。IDは実球のアドレス由来または予測内の生成値で、所有権を持たず参照解除しない。 */
        DirectX::SimpleMath::Vector3 acceleration = DirectX::SimpleMath::Vector3::Zero/**< @brief 1固定tickでの速度差を記録する値。秒単位の外力として積分するものではない。 */;
        int hp = 0/**< @brief 予測内の現在HP。取得時は実球からコピーし、ダメージや入球処理で更新する。 */, maxHp = 1/**< @brief 取得時の最大HPのコピー。ボス入球などの計算基準に使う。 */, attack = 0/**< @brief 予測内の基本攻撃値。実球から取得後、ショット球は調整値・レリック追加値・指定playerのオーラから上書きする。 */, defense = 0/**< @brief 取得時の防御値のコピー。プレイヤー球では0にし、敵の被ダメージ計算などに使う。 */;
		int anchorStacks = 0/**< @brief 敵が保持する錨スタック数のコピー。予測内で付与・共有・消費を反映する。 */;
        std::string enemyId;/**< @brief 敵定義IDのコピー。敵の識別・処理順・終了後の見積りにも使い、空文字列は敵定義なしを表す。 */
        float frontalMultiplier = 1.0f/**< @brief 正面からの接触ダメージへ使う倍率（無次元）。 */, pocketDamageRatio = 0.0f/**< @brief 敵からコピーする入球ダメージ割合の調整値。現在のPredictの入球効果計算では参照しない。 */;
        std::vector<float> collisionDamageMultipliers;/**< @brief 敵からコピーする、衝突段階ごとのダメージ倍率一覧（無次元）。 */
        EnemyBoardAbilityType boardAbility = EnemyBoardAbilityType::None/**< @brief 敵からコピーする盤面能力の分類。現在は保護共鳴による軽減元の判定に使う。 */;
        float boardAbilityRadius = 0.0f/**< @brief 保護共鳴の範囲判定に使う半径（ワールド単位）。 */;
        int protectionDamageReduction = 0/**< @brief 保護共鳴が範囲内の別の敵へ与えるダメージ軽減量。 */;
        int collisionStage = 0/**< @brief 敵の衝突ダメージ倍率を選ぶ現在段階。予測内の新規接触で進める。 */, collisionGraceTicks = 0/**< @brief 同じ相手との接触で段階を再加算しない猶予回数（固定tick数）。 */;
        std::unordered_map<std::uintptr_t, int> collisionGraceByBall;/**< @brief 相手IDごとの残り猶予tick数。取得時は空で、実行時の相手別履歴をコピーするものではない。 */
        bool active = true/**< @brief 予測内のCCD参加フラグ。取得時はCanSimulate()の結果で、撃破状態とは独立する。 */, defeated = false/**< @brief 予測内の撃破フラグ。撃破されても物理的に活動を続ける球がある。 */, pocketed = false/**< @brief 取得・更新した入球フラグ。入球に伴う全非活動状態をこの1値だけで判定するものではない。 */, playerSimulation = true/**< @brief プレイヤー用の摩擦・連続停止判定を進める予測内フラグ。activeとは別。 */;
        int stopCount = 0/**< @brief プレイヤー摩擦が数える連続低速回数。取得時は0で、実球の途中カウンターを引き継がない。 */;
        BossCombatRules::State bossState;/**< @brief ボスの装甲・ブレイク等のコピー。予測内のBeginShotや接触・入球で更新する。 */
        BossEncounterRules::TurnState bossTurn;/**< @brief ボスのターン状態のコピー。終了後の敵攻撃・回復・補給の見積りにはさらにコピーして使う。 */
        bool bossMinion = false/**< @brief 実球がボスの護衛かを表す取得値。ショット終了時の退場見積りにも使う。 */;
        int plannedAttackDamage = 0/**< @brief 取得時に予定行動から求めた敵攻撃量。将来の敵攻撃見積り用で、プレイヤーHPへ直接適用しない。 */;
        bool hasPlannedAttack = false/**< @brief 取得時の敵が戦闘参加可能で、予定行動に攻撃があるか。 */;
        bool breakBallUsed = false/**< @brief 中立Break球の使用状態。取得値を基にボス接触や入球で更新する。 */;
        bool nuisanceBall = false/**< @brief 実球がNuisanceBallを持つかの取得値。非プレイヤー側の摩擦対象の判定に使う。 */;
    };

    /// @brief 保存済み接触区切りがない間の、非貫通球接触の表示情報。
    /// @note 先に壁の区切りが保存されれば、その後の球接触では設定しない。実際のダメージや連鎖の成立を保証しない。
    struct ContactGuide
    {
        bool hitBall = false/**< @brief 球接触のガイド値を設定したか。falseなら他の値を接触結果として使わない。 */;
        bool hitEnemy = false/**< @brief 設定時の相手のphysics.enemy。与ダメージや撃破を表す値ではない。 */;
        bool chainImpactCenter = false/**< @brief 設定時の相手が敵またはBreak球であるか。連鎖効果の成立を保証しない。 */;
        DirectX::SimpleMath::Vector3 playerPosition = DirectX::SimpleMath::Vector3::Zero/**< @brief 共有Pair処理直後のショット球の中心位置（ワールド座標）。 */;
        DirectX::SimpleMath::Vector3 ballPosition = DirectX::SimpleMath::Vector3::Zero/**< @brief 共有Pair処理直後の相手球の中心位置（ワールド座標）。 */;
        DirectX::SimpleMath::Vector3 ballDirection = DirectX::SimpleMath::Vector3::Zero/**< @brief 共有Pair処理直後の相手速度。長さ二乗が0.0001を超える場合だけ3成分で正規化し、それ以下は微小値や0が残る。 */;
    };

    /// @brief 軌跡、コピー上の球・資源の終点と、終了後の見積りを持つ予測結果。
    /// @details ballsは物理計算の終点を保持し、正常完了時のプレイヤーHPだけは終了時レリック回復も反映する。
    /// complete時に求めるボス終了・敵攻撃・補給等の見積りは、それらを実行してballsを書き換えた結果ではない。
    /// @note completeとpathTruncatedは独立する。早期終了では取得済みの値が一部入る場合があり、completeがfalseでも全値が既定値とは限らない。
    struct Result
    {
        std::vector<DirectX::SimpleMath::Vector3> path;/**< @brief ショット球の表示用中心座標列（ワールド座標、最大1000点）。同位置を重複させず、間隔・方向変化・接触で追加する。非活動時や上限後の最終位置は含まない場合がある。 */
        // 壁または貫通しない球と新たに接触すると、接触後の軌道区間が始まる。
        // AI はシミュレーション結果と軌道の全体を参照できる。
        std::vector<std::size_t> reflectionPathIndices;/**< @brief 壁反射または新規の非貫通球接触で記録したpathの0始まりの区切り添字。pathTruncatedがtrueの間は追加せず、同じ添字が重なる場合もある。 */
        ContactGuide initialContactGuide;/**< @brief 接触区切りがまだ保存されていない時に設定する球接触ガイド。先行する壁区切りがあれば設定しない。点数上限で区切りを保存できない場合は後続接触で更新され得る。 */
        std::vector<Ball> balls;/**< @brief 予測内の球の値一覧。取得順を保ち、生成したミニオンを末尾へ追加する。実ワールドへの借用ポインター一覧ではない。 */
		ShotRelicRules shot;/**< @brief 入力からコピーし、予測内でレリック等の接触・壁反射効果を更新したショット状態。 */
		CushionChargeRules::State cushionCharges{}/**< @brief 入力をコピーしてBeginPlayerShotを適用し、予測内の生成・消費・跳弾を反映した状態。 */;
		bool cushionBoostConsumed = false/**< @brief この予測で壁反射によるスタック消費が起きたか。Inputの同名値は引き継がない。 */;
        bool complete = false/**< @brief ステッパーの限界通知がなく、プレイヤー入球でHPが0になったか、全球の速度二乗0.03未満が11tick連続して終了したか。戦闘勝利や全ターン処理の完了ではない。 */, pathTruncated = false/**< @brief 1000点の保存上限によって新しい軌跡点を捨てたか。物理予測の終了やcompleteとは独立する。 */;
        int ticks = 0/**< @brief 摩擦処理後にContinuousBallStepper::Step()を試した外側ループ回数（最大1200）。途中終了や不正状態の検出回も数え、進行済み秒数を表す値ではない。 */, substeps = 0/**< @brief 各Step()が返した接触時刻探索反復回数の累計。初期時刻の接触処理は含まない。60000以上の停止判定はtick終了後なので、厳密な最大値60000ではない。 */, damage = 0/**< @brief 予測内で敵へ適用したダメージの累計。通常・範囲・入球・ボス固定効果を含み、プレイヤーのHP減少は含まない。 */;
        int bossFixedDamage = 0/**< @brief Break球または護衛との衝突でボスへ適用した固定ダメージの累計。ボス入球分は別。 */, breakBallHits = 0/**< @brief Break球または護衛のボス衝突処理回数。名前によらず護衛の衝突も含む。 */;
        int bossPocketDamage = 0/**< @brief ボスの入球効果で適用したダメージの累計。 */, bossPocketCount = 0/**< @brief ボス入球効果が受理された回数。戻り位置を確保できない接触等は含まない。 */;
        // 観測専用。従来のdamage（通常入球による残HP消滅も含む）や物理結果は変えない。
        int playerEnemyHpDamage = 0;
        int enemyEnemyHpDamage = 0;
        int otherEnemyHpDamage = 0;
        int normalPocketRemovedHp = 0;
        // 配置と敵HPの物理終点はそのまま保持する。以下は、
        // 敵の攻撃や次のプレイヤーショットの前に起きるショット終了時の遷移を表す。
        bool bossEncounterCleared = false/**< @brief complete時に物理終点から求めるボス戦クリア見積り。後続フェーズと通常敵の条件も使う。 */;
        bool bossCoreDefeated = false/**< @brief complete時に、本体または護衛が存在し、生存中のボス本体がないと判定したか。 */;
        bool bossPendingPhases = false/**< @brief complete時に、フェーズ戦でcurrentPhaseがtotalPhases未満か。次フェーズの生成は行わない。 */;
        int bossRemainingOrdinaryEnemies = 0/**< @brief complete時の終点で、活動中・未撃破・未入球かつHPが正の通常敵数。ボス本体と護衛を除く。 */;
        int expectedEnemyTurnDamage = 0/**< @brief complete時の敵の攻撃予定量から残シールドを差し引いた被害見積り。プレイヤーHPへは適用せず、敵ターン全体の実行結果ではない。 */;
        int bossMinionsRetiredAfterShot = 0/**< @brief complete時の終点から、ショット終了時に退場させる護衛数の見積り。balls自体を退場状態へ変更しない。 */;
        bool bossRecoveryStrongAttackAnnounced = false/**< @brief complete時にボス終了処理のコピーから求める、回復に伴う強攻撃予告の見積り。実イベントは通知しない。 */;
        bool bossAdvanceSupplyAttemptedIfTurnContinues = false/**< @brief complete時に、敵ターンへ進む場合のボス補給処理が消費されると見積もったか。実際の補給は行わない。 */;
        int bossAdvanceSupplyRequestedIfTurnContinues = 0/**< @brief complete時に、敵ターンへ進む場合のボス補給要求数として求めた値。ballsへ追加する球数ではない。 */;
		int chainImpactHits = 0/**< @brief 連鎖衝撃の範囲処理でHPを減らせた対象の延べ数。アンカー範囲攻撃など全範囲効果の共通カウントではない。 */;
        int stopShieldGranted = 0/**< @brief 発射時の付与量と、予測中のシールド加算・上限制限による残量差分の累計。 */;
        int playerShieldRemaining = 0/**< @brief 発射時のshotShieldから始め、予測内の獲得・吸収を反映した残シールド量。実行中の全シールド状態のコピーではない。 */;
        int eventBallHealing = 0;
        int eventBallHealingPotential = 0;
        int eventBallHealingLost = 0;
        ShotRelicRules::Recovery endOfShotRelicHealing{}; // 接触時の球回復を含まない。
        bool endOfShotRelicRecoveryResolved = false; // 正常終了へ到達し、終了時回復を一度解決したか。
        int playerShieldAbsorbed = 0/**< @brief 予測中のポケットダメージをシールドで吸収した累計量。後続の敵攻撃見積りによる吸収は加算しない。 */;
		BallStatus shotStatus{}/**< @brief 選択したショット球の調整値。通常は取得した性能値、offer指定時はそのstatusをコピーする。 */;
        BallCategory shotCategory = BallCategory::Standard/**< @brief offer、指定された現在カテゴリ、ショット定義IDの順で決めたカテゴリ。 */;
		PierceTraceRules::State pierceTraces{}/**< @brief 入力をコピーしてBeginShotを適用し、貫通痕・スタック生成やミニオン消費を反映した状態。 */;
		HeavyCollisionRules::State heavyCollisions{}/**< @brief 入力をコピーしてBeginShotを適用し、移動距離・衝突強化・消費と最後のEndShot集計を反映した状態。 */;
		AxisSupportRules::DeckCategories deckCategories{}/**< @brief 他軸支援の判定に使う、入力からコピーしたデッキ内カテゴリの有無。 */;
		int crossAxisSupportGeneratedThisShot = 0/**< @brief この予測ショットで成立した他軸支援生成の共有回数。全スタック増加数の累計ではない。 */;
		int heavyCollisionCount = 0/**< @brief 最終集計後のheavyCollisions.stackCountの写し。物理衝突の回数ではない。 */;
		int playerAnchorStacks = 0/**< @brief 入力から始め、敵錨の消費による変換等を反映した自錨スタック数。 */;
		int anchorConversionProgress = 0/**< @brief 敵錨から自錨への変換で持ち越す進捗値。入力をコピーして予測内で更新する。 */;
        int anchorNextGrantBonus = 0/**< @brief 入力からコピーして敵錨付与計算に使う追加値。この予測内では値自体を更新しない。 */;
		int cushionStrongUses = 0/**< @brief 壁反射処理で更新するcushionCharges.consumedThisShotの写し。跳弾登録など全消費の合計ではない。 */;
		int synergyDamageBonus = 0/**< @brief 接触ダメージへ加える保持値。現在のPredictでは設定せず、既定値0のまま。 */;
		bool cushionStrongConsumed = false/**< @brief 現在のPredictでは参照・更新しない保持フラグ。既定値falseのまま。 */;
		bool heavyFinisherConsumed = false/**< @brief 有効な重量フィニッシャーを範囲命中後に消費したか。予測内の再消費抑制に使う。 */;
		bool anchorFinisherTriggered = false/**< @brief この予測でアンカーフィニッシャーの敵錨消費処理を開始したか。再実行の抑制に使う。 */;
		bool anchorGrantCommitted = false/**< @brief この予測で最初の敵錨付与処理を済ませたか。上限等により実増加量が0でも設定され得る。 */;
		std::unordered_set<std::uintptr_t> uniquePiercedEnemies;/**< @brief この予測で貫通成立を記録した相異なる敵IDの集合。IDは比較用で参照解除しない。 */
        double milliseconds = 0.0/**< @brief シミュレーションループ後の返却経路で集計するPredict本体の実測経過時間（ミリ秒）。早期returnでは0のまま。入力構築や検証ファイル出力は含まない。 */;

        /// @brief 指定した接触区切りまで表示するための軌跡点数を求める。
        /// @param[in] reflections 許容する区切り数。reflectionPathIndicesの0始まりの添字として使う。
        /// @return 対応する区切りがあれば、その添字+1とpath.size()の小さい方。なければpath全体の点数。
        /// @note 区切りは壁反射だけでなく、新規の非貫通球接触も含む。返すのは保存点の数で、予測を再実行・打ち切りはしない。
        std::size_t PreviewPointCount(std::size_t reflections) const
        {
            return reflectionPathIndices.size() > reflections
                ? (std::min)(path.size(), reflectionPathIndices[reflections] + 1)
                : path.size();
        }
        /// @brief 指定した区切り数の先に、保存された接触区切りがあるかを判定する。
        /// @param[in] reflections reflectionPathIndicesの0始まりの添字として使う許容区切り数。
        /// @return reflectionPathIndices.size()がreflectionsより大きければtrue。
        /// @note 物理予測の完了やpathTruncatedを判定する関数ではなく、保存済み区切りだけを調べる。
        bool PreviewReachesLimit(std::size_t reflections) const
        {
            return reflectionPathIndices.size() > reflections;
        }
    };

    /// @brief 借用する実球・形状の一覧と、予測開始に使うゲーム側の値をまとめる。
    /// @details 一覧とルール値は自身が保持するが、一覧の要素が指す実体は所有・延命しない。入力を作った時点で実球の全状態を固定する型ではない。
    /// Predict()とWorldKey()は呼び出し中に実体を読み、その時点の球・形状を取得する。
    /// @pre 借用先、必要な兄弟コンポーネントと所有元を呼び出し中有効に保ち、取得中に変更・破棄しないこと。
    /// @note Predict()は入力値を包括的に正規化しない。台枠とポケットのnullの扱いはAPIごとに異なる。
    struct Input
    {
        std::vector<BallComponent*> balls;/**< @brief 取得順を渡す実球への借用ポインター一覧。Predict時の値取得ではnull・所有元なし・衝突コンポーネントなしを除く。 */
        std::vector<TableFrame*> tableFrames;/**< @brief 壁を取得する台枠への借用ポインター一覧。Predictは有効かつ所有元がアクティブな台枠を使う。要素と所有元は非nullで有効に保つ。 */
        std::vector<Pocket*> pockets;/**< @brief ポケット形状を取得する借用一覧。Predictはnull等を除くが、WorldKeyでは要素と所有元を無検査で参照するため有効に保つ。 */
        CushionChargeRules::State cushionCharges{}/**< @brief 予測開始前のクッション状態の値。PredictはコピーへBeginPlayerShotを適用する。 */;
        PierceTraceRules::State pierceTraces{}/**< @brief 予測開始前の貫通痕とスタックの値。PredictはコピーへBeginShotを適用する。 */;
        ShotRelicRules shot{}/**< @brief レリックやショット補正の値。Predict内へコピーし、offerがあればballIdだけをその定義IDへ置き換える。 */;
        int currentBallCategory = -1/**< @brief hasCurrentBallがtrueの場合に使う現在カテゴリの整数表現。未設定時の既定値は-1。 */;
        float pierceSpeedRetention = 1.0f/**< @brief offerなしの場合にショット球へ設定する貫通後速度保持率（無次元）。 */;
        int playerPocketDamage = 0/**< @brief ショット球が入球したとき、予測シールドで吸収する前のHPダメージ量。 */;
        int pierceMaximumUses = 0/**< @brief offerなしの場合にショット球へ設定する貫通使用回数の上限。 */;
        int relicAttackBonus = 0/**< @brief ショット球の攻撃値を設定するときに加えるレリック追加攻撃値。 */;
		HeavyCollisionRules::State heavyCollisions{}/**< @brief 重量スタックと強化・距離集計の開始値。Predict内のコピーへBeginShotを適用する。 */;
        AxisSupportRules::DeckCategories deckCategories{}/**< @brief 他軸支援に使うデッキ内カテゴリの有無。予測内へコピーする。 */;
        int playerAnchorStacks = 0/**< @brief 予測開始時点として渡す自錨スタック数。 */;
		int anchorConversionProgress = 0/**< @brief 予測開始時点として渡す敵錨から自錨への変換進捗。 */;
        int anchorNextGrantBonus = 0/**< @brief アンカー球の敵錨付与へ加算する開始値。予測内へコピーする。 */;
        int playerEnemyContacts = 0/**< @brief 実行時比較用のプレイヤー対敵の接触回数。WriteVerificationActualが出力し、Predictの開始値へは直接コピーしない。 */;
        int enemyEnemyContacts = 0/**< @brief 実行時比較用の敵同士の接触回数。WriteVerificationActualが出力し、Predictの開始値へは直接コピーしない。 */;
        bool hasCurrentBall = false/**< @brief currentBallCategoryが利用可能か。offerがない場合のカテゴリ選択に使う。 */;
        bool hasPierceBallCharger = false/**< @brief offerがplayer_pierceの場合に、基本貫通回数へ1を加え速度保持率を1にする条件。 */;
        bool cushionBoostConsumed = false/**< @brief 実行時比較の出力用フラグ。PredictはResultの同名フラグへコピーしない。 */;
        bool phaseBattle = false/**< @brief 終了後のボス戦判定でフェーズ進行条件を使うか。 */;
        bool previewPhaseActions = false/**< @brief 敵の予定行動を取得するとき、フェーズ進行用の行動予測を使うか。 */;
        int currentPhase = 0/**< @brief 終了後のボス戦判定に渡す現在フェーズ番号。 */, totalPhases = 0/**< @brief 終了後のボス戦判定に渡す総フェーズ数。 */;
        float chargeDamageMultiplier = 2.0f/**< @brief 敵の予定行動からチャージ攻撃量を見積もる際に使う倍率（無次元）。 */;
    };

    /// @brief 入力を読み取ってコピー上でショットを進め、軌跡と戦闘・資源の終点を求める。
    /// @param[in] input 借用する実球・形状の一覧と、予測開始時に使うルール値。
    /// @param[in] player GetBall()のアドレスをショット球IDに使い、攻撃値へ加えるオーラも読み取るプレイヤー。
    /// @param[in] velocity ショット球へ設定する初速度（ワールド距離/tick）。通常はYが0の有限値を使う。
    /// @param[in] skipFirstPlayerFriction trueなら最初のtickだけプレイヤー摩擦を省略する。
    /// @param[in] offer 非nullなら調整値・カテゴリ・定義IDを候補球の値へ置き換える。呼び出し中だけ借用し、保持しない。
    /// @return 所有するコピー上の球・軌跡・資源状態と終了判定。実ワールドへ結果を書き戻さない。
    /// @pre 借用先を有効に保ち、実球の必要な初期化・結び付けを済ませ、IDを区別できる一覧を用意すること。
    /// 性能値は共有物理・戦闘ルールの前提を満たすこと。offerの調整値もここでは正規化しない。
    /// @details 球を取得順にコピーし、ショット球の速度とショット状態を設定してから壁・ポケットを値へコピーする。
    /// 全活動球へ摩擦・開始処理を行い、ContinuousBallStepper::Step()で1tickずつ連続衝突判定する。
    /// 物理反復の限界通知、終了条件未達の1200tick、またはtick終了後の累積60000substepsを停止条件とし、適用済み結果は巻き戻さない。
    /// @note completeは、プレイヤー入球でHPが0になった場合、または非活動球も含む全コピー球の速度二乗0.03未満が11tick連続した場合の完了判定。
    /// 上限による停止と保存点上限を区別する。ループ後の返却経路では未完了でも重量のEndShot集計を行い、complete時だけ終了後のボス・敵ターン見積りを付ける。
    /// 正常完了時だけ接触時回復の後に終了時レリック回復をコピーHPへ適用し、死亡・未完了時は適用しない。
    /// @note 初速度の早期検査はX/Zの非有限値または長さ二乗0.0001以下を除くもので、全入力の有限性検査ではない。
    /// 早期に戻る場合、無効な速度なら全既定値、ショット球なし・非活動なら一部取得済みの値を返し、millisecondsは0のまま。
    /// @note 実行時と共有するルールを使うが、実際の全ゲームイベント・敵ターンを実行する関数ではない。
    Result Predict(const Input& input, const PlayerBall& player,
        const DirectX::SimpleMath::Vector3& velocity, bool skipFirstPlayerFriction, const PlayerBallData* offer = nullptr);
    // シーンの実体を借用せず、球・形状・スタックを値で所有する独立盤面。
    struct StandaloneBoard
    {
        std::vector<Ball> balls;
        std::vector<Collision::Segment> walls;
        std::vector<Collision::Sphere> pockets;
        std::string ballId;
        int heavyStacks = 0;
        int reflectionStacks = 0;
        PierceTraceRules::State pierce;
        int anchorStacks = 0;
    };
    // 発射直後と各固定tickの終点を短時間だけ借用できる。
    using TickObserver = std::function<void(const Result&)>;
    Result SimulateBoard(const StandaloneBoard& board,
        const DirectX::SimpleMath::Vector3& velocity, const TickObserver& observeTick = {});

    /// @brief 現在読み取れる入力の一部を混ぜ、キャッシュの再利用判定を補助する64ビットキーを求める。
    /// @param[in] input 球・台枠・ポケットへの借用一覧とゲーム側の値。
    /// @return アドレス由来ID、列挙順、選択した状態と浮動小数点のビット表現を混ぜたハッシュ値。
    /// @pre 台枠・ポケットの各要素と所有元は非nullで有効であり、球も必要な初期化を済ませていること。
    /// @details 呼び出しごとに球をコピーし、台枠やポケットの現在形状も読む。入力構築時の状態を保存する関数ではない。
    /// @note 全フィールドや全状態の同値、ハッシュの無衝突は保証しない。velocity、skipFirstPlayerFriction、offerも引数に含まれない。
    /// キャッシュには必要な呼び出し条件を別に併用する。アドレス・列挙順に依存するため、永続IDやプロセスをまたぐ比較には使わない。
    std::uint64_t WorldKey(const Input& input);

    /// @brief 検証を明示的に有効化した場合に、予測とキー比較の結果をJSONへ書き出す。
    /// @param[in] input Predict()とWorldKey()へ渡す入力。
    /// @param[in] player 予測対象のプレイヤー。
    /// @param[in] velocity 初速度（ワールド距離/tick）。
    /// @param[in] skipFirstPlayerFriction 最初のtickのプレイヤー摩擦を省略するか。
    /// @pre 有効時にはPredict()とWorldKey()の借用・数値の前提を満たすこと。
    /// @details _DEBUGかつ環境変数DX22_TEST_PREDICTIONが文字列1のときだけ、offerなしのPredict()を実行する。
    /// 現在の作業ディレクトリーを基準にruntimeを作り、runtime/shot_prediction_expected.jsonを上書きする。
    /// @note 通常構成では何もしない。world_unchangedは前後のキー一致であり、全ワールド不変の証明ではない。
    /// 出力成功を戻り値で通知せず、ファイルシステム例外は捕捉しない。
    void WriteVerificationPrediction(const Input& input, const PlayerBall& player,
        const DirectX::SimpleMath::Vector3& velocity, bool skipFirstPlayerFriction);
    /// @brief 検証を明示的に有効化した場合に、呼び出し時点の実球と終了後見積りをJSONへ書き出す。
    /// @param[in] input 実球を取得する一覧と、比較に使うゲーム側の値。
    /// @param[in] shotEndEffectsApplied trueなら終了効果後、falseなら物理停止時の観測として出力する。
    /// @pre 有効時には借用する実体と必要なコンポーネントを有効に保持すること。
    /// @details _DEBUGかつ環境変数DX22_TEST_PREDICTIONが文字列1のときだけ取得する。
    /// 現在の作業ディレクトリーを基準にruntimeを作り、runtime/shot_prediction_actual.jsonを上書きする。
    /// @note シミュレーションや実球の変更は行わず、呼び出し時点を自動でショット終端へ合わせることもしない。
    /// 出力成功を戻り値で通知せず、ファイルシステム例外は捕捉しない。
    void WriteVerificationActual(const Input& input, bool shotEndEffectsApplied = false);
}
