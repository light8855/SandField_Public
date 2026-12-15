#pragma once
#include "ColliderBase.h"
class CircleCollider : public ColliderBase
{
protected:
	float radius_ = 1.0f; // 半径

public:
	float GetLength() { return radius_; }
	 void SetLength(float len) { radius_ = len; }
	using ColliderBase::ColliderBase;
	 bool CheckHit(ColliderBase* other) override;
	 bool Raycast(const Ray& ray, float maxDist, RaycastHit& outHit) override;
};

