#pragma once
#include "../Core/GameObject.h"

class Timer : public GameObject
{
public:
	void Init()   override;
	void Update() override;
	void Uninit() override;
	void Draw()   override;

	void SetTime(float seconds) { timeLeft_ = seconds; }
	float GetTimeLeft() const { return timeLeft_; }
	bool IsTimeUp() const { return timeLeft_ <= 0.0f; }

private:
	float timeLeft_  = 180.0f; 
	bool  isTimeUp_  = false;  

	class SpriteRenderer* bgSprite_ = nullptr;
	class SpriteRenderer* colonSprite_ = nullptr;
	class UI_NumberRenderer* numberRenderer_ = nullptr;
};
