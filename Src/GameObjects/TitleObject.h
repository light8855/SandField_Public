#pragma once
#include "../Core/GameObject.h"

class SpriteRenderer;

class TitleObject : public GameObject
{
public:
	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;

private:
	SpriteRenderer* logoSprite_ = nullptr;
	SpriteRenderer* pressSprite_ = nullptr;
	float timeCount_ = 0.0f;
	bool isStarted_ = false; // 遷移の重複防止フラグ
};

