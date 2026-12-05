#include "GameWorld.h"

#include "GameObject.h"
#include "TagComponent.h"

#include <algorithm>

// 所有コンテナーの破棄により、各GameObjectのデストラクターを呼び出す。
GameWorld::~GameWorld() = default;

// 所有元の巡回開始時だけ破棄要求を判定し、各コンポーネントの有効フラグは見ない。
void GameWorld::VisitComponents(
	ComponentVisitor visitor,
	void* context) const
{
	for (const auto& gameObject : m_Objects)
	{
		if (gameObject->IsDestroyRequested())
		{
			continue;
		}
		for (const auto& component : gameObject->m_Components)
		{
			visitor(component.get(), context);
		}
	}
}

// 構築済みのオブジェクトを所有コンテナーへ移し、借用ポインターを返す。
GameObject* GameWorld::Create(const std::string& name)
{
	auto gameObject = std::make_unique<GameObject>(name);
	GameObject* result = gameObject.get();
	m_Objects.emplace_back(std::move(gameObject));
	return result;
}

// 所有関係を確認できた場合だけ、対象の破棄要求フラグを設定する。
void GameWorld::RequestDestroy(GameObject* gameObject)
{
	if (gameObject != nullptr && Contains(gameObject))
	{
		gameObject->Destroy();
	}
}

// 破棄要求済みのunique_ptrを除去し、その場で実体を破棄する。
void GameWorld::RemoveDestroyed()
{
	std::erase_if(
		m_Objects,
		[](const std::unique_ptr<GameObject>& gameObject)
		{
			return gameObject->IsDestroyRequested();
		});
}

// 開始時の件数に対してUpdateを呼び、有効状態と破棄要求の判定はGameObject側へ委ねる。
void GameWorld::Update()
{
	// コンポーネントがオブジェクトを追加し得るため、コールバックをまたいでベクターのイテレーターを保持しない。
	// 新しく生成したオブジェクトはこの呼び出しでは処理せず、別の走査から参加し得る。
	const std::size_t count = m_Objects.size();
	for (std::size_t index = 0; index < count; ++index)
	{
		GameObject* gameObject = m_Objects[index].get();
		gameObject->Update();
	}
}

// 開始時の件数に対してFixedUpdateを呼び、有効状態と破棄要求の判定はGameObject側へ委ねる。
void GameWorld::FixedUpdate()
{
	// コンポーネントがオブジェクトを追加し得るため、コールバックをまたいでベクターのイテレーターを保持しない。
	// 新しく生成したオブジェクトはこの呼び出しでは処理せず、別の走査から参加し得る。
	const std::size_t count = m_Objects.size();
	for (std::size_t index = 0; index < count; ++index)
	{
		GameObject* gameObject = m_Objects[index].get();
		gameObject->FixedUpdate();
	}
}

// 開始時の件数に対してLateUpdateを呼び、有効状態と破棄要求の判定はGameObject側へ委ねる。
void GameWorld::LateUpdate()
{
	// コンポーネントがオブジェクトを追加し得るため、コールバックをまたいでベクターのイテレーターを保持しない。
	// 新しく生成したオブジェクトはこの呼び出しでは処理せず、別の走査から参加し得る。
	const std::size_t count = m_Objects.size();
	for (std::size_t index = 0; index < count; ++index)
	{
		GameObject* gameObject = m_Objects[index].get();
		gameObject->LateUpdate();
	}
}

// 開始時の件数に対してDrawを呼び、有効状態と破棄要求の判定はGameObject側へ委ねる。
void GameWorld::Draw()
{
	// コンポーネントがオブジェクトを追加し得るため、コールバックをまたいでベクターのイテレーターを保持しない。
	// 新しく生成したオブジェクトはこの呼び出しでは処理せず、別の走査から参加し得る。
	const std::size_t count = m_Objects.size();
	for (std::size_t index = 0; index < count; ++index)
	{
		GameObject* gameObject = m_Objects[index].get();
		gameObject->Draw();
	}
}

// 全オブジェクトへのUninit呼び出しが完了してから、所有コンテナーを空にする。
void GameWorld::Clear()
{
	for (const auto& gameObject : m_Objects)
	{
		gameObject->Uninit();
	}
	m_Objects.clear();
}

// 所有アドレスとの一致と破棄要求だけを判定し、有効フラグでは除外しない。
bool GameWorld::Contains(const GameObject* gameObject) const
{
	if (gameObject == nullptr)
	{
		return false;
	}

	return std::any_of(
		m_Objects.begin(),
		m_Objects.end(),
		[gameObject](const std::unique_ptr<GameObject>& owned)
		{
			return owned.get() == gameObject && !owned->IsDestroyRequested();
		});
}

// 破棄要求のない所有元を対象に、コンポーネントの所有アドレスと照合する。
bool GameWorld::Contains(const Component* component) const
{
	// 呼び出し側が、コンポーネントの破棄後もアドレスを保持している場合がある。
	// 渡されたアドレスを一度も間接参照せずに、所有関係を確認する。
	if (component == nullptr) return false;
	for (const auto& gameObject : m_Objects)
	{
		if (gameObject->IsDestroyRequested()) continue;
		for (const auto& owned : gameObject->m_Components)
		{
			if (owned.get() == component) return true;
		}
	}
	return false;
}

// 最初に取得したTagComponentを照合し、破棄要求のない所有元を一回ずつ追加する。
std::vector<GameObject*> GameWorld::GetObjectsWithTag(GameObjectTag tag) const
{
	std::vector<GameObject*> result;
	for (const auto& gameObject : m_Objects)
	{
		if (gameObject->IsDestroyRequested())
		{
			continue;
		}

		TagComponent* tagComponent = gameObject->GetComponent<TagComponent>();
		if (tagComponent != nullptr && tagComponent->GetTag() == tag)
		{
			result.push_back(gameObject.get());
		}
	}
	return result;
}
