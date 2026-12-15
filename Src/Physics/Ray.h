#pragma once
#include <DirectXMath.h>

class GameObject;
class ColliderBase;

struct Ray
{
	DirectX::XMFLOAT3 origin; // 始点（ワールド座標）
	DirectX::XMFLOAT3 dir; // 方向（正規化して渡す）
};

struct RaycastHit
{
	DirectX::XMFLOAT3 point;
	DirectX::XMFLOAT3 normal;
	float distance = 0.0f;

	GameObject* object = nullptr;
	ColliderBase* collider = nullptr;
};