#include "../main.h"
#include "../Core/Manager.h"
#include "../Rendering/Renderer.h"
#include "Camera.h"
#include "../Core/Scene.h"
#include "Player.h"
#include "../Components/Shake.h"
#include "../Audio/SoundManager.h"
#include "../Input/Input.h"
#include <algorithm>

namespace
{
	// --- 定数定義 ---
	// 注視点をどれだけずらすか
	const XMFLOAT3 CAMERA_TARGET_OFFSET = XMFLOAT3(0.0f, 2.0f, 0.0f);
	// プレイヤーからどれだけ離れているか
	constexpr float CAMERA_DISTANCE = 5.0f;
	// カメラのオフセット値
	const XMFLOAT3 CAMERA_OFFSET = XMFLOAT3(0.0f, 4.0f, 0.0f);
	// マウス感度
	constexpr float MOUSE_SENSITIVITY = 0.002f;
	// ピッチ制限
	constexpr float PITCH_MIN = -1.2f;
	constexpr float PITCH_MAX = 1.2f;
#ifdef _DEBUG
	// マウスホイールによるカメラ距離の調整感度
	constexpr float WHEEL_DISTANCE_SENSITIVITY = 0.01f;
	// フリーカメラ移動速度
	constexpr float FREE_CAMERA_MOVE_SPEED = 10.0f;
#endif
}

void Camera::Init()
{
	position_ = XMFLOAT3(0.0f, 5.0f, -10.0f);
	target_ = XMFLOAT3(0.0f, 0.0f, 0.0f);

	// コンポーネントを手動で構成
	auto shake = AddComponent<Shake>();
	shake->SetApplyToPosition(false); // Cameraは毎フレームposition_をTargetから再計算するため自動適用をオフに

	SoundManager::Instance().Play("BGM", true);
}

void Camera::Update()
{
	Scene* scene = Manager::GetScene();
	Player* player = scene ? scene->GetGameObject<Player>() : nullptr;
	float dt = Manager::GetDeltaTime();
	// 目標距離へ補間し、照準開始・終了時のカメラ移動を滑らかにする
	zoomFactor_ += (targetZoomFactor_ - zoomFactor_) * std::min(1.0f, dt * 8.0f);

	// 入力処理
	HandleInput();

	// カメラモードに応じた更新
#ifdef _DEBUG
	if (isFreeCameraMode_)
	{
		UpdateFreeCamera(dt);
	}
	else
#endif // _DEBUG
	{
		UpdateNormalCamera(dt, player);
	}
	
	// 自身にアタッチされた全コンポーネントのUpdateを呼び出す
	GameObject::Update();

	// ビュー・プロジェクション行列の更新
	UpdateMatrices();

	GameObject::position_ = position_;
}

void Camera::HandleInput()
{
#ifdef _DEBUG
	// フリーカメラモード
	if (Input::GetKeyTrigger('P'))
	{
		isFreeCameraMode_ = !isFreeCameraMode_;
		if (isFreeCameraMode_)
		{
			// フリーモードに入る時、現在のカメラ位置と角度を保存
			freeCameraPosition_ = position_;
			freeCameraYaw_ = yaw_;
			freeCameraPitch_ = pitch_;
			isFreeCameraMouseLocked_ = false; // ロックを初期化
		}
	}

	// フリーカメラ中のマウス操作ロック
	if (isFreeCameraMode_ && Input::GetKeyTrigger('M'))
	{
		isFreeCameraMouseLocked_ = !isFreeCameraMouseLocked_;
	}
#endif // _DEBUG

}

