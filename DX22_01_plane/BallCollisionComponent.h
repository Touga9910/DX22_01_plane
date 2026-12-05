#pragma once

#include "Collision.h"
#include "BallPhysicsRules.h"
#include "Component.h"
#include "SimpleMath.h"

#include <vector>

class BallComponent;
class BallPhysicsComponent;
class Pocket;

/// @brief 球を共有物理ルールへ接続し、環境・球接触からゲーム側の効果と通知を処理する。
/// @details 物理コンポーネントと BindBall() で指定された球を借用し、貫通・接触・ショットの勢いの履歴を自身で保持する。
/// @pre 値を間接参照するAPIでは Awake() による物理接続と BindBall() を済ませ、参照先を呼び出し中有効に保つこと。
/// コールバックやゲーム通知の途中で、それらの実体を直接解放してはならない。
/// @note CanSimulate() は物理参加の条件であり、敵の戦闘参加可否や撃破判定とは区別する。
/// CapturePhysicsBody() と CommitPhysicsBody() は対称な全状態の保存・復元ではない。
class BallCollisionComponent final : public Component
{
public:
    /// @brief 同じ所有元の物理コンポーネントを取得し、不足時は所有元へ破棄要求を設定する。
    /// @pre 新規追加の前に BallPhysicsComponent を同じ所有元へ登録しておくこと。
    /// @note 所有元がなければ何もしない。BallComponent の登録や BindBall() は行わない。
    void Awake() override;

