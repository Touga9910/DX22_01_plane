#pragma once

// 一回の戦闘の内部進行状態。ClearReward と GameOver は意図的に
// この状態機械の対象外にしている.
enum class BattleState
{
    Inactive,

    AimingDirection,
    AimingPower,

    BallsMoving,
    EnemyAttack,
    TurnEnd,

    Finished,
};

enum class BattleResult
{
    None,
    Victory,
    Defeat,
};

// 敵の行動はプレイヤーのショット前に決まり、次の敵フェーズまで
// 固定される。Wait は、予算を確定済みだった行動が.
// 取り消された場合も表す.
enum class EnemyActionType
{
    Wait,
    NormalAttack,
    ChargeStart,
    ChargeAttack,
};

enum class EnemyChargeState
{
    Normal,
    Charging,
};

// HP 変化や撃破時の後始末より前に取得する、不変の戦闘意図.
// 計測にはこの事実を使い、撃破済みの敵の現在の攻撃を問い合わせてはならない.
struct EnemyDefeatSnapshot
{
    EnemyActionType plannedAction = EnemyActionType::Wait;
    int attack = 0;
    float plannedDamageMultiplier = 1.0f;
    bool charging = false;
    int turnsUntilAttack = 0;
    bool chargeEnabled = false;
    bool stunned = false;
};

// ダメージの呼び出し側はゲームプレイ上の軸だけを渡す。そのため EnemyBall は、.
// 原因となったプレイヤーや子球の具体的なコンポーネントを知る必要がない.
enum class EnemyDamageKind
{
    Other,
    PierceAxis,
};

enum class ChargeInterruptReason
{
    None,
    Movement,
    PierceDamage,
    Pocketed,
    Defeated,
};

struct ChargeInterruptionResult
{
    ChargeInterruptReason reason = ChargeInterruptReason::None;
    float movementDistance = 0.0f;
    float movementThreshold = 0.0f;
    int pierceDamage = 0;
    float pierceDamageThreshold = 0.0f;

    /// <summary>
    /// チャージ中断の理由から、中断が実際に発生したかを判定する。
    /// </summary>
    bool WasInterrupted() const
    {
        return reason != ChargeInterruptReason::None;
    }
};

const char* ToString(BattleState state);
const char* ToString(BattleResult result);

/// <summary>
/// 敵の行動種別をログ用の文字列に変換する。
/// </summary>
inline const char* ToString(EnemyActionType action)
{
    switch (action)
    {
    case EnemyActionType::NormalAttack: return "normal_attack";
    case EnemyActionType::ChargeStart: return "charge_start";
    case EnemyActionType::ChargeAttack: return "charge_attack";
    default: return "wait";
    }
}

/// <summary>
/// 敵のチャージ状態をログ用の文字列に変換する。
/// </summary>
inline const char* ToString(EnemyChargeState state)
{
    return state == EnemyChargeState::Charging
        ? "charging"
        : "normal";
}

/// <summary>
/// チャージを中断した理由をログ用の文字列に変換する。
/// </summary>
inline const char* ToString(ChargeInterruptReason reason)
{
    switch (reason)
    {
    case ChargeInterruptReason::Movement: return "movement";
    case ChargeInterruptReason::PierceDamage: return "pierce_damage";
    case ChargeInterruptReason::Pocketed: return "pocketed";
    case ChargeInterruptReason::Defeated: return "defeated";
    default: return "none";
    }
}
