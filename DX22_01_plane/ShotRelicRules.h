#pragma once

#include "GameTypes.h"
#include <algorithm>

/// @brief 1ショット中のレリック所持値・接触回数・発動待ち状態を扱う値型。
/// @details 実行時と予測内のコピーから使い、保持値と条件から倍率・追加ダメージを返す。HPや実球へ直接適用せず、報酬やラン全体の記録も扱わない。
/// @note ショット開始時の値の構築・初期化と、接触や停止を通知する時機は呼び出し側が管理する。値の直接代入を検査・正規化する型ではない。
/// 回数と追加値は通常0以上で使い、整数の加算は int の範囲に収めること。
struct ShotRelicRules
{
    static constexpr int EmergencyRepairContactThreshold = 3;
    static constexpr int EmergencyRepairHealAmount = 1;

    struct Recovery
    {
        int potential = 0, effective = 0, lost = 0;
        int hpBefore = 0, hpAfter = 0;
    };

    std::array<bool, static_cast<std::size_t>(RelicType::Count)> relics{}/**< @brief レリック種別を添字とする所持フラグのコピー。所有する固定長配列で、全要素falseから始まる。 */;	    // 現在所持しているレリックの有無
    std::string ballId;/**< @brief このショットに使う球の定義ID。各効果の対象球判定に使う所有文字列。 */														    // このショットで使用しているボール定義ID
    int collisionBonus = 0/**< @brief CollisionAttackUp 所持時の Contact() 通知ごとに蓄積する追加攻撃値。 */, playerEnemyContacts = 0/**< @brief Contact(true) の通知回数。幾何学的な接触の自動検出値ではない。 */, enemyEnemyContacts = 0/**< @brief Contact(false) の通知回数。分類の正しさは呼び出し側が担う。 */;	// 衝突系レリックの加算値と接触回数
    int wallContacts = 0/**< @brief Wall() で通知された壁接触回数。バウンド以外の球でも増える。 */, bounceBonus = 0/**< @brief 対象レリックと player_bounce の壁通知で上限3まで蓄積し、該当する追加ダメージ取得時に0へ戻す値。 */;									    // 壁接触回数とバウンドボール用の蓄積ダメージ
    bool bankReady = false/**< @brief 所持条件を満たした壁通知で準備されたバンクショットが待機中か。 */, bankConsumed = false/**< @brief このショットでバンク倍率を既に消費したか。再準備を抑制する。 */, anchorStopped = false/**< @brief player_anchor で Anchor() の停止通知を受けたか。速度を直接判定した結果ではない。 */;		// バンクショット準備・消費状態とアンカー停止状態
    float launchPower = 0.0f/**< @brief 発射時の威力として渡す値。通常の呼び出し元は初速度の長さ（ワールド距離/tick）を使い、標準球の4.0001以下の条件に使う。 */;											    	// ショット開始時の発射威力

    /// @brief 指定レリックの所持フラグを読む。
    /// @param[in] type 所持を調べるレリック種別。
    /// @return relics の対応要素の値。
    /// @pre type の整数表現が0以上 RelicType::Count 未満であること。範囲検査は行わない。
    /// @note 状態は変更しない。
    bool Has(RelicType type) const { return relics[static_cast<std::size_t>(type)]; }	// 指定したレリックを所持していればtrueを返す

    // 呼出し側が正常なショット終了へ到達した時だけ適用する。
    // HPや所持値・接触回数は変更せず、満HPで失われる回復も分けて返す。
    Recovery EmergencyRepairRecovery(int hp, int maxHp) const
    {
        Recovery result;
        result.hpBefore = result.hpAfter = hp;
        if (!Has(RelicType::EmergencyRepairKit) ||
            playerEnemyContacts + enemyEnemyContacts < EmergencyRepairContactThreshold)
            return result;
        result.potential = EmergencyRepairHealAmount;
        result.effective = (std::max)(0, (std::min)(maxHp, hp + result.potential) - hp);
        result.lost = result.potential - result.effective;
        result.hpAfter += result.effective;
        return result;
    }

