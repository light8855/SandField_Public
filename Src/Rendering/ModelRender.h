#pragma once
#include "../Core/Component.h"
#include "Renderer.h"
#include <string>
#include <unordered_map>

class ModelRender : public Component
{
private:
	const MODEL* model_ = nullptr;

public:
	using Component::Component;

	void Load(const char* fileName);
	void Draw() override;
	void DrawShadow() override;
};

