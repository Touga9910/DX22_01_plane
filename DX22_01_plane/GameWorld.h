#pragma once

#include "Component.h"
#include "GameObjectTag.h"

#include <memory>
#include <string>
#include <type_traits>
#include <vector>

class GameObject;

/// @brief ゲームオブジェクトを所有し、生成・遅延破棄・更新の呼び出しと検索を管理する。
/// @details Create() で登録した GameObject の実体を所有する。取得 API の生ポインターは借用値で、所有権は移らない。
/// RemoveDestroyed() による対象の削除、Clear()、ワールド自身の破棄後は、対応するオブジェクトとコンポーネントの借用ポインターを使用できない。
/// @note 破棄要求だけでは実体を解放しない。検索・巡回では所有元の破棄要求を選別に使い、
/// オブジェクトの有効フラグ、コンポーネントの有効フラグ、終了通知済み状態では除外しない。
/// @note 更新・描画では開始時のオブジェクト数を固定し、追加分はその呼び出しの対象外とする。
/// 検索用の巡回は件数を固定せず、コンテナーの構造変更から走査を保護しない。
class GameWorld final
{
public:
	/// @brief 登録オブジェクトを持たない空のワールドを構築する。
	GameWorld() = default;
	/// @brief 所有するすべてのゲームオブジェクトを破棄する。
	/// @details 各オブジェクトの破棄を通して、未完了の終了通知とコンポーネント実体の解放を行う。
	/// @note ワールドから取得していたオブジェクトとコンポーネントへの借用ポインターは無効になる。
	~GameWorld();

	/// @brief 所有するオブジェクトの二重所有を防ぐため、ワールドのコピー構築を禁止する。
	/// @note コピー元を受け取る宣言だが、削除済みのため呼び出せない。
	GameWorld(const GameWorld&) = delete;
	/// @brief 所有するオブジェクトの二重所有を防ぐため、ワールドのコピー代入を禁止する。
	/// @return 削除済みのため、結果を取得する呼び出しはできない。
	GameWorld& operator=(const GameWorld&) = delete;

	/// @brief 名前を指定してゲームオブジェクトを生成し、ワールドへ登録する。
	/// @param[in] name 生成するオブジェクトへコピーして保持させる名前。
	/// @return ワールドが所有する新しいオブジェクトへの借用ポインター。呼び出し側で解放しない。
	/// @note オブジェクトの構築が終わってからワールドへ登録する。内部コンテナーの再確保だけでは実体のアドレスは変わらない。
	/// 更新・描画中に生成した場合、その呼び出しの対象には含めないが、同じフレームの別の呼び出しから参加し得る。
	GameObject* Create(const std::string& name);

	/// @brief ワールドが所有するオブジェクトへ、遅延削除の要求を設定する。
	/// @param[in] gameObject 破棄を要求するオブジェクトのアドレス。
	/// @details nullptr、未所有のアドレス、すでに破棄要求済みのオブジェクトでは何もしない。
	/// 所有関係の確認では引数を間接参照せず、確認後にそのオブジェクトの Destroy() を呼び出す。
	/// @note ここでは終了通知やメモリ解放を行わない。実際の削除は RemoveDestroyed() などの管理処理が行う。
	void RequestDestroy(GameObject* gameObject);

	/// @brief 破棄要求済みのオブジェクトを登録一覧から取り除き、実体を破棄する。
	/// @details 各オブジェクトの破棄により、未完了の終了通知と所有コンポーネントの解放を行う。
	/// @note 削除したオブジェクトとそのコンポーネントへの借用ポインターは無効になる。
	/// 更新・描画・検索の走査中に要素を削除する保護はないため、それらの走査が終わってから呼び出す。
	void RemoveDestroyed();

	/// @brief 開始時に登録されているオブジェクトへ、登録順に通常更新を呼び出す。
	/// @details この呼び出しの開始時点の件数だけを走査し、各オブジェクトの Update() に処理を委ねる。
	/// 有効状態と破棄要求の判定はオブジェクト側で行い、ワールド側ではこの処理による削除を行わない。
	/// @note 走査中の追加分はこの呼び出しの対象外だが、同じフレームの別の呼び出しから参加し得る。
	/// 走査中に Clear() や RemoveDestroyed() でオブジェクトを削除してはならない。
	void Update();

