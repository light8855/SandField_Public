#include "PlayerInput.h"
#include "../Input/Input.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../GameObjects/Camera.h"
#include <cmath>
#include <algorithm>

void PlayerInput::Init()
{
	if (auto* scene = Manager::GetScene())
	{
		camera_ = scene->GetGameObject<Camera>();
	}
}

void PlayerInput::Update()
{
	state_.Clear();

	// カメラのYaw角から前方/右方向を計算
	float cameraYaw = 0.0f;
	if (camera_)
	{
		cameraYaw = camera_->GetYaw();
	}
	const float cosY = std::cosf(cameraYaw);
	const float sinY = std::sinf(cameraYaw);

	// カメラ基準の前方・右方向ベクトル
	const DirectX::XMFLOAT3 camForward = { sinY, 0.0f, cosY };
	const DirectX::XMFLOAT3 camRight = { cosY, 0.0f, -sinY };

	// WSADキーの入力を取得
	float inputForward = 0.0f;
	float inputRight = 0.0f;
	
	if (Input::GetKeyPress('W')) { inputForward += 1.0f; }
	if (Input::GetKeyPress('S')) { inputForward -= 1.0f; }
	if (Input::GetKeyPress('D')) { inputRight += 1.0f; }
	if (Input::GetKeyPress('A')) { inputRight -= 1.0f; }

	// 移動方向ベクトルを合成
	DirectX::XMFLOAT3 moveDir = {
		camForward.x * inputForward + camRight.x * inputRight,
		0.0f,
		camForward.z * inputForward + camRight.z * inputRight
	};

	const float moveMag = std::sqrtf(moveDir.x * moveDir.x + moveDir.z * moveDir.z);

	// 入力がある場合、正規化して InputState に格納
	if (moveMag > 0.001f)
	{
		state_.moveDir.x = moveDir.x / moveMag;
		state_.moveDir.z = moveDir.z / moveMag;
		state_.moveAxis = std::min(moveMag, 1.0f);
	}

	// アクション系のトリガー入力を取得
	state_.jumpTrigger = Input::GetKeyTrigger(VK_SPACE);
	state_.throwBombHold = Input::GetKeyPress('F');
	state_.throwBombRelease = Input::GetKeyRelease('F');
	state_.sandUpTrigger = Input::GetKeyPress('E');
	state_.sandDownTrigger = Input::GetKeyPress('Q');
}
