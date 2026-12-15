#pragma once
#include "../../Core/GameObject.h"

class UI_ClearTime : public GameObject
{
public:
	void Init()override;
	void Uninit()override;
	void Draw()override;

	void SetClearTime(float time) { clearTime_ = time; }

private:
	float clearTime_ = 0.0f;

	class SpriteRenderer* timeFrameSprite_ = nullptr;
	class SpriteRenderer* colonSprite_ = nullptr;
	class UI_NumberRenderer* numberRenderer_ = nullptr;
};
