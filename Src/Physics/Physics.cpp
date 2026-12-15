#include "Physics.h"
#include "RigidBody.h"
#include "../Core/Manager.h"
#include "../Rendering/SandField.h"

Physics& Physics::Instance()
{
	static Physics s_Instance;
	return s_Instance;
}

void Physics::RegisterCollider(ColliderBase* c)
{
	colliders_.push_back(c);
}

void Physics::UnregisterCollider(ColliderBase* c)
{
	colliders_.remove(c);
}

void Physics::RegisterRigidBody(RigidBody* rb)
{
	rigidBodies_.push_back(rb);
}

void Physics::UnregisterRigidBody(RigidBody* rb)
{
	rigidBodies_.remove(rb);
}

void Physics::Update(float deltaTime)
{
	// SandFieldを取得（地面との衝突判定用）
	SandField* sandField = Manager::GetScene()->GetGameObject<SandField>();

	// 登録された全RigidBodyに対して物理更新を実行
	for (RigidBody* rb : rigidBodies_)
	{
		if (rb != nullptr && rb->GetGameObject() != nullptr)
		{
			// 物理更新（重力、速度、位置の更新）
			rb->PhysicsUpdate(deltaTime, gravity_);

			// 地面との衝突判定（SandFieldが存在する場合）
			if (sandField != nullptr)
			{
				XMFLOAT3 position = rb->GetGameObject()->GetPosition();
				float groundHeight = sandField->GetHeight(position);
				rb->CheckGroundCollision(groundHeight);
			}
		}
	}
}
