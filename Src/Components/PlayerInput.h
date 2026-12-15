#pragma once
#include "../Core/Component.h"
#include <DirectXMath.h>
/// <summary>
/// 1フレーム分のプレイヤー入力
/// </summary>
struct InputState
{
	DirectX::XMFLOAT3 moveDir{};
	float moveAxis = 0.0f;
	bool jumpTrigger = false;
	bool throwBombHold = false;
	bool throwBombRelease = false;
	bool sandUpTrigger = false;
	bool sandDownTrigger = false;

	void Clear()
	{
		moveDir = DirectX::XMFLOAT3(0, 0, 0);
		moveAxis = 0.0f;
		jumpTrigger = false;
		throwBombHold = false;
		throwBombRelease = false;
		sandUpTrigger = false;
		sandDownTrigger = false;
	}
};
/// <summary>
/// デバイス入力をゲーム用のInputStateへ変換するコンポーネント
/// </summary>
class PlayerInput : public Component
{
private:
	InputState state_{};
	class Camera* camera_ = nullptr;

public:
	using Component::Component;

	void Init() override;
	void Update() override;

	const InputState& GetState() const { return state_; }
};
