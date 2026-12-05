#pragma once

#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Component.h"

class TransformComponent;
class GameWorld;

/// @brief コンポーネントを所有し、更新・描画と終了通知をまとめて管理する。
/// @details コンポーネントの実体はこのオブジェクトが所有し、自身の破棄時に解放する。
/// コンストラクターで TransformComponent を自動追加し、そのポインターを保持する。
/// @note 取得 API が返すコンポーネントのポインターは借用値であり、呼び出し側へ所有権は移らない。
/// 借用先の実体はこのオブジェクトの破棄まで保持される。コンポーネント一覧の再確保だけでは実体のアドレスは変わらない。
/// @note Uninit() は終了通知を行うだけで、コンポーネントの解放や更新・描画の停止を行わない。
class GameObject
{
public:
    // -------------------------
    // 生成・終了
    // -------------------------

    /// @brief 名前を設定し、TransformComponent を自動追加してゲームオブジェクトを構築する。
    /// @param[in] name オブジェクトにコピーして保持する識別用の名前。
    /// @note 追加した TransformComponent の所有元を自身に設定し、登録後に Awake() を呼ぶ。
    explicit GameObject(const std::string& name);

    /// @brief 未完了の終了通知を行い、所有するコンポーネントを解放する。
    /// @details 本体で Uninit() を呼び、その後のメンバー破棄でコンポーネントの実体を破棄する。
    /// @note このオブジェクトが返した借用ポインター・参照は、破棄後に使用できない。
    ~GameObject();

    /// @brief 登録順に OnDestroy() を通知し、正常終了後に通知済み状態へ移行する。
    /// @details 正常に完了した後の再呼び出しでは何もしない。コンポーネントの実体や一覧は解放しない。
    /// @note 自身の有効フラグ・破棄要求は変更せず、更新・描画の入口も通知済み状態を判定しない。
    /// @note 完了フラグは全通知の後に設定するため、通知中の再入を防ぐ処理ではない。
    void Uninit();

    // -------------------------
    // 更新・描画
    // -------------------------

    /// @brief 有効なコンポーネントを登録順に通常更新する。
    /// @details 呼び出し時に自身が無効、または破棄要求済みなら何もしない。走査開始時の件数を対象とし、
    /// 各コンポーネントの実行前に破棄要求と有効状態を確認する。未開始なら Start() の後に Update() を呼ぶ。
    /// @note Start() は通常更新と固定更新で開始済み状態を共有し、初回の開始処理が戻った後に開始済みを記録する。
    /// Start() 後には状態を再確認しないため、そこで無効化や破棄要求を行っても同じコンポーネントの Update() は呼ばれ得る。
    /// @note 走査中の追加分はこの呼び出しでは処理せず、同じフレームの別の走査から参加し得る。
    /// SetActive() による自身の無効化は走査途中では再確認せず、破棄要求は次のコンポーネントの実行前に確認する。
    void Update();

    /// @brief 有効なコンポーネントを登録順に固定時間刻みで更新する。
    /// @details 呼び出し時に自身が無効、または破棄要求済みなら何もしない。走査開始時の件数を対象とし、
    /// 各コンポーネントの実行前に破棄要求と有効状態を確認する。未開始なら Start() の後に FixedUpdate() を呼ぶ。
    /// @note Start() は通常更新と固定更新で開始済み状態を共有し、初回の開始処理が戻った後に開始済みを記録する。
    /// Start() 後には状態を再確認しないため、そこで無効化や破棄要求を行っても同じコンポーネントの FixedUpdate() は呼ばれ得る。
    /// @note 走査中の追加分はこの呼び出しでは処理せず、同じフレームの別の走査から参加し得る。
    /// SetActive() による自身の無効化は走査途中では再確認せず、破棄要求は次のコンポーネントの実行前に確認する。
    void FixedUpdate();

    /// @brief 有効なコンポーネントの通常更新後の処理を、登録順に呼び出す。
    /// @details 呼び出し時に自身が無効、または破棄要求済みなら何もしない。走査開始時の件数だけを対象とし、
    /// 各コンポーネントの実行前に破棄要求と有効状態を確認する。
    /// @note Start() は呼ばず、未開始でも有効なコンポーネントには LateUpdate() を呼ぶ。
    /// 追加分はこの呼び出しの対象外で、自身の有効フラグは走査途中では再確認しない。
    void LateUpdate();

