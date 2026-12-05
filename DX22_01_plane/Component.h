#pragma once

class GameObject;
class TransformComponent;

/// @brief GameObject に登録するコンポーネントの基底クラス。
/// @details ライフサイクルのコールバック、所有元への借用ポインター、自身の有効フラグを提供する。
/// 新規生成時は未所属・有効・未開始であり、GameObject の登録処理が所有元の設定と Awake() の呼び出しを行う。
/// @note 基底の各コールバックは空実装。更新・描画時の選別と開始済み状態の管理は所有元が行い、
/// コールバック自体を直接呼んでも、有効フラグや所有元の状態を検査する処理は実行されない。
class Component
{
public:
    /// @brief 所有元なし、有効かつ未開始の状態で構築する。
    Component() = default;
    /// @brief 基底ポインターを通じて派生コンポーネントの実体を破棄する。
    /// @note このデストラクター自身は OnDestroy() を呼び出さない。終了通知は所有元の Uninit() が担当する。
    virtual ~Component() = default;

    // -------------------------
    // ライフサイクル
    // -------------------------

    /// @brief 新規登録直後の初期化処理を派生クラスに提供する。
    /// @details GameObject の AddComponent() が新しい実体へ所有元を設定して登録した後、同期的に呼ぶ。
    /// @note 所有元と自身の有効状態、および所有元の破棄要求では呼び出しを制限しない。既存の実体を再利用した場合は呼ばない。
    virtual void Awake() {}

    /// @brief 最初の通常更新または固定更新に先立つ開始処理を派生クラスに提供する。
    /// @details 所有元が Update() または FixedUpdate() の実行対象としたとき、未開始ならその更新の直前に呼ぶ。
    /// 両更新は開始済み状態を共有し、Start() から戻った後に開始済みを記録する。
    /// @note 開始処理中の再入を防ぐ処理ではない。Start() 後には状態を再確認しないため、
    /// ここで無効化や所有元への破棄要求を行っても、同じコンポーネントの Update() または FixedUpdate() は呼ばれ得る。
    virtual void Start() {}

    /// @brief 通常更新で行う処理を派生クラスに提供する。
    /// @details 所有元の通常更新で、自身が有効なら呼び出し対象となる。未開始なら先に Start() を呼ぶ。
    /// @note 所有元の更新入口で有効状態と破棄要求を、各コンポーネントの実行前に破棄要求を確認する。
    /// 開始時の件数を超える追加分はこの走査には含めない。
    virtual void Update() {}

    /// @brief 固定時間刻みの更新で行う処理を派生クラスに提供する。
    /// @details 所有元の固定更新で、自身が有効なら呼び出し対象となる。未開始なら先に Start() を呼ぶ。
    /// @note 所有元の更新入口で有効状態と破棄要求を、各コンポーネントの実行前に破棄要求を確認する。
    /// 固定刻みの時間管理は呼び出し側が担当し、このコールバックは経過時間を引数として受け取らない。
    virtual void FixedUpdate() {}

    /// @brief 通常更新後の処理を派生クラスに提供する。
    /// @details 所有元の LateUpdate() が、自身を有効な実行対象としたときに呼ぶ。
    /// @note この段階では Start() を呼ばないため、未開始のコンポーネントにも通知され得る。
    virtual void LateUpdate() {}

    /// @brief 描画段階の処理を派生クラスに提供する。
    /// @details 所有元の Draw() が、自身を有効な実行対象としたときに呼ぶ。
    /// @note この段階では Start() を呼ばないため、未開始のコンポーネントにも通知され得る。
    virtual void Draw() {}

    /// @brief 所有元の終了通知で行う処理を派生クラスに提供する。
    /// @details GameObject の Uninit() が、有効状態や開始済み状態によらず登録順に呼び出す。
    /// @note 通知そのものはコンポーネントの実体を解放しない。所有元は全通知の正常終了後に完了を記録し、
    /// その後の再通知を抑制するが、通知中の再入を防ぐ処理ではない。
    virtual void OnDestroy() {}

    // -------------------------
    // 所有オブジェクトの取得
    // -------------------------

    /// @brief 自身の所有元を取得する。
    /// @return 所有元の GameObject への借用ポインター。未所属なら nullptr。
    /// @note 所有権は移らず、呼び出し側で解放しない。所有元の破棄後は使用できない。
    /// 所有元の有効状態・破棄要求・終了通知済み状態や、自身の有効状態では絞り込まない。
    GameObject* GetGameObject() const;

    /// @brief 所有元が保持する位置・姿勢用コンポーネントを取得する。
    /// @return 所有元の TransformComponent への借用ポインター。未所属なら nullptr。
    /// @note 所有権は所有元に残り、呼び出し側で解放しない。所有元の破棄後は使用できない。
    /// 所有元の有効状態・破棄要求・終了通知済み状態や、自身の有効状態では絞り込まない。
    TransformComponent* GetTransform() const;

    // -------------------------
    // 有効状態
    // -------------------------

    /// @brief 自身の有効フラグを取得する。
    /// @retval true 有効フラグが設定されている。
    /// @retval false 有効フラグが解除されている。
    /// @note 所有元の状態は調べないため、true だけで更新・描画の実行を保証するものではない。
    bool IsEnabled() const
    {
        return m_IsEnabled;
    }

    /// @brief 自身の有効フラグだけを変更する。
    /// @param[in] enabled true で有効、false で無効にする。
    /// @note 所有元の状態や開始済み状態は変更せず、Awake()、Start()、OnDestroy() も呼ばない。
    /// 実行中のコールバックを中断する操作ではなく、以降の有効状態の確認で参照される。
    void SetEnabled(bool enabled)
    {
        m_IsEnabled = enabled;
    }

private:
    friend class GameObject;

    // -------------------------
    // 所有元設定
    // -------------------------

    // GameObjectの新規登録時に、実体を所有するオブジェクトへの借用ポインターを設定する。
    void SetOwner(GameObject* owner)
    {
        m_Owner = owner;
    }

private:
    // -------------------------
    // メンバー変数
    // -------------------------

    GameObject* m_Owner = nullptr;   // このコンポーネントを所有するGameObject。未設定時はnullptr

    bool m_IsEnabled = true;         // 所有元が更新・描画時に確認する有効フラグ。所有元の状態とは独立
    bool m_HasStarted = false;       // 通常更新と固定更新で共有し、Startから戻った後にtrueとなる開始済みフラグ
};
