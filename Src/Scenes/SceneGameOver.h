#pragma once
#include "../Core/Scene.h"
class SceneGameOver : public Scene
{
	void Init()override;
	void Update()override;
private:
	bool isTransitioning_ = false;
};

