#pragma once
#include "../Core/GameObject.h"
#include <string>

class ModelRender;
class SkinmeshModel;
class BoxCollider;

class StageProp : public GameObject
{
private:
	std::string modelPath_;
	ModelRender* modelRender_ = nullptr;
	SkinmeshModel* skinmesh_ = nullptr;
	BoxCollider* collider_ = nullptr;

	// コライダはAABB（回転しない箱）として扱う。
	// モデル実寸のAABBが無いので、スケールに追従できるよう「基準値（scale=1）」を保持する。
	XMFLOAT3 colliderBaseHalfSize_ = XMFLOAT3(0.5f, 0.5f, 0.5f);
	XMFLOAT3 colliderBaseCenterOffset_ = XMFLOAT3(0.0f, 0.0f, 0.0f); // scale=1のときの中心オフセット

public:
	void Init() override;
	void Update() override;

	const char* GetModelPath() const { return modelPath_.c_str(); }
	void SetModelPath(const char* path);
	void SetColliderHalfSize(const XMFLOAT3& halfSize);
	void SetColliderCenterOffset(const XMFLOAT3& offset);
};