    /// @brief 壁接触の通知を1回数え、バウンド蓄積とバンク待機状態を更新する。
    /// @details wallContacts は常に1増やす。BounceBallSpring を所持し ballId が player_bounce なら bounceBonus を1増やして上限3に収める。
    /// BankShot を所持し未消費なら bankReady を true にする。球IDはこのバンク待機判定には使わない。
    /// @note 実際の壁・反射・接近方向は検査しない。回数を増やすべき接触だけを呼び出し側が通知する。負の蓄積値を0へ直す処理はない。
    void Wall()
    {
        ++wallContacts;
        if (Has(RelicType::BounceBallSpring) && ballId == "player_bounce")
            bounceBonus = (std::min)(3, bounceBonus + 1);
        if (Has(RelicType::BankShot) && !bankConsumed) bankReady = true;
    }

    /// @brief 待機中のバンクショットを1回だけ消費し、ダメージへ掛ける倍率を返す。
    /// @retval 2 BankShot を所持し、待機中かつ未消費だったため、待機を解除して消費済みにした。
    /// @retval 1 条件を満たさず、状態を変更しなかった。
    /// @note 倍率を返すだけで、ダメージやHPへ実際に適用する処理は行わない。球IDや接触相手は検査しない。
    int ConsumeBankShotDamageMultiplier()
    {
        if (!Has(RelicType::BankShot) || !bankReady || bankConsumed) return 1;
        bankReady = false;
        bankConsumed = true;
        return 2;
    }

    /// @brief 球ID・接触履歴と所持レリックから追加ダメージを求め、該当するバウンド蓄積だけを消費する。
    /// @return 条件を満たす各レリックの追加値の合計。保持値の範囲補正は行わない。
    /// @details StandardBallScope 所持かつ player_standard で、launchPower が4.0001以下、wallContacts が0なら1を加える。
    /// HeavyBallCore 所持かつ player_heavy なら1を加える。BounceBallSpring 所持かつ player_bounce なら bounceBonus を加えて0へ戻す。
    /// AnchorBallChain 所持かつ player_anchor で anchorStopped が true なら1を加える。
    /// @note バウンド条件が不成立なら bounceBonus は維持する。他の該当追加値はこの呼び出しだけでは消費済みにならず、繰り返し取得できる。
    /// 呼び出し側がプレイヤー対敵の適切な接触で使う。相手種別・撃破・HPはここでは検査しない。
    int ConsumePlayerEnemyRelicDamageBonus()
    {
        int bonus = 0;
        if (Has(RelicType::StandardBallScope) && ballId == "player_standard" &&
            launchPower <= 4.0001f && wallContacts == 0) ++bonus;
        if (Has(RelicType::HeavyBallCore) && ballId == "player_heavy") ++bonus;
        if (Has(RelicType::BounceBallSpring) && ballId == "player_bounce")
        {
            bonus += bounceBonus;
            bounceBonus = 0;
        }
        if (Has(RelicType::AnchorBallChain) && ballId == "player_anchor" && anchorStopped) ++bonus;
        return bonus;
    }

    /// @brief 使用球が player_anchor の場合だけ、停止通知を記録する。
    /// @details ballId が一致すれば anchorStopped を true にし、それ以外なら何もしない。
    /// @note 停止速度やレリック所持の検査は行わない。一度設定したフラグはこの関数では解除しない。
    void Anchor() { if (ballId == "player_anchor") anchorStopped = true; }	// アンカーボールが停止状態へ入ったことを記録

    /// @brief 呼び出し側が分類した球接触を数え、所持条件に応じて衝突追加値を増やす。
    /// @param[in] playerEnemy true はプレイヤー対敵、false は敵同士の接触として通知する。
    /// @details 指定された側の接触回数を1増やす。CollisionAttackUp を所持していれば、分類によらず collisionBonus も1増やす。
    /// @note 球の実体・種別や接触の成立は検査しない。false を中立球などの無関係な接触を無視する指定として使わない。
    void Contact(bool playerEnemy)
    {
        if (playerEnemy) ++playerEnemyContacts;
        else ++enemyEnemyContacts;
        if (Has(RelicType::CollisionAttackUp)) ++collisionBonus;
    }

    /// @brief 現在保持するショット中の衝突追加値を取得する。
    /// @return collisionBonus の値。所持レリックによる再判定や非負への補正はしない。
    /// @note 状態を変更せず、取得で追加値を消費しない。
    int GetCurrentShotCollisionAttackBonus() const { return collisionBonus; }	// 現在のショットで蓄積した衝突追加ダメージを返す
};
