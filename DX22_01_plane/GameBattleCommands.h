#pragma once

// Game の実装外から使う、検証済みの戦闘進行要求.
class GameBattleCommands final
{
public:
    static void CompleteCurrentStage();
    static void BeginAimDirection();
    static void BeginPowerSelection();
    static void CancelShot();
    static int ConsumeBankShotDamageMultiplier();
    static int ConsumePlayerEnemyRelicDamageBonus();

    /// <summary>
    /// 戦闘コマンドの静的インターフェースをインスタンス化できないようにする。
    /// </summary>
    GameBattleCommands() = delete;
};
