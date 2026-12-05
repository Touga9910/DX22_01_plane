#pragma once

#include "BallPhysicsComponent.h"
#include "BallRenderComponent.h"
#include "BallStatusComponent.h"
#include "Collision.h"
#include "Component.h"
#include "SphereColliderComponent.h"
#include "StatusEffect.h"

#include <algorithm>
#include <functional>
#include <string>

class BallCollisionComponent;

/// @brief プレイヤー・敵などの球に共通するHP・物理・座標・ハンドラーの操作をまとめる。
/// @details 実体の値は同じ所有元のステータス・物理・コライダー・描画・衝突コンポーネントと分担する。
/// 取得した兄弟コンポーネントは借用し、所有権は GameObject にある。
/// @pre 兄弟コンポーネントを参照するAPIは、Awake() で必要な5型を正常取得し、参照先が有効な状態で使うこと。
/// @note 参照を返すAPIの値は借用であり、対応する実体の破棄後は使えない。直接状態効果とオーラの一覧は自身が保持する。
/// 物理値への直接書き込みでは正規化や他コンポーネントへの同期を自動実行しない。
/// 1固定tickは1/60秒で、速度はワールド距離/tick、加速度の記録値は1tickごとの速度差として扱う。
class BallComponent final : public Component
{
public:
    /// @brief 所有元から必要な兄弟コンポーネントを取得し、物理半径をコライダーへ反映する。
    /// @details BallStatusComponent、BallPhysicsComponent、SphereColliderComponent、BallRenderComponent、BallCollisionComponent を取得する。
    /// @pre GameObject への新規追加時に呼ばれるため、必要な5型を先に同じ所有元へ登録しておくこと。
    /// @note 自動追加は行わない。所有元がなければ何もせず、不足があれば所有元へ破棄要求を設定して戻る。
    /// 正常に取得しても、位置履歴やショット能力の初期化、BallCollisionComponent への BindBall() はここでは行わない。
    void Awake() override;

    /// @brief 未撃破ならステータス側の防御計算を適用し、HPが尽きた場合に Defeat() を呼ぶ。
    /// @param[in] damage 防御計算前の整数ダメージ。0や負値も最低1の計算対象となる。
    /// @note BallStatusComponent の防御値を使う。この型の CalculateDamageTaken() に含まれる状態効果・オーラ分を、ここで別途加算はしない。
    /// シールド計算は行わず、すでに撃破済みなら何もしない。
    void Damage(int damage);
	/// @brief 防御・シールド計算後の正のダメージをHPへ適用し、尽きた場合に Defeat() を呼ぶ。
	/// @param[in] damage 適用する最終ダメージ。0以下なら何もしない。
	/// @note 防御計算や最低1への補正は行わない。すでに撃破済みなら何もしない。
	void DamageAfterDefense(int damage);
    /// @brief 入力ダメージを Damage() へそのまま渡す。
    /// @param[in] damage 防御計算前の整数ダメージ。
    /// @note 状態効果やシールドを含む別の被ダメージ経路を、自動で選択する入口ではない。
    void TakeDamage(int damage);
    /// @brief 撃破状態とHP0を設定し、速度・加速度を0にして登録済みの撃破処理を呼ぶ。
    /// @details 物理半径をコライダーへ反映した後、撃破ハンドラーがあれば同期的に呼ぶ。すでに撃破済みなら何もしない。
    /// @note この関数自身は所有元を破棄せず、ショット能力や転がり回転も初期化しない。ハンドラーが行う副作用は呼び出し側の設定に従う。
    void Defeat();

    /// @brief ステータス側の撃破フラグを取得する。
    /// @retval true 撃破フラグが設定されている。
    /// @retval false 撃破フラグが解除されている。
    /// @note 現在HPから計算する値ではなく、HP0の判定とは独立する。
    bool IsDefeated() const { return m_StatusComponent->IsDefeated(); }
    /// @brief 現在HPが0以下かを判定する。
    /// @retval true 現在HPが0以下。
    /// @retval false 現在HPが正。
    /// @note 撃破フラグは検査しない。
    bool IsHpZero() const { return GetHP() <= 0; }
    /// @brief 撃破フラグを解除し、物理半径をコライダーへ反映する。
    /// @note HPの回復、速度や転がり回転の初期化、所有元の有効化は行わない。
    void ResetDefeated();

