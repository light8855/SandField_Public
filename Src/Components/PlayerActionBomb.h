#pragma once
#include "../Core/Component.h"
#include <DirectXMath.h>
#include <cstdint>

class Camera;
class Bomb;

/// <summary>
/// プレイヤーのボムの構えと投擲を制御するコンポーネント
/// </summary>
class PlayerActionBomb : public Component
{
private:
	Camera* camera_ = nullptr;
	Bomb* heldBomb_ = nullptr;     // 構え中に手元へ表示する爆弾
	std::uint64_t throwCount_ = 0; // 実際に速度を与えて投げた累計回数

	Bomb* CreateBomb();
	void UpdateHeldBombPosition();

public:
	using Component::Component;

	void Init() override;

	/// <summary>
	/// 投擲アニメーションでボムを手放すフレームに、ボムをカメラ方向へ投げる
	/// </summary>
	void ThrowBomb();

	void BeginAim();
	void UpdateHeldBomb();
	std::uint64_t GetThrowCount() const { return throwCount_; }
};
