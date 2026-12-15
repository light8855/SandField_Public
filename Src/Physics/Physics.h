#pragma once
#include "ColliderBase.h"
#include <list>
#include "Ray.h"
#include "../main.h"

class RigidBody;
class SandField;

class Physics
{
public:
	static Physics& Instance();

	// コライダ管理
	void RegisterCollider(ColliderBase* c);
	void UnregisterCollider(ColliderBase* c);

	// RigidBody管理
	void RegisterRigidBody(class RigidBody* rb);
	void UnregisterRigidBody(class RigidBody* rb);

	// 物理更新
	void Update(float deltaTime);

	// 重力設定
	void SetGravity(XMFLOAT3 gravity) { gravity_ = gravity; }
	XMFLOAT3 GetGravity() const { return gravity_; }

private:
	std::list<ColliderBase*> colliders_;
	std::list<class RigidBody*> rigidBodies_;
	XMFLOAT3 gravity_ = XMFLOAT3(0.0f, -9.8f, 0.0f); // デフォルト重力（Y軸負方向）
};