    /// @brief 調整値を正規化して設定し、全回復・撃破解除と物理係数・半径への反映を行う。
    /// @param[in] status コピーして設定する調整値。
    /// @details 現在HPを既存の最大HPへ戻し、撃破フラグを解除する。質量・反発・摩擦を物理側へコピーし、UpdateRadius() を行う。
    /// @note 最大HPと戦闘補正は維持する。速度、状態効果、ショット中の能力履歴は初期化しない。
    void SetStatus(const BallStatus& status);
    /// @brief ステータス側に保持する調整値を取得する。
    /// @return BallStatus への読み取り専用の借用参照。
    /// @note 物理値を変更可能な参照から直接変えた場合、その変更をこの値へ書き戻す処理はない。
    const BallStatus& GetStatus() const { return m_StatusComponent->GetStatus(); }

    /// @brief 現在HPを取得する。
    /// @return ステータス側が保持する0以上、最大HP以下の値。
    int GetHP() const { return m_StatusComponent->GetCurrentHp(); }
    /// @brief 最大HPを取得する。
    /// @return ステータス側が独立して保持する1以上のHP上限。
    int GetMaxHP() const { return m_StatusComponent->GetMaxHp(); }
    /// @brief 基本値・戦闘補正・直接状態効果・オーラを合算した攻撃力を取得する。
    /// @return 合算結果を0以上へ制限した整数値。
    /// @pre 合算の途中結果が int の範囲で表せること。
    int GetAttack() const
    {
        return (std::max)(0, m_StatusComponent->GetAttack() +
            m_StatusEffects.GetAttackModifier() +
            m_AuraStatusEffects.GetAttackModifier());
    }
    /// @brief 基本値・戦闘補正・直接状態効果・オーラを合算した防御力を取得する。
    /// @return 合算結果を0以上へ制限した整数値。
    /// @pre 合算の途中結果が int の範囲で表せること。
    int GetDefense() const
    {
        return (std::max)(0, m_StatusComponent->GetDefense() +
            m_StatusEffects.GetDefenseModifier() +
            m_AuraStatusEffects.GetDefenseModifier());
    }
    /// @brief この型の GetDefense() を入力ダメージから引き、最低1の被ダメージを計算する。
    /// @param[in] damage 防御計算前の整数ダメージ。
    /// @return max(1, damage - GetDefense()) の値。HPや撃破状態は変更しない。
    /// @pre 防御値の合算と減算結果が int の範囲で表せること。
    /// @note 状態効果とオーラも防御へ含む。Damage() 内のステータス側だけの防御計算とは区別する。
    int CalculateDamageTaken(int damage) const
    {
        return (std::max)(1, damage - GetDefense());
    }
    /// @brief ステータス側の攻撃・防御の戦闘補正を設定する。
    /// @param[in] attackModifier 攻撃補正。負値は0とする。
    /// @param[in] defenseModifier 防御補正。負値は0とする。
    /// @note 基本値や状態効果・オーラ、HPは変更しない。
    void SetCombatModifiers(int attackModifier, int defenseModifier)
    {
        m_StatusComponent->SetCombatModifiers(
            attackModifier,
            defenseModifier);
    }
    /// @brief 球へ直接適用する状態効果の一覧をコピーして置き換える。
    /// @param[in] effects 保持する状態効果の値。
    /// @note オーラ用の一覧は変更しない。効果の経過時間を進める処理もここでは行わない。
    void SetStatusEffects(const StatusEffectCollection& effects)
    {
        m_StatusEffects = effects;
    }
    /// @brief 直接適用する状態効果を変更するための参照を取得する。
    /// @return 自身が保持する状態効果一覧への借用参照。
    StatusEffectCollection& GetMutableStatusEffects() { return m_StatusEffects; }
    /// @brief 直接適用する状態効果を読み取る。
    /// @return 自身が保持する状態効果一覧への読み取り専用の借用参照。
    const StatusEffectCollection& GetStatusEffects() const { return m_StatusEffects; }
    /// @brief オーラ由来の状態効果の一覧をコピーして置き換える。
    /// @param[in] effects 保持するオーラ効果の値。
    /// @note 直接適用する状態効果の一覧は変更しない。
    void SetAuraStatusEffects(const StatusEffectCollection& effects)
    {
        m_AuraStatusEffects = effects;
    }
    /// @brief オーラ由来の状態効果を読み取る。
    /// @return 自身が保持するオーラ効果一覧への読み取り専用の借用参照。
    const StatusEffectCollection& GetAuraStatusEffects() const
    {
        return m_AuraStatusEffects;
    }
    /// @brief 保持する分裂能力フラグを取得する。
    /// @return BallStatus の abilities.split。能力の発動条件や実行結果を判定する値ではない。
    bool HasSplitAbility() const { return GetStatus().abilities.split; }
    /// @brief 保持する貫通能力フラグを取得する。
    /// @return BallStatus の abilities.pierce。残り貫通回数や接触条件は検査しない。
    bool HasPierceAbility() const { return GetStatus().abilities.pierce; }
    /// @brief 保持するアンカー能力フラグを取得する。
    /// @return BallStatus の abilities.anchor。停止状態や免疫設定は検査しない。
    bool HasAnchorAbility() const { return GetStatus().abilities.anchor; }
    /// @brief 接続済みの衝突コンポーネントへショット能力の初期化を委譲する。
    /// @details 衝突側の貫通使用回数・貫通先・接触先・ショットの勢いと追突使用履歴を初期化する。
    /// @note 衝突コンポーネントを取得していなければ何もしない。位置、速度、HP、能力設定は変更しない。
    void ResetShotAbilityState();

