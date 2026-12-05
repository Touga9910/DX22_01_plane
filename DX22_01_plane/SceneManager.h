#pragma once

#include "GameTypes.h"

#include <functional>
#include <memory>

class Scene;

/// @brief 現在のシーンを単独所有し、種別に応じた生成と切り替えを行う。
/// @details 戦闘シーンの生成には登録済みの BattleSceneFactory を使う。
/// @note シーンの Update() や DrawUI() の呼び出し、ワールドの更新順は管理しない。
class SceneManager final
{
public:
	/// @brief 管理対象も戦闘シーン用の生成関数もない状態で構築する。
	/// @details Get() は nullptr、GetType() は SceneType::Max を返す。
	SceneManager();
	/// @brief 管理中のシーンと保存済みの生成関数を破棄する。
	/// @note Get() から借用したポインターは無効になる。
	~SceneManager();

	/// @brief シーンの所有権を一意に保つためコピー構築を禁止する。
	SceneManager(const SceneManager&) = delete;
	/// @brief シーンの所有権を一意に保つためコピー代入を禁止する。
	SceneManager& operator=(const SceneManager&) = delete;

	/// @brief 引数なしで戦闘シーンの所有権を返す生成関数。
	/// @details 返した unique_ptr の所有権は SceneManager へ移る。空の関数や nullptr の結果は生成失敗として扱う。
	using BattleSceneFactory =
		std::function<std::unique_ptr<Scene>()>;

	/// @brief 次回以降の戦闘シーンの生成関数を置き換える。
	/// @param[in] factory 保存する生成関数。空なら戦闘シーンの生成を無効にする。
	/// @details 引数を管理側へ移し、現在のシーンは変更しない。登録は Reset() 後も維持する。
	/// @note 関数が外部の値を参照として保持する場合、その参照先の寿命は登録側が維持する。
	void SetBattleSceneFactory(BattleSceneFactory factory);

	/// @brief シーンをまだ所有していない場合に初期シーンを生成する。
	/// @param[in] sceneType 生成する種別。SceneType::Title 以上、SceneType::Max 未満を受け付ける。
	/// @retval true 対象のシーンを生成して管理対象にした。
	/// @retval false 既にシーンを所有している、種別が範囲外、または生成結果が nullptr だった。
	/// @details 既にシーンがある場合は変更せず false を返す。それ以外は Change() と同じ処理を行う。
	/// @note 生成処理の例外は捕捉しない。失敗後の状態も Change() の契約に従う。
	bool Initialize(SceneType sceneType);

	/// @brief 指定した種別のシーンを生成し、現在のシーンを切り替える。
	/// @param[in] sceneType 遷移先の種別。SceneType::Title 以上、SceneType::Max 未満を受け付ける。
	/// @retval true 生成したシーンを所有し、種別を sceneType に更新した。
	/// @retval false 種別が範囲外、または生成結果が nullptr だった。
	/// @details 範囲外の種別なら現在のシーンと種別を維持する。有効な種別なら旧シーンを破棄してから生成し、同じ種別でも再生成する。
	/// @note 生成結果が nullptr なら Get() は nullptr、GetType() は SceneType::Max となり、旧シーンは復元しない。
	/// @note 生成処理の例外は捕捉しない。旧シーン破棄後に生成が例外を送出すると、Get() は nullptr となり、GetType() には直前の値が残り得る。
	/// @note 旧シーンへの借用ポインターは、有効な種別への切り替えで無効になる。
	bool Change(SceneType sceneType);

	/// @brief 現在のシーンを破棄し、管理対象のない状態へ戻す。
	/// @details Get() は nullptr、GetType() は SceneType::Max となる。繰り返し呼べる。
	/// @note 戦闘シーン用の生成関数は保持する。旧シーンへの借用ポインターは無効になる。
	void Reset();

	/// @brief 現在管理しているシーンを借用する。
	/// @return 管理対象への非所有ポインター。対象がなければ nullptr。
	/// @note 管理側の破棄、Reset()、有効な種別への Change() で無効になる。所有権は呼び出し側へ移らない。
	Scene* Get() const { return m_Current.get(); }

	/// @brief 管理側に保存されているシーン種別を返す。
	/// @return 最後に生成に成功した種別。構築直後、Reset() 後、nullptr による生成失敗後は SceneType::Max。
	/// @note 生成例外の後は Get() が nullptr でも以前の種別が残り得る。
	SceneType GetType() const { return m_CurrentType; }

private:
	// 指定された種別に対応する具体的なシーンを生成する。
	std::unique_ptr<Scene> Create(SceneType sceneType) const;

	std::unique_ptr<Scene> m_Current;
	BattleSceneFactory m_BattleSceneFactory;
	SceneType m_CurrentType = SceneType::Max;
};
