#pragma once
#include "../Core/GameObject.h"
#include <DirectXMath.h>

class OrbitCamera : public GameObject
{
public:
	// カメラのパラメータを設定する（生成直後に呼ぶ）
	void Setup(float radius, float height, DirectX::XMFLOAT3 target, float speed);

	void Init() override;
	void Update() override;
	void Draw() override;
	DirectX::XMMATRIX GetViewMatrix() const { return DirectX::XMLoadFloat4x4(&viewMatrix_); }
	DirectX::XMMATRIX GetProjMatrix() const { return DirectX::XMLoadFloat4x4(&projMatrix_); }

private:
	// --- カメラパラメータ ---
	float radius_ = 20.0f;
	float height_ = 27.0f;
	DirectX::XMFLOAT3 target_ = { 0.0f, 5.0f, 0.0f };
	float rotationSpeed_ = 0.25f;

	// --- 内部状態 ---
	float angle_ = 0.0f;
	DirectX::XMFLOAT3 position_{};
	DirectX::XMFLOAT4X4 viewMatrix_{};
	DirectX::XMFLOAT4X4 projMatrix_{};
};