    /// @brief 現在HPを0から既存の最大HPまでへ制限して設定する。
    /// @param[in] hp 設定する現在HP。
    /// @note 撃破フラグは変更しない。続けて行う同期は物理半径からコライダーへの反映だけである。
    void SetHP(int hp);
    /// @brief 最大HPを1以上に設定し、現在HPの超過分を切り詰める。
    /// @param[in] maxHp 設定する上限。1未満は1とする。
    /// @note 上限を増やしても回復せず、撃破フラグも変更しない。その後、物理半径をコライダーへ反映する。
    void SetMaxHP(int maxHp);
    /// @brief 調整値を正規化して置き換え、物理係数と半径へ反映する。
    /// @param[in] status コピーして設定する調整値。
    /// @details 質量・反発・摩擦を物理側へコピーし、UpdateRadius() を行う。現在HPは既存の最大HPまでへ制限する。
    /// @note SetStatus() と異なり、全回復や撃破解除を行わない。最大HP、速度、状態効果、能力履歴は維持する。
    void ApplyStatusValuesOnly(const BallStatus& status);

    /// @brief 現在位置を物理ステップの開始位置として保存し、速度のY成分を0にする。
    /// @note 位置を移動させず、摩擦の適用や停止回数の更新も行わない。
    void BeginPhysicsStep();
    /// @brief 保存した開始位置と現在位置のXZ変位から転がり回転を更新する。
    /// @details 水平変位が0.0001を超える場合、その長さを物理半径で割った角度の回転を現在の転がり回転へ右から掛ける。
    /// @pre 開始位置を適切に保存し、計算する位置と、移動時に用いる正の物理半径が有限であること。
    /// @note ステップ中の移動経路長の総和ではなく、開始点からの変位を使う。位置・速度・Transform の回転は変更せず、クォータニオンの正規化も行わない。
    void FinishPhysicsStep();
    /// @brief 保存している初期位置へ ResetAtPosition() を適用する。
    /// @note 初期位置の保存値、HP、撃破フラグは変更しない。
    void ResetToInitialPosition();
    /// @brief 指定位置へ戻し、速度・加速度・転がり回転とショット能力履歴を初期化する。
    /// @param[in] position 設定するワールド座標。物理ステップの開始位置にも保存する。
    /// @details 速度と加速度は0、転がり回転は単位クォータニオンにする。
    /// @note 初期位置の保存値、HP、撃破フラグ、Transform の回転・拡縮率は変更しない。
    void ResetAtPosition(
        const DirectX::SimpleMath::Vector3& position);
    /// @brief ポケットハンドラーがあれば呼び、なければ速度・加速度を0にする。
    /// @note ハンドラーがある場合はその処理へ委ね、ここで追加の停止や破棄を行わない。
    /// ポケット済み状態やHPの更新も、この関数自身が共通で設定するものではない。
    void OnPocketHit();

