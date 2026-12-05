#include "Component.h"

#include "GameObject.h"
#include "TransformComponent.h"

// 有効状態や破棄要求を選別せず、保持する所有元のポインターを返す。
GameObject* Component::GetGameObject() const
{
    return m_Owner;
}

// 未所属ならnullptrを返し、所属していれば所有元が保持するTransformを取得する。
TransformComponent* Component::GetTransform() const
{
    if (m_Owner == nullptr)
    {
        return nullptr;
    }

    return m_Owner->GetTransform();
}