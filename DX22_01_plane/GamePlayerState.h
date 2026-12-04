#pragma once

class PlayerBall;

// 有効なプレイヤー球と、ランが所有する状態や防御を同期する.
// ゲームオブジェクトは、この受け渡しのために Game の統括機能を必要としない.
class GamePlayerState final
{
public:
    static void ApplyTo(PlayerBall* player);
    static void CaptureFrom(const PlayerBall* player);
    static int PocketDamageAmount();
    static int AbsorbShieldDamage(int damage);

    /// <summary>
    /// プレイヤー状態の操作用クラスをインスタンス化できないようにする。
    /// </summary>
    GamePlayerState() = delete;
};