    /// @brief リセット先に使う初期位置を物理コンポーネントへ保存する。
    /// @param[in] position 保存するワールド座標。
    /// @note 現在位置や物理ステップの開始位置は変更しない。
    void SetInitialPosition(const DirectX::SimpleMath::Vector3& position)
    {
        m_PhysicsComponent->InitialPosition() = position;
    }

    /// @brief 物理側の現在速度を取得する。
    /// @return 1固定tick当たりのワールド座標の移動量を表す値のコピー。
    DirectX::SimpleMath::Vector3 GetVelocity() const { return m_PhysicsComponent->GetVelocity(); }
    /// @brief 物理側の転がり回転を取得する。
    /// @return 保持するクォータニオンのコピー。Transform の回転とは別の値。
    DirectX::SimpleMath::Quaternion GetRollingRotation() const { return m_PhysicsComponent->GetRollingRotation(); }
    /// @brief 物理側の衝突半径を取得する。
    /// @return 保持する半径（ワールド単位）。ステータス側の半径とは異なる場合がある。
    float GetRadius() const { return m_PhysicsComponent->GetRadius(); }
    /// @brief 所有元のTransformから位置を取得する。
    /// @return ワールド座標のコピー。Transform を取得できなければ原点。
    DirectX::SimpleMath::Vector3 GetPosition() const;
    /// @brief 所有元のTransformから回転を取得する。
    /// @return クォータニオンのコピー。Transform を取得できなければ単位クォータニオン。
    DirectX::SimpleMath::Quaternion GetRotation() const;
    /// @brief 所有元のTransformから各軸の拡縮率を取得する。
    /// @return 各軸の倍率のコピー。Transform を取得できなければ各成分が1の値。
    DirectX::SimpleMath::Vector3 GetScale() const;
    /// @brief 所有元のTransformの位置を置き換える。
    /// @param[in] position 設定するワールド座標。
    /// @note Transform を取得できなければ何もしない。入力を検証せず、位置履歴や速度も更新しない。
    void SetPosition(const DirectX::SimpleMath::Vector3& position);
    /// @brief 所有元のTransformの現在位置へ移動量を加える。
    /// @param[in] movement ワールド座標の各成分へ加算する値。
    /// @note Transform を取得できなければ何もしない。入力を検証せず、移動通知や位置履歴の更新は行わない。
    void Translate(const DirectX::SimpleMath::Vector3& movement);
    /// @brief 所有元のTransformの回転を置き換える。
    /// @param[in] rotation 設定するクォータニオン。
    /// @note Transform を取得できなければ何もしない。正規化せず、転がり回転も変更しない。
    void SetRotation(const DirectX::SimpleMath::Quaternion& rotation);
    /// @brief 所有元のTransformの拡縮率を置き換える。
    /// @param[in] scale 各軸に設定する倍率。
    /// @note Transform を取得できなければ何もしない。入力の検証や半径の再計算は行わない。
    void SetScale(const DirectX::SimpleMath::Vector3& scale);

    /// @brief 半径を非負へ補正してステータスへ設定し、その正規化結果を物理側とコライダーへ反映する。
    /// @param[in] radius 設定する半径（ワールド単位）。
    /// @note 現在HPは既存の上限までへ制限し、撃破フラグは維持する。0を設定してもモデル由来の半径へ求め直さない。
    /// 調整値全体の正規化を通すが、質量・反発・摩擦を物理側へ再コピーする操作ではない。
    void SetRadius(float radius);
    /// @brief 現在位置と物理半径から衝突判定用の球を組み立てる。
    /// @return 中心と半径の値のコピー。保持しているコライダーを返すものではない。
    Collision::Sphere GetSphere() const { return { GetPosition(), GetRadius() }; }
    /// @brief 物理側の現在速度が停止しきい値を下回るかを判定する。
    /// @retval true 速度の二乗が0.03を厳密に下回る。
    /// @retval false 上記の比較が成立しない。
    /// @note 瞬間判定であり、速度の変更や連続停止回数の管理は行わない。
    bool IsStopped() const { return m_PhysicsComponent->IsStopped(); }