    /// @brief 有効なコンポーネントの描画処理を、登録順に呼び出す。
    /// @details 呼び出し時に自身が無効、または破棄要求済みなら何もしない。走査開始時の件数だけを対象とし、
    /// 各コンポーネントの実行前に破棄要求と有効状態を確認する。
    /// @note Start() は呼ばず、未開始でも有効なコンポーネントには Draw() を呼ぶ。
    /// 追加分はこの呼び出しの対象外で、自身の有効フラグは走査途中では再確認しない。
    void Draw();

    // -------------------------
    // 破棄状態
    // -------------------------

    /// @brief 破棄要求フラグを設定する。
    /// @details 実体の削除や OnDestroy() の通知は行わず、実際の削除は所有・管理側に委ねる。
    /// 以降の更新・描画は入口で実行を見合わせ、すでに進行中の走査は次のコンポーネントの実行前に中断する。
    /// @note 実行中のコールバックを中断する処理ではない。Start() 内の要求後も同じコンポーネントの更新は呼ばれ得る。
    void Destroy();

    /// @brief 破棄要求フラグを取得する。
    /// @retval true 破棄が要求されている。
    /// @retval false 破棄が要求されていない。
    /// @note 実体の解放や Uninit() の完了を表す値ではない。
    bool IsDead() const
    {
        return m_DestroyRequested;
    }

    /// @brief IsDead() と同じ破棄要求フラグを取得する。
    /// @retval true 破棄が要求されている。
    /// @retval false 破棄が要求されていない。
    bool IsDestroyRequested() const
    {
        return m_DestroyRequested;
    }

    // -------------------------
    // 名前
    // -------------------------

    /// @brief 保持している識別用の名前を取得する。
    /// @return 自身が所有する名前への借用の const 参照。
    /// @note 参照先は自身の破棄まで存在するが、SetName() によって内容が変わる。
    const std::string& GetName() const
    {
        return m_Name;
    }

    /// @brief 保持している識別用の名前を置き換える。
    /// @param[in] name コピーして保持する新しい名前。
    void SetName(const std::string& name)
    {
        m_Name = name;
    }

    // -------------------------
    // 有効状態
    // -------------------------

    /// @brief 自身の有効フラグを取得する。
    /// @retval true 有効フラグが設定されている。
    /// @retval false 有効フラグが解除されている。
    /// @note 破棄要求・終了通知済み状態とは独立しており、更新や描画が実行されることまでは保証しない。
    bool IsActive() const
    {
        return m_IsActive;
    }

    /// @brief 更新・描画の入口で使用する自身の有効フラグを設定する。
    /// @param[in] active true で有効、false で無効にする。
    /// @note 各コンポーネントの有効状態や破棄要求・終了通知済み状態は変更しない。
    /// 走査途中ではこのフラグを再確認しないため、進行中の走査を直ちに止める操作ではない。
    void SetActive(bool active)
    {
        m_IsActive = active;
    }

    // -------------------------
    // Transform取得
    // -------------------------

    /// @brief 構築時に自動追加した位置・姿勢用コンポーネントを取得する。
    /// @return 自身が所有する TransformComponent への借用ポインター。
    /// @note 所有権は移らず、呼び出し側で解放しない。自身の破棄後は使用できない。
    TransformComponent* GetTransform() const
    {
        return m_Transform;
    }

    // -------------------------
    // コンポーネント追加・取得
    // -------------------------

