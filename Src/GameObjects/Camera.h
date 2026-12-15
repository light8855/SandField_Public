#pragma once
#include "../Core/GameObject.h"

class Camera : public GameObject
{
public:
	void Init() override;
	void Update() override;
	void Draw() override;

	XMMATRIX GetViewMatrix() { return XMLoadFloat4x4(&viewMatrix_); }
	XMMATRIX GetProjMatrix() { return XMLoadFloat4x4(&projMatrix_); }

	// ズーム倍率を設定
	void SetZoomFactor(float zoom) { zoomFactor_ = zoom; }
	// イージングで近づく目標ズーム倍率を設定
	void SetTargetZoomFactor(float zoom) { targetZoomFactor_ = zoom; }

	// カメラのyaw角を取得
	float GetYaw() const { return yaw_; }
	
	// カメラのpitch角を取得
	float GetPitch() const { return pitch_; }

protected:
	XMFLOAT3   position_{};
	XMFLOAT3   target_{};
	XMFLOAT4X4 viewMatrix_{};
	XMFLOAT4X4 projMatrix_{};
	float      zoomFactor_ = 1.0f;
	float      targetZoomFactor_ = 1.0f;

	// マウスルック用
	float      yaw_ = 0.0f;
	float      pitch_ = 0.0f;

#ifdef _DEBUG
	// デバッグ用: 高さ調整用オフセット（現在未使用）
	float      debugHeightOffset_ = 0.0f;
	// デバッグ用: ホイールによるカメラ距離の調整
	float      debugDistanceOffset_ = 0.0f;

	// フリーカメラモード（撮影用）
	bool       isFreeCameraMode_ = false;
	bool       isFreeCameraMouseLocked_ = false;
	XMFLOAT3   freeCameraPosition_{};
	float      freeCameraYaw_ = 0.0f;
	float      freeCameraPitch_ = 0.0f;
#endif // _DEBUG

private:
	// 入力処理
	void HandleInput();
	
#ifdef _DEBUG
	// フリーカメラモード更新
	void UpdateFreeCamera(float dt);
#endif // _DEBUG
	
	// 通常カメラモード更新
	void UpdateNormalCamera(float dt, class Player* player);
	
	// ビュー・プロジェクション行列の更新
	void UpdateMatrices();
};
