#include "RigidBody.h"
#include "../Core/GameObject.h"
#include "Physics.h"

void RigidBody::Init()
{
	// Physicsシステムに登録
	Physics::Instance().RegisterRigidBody(this);
}

void RigidBody::Uninit()
{
	// Physicsシステムから登録解除
	Physics::Instance().UnregisterRigidBody(this);
}

void RigidBody::AddForce(XMFLOAT3 force)
{
	// F = ma より、a = F/m
	XMVECTOR f = XMLoadFloat3(&force);
	XMVECTOR m = XMVectorReplicate(mass_);
	XMVECTOR a = XMVectorDivide(f, m);
	
	XMVECTOR currentAccel = XMLoadFloat3(&acceleration_);
	XMVECTOR newAccel = XMVectorAdd(currentAccel, a);
	XMStoreFloat3(&acceleration_, newAccel);
}

void RigidBody::PhysicsUpdate(float deltaTime, XMFLOAT3 gravity)
{
	// キネマティックの場合は物理更新をスキップ
	if (isKinematic_)
	{
		return;
	}

	// CCD用：更新前の位置を保持
	prevPosition_ = gameObject_->GetPosition();

	// 重力を適用
	if (useGravity_)
	{
		XMVECTOR g = XMLoadFloat3(&gravity);
		XMVECTOR accel = XMLoadFloat3(&acceleration_);
		accel = XMVectorAdd(accel, g);
		XMStoreFloat3(&acceleration_, accel);
	}

	// オイラー法による更新
	// v = v + a * dt
	XMVECTOR vel = XMLoadFloat3(&velocity_);
	XMVECTOR accel = XMLoadFloat3(&acceleration_);
	XMVECTOR dt = XMVectorReplicate(deltaTime);
	
	vel = XMVectorAdd(vel, XMVectorMultiply(accel, dt));
	XMStoreFloat3(&velocity_, vel);

	// p = p + v * dt
	XMFLOAT3 currentPos = gameObject_->GetPosition();
	XMVECTOR pos = XMLoadFloat3(&currentPos);
	pos = XMVectorAdd(pos, XMVectorMultiply(vel, dt));
	XMStoreFloat3(&currentPos, pos);
	gameObject_->SetPosition(currentPos);

	// 加速度をリセット（次のフレームで再計算される）
	acceleration_ = XMFLOAT3(0.0f, 0.0f, 0.0f);
}

void RigidBody::CheckGroundCollision(float groundHeight)
{
	// キネマティックの場合は衝突判定をスキップ
	if (isKinematic_)
	{
		return;
	}

	XMFLOAT3 currentPos = gameObject_->GetPosition();
	// groundOffset_はオブジェクトの中心から地面までの距離（通常は負の値、例：-0.5 = 中心から0.5下）
	float objectBottomY = currentPos.y + groundOffset_; // オブジェクトの底のY座標

	// 地面より下にいる場合（地面に衝突している）
	if (objectBottomY <= groundHeight)
	{
		// 位置を地面の高さに修正（オブジェクトの底が地面に接触するように）
		currentPos.y = groundHeight - groundOffset_;
		gameObject_->SetPosition(currentPos);

		// Y方向の速度を0にする（地面に着地）
		// 下向きの速度のみ0にする（上向きの速度はそのまま）
		if (velocity_.y < 0.0f)
		{
			velocity_.y = 0.0f;
		}
	}
}

