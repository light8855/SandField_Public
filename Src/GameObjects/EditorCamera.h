#pragma once
#include "Camera.h"

// StageEdit専用：フリーフライ操作のカメラ
// - WASD: 平面移動
// - Q/E: 下降/上昇
// - 右ボタン押下中: マウスで視点回転
// - Shift: 加速
class EditorCamera : public Camera
{
private:
	float yaw_ = 0.0f;
	float pitch_ = 0.0f;
	bool wasDragging_ = false;

public:
	void Init() override;
	void Update() override;
};





