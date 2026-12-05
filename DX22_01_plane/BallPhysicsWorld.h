#pragma once

#include "ContinuousBallStepper.h"

#include <functional>

class BallComponent;
class GameWorld;

namespace DirectX::SimpleMath
{
    struct Vector3;
}

/// @brief 物理更新先のワールドと、更新中に呼び出す継続判定・移動通知をまとめる。
/// @details worldは借用し、コールバックはこの構造体に値として保持する。
/// @pre Step() の間、worldと列挙されるボール・衝突・物理・壁・ポケットの各コンポーネント、
/// その所有オブジェクト、およびコールバックの参照先を有効に保つこと。
/// コールバック内でも、更新中のこれらの実体を破棄してはならない。
struct BallPhysicsWorldContext
{
    /// @brief ボール・壁・ポケットを列挙し、移動や衝突の結果を反映する借用ワールド。
    GameWorld& world;
    /// @brief 初期接触処理後と各探索反復後に、以後の時間進行を続けるかを返す関数。
    /// @details falseで途中終了するが、それまでの接触・移動は巻き戻さない。
    /// 呼び出される時点で実行可能な関数を必ず設定する。空かどうかの検査は行わない。
    std::function<bool()> shouldContinue;
    /// @brief 各同期移動の直後に、対象球と移動前後のワールド座標を通知する関数。
    /// @details 引数は順に借用したball、移動前のfrom、移動後のto。座標の参照は呼び出し中だけ有効。
    /// ゼロ距離の移動も通知され得る。衝突応答による位置補正をすべて通知する関数ではない。
    /// 呼び出される時点で実行可能な関数を必ず設定する。空かどうかの検査は行わない。
    std::function<void(
        BallComponent&,
        const DirectX::SimpleMath::Vector3&,
        const DirectX::SimpleMath::Vector3&)> traceMovement;
};

/// @brief 実ワールドのボールを集め、1tickの連続衝突判定と衝突応答をまとめて実行する。
/// @details 球の移動と接触処理は借用したコンポーネントへ直接反映する。
/// 摩擦やtick開始時の停止判定をここで準備することはなく、事前の固定更新を前提とする。
class BallPhysicsWorld final
{
public:
    /// @brief 使用する同期移動・連続衝突判定モデルの識別名。文字列リテラルの寿命は静的。
    static constexpr const char* ModelName = "synchronized_ccd_toi_v1";
    /// @brief 対象球の接触履歴を整理し、連続衝突判定で1tick分の進行を試みる。
    /// @param[in] context 更新先ワールドと継続判定・移動通知。参照先の物理状態は変更する。
    /// @return 探索反復回数、進めたtick割合、処理限界の有無を表す結果。
    /// @pre 全対象球について当該tickの摩擦・停止状態を準備した後に、一度だけ呼ぶこと。
    /// contextと各借用先の寿命、および両コールバックの実行可能性を満たすこと。
    /// @details 活動中かつ破棄要求のない所有オブジェクトから、衝突処理へ参加できる球を集める。
    /// 各球で消失した相手の接触履歴と停止時の勢いを整理し、開始位置の保存と速度Y成分のゼロ化を行う。
    /// 次に物理状態・HP・攻撃値・敵IDなどのキーでstable_sortし、壁とポケットを用いたCCDを実行する。
    /// 同一キーの球は列挙順を保つため、その場合まで生成順から独立した処理順を保証しない。
    /// CCD終了後も参加可能な各球について、実際の水平移動から転がり回転を更新する。
    /// @note 1tickは従来の1/60秒の固定更新に対応する。速度はワールド距離/tickで、
    /// 戻り値のadvancedFractionは秒ではなくtick割合（1.0で1tick）。
    /// shouldContinueがfalseの場合は初期接触後または探索反復後に終了するため、
    /// limitReachedがfalseでも1tick完了とは限らない。途中までの変更は巻き戻さない。
    /// 衝突応答の具体的な効果はBallCollisionComponentへ委ねる。
    static ContinuousBallStepper::Result Step(
        const BallPhysicsWorldContext& context);
};