    /// @brief 球の物理値と拡縮率を確認・編集するImGui欄を描画する。
    /// @param[in] label 見出しとImGuiの識別に使う文字列。
    /// @details 拡縮率の変更時は半径を再計算する。質量・反発・摩擦の編集は物理側の値を直接変える。
    /// @note 物理値の編集を BallStatus へ書き戻す処理ではなく、この関数が自動で調整値全体を同期することはない。
    void DrawImGui(const std::string& label);

    /// @brief ステータスの正の半径を優先し、それ以外はモデル半径と最大拡縮率から物理半径を求める。
    /// @details 明示値がなければ、モデル基準半径（描画コンポーネント未取得時は1）にTransformのX・Y・Zの最大倍率を掛ける。
    /// 得た物理半径をコライダーへ反映するが、ステータスへは書き戻さない。
    /// @note 拡縮率の絶対値を取らず、算出した値の有限性や正値を検査しない。
    void UpdateRadius();
    /// @brief 取得済みのコライダーへ物理側の半径だけを渡す。
    /// @note コライダーを取得していなければ何もしない。ステータス、HP、位置、速度、描画などをまとめて同期する操作ではない。
    /// コライダー側の設定関数が非負への補正を行うため、未検証の物理半径と常に同値になる保証はない。
    void SynchronizeComponents();

    /// @brief ポケット接触時に使うハンドラーを値として保持する。
    /// @param[in] handler OnPocketHit() から同期的に呼ぶ処理。空なら既定の停止処理を使う。
    /// @note 関数オブジェクトの移動後、その内部で借用する参照先の寿命は呼び出し側が維持する。
    void SetPocketHandler(std::function<void()> handler)
    {
        m_PocketHandler = std::move(handler);
    }

    /// @brief 撃破処理時に使うハンドラーを値として保持する。
    /// @param[in] handler Defeat() から同期的に呼ぶ処理。空なら追加の通知処理は行わない。
    /// @note 関数オブジェクトの移動後、その内部で借用する参照先の寿命は呼び出し側が維持する。
    void SetDefeatHandler(std::function<void()> handler)
    {
        m_DefeatHandler = std::move(handler);
    }

    /// @brief 所有元のGameObjectへ破棄要求を設定する。
    /// @note 所有元がなければ何もしない。実体の解放やHP・撃破フラグの設定はここでは行わない。
    void Destroy();

    /// @brief 物理側の速度を直接変更する参照を取得する。
    /// @return 1固定tick当たりのワールド移動量を表す内部値への借用参照。
    DirectX::SimpleMath::Vector3& GetMutableVelocity() { return m_PhysicsComponent->Velocity(); }
    /// @brief 物理側の加速度を直接変更する参照を取得する。
    /// @return 1tickごとの速度差を表す内部値への借用参照。
    DirectX::SimpleMath::Vector3& GetMutableAcceleration() { return m_PhysicsComponent->Acceleration(); }
    /// @brief 物理側の転がり回転を直接変更する参照を取得する。
    /// @return 内部クォータニオンへの借用参照。書き込み時の正規化は行わない。
    DirectX::SimpleMath::Quaternion& GetMutableRollingRotation() { return m_PhysicsComponent->RollingRotation(); }
    /// @brief 物理側の摩擦値を直接変更する参照を取得する。
    /// @return 1tickで減らす速さの基準値への借用参照。書き込み値の有限性や範囲は検査しない。
    float& GetMutableFriction() { return m_PhysicsComponent->Friction(); }

private:
    void ApplyStatusValues(const BallStatus& status);

private:
    BallStatusComponent* m_StatusComponent = nullptr;
    BallPhysicsComponent* m_PhysicsComponent = nullptr;
    SphereColliderComponent* m_ColliderComponent = nullptr;
    BallRenderComponent* m_RenderComponent = nullptr;
    BallCollisionComponent* m_BallCollisionComponent = nullptr;
    StatusEffectCollection m_StatusEffects;
    // 現在有効なフィールド上のオブジェクトから再構成する。プレイヤーの
    // 永続的な状態効果やラン中の状態効果を上書きしない。
    StatusEffectCollection m_AuraStatusEffects;

    std::function<void()> m_PocketHandler;
    std::function<void()> m_DefeatHandler;

};
