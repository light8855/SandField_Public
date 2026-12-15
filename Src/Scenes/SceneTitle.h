#pragma once
#include "../Core/Scene.h"
#include "StageEnvironment.h"
class SceneTitle : public Scene
{
	StageEnvironment environment_;
public:
	void Init()override;
};

