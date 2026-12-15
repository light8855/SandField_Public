#include "OrbitCamera.h"
#include "../Core/Manager.h"
#include "../Rendering/Renderer.h"
#include "../main.h"

void OrbitCamera::Setup(float radius, float height, DirectX::XMFLOAT3 target, float speed)
{
	radius_ = radius;
	height_ = height;
	target_ = target;
	rotationSpeed_ = speed;
	
	// パラメータが設定された直後に座標を確定する
	position_ = DirectX::XMFLOAT3(0.0f, height_, -radius_);
}

void OrbitCamera::Init()
{
	// 初期化はSetupで行うため空にするか、デフォルト値での初期化を残す
	position_ = DirectX::XMFLOAT3(0.0f, height_, -radius_);
}

void OrbitCamera::Update()
{
	float dt = Manager::GetDeltaTime();
	
	// カメラをゆっくり回転させる
	angle_ += rotationSpeed_ * dt;
	
	position_.x = target_.x + sinf(angle_) * radius_;
	position_.z = target_.z + cosf(angle_) * radius_;
	position_.y = height_;

	// ビュー行列の更新
	DirectX::XMFLOAT3 up{ 0.0f, 1.0f, 0.0f };
	DirectX::XMMATRIX viewMatrix = DirectX::XMMatrixLookAtLH(DirectX::XMLoadFloat3(&position_), DirectX::XMLoadFloat3(&target_), DirectX::XMLoadFloat3(&up));
	DirectX::XMStoreFloat4x4(&viewMatrix_, viewMatrix);

	DirectX::XMMATRIX projectionMatrix = DirectX::XMMatrixPerspectiveFovLH(1.0f, (float)SCREEN_WIDTH / SCREEN_HEIGHT, 1.0f, 1000.0f);
	DirectX::XMStoreFloat4x4(&projMatrix_, projectionMatrix);

	GameObject::position_ = position_;
}

void OrbitCamera::Draw()
{
	Renderer::SetViewMatrix(DirectX::XMLoadFloat4x4(&viewMatrix_));
	Renderer::SetProjectionMatrix(DirectX::XMLoadFloat4x4(&projMatrix_));
}