	/// @brief 開始時に登録されているオブジェクトへ、登録順に固定時間更新を呼び出す。
	/// @details この呼び出しの開始時点の件数だけを走査し、各オブジェクトの FixedUpdate() に処理を委ねる。
	/// 有効状態と破棄要求の判定はオブジェクト側で行い、ワールド側ではこの処理による削除を行わない。
	/// @note 走査中の追加分はこの呼び出しの対象外だが、同じフレームの別の呼び出しから参加し得る。
	/// 走査中に Clear() や RemoveDestroyed() でオブジェクトを削除してはならない。
	void FixedUpdate();

	/// @brief 開始時に登録されているオブジェクトへ、登録順に通常更新後の処理を呼び出す。
	/// @details この呼び出しの開始時点の件数だけを走査し、各オブジェクトの LateUpdate() に処理を委ねる。
	/// 有効状態と破棄要求の判定はオブジェクト側で行い、ワールド側ではこの処理による削除を行わない。
	/// @note 走査中の追加分はこの呼び出しの対象外だが、同じフレームの別の呼び出しから参加し得る。
	/// 走査中に Clear() や RemoveDestroyed() でオブジェクトを削除してはならない。
	void LateUpdate();

	/// @brief 開始時に登録されているオブジェクトへ、登録順に描画処理を呼び出す。
	/// @details この呼び出しの開始時点の件数だけを走査し、各オブジェクトの Draw() に処理を委ねる。
	/// 有効状態と破棄要求の判定はオブジェクト側で行い、ワールド側ではこの処理による削除を行わない。
	/// @note 走査中の追加分はこの呼び出しの対象外だが、同じフレームの別の呼び出しから参加し得る。
	/// 走査中に Clear() や RemoveDestroyed() でオブジェクトを削除してはならない。
	void Draw();

	/// @brief すべてのオブジェクトへ終了通知を行った後、実体を破棄してワールドを空にする。
	/// @details 登録順に各オブジェクトの Uninit() を呼び、その後で所有コンテナーを空にする。
	/// 正常に終了通知済みのオブジェクトには、その通知を繰り返さない。
	/// @note 登録していたオブジェクトとコンポーネントへの借用ポインターは無効になる。
	/// 終了通知中や他の走査中にコンテナーを変更する保護はないため、走査が終わってから呼び出す。
	void Clear();

	/// @brief 指定アドレスが、破棄要求のない所有オブジェクトと一致するかを判定する。
	/// @param[in] gameObject 所有関係を調べるオブジェクトのアドレス。
	/// @retval true 所有中で、破棄が要求されていない。
	/// @retval false nullptr、未所有、または破棄要求済みの場合。
	/// @note 引数を間接参照せず、所有中のアドレスと照合する。有効フラグや終了通知済み状態では除外しない。
	bool Contains(const GameObject* gameObject) const;

	/// @brief 指定アドレスが、破棄要求のない所有元のコンポーネントと一致するかを判定する。
	/// @param[in] component 所有関係を調べるコンポーネントのアドレス。
	/// @retval true 破棄要求のない所有オブジェクトが、そのコンポーネントを保持している。
	/// @retval false nullptr、未所有、または所有元が破棄要求済みの場合。
	/// @note 引数を間接参照せず、所有中のコンポーネントのアドレスと照合する。
	/// オブジェクトやコンポーネントの有効フラグ、終了通知済み状態では除外しない。
	bool Contains(const Component* component) const;

	/// @brief T として扱えるコンポーネントを、所有元とコンポーネントの登録順に収集する。
	/// @tparam T Component 自身またはその派生型。
	/// @return T* への dynamic_cast に成功した実体への借用ポインターの一覧。該当しなければ空の一覧。
	/// @note 所有元が破棄要求済みなら除外する。有効フラグや終了通知済み状態では絞り込まない。
	/// 一覧は値として返すが、各コンポーネントの所有権は所有元に残る。実体の削除後はポインターを使用できない。
	template<typename T>
	std::vector<T*> GetComponents() const
	{
		static_assert(
			std::is_base_of_v<Component, T>,
			"T must inherit from Component");

		std::vector<T*> result;
		VisitComponents(&CollectComponent<T>, &result);
		return result;
	}

