#pragma once
#include "../Core/Component.h"
#include "Renderer.h"

// 描画時にマテリアルのアルファを上書きしてゴーストを表示する
class GhostModelRender : public Component
{
private:
	const MODEL* model_ = nullptr;
	float alpha_ = 0.35f;

public:
	using Component::Component;

	void Load(const char* fileName);
	void SetAlpha(float a) { alpha_ = a; }
	float GetAlpha() const { return alpha_; }
	void Draw() override;
};





