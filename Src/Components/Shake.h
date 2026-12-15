#pragma once
#include "../Core/Component.h"
#include <DirectXMath.h>
#include <cstdlib>

using namespace DirectX;

/// <summary>
/// オブジェクトを振動（シェイク）させるための汎用コンポーネント
/// </summary>
class Shake : public Component
{
private:
	float shakeTime_ = 0.0f;       // 揺らし続ける残り時間
	float shakeMaxTime_ = 0.0f;    // 基準となる最大時間（減衰用）
	float shakePower_ = 0.0f;      // 揺れの強さ

	XMFLOAT3 currentOffset_ = { 0.0f, 0.0f, 0.0f }; // 現在のズレ幅
	XMFLOAT3 lastOffset_ = { 0.0f, 0.0f, 0.0f };    // 前フレームで適用したズレ

	bool applyToPosition_ = true;  // 直接 position_ を書き換えるか（Camera等はfalse）

public:
	using Component::Component;

	void Init() override;
	void Update() override;
	void StartShake(float time, float power);

	void SetApplyToPosition(bool apply) { applyToPosition_ = apply; }
	XMFLOAT3 GetShakeOffset() const { return currentOffset_; }
};