    /// @brief T として取得できる既存のコンポーネントを返し、なければ生成して登録する。
    /// @tparam T Component 自身またはその派生型。
    /// @tparam Args T のコンストラクターへ完全転送する引数の型。
    /// @param args 新規生成時に T のコンストラクターへ完全転送する引数。既存のものを再利用する場合は生成に使用しない。
    /// @return 登録済み、または新規に登録したコンポーネントへの借用ポインター。所有権は自身にある。
    /// @details 既存判定は T* への dynamic_cast の成功で行い、登録順で最初のものを返す。完全同一型だけの判定ではない。
    /// 新規生成時は所有元を自身に設定して一覧へ登録した後、Awake() を呼び出す。
    /// @note 自身やコンポーネントの有効状態、破棄要求、終了通知済み状態による検索・登録の制限は行わない。
    /// Start() はここでは呼ばず、対象となる最初の通常更新または固定更新で呼ぶ。
    /// 更新・描画の走査中の追加分はその走査の対象外だが、同じフレームの別の走査から参加し得る。
    /// @note 戻り値を呼び出し側で解放しない。自身の破棄後は使用できない。
    template<class T, class... Args>
    T* AddComponent(Args&&... args)
    {
        static_assert(
            std::is_base_of_v<Component, T>,
            "T must inherit from Component"
            );

        if (T* existing = GetComponent<T>())
        {
            return existing;
        }

        auto component =
            std::make_unique<T>(std::forward<Args>(args)...);

        T* componentPointer = component.get();

        componentPointer->SetOwner(this);

        m_Components.push_back(std::move(component));

        componentPointer->Awake();

        return componentPointer;
    }

    /// @brief T として扱える最初のコンポーネントを登録順に検索する。
    /// @tparam T Component 自身またはその派生型。
    /// @return T* への dynamic_cast に成功した最初のコンポーネントへの借用ポインター。
    /// @retval nullptr T として扱えるコンポーネントがない場合。
    /// @note 完全同一型だけでなく T の派生型も対象となり、有効状態・破棄要求・終了通知済み状態では絞り込まない。
    /// 所有権は移らず、戻り値を呼び出し側で解放しない。自身の破棄後は使用できない。
    template<class T>
    T* GetComponent() const
    {
        static_assert(
            std::is_base_of_v<Component, T>,
            "T must inherit from Component"
            );

        for (const auto& component : m_Components)
        {
            T* result = dynamic_cast<T*>(component.get());

            if (result != nullptr)
            {
                return result;
            }
        }

        return nullptr;
    }

    /// @brief T として扱えるコンポーネントが登録されているかを判定する。
    /// @tparam T Component 自身またはその派生型。
    /// @retval true T* への dynamic_cast に成功するコンポーネントが存在する。
    /// @retval false 該当するコンポーネントが存在しない。
    /// @note 有効状態・破棄要求・終了通知済み状態では絞り込まない。
    template<class T>
    bool HasComponent() const
    {
        return GetComponent<T>() != nullptr;
    }

    /// @brief T として扱えるすべてのコンポーネントを登録順に収集する。
    /// @tparam T Component 自身またはその派生型。
    /// @return T* への dynamic_cast に成功した借用ポインターの一覧。該当しなければ空の一覧。
    /// @note 有効状態・破棄要求・終了通知済み状態では絞り込まない。一覧自体は値として返す。
    /// 各実体の所有権は自身に残り、呼び出し側で解放しない。自身の破棄後は各ポインターを使用できない。
    template<class T>
    std::vector<T*> GetComponents() const
    {
        static_assert(
            std::is_base_of_v<Component, T>,
            "T must inherit from Component"
            );

        std::vector<T*> result;

        for (const auto& component : m_Components)
        {
            if (T* typedComponent = dynamic_cast<T*>(component.get()))
            {
                result.push_back(typedComponent);
            }
        }

        return result;
    }

private:
	friend class GameWorld;

    // -------------------------
    // メンバー変数
    // -------------------------

    std::string m_Name;                                      // GameObjectの識別用名称

    std::vector<std::unique_ptr<Component>> m_Components;    // このGameObjectが所有するコンポーネント一覧

    TransformComponent* m_Transform = nullptr;               // 自動追加されるTransformComponentへの参照

    bool m_IsActive = true;                                  // trueの場合、更新・描画処理の対象となる
    bool m_DestroyRequested = false;                         // 入口と各コンポーネント実行前で確認する破棄要求
    bool m_IsFinalized = false;                              // Uninitによる全OnDestroy通知が正常完了したか
};
