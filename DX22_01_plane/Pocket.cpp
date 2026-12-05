#include "Pocket.h"

#include "GameObject.h"
#include "SphereColliderComponent.h"
#include "TransformComponent.h"

#include <algorithm>

using namespace DirectX::SimpleMath;

// ポケットの初期半径を0以上に補正して保持する。
Pocket::Pocket(float initialRadius)
    : m_InitialRadius((std::max)(0.0f, initialRadius))
{
}

// 同じ所有元の既存球コライダーへ半径とトリガー設定を適用する。見つからなければ破棄を要求する。
void Pocket::Awake()
{
    GameObject* owner = GetGameObject();
    if (owner == nullptr)
    {
        return;
    }

    m_ColliderComponent = owner->GetComponent<SphereColliderComponent>();
    if (m_ColliderComponent == nullptr)
    {
        owner->Destroy();
        return;
    }

    m_ColliderComponent->SetRadius(m_InitialRadius);
    m_ColliderComponent->SetTrigger(true);
}

// ポケットのワールド座標を更新する。
void Pocket::SetPosition(const Vector3& position)
{
    if (TransformComponent* transform = GetTransform())
    {
        transform->SetPosition(position);
    }
}

// 保存半径を下限補正し、取得済みの球コライダーがあればその半径も更新する。
void Pocket::SetRadius(float radius)
{
    m_InitialRadius = (std::max)(0.0f, radius);

    if (m_ColliderComponent != nullptr)
    {
        m_ColliderComponent->SetRadius(m_InitialRadius);
    }
}

// 現在の位置と半径からポケットの球形当たり判定を返す。
Collision::Sphere Pocket::GetSphere() const
{
    if (m_ColliderComponent != nullptr)
    {
        return m_ColliderComponent->GetSphere();
    }

    const TransformComponent* transform = GetTransform();
    return {
        transform != nullptr ? transform->GetPosition() : Vector3::Zero,
        m_InitialRadius
    };
}
