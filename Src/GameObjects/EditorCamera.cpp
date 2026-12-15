#include "EditorCamera.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../Input/Input.h"
#include <algorithm>
#include <cmath>

namespace
{
	inline XMFLOAT3 Normalize3(const XMFLOAT3& v)
	{
		float len = std::sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
		if (len <= 1e-6f) return XMFLOAT3(0, 0, 1);
		return XMFLOAT3(v.x / len, v.y / len, v.z / len);
	}
}

void EditorCamera::Init()
{
	// 座標と注視点の初期化
	position_ = XMFLOAT3(0.0f, 8.0f, -12.0f);
	target_ = XMFLOAT3(0.0f, 0.0f, 0.0f);

	// 回転角（yaw/pitch）の算出
	XMFLOAT3 dir = XMFLOAT3(target_.x - position_.x, target_.y - position_.y, target_.z - position_.z);
	dir = Normalize3(dir);
	yaw_ = std::atan2f(dir.x, dir.z);
	pitch_ = std::asinf(std::clamp(dir.y, -1.0f, 1.0f));

	// 外界（SkyBox等）への同期用位置更新
	GameObject::position_ = position_;
}

void EditorCamera::Update()
{
	const float dt = Manager::GetDeltaTime();
	float speed = 12.0f;
	if (Input::GetKeyPress(VK_SHIFT)) speed *= 3.0f;

	// 入力側でフォーカス復帰時の移動量をリセットしている。
	const bool isDragging = Input::GetMouseButton(MOUSEBUTTON_R);
	if (isDragging && wasDragging_)
	{
		const POINT delta = Input::GetMouseDelta();
		constexpr float LOOK_SENSITIVITY = 0.005f;
		yaw_ += static_cast<float>(delta.x) * LOOK_SENSITIVITY;
		pitch_ -= static_cast<float>(delta.y) * LOOK_SENSITIVITY;
		pitch_ = std::clamp(pitch_, -1.5f, 1.5f);
	}
	wasDragging_ = isDragging;

	// 基底ベクトルの計算
	XMFLOAT3 forward(
		std::cosf(pitch_) * std::sinf(yaw_),
		std::sinf(pitch_),
		std::cosf(pitch_) * std::cosf(yaw_)
	);
	forward = Normalize3(forward);

	XMFLOAT3 up(0.0f, 1.0f, 0.0f);
	XMFLOAT3 right(
		up.y * forward.z - up.z * forward.y,
		up.z * forward.x - up.x * forward.z,
		up.x * forward.y - up.y * forward.x
	);
	right = Normalize3(right);

	// 移動制御 (WASD+QE)
	XMFLOAT3 move(0, 0, 0);
	if (Input::GetKeyPress(VK_W)) { move.x += forward.x; move.y += forward.y; move.z += forward.z; }
	if (Input::GetKeyPress(VK_S)) { move.x -= forward.x; move.y -= forward.y; move.z -= forward.z; }
	if (Input::GetKeyPress(VK_D)) { move.x += right.x;   move.y += right.y;   move.z += right.z; }
	if (Input::GetKeyPress(VK_A)) { move.x -= right.x;   move.y -= right.y;   move.z -= right.z; }
	if (Input::GetKeyPress(VK_E)) { move.y += 1.0f; }
	if (Input::GetKeyPress(VK_Q)) { move.y -= 1.0f; }

	if (std::abs(move.x) > 0.0001f || std::abs(move.y) > 0.0001f || std::abs(move.z) > 0.0001f)
	{
		move = Normalize3(move);
		position_.x += move.x * speed * dt;
		position_.y += move.y * speed * dt;
		position_.z += move.z * speed * dt;
	}

	target_ = XMFLOAT3(
		position_.x + forward.x,
		position_.y + forward.y,
		position_.z + forward.z
	);

	// 各種行列の更新
	XMMATRIX view = XMMatrixLookAtLH(XMLoadFloat3(&position_), XMLoadFloat3(&target_), XMLoadFloat3(&up));
	XMStoreFloat4x4(&viewMatrix_, view);

	XMMATRIX proj = XMMatrixPerspectiveFovLH(1.0f, (float)SCREEN_WIDTH / SCREEN_HEIGHT, 1.0f, 5000.0f);
	XMStoreFloat4x4(&projMatrix_, proj);

	// 基底クラスの位置同期
	GameObject::position_ = position_;
}