#ifdef _DEBUG
void Camera::UpdateFreeCamera(float dt)
{
	// マウス入力で回転（ロックされていない場合のみ）
	if (Input::IsMouseCaptured() && !isFreeCameraMouseLocked_)
	{
		POINT delta = Input::GetMouseDelta();
		freeCameraYaw_ += delta.x * MOUSE_SENSITIVITY;
		freeCameraPitch_ -= delta.y * MOUSE_SENSITIVITY; // 通常カメラ（TPS操作）と操作感を揃えるためにY軸を反転（+= から -= に変更）
		freeCameraPitch_ = std::clamp(freeCameraPitch_, PITCH_MIN, PITCH_MAX);
	}

	// 移動方向を計算
	float cosY = cosf(freeCameraYaw_);
	float sinY = sinf(freeCameraYaw_);
	XMFLOAT3 forward = { sinY, 0.0f, cosY };
	XMFLOAT3 right = { cosY, 0.0f, -sinY };

	// IJKL + UOで移動
	float moveSpeed = FREE_CAMERA_MOVE_SPEED * dt;
	if (Input::GetKeyPress('I'))
	{
		freeCameraPosition_.x += forward.x * moveSpeed;
		freeCameraPosition_.z += forward.z * moveSpeed;
	}
	if (Input::GetKeyPress('K'))
	{
		freeCameraPosition_.x -= forward.x * moveSpeed;
		freeCameraPosition_.z -= forward.z * moveSpeed;
	}
	if (Input::GetKeyPress('L'))
	{
		freeCameraPosition_.x += right.x * moveSpeed;
		freeCameraPosition_.z += right.z * moveSpeed;
	}
	if (Input::GetKeyPress('J'))
	{
		freeCameraPosition_.x -= right.x * moveSpeed;
		freeCameraPosition_.z -= right.z * moveSpeed;
	}
	if (Input::GetKeyPress('O'))
	{
		freeCameraPosition_.y += moveSpeed;
	}
	if (Input::GetKeyPress('U'))
	{
		freeCameraPosition_.y -= moveSpeed;
	}

	// カメラ位置と注視点を設定
	position_ = freeCameraPosition_;
	
	// 注視点はカメラから見た方向
	float cosPitch = cosf(freeCameraPitch_);
	float sinPitch = sinf(freeCameraPitch_);
	target_.x = position_.x + sinY * cosPitch;
	target_.y = position_.y + sinPitch;
	target_.z = position_.z + cosY * cosPitch;
}
#endif // _DEBUG

void Camera::UpdateNormalCamera(float dt, Player* player)
{
	// マウス入力でカメラ回転
	if (Input::IsMouseCaptured())
	{
		POINT delta = Input::GetMouseDelta();
		yaw_ += delta.x * MOUSE_SENSITIVITY;
		pitch_ += delta.y * MOUSE_SENSITIVITY;
	}

	// ピッチ制限
	pitch_ = std::clamp(pitch_, PITCH_MIN, PITCH_MAX);

#ifdef _DEBUG
	// デバッグ用: カメラ距離の調整（MouseWheelのみ）
	int wheelDelta = Input::GetMouseWheelDelta();
	if (wheelDelta != 0)
	{
		debugDistanceOffset_ += wheelDelta * WHEEL_DISTANCE_SENSITIVITY;
	}
#endif // _DEBUG

	// Playerがいないシーンでは、現在のposition_/target_を維持
	if (player == nullptr)
	{
		return;
	}

	XMFLOAT3 playerPosition = player->GetPosition();

	// yaw/pitchから球面座標でカメラオフセットを計算
#ifdef _DEBUG
	float currentDistance = CAMERA_DISTANCE * zoomFactor_ + debugDistanceOffset_;
#else
	float currentDistance = CAMERA_DISTANCE * zoomFactor_;
#endif
	float cosP = cosf(pitch_);
	float sinP = sinf(pitch_);
	float cosY = cosf(yaw_);
	float sinY = sinf(yaw_);

	XMFLOAT3 offset;
	offset.x = -sinY * cosP * currentDistance;
	offset.y = sinP * currentDistance;
	offset.z = -cosY * cosP * currentDistance;

	// ターゲット位置を設定
	target_ = playerPosition;
	target_.x += CAMERA_TARGET_OFFSET.x;
	target_.y += CAMERA_TARGET_OFFSET.y;
	target_.z += CAMERA_TARGET_OFFSET.z;

	// カメラ位置を設定
	position_.x = target_.x + offset.x;
	position_.y = target_.y + offset.y;
	position_.z = target_.z + offset.z;
}

void Camera::UpdateMatrices()
{
	XMFLOAT3 up{ 0.0f, 1.0f, 0.0f };

	XMFLOAT3 finalPos = position_;
	XMFLOAT3 finalTarget = target_;

	// カメラシェイクのオフセットを加算する
	if (auto shake = GetComponent<Shake>())
	{
		XMFLOAT3 offset = shake->GetShakeOffset();
		finalPos.x += offset.x;
		finalPos.y += offset.y;
		finalPos.z += offset.z;
		finalTarget.x += offset.x;
		finalTarget.y += offset.y;
		finalTarget.z += offset.z;
	}

	// ビュー・プロジェクション行列設定
	XMMATRIX viewMatrix = XMMatrixLookAtLH(XMLoadFloat3(&finalPos), XMLoadFloat3(&finalTarget), XMLoadFloat3(&up));
	XMStoreFloat4x4(&viewMatrix_, viewMatrix);

	XMMATRIX projectionMatrix;
	projectionMatrix = XMMatrixPerspectiveFovLH(1.0f, (float)SCREEN_WIDTH / SCREEN_HEIGHT, 1.0f, 1000.0f);
	XMStoreFloat4x4(&projMatrix_, projectionMatrix);
}

void Camera::Draw()
{
	Renderer::SetViewMatrix(XMLoadFloat4x4(&viewMatrix_));
	Renderer::SetProjectionMatrix(XMLoadFloat4x4(&projMatrix_));
}
