#pragma once
#include "ColliderBase.h"
#include "../Core/GameObject.h"
#include "../main.h"
class CylinderCollider : public ColliderBase
{
private:
	float radius_ = 1.0f;
	float height_ = 1.0f;
public:
	using ColliderBase::ColliderBase;
	// アクセサ
	float GetRadius() { return radius_; }
	// 高さの長さではなく、円柱の上端のワールドY座標を返す。
	float GetHeight()
	{
		XMMATRIX world = gameObject_->GetWorldMatrix();
		XMFLOAT4X4 worldF;
		XMStoreFloat4x4(&worldF, world);
		return height_ + worldF._42;
	}
	float SetRadius(float value) { radius_ = value; return radius_; }
	void SetHeight(float value){ height_ = value; }

	bool CheckHit(ColliderBase* other)override;
	bool Raycast(const Ray& ray, float maxDist, RaycastHit& outHit) override;
};

