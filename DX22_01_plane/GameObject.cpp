#include "GameObject.h"

#include "TransformComponent.h"

// TransformComponentの登録で所有元を設定し、Awakeまで実行する。
GameObject::GameObject(const std::string& name)
    : m_Name(name)
{
    m_Transform = AddComponent<TransformComponent>();
}

// コンポーネント一覧を解放する前に、未完了の終了通知を行う。
GameObject::~GameObject()
{
	Uninit();
}

// 全OnDestroy通知が正常に終わった後に、完了を記録する。
void GameObject::Uninit()
{
	if (m_IsFinalized)
	{
		return;
	}

    for (const auto& component : m_Components)
    {
        component->OnDestroy();
    }

	m_IsFinalized = true;
}

// 入口の状態判定後、呼び出し開始時の登録件数だけを処理する。
void GameObject::Update()
{
    if (!m_IsActive || m_DestroyRequested)
    {
        return;
    }

    // 走査開始時の件数を固定し、コールバック中の追加分はこの走査から除く。
    const std::size_t count = m_Components.size();
    for (std::size_t index = 0; index < count; ++index)
    {
        Component* component = m_Components[index].get();
        if (m_DestroyRequested)
        {
            break;
        }

        if (!component->IsEnabled())
        {
            continue;
        }

        // 初回の開始処理から戻った後に開始済みを記録し、状態の再判定を挟まずUpdateを呼ぶ。
        if (!component->m_HasStarted)
        {
            component->Start();
            component->m_HasStarted = true;
        }

        component->Update();
    }
}

// この段階ではStartを呼ばず、開始時の件数に対してLateUpdateを適用する。
void GameObject::LateUpdate()
{
    if (!m_IsActive || m_DestroyRequested)
    {
        return;
    }

    // 走査開始時の件数を固定し、コールバック中の追加分はこの走査から除く。
    const std::size_t count = m_Components.size();
    for (std::size_t index = 0; index < count; ++index)
    {
        Component* component = m_Components[index].get();
        if (m_DestroyRequested)
        {
            break;
        }

        if (component->IsEnabled())
        {
            component->LateUpdate();
        }
    }
}

// この段階ではStartを呼ばず、開始時の件数に対してDrawを適用する。
void GameObject::Draw()
{
    if (!m_IsActive || m_DestroyRequested)
    {
        return;
    }

    // 走査開始時の件数を固定し、コールバック中の追加分はこの走査から除く。
    const std::size_t count = m_Components.size();
    for (std::size_t index = 0; index < count; ++index)
    {
        Component* component = m_Components[index].get();
        if (m_DestroyRequested)
        {
            break;
        }

        if (component->IsEnabled())
        {
            component->Draw();
        }
    }
}

// 管理側の削除処理に向け、破棄要求フラグだけを設定する。
void GameObject::Destroy()
{
    m_DestroyRequested = true;
}

// 通常更新と共有する開始済みフラグを使い、固定更新を実行する。
void GameObject::FixedUpdate()
{
	if (!m_IsActive || m_DestroyRequested)
	{
		return;
	}

	// 走査開始時の件数を固定し、コールバック中の追加分はこの走査から除く。
	const std::size_t count = m_Components.size();
	for (std::size_t index = 0; index < count; ++index)
	{
	    Component* component = m_Components[index].get();
		if (m_DestroyRequested)
		{
			break;
		}

		if (component->IsEnabled())
		{
			if (!component->m_HasStarted)
			{
				component->Start();
				component->m_HasStarted = true;
			}
			component->FixedUpdate();
		}
	}
}