    /// @brief 衝突処理で使う球への借用ポインターを保持する。
    /// @param[in] ball この衝突コンポーネントと同じ所有元に属する球。
    /// @pre ball と Awake() で取得する物理コンポーネントを、以後参照する間有効に保持すること。
    /// @note 同じ所有元かどうかは検査せず、所有権も取得しない。履歴や貫通回数は初期化しない。
    void BindBall(BallComponent& ball);
    /// @brief 所有元と関連コンポーネントが、物理的な衝突処理の対象かを判定する。
    /// @retval true 共通条件と、存在するプレイヤーまたは敵の参加条件を満たす。
    /// @retval false 所有元なし・無効・破棄要求済み、必要な接続なし、または参加条件を満たさない。
    /// @details 共通条件では自身、接続球、物理コンポーネントの有効状態を確認する。
    /// PlayerBall があれば有効・未撃破・未ポケットを要求する。PlayerBall がなく EnemyBall がある場合だけ、その有効・未ポケットを要求する。
    /// 両方の制御コンポーネントがなければ、共通条件だけで参加可能とする。
    /// @note 敵の撃破状態は除外条件ではなく、撃破済みの球も物理対象になり得る。戦闘参加可否や、数値全体の妥当性を判定する関数ではない。
    bool CanSimulate() const;
    /// @brief 指定一覧にない相手を、貫通先と接触先の履歴から取り除く。
    /// @param[in] activeBalls 残す相手のアドレスを照合する一覧。呼び出し後に一覧自体は保持しない。
    /// @note 記録したポインターの参照先を間接参照せず、アドレスの一致だけを調べる。球の位置や使用済み貫通回数は変更しない。
    void ForgetMissingContacts(const std::vector<BallComponent*>& activeBalls);
    /// @brief 移動区間のポケット接触を先に調べ、その後で壁との物理応答と関連通知を処理する。
    /// @param[in] movementStart この区間の開始ワールド座標。ポケットの線分判定に使う。
    /// @param[in] walls 一覧順に処理する壁線分の値。
    /// @param[in] interiorReference 壁の内向き法線を選ぶワールド座標の基準点。
    /// @param[in] pockets 一覧順に調べる借用ポケット。所有元がアクティブな要素の最初の接触を通知する。
    /// @pre 各借用先と、通知から参照する実体を呼び出し中有効に保つこと。球の計算値は各物理ルールの前提を満たすこと。
    /// @details CanSimulate() がfalseなら何もしない。先行するポケット判定が成立すれば、ハンドラーの処理結果によらず壁処理へ進まない。
    /// ボス用の追加壁を先に、次に渡された壁を処理し、位置・速度と停止時の勢いを反映する。まだ参加可能ならポケットを再確認する。
    /// @note ポケット自身の有効フラグは検査しない。壁の反射がfalseでも位置補正は反映し得る。
    /// 反射時は種別に応じたゲームイベントや計測を通知するため、純粋な値計算ではない。
    void ResolveEnvironment(
        const DirectX::SimpleMath::Vector3& movementStart,
        const std::vector<Collision::Segment>& walls,
        const DirectX::SimpleMath::Vector3& interiorReference,
        const std::vector<Pocket*>& pockets);
    /// @brief 2球の物理応答を反映し、新規接触と戦闘状態の条件に応じて能力・ダメージ・通知を処理する。
    /// @param[in,out] other 相手側の衝突コンポーネント。双方の物理状態・履歴などを更新し得る。
    /// @pre 双方の借用先と、通知から参照する実体を呼び出し中有効に保ち、物理値と識別子は共有ルールの前提を満たすこと。
    /// @details 自分自身との組合せ、または一方の CanSimulate() がfalseなら何もしない。
    /// 共有の Pair() の結果は双方へ先に反映し、新しい攻撃接触でない場合や BallsMoving 以外の戦闘状態では、その後の戦闘処理へ進まない。
    /// @note 種別や戦闘参加条件によって処理が分岐し、すべての接触でダメージやすべての能力が発生する保証はない。
    /// ショット効果の消費、HP・撃破状態の変更、ゲームイベントや計測通知が起こり得る。途中までの物理反映を巻き戻す操作ではない。
    void ResolveBallPair(BallCollisionComponent& other);
    /// @brief ショット由来の勢いフラグをtrueにする。
    /// @note 球の種別や速度は検査しない。撃破済み球の追突使用履歴、貫通回数や接触履歴は初期化しない。
    void BeginPlayerShotMomentum();
    /// @brief 現在速度に応じて、ショット由来の勢いフラグを解除する。
    /// @details 速度二乗が0.03以上でなければ解除する。追突使用履歴は保持する。
    /// @note 物理コンポーネントの取得が必要。速度や連続停止回数は変更しない。
    void ClearStoppedShotMomentum();
    /// @brief 貫通使用回数、貫通先・接触先の履歴とショットの勢いを初期化する。
    /// @details 追突使用済みフラグも解除する。
    /// @note 位置・速度・加速度、HPや能力設定、接続した球と物理コンポーネントは変更しない。
    void ResetShotAbilityState();
    /// @brief 接続球と物理側の現在値を、共有物理ルール用の値へコピーする。
    /// @return 位置・速度・性能・種別・貫通と接触履歴・ショットの勢いを持つ Body の値。
    /// @pre 所有元、接続球、物理コンポーネント、および現在ショットの照会先を有効に参照できること。
    /// @details 性能値は球の調整値をコピーした後、半径・質量・反発・摩擦を物理側の保持値で上書きする。
    /// 貫通上限と速度保持率は現在ショットの照会値を使う。敵フラグは EnemyBall の存在だけでなく戦闘参加可否を反映する。
    /// @note CanSimulate() や正規化を自動実行する関数ではない。IDと履歴には球のアドレス値を用いるが、返した値は実体の所有権を持たない。
    /// CommitPhysicsBody() がすべてのフィールドを逆に書き戻すわけではない。
    BallPhysicsRules::Body CapturePhysicsBody() const;
    /// @brief 共有物理状態の位置・速度・勢い・貫通使用回数と履歴を実体へ反映する。
    /// @param[in] body 書き戻す状態。入力自体は変更しない。
    /// @pre 所有元、接続球と物理コンポーネントを有効に保ち、履歴のIDはこの実装が対応付ける球のアドレス値であること。
    /// @details 勢いを反映した後、現在速度による解除判定を行う。強化消費フラグがtrueなら、存在する敵へ軽量補正の消費を委譲する。
    /// @note 性能値、半径・質量・反発・摩擦、種別、ID、貫通上限・保持率は書き戻さず、入力全体の検証も行わない。
    /// HPやダメージを直接適用する関数ではないが、履歴の再構築や能力消費には副作用がある。
    void CommitPhysicsBody(const BallPhysicsRules::Body& body);
    /// @brief 現存する貫通済みの相手から、接触範囲を抜ける水平単位方向を求める。
    /// @param[out] direction trueの場合だけ書く方向。falseなら変更しない。
    /// @retval true 現在のゲームワールドで、共有ルールの脱出条件を満たす相手を見つけた。
    /// @retval false 履歴なし、物理参加不可、または条件を満たす現存相手がない。
    /// @pre 履歴を照合する場合は GameRuntime のワールドを参照でき、位置・速度・半径が物理ルールの前提を満たすこと。
    /// @details 記録した相手のポインターを間接参照せず、ワールドの衝突コンポーネント一覧と照合してから相手の状態を取得する。
    /// @note 履歴の追加・削除や残り貫通回数の更新は行わない。列挙順で最初に条件を満たす相手の方向を返す。
    bool TryGetPierceExitDirection(DirectX::SimpleMath::Vector3& direction) const;

private:
    DirectX::SimpleMath::Vector3 GetPosition() const;
    void SetPosition(const DirectX::SimpleMath::Vector3& position);
    void Translate(const DirectX::SimpleMath::Vector3& movement);
    Collision::Sphere GetSphere() const;
    int GetAttack() const;
    bool HasPierceAbility() const;
    bool CheckPocketHitAlongMovement(
        const DirectX::SimpleMath::Vector3& movementStart,
        const std::vector<Pocket*>& pockets);
    void OnPocketHit();

private:
    BallComponent* m_BallComponent = nullptr;
    BallPhysicsComponent* m_PhysicsComponent = nullptr;
    int m_PierceUseCount = 0;
    BallPhysicsRules::ShotMomentum m_ShotMomentum;
    std::vector<const BallComponent*> m_PiercedBalls;
    std::vector<const BallComponent*> m_TouchingBalls;
};