	/// @brief 中間一覧を作らず、T として扱えるコンポーネントへ同期的に処理を適用する。
	/// @tparam T Component 自身またはその派生型。
	/// @tparam Visitor T* を受け取れる呼び出し可能な型。
	/// @param visitor 各対象の借用ポインターを渡して同期実行する処理。コールバック自体をコピーせず、呼び出し後にも保持しない。
	/// @details 所有元とコンポーネントの登録順に巡回し、T* への dynamic_cast に成功した対象へ処理を適用する。
	/// 所有元の破棄要求はその所有元の巡回開始時に確認し、有効フラグや終了通知済み状態では絞り込まない。
	/// @note コールバック中に現在の所有元が破棄要求済みになっても、その所有元の残りのコンポーネントは巡回し続ける。
	/// @note 対象は const ではない借用ポインターであり、const 関数でもコンポーネント自体の変更を禁止するものではない。
	/// ただし、巡回中にオブジェクトやコンポーネントの追加・削除など、コンテナーの構造を変更してはならない。
	template<typename T, typename Visitor>
	void ForEachComponent(Visitor&& visitor) const
	{
		static_assert(
			std::is_base_of_v<Component, T>,
			"T must inherit from Component");
		using VisitorType = std::remove_reference_t<Visitor>;
		struct Context final
		{
			VisitorType* callback = nullptr;
		};
		Context context{ &visitor };
		VisitComponents(
			[](Component* component, void* rawContext)
			{
				if (T* typed = dynamic_cast<T*>(component))
				{
					Context& typedContext =
						*static_cast<Context*>(rawContext);
					(*typedContext.callback)(typed);
				}
			},
			&context);
	}

	/// @brief T として扱えるコンポーネントの所有オブジェクトを、登録順に収集する。
	/// @tparam T Component 自身またはその派生型。
	/// @return 一致したコンポーネントごとの所有元への借用ポインター一覧。該当しなければ空の一覧。
	/// @details T* への dynamic_cast に成功するコンポーネントごとに所有元を追加するため、同じオブジェクトが重複して入る場合がある。
	/// @note 所有元が破棄要求済みなら除外する。有効フラグや終了通知済み状態では絞り込まない。
	/// 一覧は値として返し、各実体の所有権はワールドに残る。実体の削除後はポインターを使用できない。
	template<typename T>
	std::vector<GameObject*> GetObjectsWith() const
	{
		static_assert(
			std::is_base_of_v<Component, T>,
			"T must inherit from Component");

		std::vector<GameObject*> result;
		VisitComponents(&CollectOwner<T>, &result);
		return result;
	}

	/// @brief 最初に取得できるタグコンポーネントが指定タグと一致するオブジェクトを収集する。
	/// @param[in] tag 照合するタグの値。タグコンポーネントを持たないオブジェクトは一致扱いにしない。
	/// @return オブジェクトの登録順に並ぶ借用ポインター一覧。該当しなければ空の一覧。
	/// @note 破棄要求済みの所有元は除外し、有効フラグや終了通知済み状態では絞り込まない。
	/// 所有権はワールドに残り、実体の削除後はポインターを使用できない。
	std::vector<GameObject*> GetObjectsWithTag(GameObjectTag tag) const;

private:
	using ComponentVisitor = void (*)(Component*, void*);

	// 中間リストを確保せず、GameObject の格納領域を非公開に保つ。
	void VisitComponents(ComponentVisitor visitor, void* context) const;

	// T* への動的変換に成功した実体だけを、出力一覧へ追加する。
	template<typename T>
	static void CollectComponent(Component* component, void* context)
	{
		if (T* typed = dynamic_cast<T*>(component))
		{
			static_cast<std::vector<T*>*>(context)->push_back(typed);
		}
	}

	// 一致したコンポーネントごとに所有元を追加し、重複の除去は行わない。
	template<typename T>
	static void CollectOwner(Component* component, void* context)
	{
		if (T* typed = dynamic_cast<T*>(component))
		{
			static_cast<std::vector<GameObject*>*>(context)->push_back(
				typed->GetGameObject());
		}
	}

	std::vector<std::unique_ptr<GameObject>> m_Objects;
};
