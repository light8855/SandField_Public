#pragma once
#include "../Core/Scene.h"
class SceneClear : public Scene
{
public:
	SceneClear(float clearTime = 0.0f) : clearTime_(clearTime) {}
	void Init()override;
	void Update()override;
private:
	float clearTime_;
	bool isTransitioning_ = false;
};

