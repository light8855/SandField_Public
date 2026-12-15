#pragma once
#include "ColliderBase.h"
#include "../main.h"

// AABBコライダ
// ワールド軸に平行な箱として当たり判定を行う。箱自体は回転しない。
// 箱の中心は GameObject の position_ に、中心オフセットを加えたものを使う。
class BoxCollider : public ColliderBase
{
private:
	XMFLOAT3 halfSize_ = XMFLOAT3(0.5f, 0.5f, 0.5f); // 各軸の半分サイズ
	XMFLOAT3 centerOffset_ = XMFLOAT3(0.0f, 0.0f, 0.0f); // ワールド行列の平行移動成分に加算するオフセット（回転・拡縮は適用しない）

#ifdef _DEBUG
	static bool s_debugDrawEnabled_;
#endif

public:
	using ColliderBase::ColliderBase;

#ifdef _DEBUG
	void Init() override;
	void Uninit() override;
	void Draw() override;

	static void SetDebugDrawEnabled(bool enabled) { s_debugDrawEnabled_ = enabled; }
	static bool GetDebugDrawEnabled() { return s_debugDrawEnabled_; }
#endif

	void SetHalfSize(const XMFLOAT3& hs) { halfSize_ = hs; }
	XMFLOAT3 GetHalfSize() const { return halfSize_; }

	void SetCenterOffset(const XMFLOAT3& o) { centerOffset_ = o; }
	XMFLOAT3 GetCenterOffset() const { return centerOffset_; }

	XMFLOAT3 GetCenterWorld() const;

	bool CheckHit(ColliderBase* other) override;
	bool Raycast(const Ray& ray, float maxDist, RaycastHit& outHit) override;
};


