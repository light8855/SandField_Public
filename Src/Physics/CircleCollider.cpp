#include "CircleCollider.h"
#include "CylinderCollider.h"
#include "BoxCollider.h"
#include "../Core/GameObject.h"
#include "../main.h"

bool CircleCollider::CheckHit(ColliderBase* other)
{
	// 3D（Y含む）で当たり判定する。
	CircleCollider* srcCircle = dynamic_cast<CircleCollider*>(other);
	CylinderCollider* srcCyl = dynamic_cast<CylinderCollider*>(other);
	BoxCollider* srcBox = dynamic_cast<BoxCollider*>(other);
	if (srcCircle == nullptr && srcCyl == nullptr && srcBox == nullptr) return false;
	if (this->gameObject_ == nullptr) return false;
	if (other == nullptr) return false;
	if (other->GetGameObject() == nullptr) return false;

	// 自身のワールド座標を取得
	XMMATRIX world1 = this->gameObject_->GetWorldMatrix();
	XMFLOAT4X4 world1F;
	XMStoreFloat4x4(&world1F, world1);
	XMFLOAT3 pos1 = XMFLOAT3(world1F._41, world1F._42, world1F._43);

	// 相手のワールド座標を取得
	XMMATRIX world2 = other->GetGameObject()->GetWorldMatrix();
	XMFLOAT4X4 world2F;
	XMStoreFloat4x4(&world2F, world2);
	XMFLOAT3 pos2 = XMFLOAT3(world2F._41, world2F._42, world2F._43);

	if (srcBox != nullptr)
	{
		// Sphere vs AABB
		const XMFLOAT3 hs = srcBox->GetHalfSize();
		const XMFLOAT3 bc = srcBox->GetCenterWorld();
		const float minX = bc.x - hs.x;
		const float maxX = bc.x + hs.x;
		const float minY = bc.y - hs.y;
		const float maxY = bc.y + hs.y;
		const float minZ = bc.z - hs.z;
		const float maxZ = bc.z + hs.z;

		const float cx = (pos1.x < minX) ? minX : (pos1.x > maxX) ? maxX : pos1.x;
		const float cy = (pos1.y < minY) ? minY : (pos1.y > maxY) ? maxY : pos1.y;
		const float cz = (pos1.z < minZ) ? minZ : (pos1.z > maxZ) ? maxZ : pos1.z;
		const float dx = pos1.x - cx;
		const float dy = pos1.y - cy;
		const float dz = pos1.z - cz;
		const float r = this->GetLength();
		return (dx * dx + dy * dy + dz * dz) <= (r * r);
	}

	if (srcCircle != nullptr)
	{
		// Sphere vs Sphere
		const float r = this->GetLength() + srcCircle->GetLength();
		const float dx = pos1.x - pos2.x;
		const float dy = pos1.y - pos2.y;
		const float dz = pos1.z - pos2.z;
		const float distSq = dx * dx + dy * dy + dz * dz;
		return (r * r >= distSq);
	}

	if (srcCyl != nullptr)
	{
		// Sphere vs Cylinder（Y範囲あり）
		const float sr = this->GetLength();
		const float cr = srcCyl->GetRadius();
		const float height = std::max(0.0f, srcCyl->GetHeight() - pos2.y);
		const float cylMinY = pos2.y;
		const float cylMaxY = pos2.y + height;

		const float dx = pos1.x - pos2.x;
		const float dz = pos1.z - pos2.z;
		const float distXZSq = dx * dx + dz * dz;

		float outsideRad = 0.0f;
		const float crSq = cr * cr;
		if (distXZSq > crSq)
		{
			outsideRad = std::sqrtf(distXZSq) - cr;
		}

		float dy = 0.0f;
		if (pos1.y < cylMinY) dy = cylMinY - pos1.y;
		else if (pos1.y > cylMaxY) dy = pos1.y - cylMaxY;

		return (outsideRad * outsideRad + dy * dy) <= (sr * sr);
	}

	return false;

}

// レイの式を球の方程式へ代入し、範囲内で最も手前の解を採用する。
bool CircleCollider::Raycast(const Ray& ray, float maxDist, RaycastHit& outHit)
{
	// 球の中心をワールド座標で取得
	XMMATRIX world = this->gameObject_->GetWorldMatrix();
	XMFLOAT4X4 worldF;
	XMStoreFloat4x4(&worldF, world);
	XMFLOAT3 center = XMFLOAT3(worldF._41, worldF._42, worldF._43);

	XMVECTOR o = XMLoadFloat3(&ray.origin); 
	XMVECTOR d = XMLoadFloat3(&ray.dir); // 正規化済み前提
	XMVECTOR c = XMLoadFloat3(&center); 

	// 球の中心 c から、レイのスタート地点 o に向かう矢印
	XMVECTOR oc = XMVectorSubtract(o, c); 

	// 二次方程式 t^2 + 2(D・oc)t + (oc・oc - r^2) = 0 の係数を計算
	float b = XMVectorGetX(XMVector3Dot(oc, d));
	float cTerm = XMVectorGetX(XMVector3Dot(oc, oc)) - radius_ * radius_; 
	float disc = b * b - cTerm; if (disc < 0.0f) return false;
	float sqrtD = sqrtf(disc); 
	float t = -b - sqrtD; 

	// 判別式 < 0 なら交点なし
	if (disc < 0.0f) 
		return false;

	if (t < 0.0f)
	{
		// カメラの後ろ側なら、奥側の交点を試す
		t = -b + sqrtD;
	}

	// レイの有効範囲外ならヒット扱いしない
	if (t < 0.0f || t > maxDist)
		return false;

	// ヒット距離
	outHit.distance = t; 

	// ヒット位置 P = O + D t
	XMVECTOR p = XMVectorAdd(o, XMVectorScale(d, t));
	XMStoreFloat3(&outHit.point, p);

	// 法線 N = normalize(P - C)
	XMVECTOR n = XMVector3Normalize(XMVectorSubtract(p, c));
	XMStoreFloat3(&outHit.normal, n);

	outHit.object   = gameObject_;
	outHit.collider = this;

	return true;


}
