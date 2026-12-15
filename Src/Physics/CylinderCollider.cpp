#include "CylinderCollider.h"
#include "CircleCollider.h"
#include "BoxCollider.h"
#include "../Core/GameObject.h"
#include "../Physics/Ray.h"
#include <DirectXMath.h>

bool CylinderCollider::CheckHit(ColliderBase* other)
{
	CylinderCollider* c2 = dynamic_cast<CylinderCollider*>(other);
	CircleCollider* s2 = dynamic_cast<CircleCollider*>(other);
	BoxCollider* b2 = dynamic_cast<BoxCollider*>(other);
	if (c2 == nullptr && s2 == nullptr && b2 == nullptr)
	{
		return false;
	}

	// 自身のワールド座標を取得
	XMMATRIX world1 = this->gameObject_->GetWorldMatrix();
	XMFLOAT4X4 world1F;
	XMStoreFloat4x4(&world1F, world1);
	const XMFLOAT3 p1 = XMFLOAT3(world1F._41, world1F._42, world1F._43);

	// 相手のワールド座標を取得
	XMMATRIX world2 = other->GetGameObject()->GetWorldMatrix();
	XMFLOAT4X4 world2F;
	XMStoreFloat4x4(&world2F, world2);
	const XMFLOAT3 p2 = XMFLOAT3(world2F._41, world2F._42, world2F._43);
	const float h1 = std::max(0.0f, this->GetHeight() - p1.y);
	const float minY1 = p1.y;
	const float maxY1 = p1.y + h1;

	if (b2 != nullptr)
	{
		// Cylinder（XZ円 + Y範囲） vs AABB
		const XMFLOAT3 hs = b2->GetHalfSize();
		const XMFLOAT3 bc = b2->GetCenterWorld();
		const float minX = bc.x - hs.x;
		const float maxX = bc.x + hs.x;
		const float minY = bc.y - hs.y;
		const float maxY = bc.y + hs.y;
		const float minZ = bc.z - hs.z;
		const float maxZ = bc.z + hs.z;

		if (maxY1 < minY || minY1 > maxY) return false;

		const float cx = (p1.x < minX) ? minX : (p1.x > maxX) ? maxX : p1.x;
		const float cz = (p1.z < minZ) ? minZ : (p1.z > maxZ) ? maxZ : p1.z;
		const float dx = p1.x - cx;
		const float dz = p1.z - cz;
		const float r = this->GetRadius();
		return (dx * dx + dz * dz) <= (r * r);
	}

	const float r1 = this->GetRadius();

	if (c2 != nullptr)
	{
		// Cylinder vs Cylinder
		const float h2 = std::max(0.0f, c2->GetHeight() - p2.y);
		const float minY2 = p2.y;
		const float maxY2 = p2.y + h2;
		if (maxY1 < minY2 || minY1 > maxY2) return false;

		const float dx = p1.x - p2.x;
		const float dz = p1.z - p2.z;
		const float distSq = dx * dx + dz * dz;
		const float r = r1 + c2->GetRadius();
		return (r * r >= distSq);
	}

	if (s2 != nullptr)
	{
		// Cylinder vs Sphere
		const float sr = s2->GetLength();
		const float dx = p2.x - p1.x;
		const float dz = p2.z - p1.z;
		const float distXZSq = dx * dx + dz * dz;

		float outsideRad = 0.0f;
		const float r1Sq = r1 * r1;
		if (distXZSq > r1Sq)
		{
			outsideRad = std::sqrtf(distXZSq) - r1;
		}

		float dy = 0.0f;
		if (p2.y < minY1) dy = minY1 - p2.y;
		else if (p2.y > maxY1) dy = p2.y - maxY1;

		return (outsideRad * outsideRad + dy * dy) <= (sr * sr);
	}

	return false;
}

bool CylinderCollider::Raycast(const Ray& ray, float maxDist, RaycastHit& outHit)
{
	// レイと円柱（XZで半径、Yで高さ）の交差判定
	XMMATRIX world = gameObject_->GetWorldMatrix();
	XMFLOAT4X4 worldF;
	XMStoreFloat4x4(&worldF, world);
	XMFLOAT3 center = XMFLOAT3(worldF._41, worldF._42, worldF._43);
	float radius = GetRadius();
	float height = GetHeight() - center.y; // GetHeight() は「上端のY」なので、中心Yを引いて高さにする
	
	// レイ
	XMVECTOR o = XMLoadFloat3(&ray.origin);
	XMVECTOR d = XMLoadFloat3(&ray.dir);
	XMVECTOR c = XMLoadFloat3(&center);
	
	// まずXZ平面で無限円柱（Y無視）の判定を行う
	XMVECTOR oc = XMVectorSubtract(o, c);
	XMVECTOR ocXZ = XMVectorSet(XMVectorGetX(oc), 0.0f, XMVectorGetZ(oc), 0.0f);
	XMVECTOR dXZ = XMVectorSet(XMVectorGetX(d), 0.0f, XMVectorGetZ(d), 0.0f);
	
	float a = XMVectorGetX(XMVector3Dot(dXZ, dXZ));
	float b = 2.0f * XMVectorGetX(XMVector3Dot(ocXZ, dXZ));
	float c_val = XMVectorGetX(XMVector3Dot(ocXZ, ocXZ)) - radius * radius;
	
	float discriminant = b * b - 4.0f * a * c_val;
	if (discriminant < 0.0f || a == 0.0f)
	{
		return false;
	}
	
	float sqrtD = sqrtf(discriminant);
	float t1 = (-b - sqrtD) / (2.0f * a);
	float t2 = (-b + sqrtD) / (2.0f * a);
	
	float t = (t1 >= 0.0f && t1 <= maxDist) ? t1 : 
	          (t2 >= 0.0f && t2 <= maxDist) ? t2 : -1.0f;
	
	if (t < 0.0f || t > maxDist)
	{
		return false;
	}
	
	// ヒット位置
	XMVECTOR hitPoint = XMVectorAdd(o, XMVectorScale(d, t));
	XMFLOAT3 hitPos;
	XMStoreFloat3(&hitPos, hitPoint);
	
	// 有限円柱なので、Y範囲外ならヒット扱いしない
	if (hitPos.y < center.y || hitPos.y > center.y + height)
	{
		return false;
	}
	
	// 法線（側面のみ想定なのでYは0にする）
	XMVECTOR normal = XMVectorSubtract(hitPoint, c);
	normal = XMVectorSetY(normal, 0.0f); // Y成分は無視
	normal = XMVector3Normalize(normal);
	
	// 結果を返す
	outHit.point = hitPos;
	XMStoreFloat3(&outHit.normal, normal);
	outHit.distance = t;
	outHit.object = gameObject_;
	outHit.collider = this;
	
	return true;
}
