#include "PlayerActionBomb.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../GameObjects/Bomb.h"
#include "../GameObjects/Camera.h"
#include "../Rendering/SkinmeshModel.h"
#include "../Audio/SoundManager.h"
#include "../Physics/RigidBody.h"
#include "../Core/GameObject.h"
#include <cmath>

namespace
{
	// --- 定数定義 (Constants) ---
	constexpr float kBOMB_SPEED = 25.0f;             // 投擲の初速
	constexpr float kHAND_BOMB_OFFSET_X = 0.2f;      // 右手からの左右オフセット
	constexpr float kHAND_BOMB_OFFSET_Y = 0.75f;      // 右手からの上下オフセット
	constexpr float kHAND_BOMB_OFFSET_Z = 0.3f;      // 右手からの前後オフセット
	constexpr const char* kRIGHT_HAND_BONE = "mixamorig:RightHand";
}

void PlayerActionBomb::Init()
{
	if (auto* scene = Manager::GetScene())
	{
		camera_ = scene->GetGameObject<Camera>();
	}
}

void PlayerActionBomb::ThrowBomb()
{
	Bomb* bomb = heldBomb_ ? heldBomb_ : CreateBomb();
	if (!bomb) return;
	UpdateHeldBombPosition();
	heldBomb_ = nullptr;
	bomb->SetHeld(false);

	// 投げる音を再生
	SoundManager::Instance().Play("Throw");

	if (!camera_) return;

	// カメラのyaw/pitchから前方ベクトルを計算
	float yaw = camera_->GetYaw();
	float pitch = camera_->GetPitch();
	float cosY = std::cosf(yaw);
	float sinY = std::sinf(yaw);
	float cosP = std::cosf(pitch);
	float sinP = std::sinf(pitch);

	// 3D方向ベクトル（カメラが見ている方向）
	DirectX::XMFLOAT3 throwDir;
	throwDir.x = sinY * cosP;
	throwDir.y = -sinP;
	throwDir.z = cosY * cosP;

	// 生成したボムのRigidBodyに速度を設定して射出
	RigidBody* rb = bomb->GetComponent<RigidBody>();
	if (rb)
	{
		rb->SetVelocity(DirectX::XMFLOAT3(
			throwDir.x * kBOMB_SPEED,
			throwDir.y * kBOMB_SPEED,
			throwDir.z * kBOMB_SPEED));
		++throwCount_;
	}
}

void PlayerActionBomb::BeginAim()
{
	if (heldBomb_ == nullptr)
	{
		heldBomb_ = CreateBomb();
		if (heldBomb_)
		{
			heldBomb_->SetHeld(true);
		}
	}
	UpdateHeldBombPosition();
}

void PlayerActionBomb::UpdateHeldBomb()
{
	UpdateHeldBombPosition();
}

Bomb* PlayerActionBomb::CreateBomb()
{
	Scene* scene = Manager::GetScene();
	if (!scene) return nullptr;

	if (!camera_)
	{
		camera_ = scene->GetGameObject<Camera>();
	}
	if (!camera_) return nullptr;

	Bomb* bomb = scene->AddGameObject<Bomb>();
	if (bomb)
	{
		bomb->SetOwner(gameObject_);
	}
	return bomb;
}

void PlayerActionBomb::UpdateHeldBombPosition()
{
	if (!heldBomb_) return;

	// 右手ボーンが取得できる場合は、その位置へ爆弾を追従させる
	if (SkinmeshModel* skinmesh = gameObject_->GetComponent<SkinmeshModel>())
	{
		aiVector3D handPosition{};
		if (skinmesh->GetBoneModelPosition(kRIGHT_HAND_BONE, handPosition))
		{
			DirectX::XMFLOAT3 modelPosition(handPosition.x, handPosition.y, handPosition.z);
			DirectX::XMFLOAT3 worldPosition{};
			DirectX::XMStoreFloat3(&worldPosition,
				DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&modelPosition), gameObject_->GetWorldMatrix()));

			DirectX::XMFLOAT3 forward = gameObject_->GetForward();
			DirectX::XMFLOAT3 right = { forward.z, 0.0f, -forward.x };
			worldPosition.x += right.x * kHAND_BOMB_OFFSET_X + forward.x * kHAND_BOMB_OFFSET_Z;
			worldPosition.y += kHAND_BOMB_OFFSET_Y;
			worldPosition.z += right.z * kHAND_BOMB_OFFSET_X + forward.z * kHAND_BOMB_OFFSET_Z;
			heldBomb_->SetPosition(worldPosition);
			return;
		}
	}
}
