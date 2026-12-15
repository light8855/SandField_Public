#include "Shake.h"
#include "../Core/GameObject.h"
#include "../Core/Manager.h"

void Shake::Init()
{
	shakeTime_ = 0.0f;
	shakeMaxTime_ = 0.0f;
	shakePower_ = 0.0f;
	currentOffset_ = { 0.0f, 0.0f, 0.0f };
	lastOffset_ = { 0.0f, 0.0f, 0.0f };
}

void Shake::Update()
{
	if (!gameObject_ || !enabled_) return;

	float dt = Manager::GetDeltaTime();
	XMFLOAT3 pos = gameObject_->GetPosition();

	if (applyToPosition_)
	{
		// 前のフレームでずらした分を元に戻す（ドリフト防止）
		pos.x -= lastOffset_.x;
		pos.y -= lastOffset_.y;
		pos.z -= lastOffset_.z;
	}

	if (shakeTime_ > 0.0f)
	{
		shakeTime_ -= dt;

		if (shakeTime_ > 0.0f)
		{
			// 時間経過による揺れの減衰計算
			float decay = shakeTime_ / shakeMaxTime_;
			float currentPower = shakePower_ * decay;

			// -1.0 から 1.0 のランダムな値を生成し、強さを掛ける
			float randomX = (((std::rand() % 100) / 50.0f) - 1.0f) * currentPower;
			float randomY = (((std::rand() % 100) / 50.0f) - 1.0f) * currentPower;
			float randomZ = (((std::rand() % 100) / 50.0f) - 1.0f) * currentPower;

			currentOffset_ = { randomX, randomY, randomZ };

			if (applyToPosition_)
			{
				// 新しいズレを適用する
				pos.x += currentOffset_.x;
				pos.y += currentOffset_.y;
				pos.z += currentOffset_.z;
				lastOffset_ = currentOffset_;
			}
		}
		else
		{
			// 揺れが終わった瞬間はズレを完全にリセット
			currentOffset_ = { 0.0f, 0.0f, 0.0f };
			lastOffset_ = { 0.0f, 0.0f, 0.0f };
		}
	}
	else
	{
		currentOffset_ = { 0.0f, 0.0f, 0.0f };
		lastOffset_ = { 0.0f, 0.0f, 0.0f };
	}

	// 計算し直した座標を本体に適用する
	if (applyToPosition_)
	{
		gameObject_->SetPosition(pos);
	}
}

void Shake::StartShake(float time, float power)
{
	// 短時間で小刻みに呼ばれた場合、大きい揺れを優先するなどの配慮も可能
	if (power >= shakePower_ || shakeTime_ <= 0.0f)
	{
		shakeTime_ = time;
		shakeMaxTime_ = time;
		shakePower_ = power;
	}
}
