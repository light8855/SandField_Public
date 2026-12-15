#include "StageProp.h"
#include "../Rendering/Shader.h"
#include "../Rendering/ModelRender.h"
#include "../Rendering/SkinmeshModel.h"
#include "../Physics/BoxCollider.h"
#include <string>

void StageProp::Init()
{
	AddComponent<Shader>()->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");

	modelRender_ = AddComponent<ModelRender>();
	skinmesh_ = AddComponent<SkinmeshModel>();
	collider_ = AddComponent<BoxCollider>();
	collider_->SetCollisionProfile(CollisionProfile::WorldStatic);

	// モデルは呼び出し側でパスを確定してからSetModelPathでロードする。
}

void StageProp::Update()
{
	// 先にコンポーネント更新
	GameObject::Update();

	// スケール変更にコライダを追従させる。Stage Editor の Inspector でスケールを触る想定。
	if (collider_ != nullptr)
	{
		// halfSize は各軸スケールに追従
		XMFLOAT3 hs{
			std::max(0.01f, colliderBaseHalfSize_.x * std::fabs(scale_.x)),
			std::max(0.01f, colliderBaseHalfSize_.y * std::fabs(scale_.y)),
			std::max(0.01f, colliderBaseHalfSize_.z * std::fabs(scale_.z)),
		};
		collider_->SetHalfSize(hs);

		// 中心オフセットもスケールに追従（ローカルオフセット扱い）
		XMFLOAT3 off{
			colliderBaseCenterOffset_.x * scale_.x,
			colliderBaseCenterOffset_.y * scale_.y,
			colliderBaseCenterOffset_.z * scale_.z,
		};
		collider_->SetCenterOffset(off);
	}
}

void StageProp::SetModelPath(const char* path)
{
	if (path == nullptr) return;
	modelPath_ = path;
	if (modelRender_ == nullptr || skinmesh_ == nullptr) return;

	std::string ext;
	{
		const std::string s(path);
		const size_t dot = s.find_last_of('.');
		if (dot != std::string::npos)
		{
			ext = s.substr(dot);
			for (auto& c : ext) c = (char)tolower((unsigned char)c);
		}
	}

	if (ext == ".fbx")
	{
		skinmesh_->Load(path);
	}
	else
	{
		// .obj想定（他は今はobjロードに倒す）
		modelRender_->Load(path);
	}
}

void StageProp::SetColliderHalfSize(const XMFLOAT3& halfSize)
{
	if (collider_ == nullptr) return;
	collider_->SetHalfSize(halfSize);

	// スケール追従用の基準値を更新（将来的な手動調整用）
	const float sx = (std::fabs(scale_.x) <= 0.0001f) ? 1.0f : std::fabs(scale_.x);
	const float sy = (std::fabs(scale_.y) <= 0.0001f) ? 1.0f : std::fabs(scale_.y);
	const float sz = (std::fabs(scale_.z) <= 0.0001f) ? 1.0f : std::fabs(scale_.z);
	colliderBaseHalfSize_ = XMFLOAT3(halfSize.x / sx, halfSize.y / sy, halfSize.z / sz);
}

void StageProp::SetColliderCenterOffset(const XMFLOAT3& offset)
{
	if (collider_ == nullptr) return;
	collider_->SetCenterOffset(offset);

	// スケール追従用の基準値を更新（ローカルオフセット扱い）
	const float sx = (std::fabs(scale_.x) <= 0.0001f) ? 1.0f : scale_.x;
	const float sy = (std::fabs(scale_.y) <= 0.0001f) ? 1.0f : scale_.y;
	const float sz = (std::fabs(scale_.z) <= 0.0001f) ? 1.0f : scale_.z;
	colliderBaseCenterOffset_ = XMFLOAT3(offset.x / sx, offset.y / sy, offset.z / sz);
}


