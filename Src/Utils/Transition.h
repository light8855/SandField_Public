#pragma once
#include "../Core/GameObject.h"
class Transition : public GameObject
{
public:
	enum eMode
	{
		NONE,
		FADE_IN,
		FADE_OUT,
	};
private:
	class SpriteRenderer* sprite_ = nullptr;
	int currentCount_ = 0;
	int endCount_ = 0;
	std::function<void()> onFadeComplete_ = nullptr;
	eMode currentMode_ = eMode::NONE;

public:
	void Init() override;
	void Update() override;

	void FadeIn(int flameCount, std::function<void()> onFadeInComplete);
	void FadeOut(int flameCount, std::function<void()> onFadeOutComplete);
};

