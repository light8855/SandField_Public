#include "Transition.h"

#include "../Rendering/Shader.h"
#include "../Rendering/SpriteRenderer.h"
#include <utility>

void Transition::Init()
{
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");
	sprite_ = AddComponent<SpriteRenderer>();
	sprite_->Init(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, "Asset\\Texture\\fade.png");
	MATERIAL material{};
	material.Diffuse = XMFLOAT4(0.0f, 0.0f, 0.0f, 0.0f);
	material.TextureEnable = false;
	sprite_->SetMaterial(material);
}

void Transition::Update()
{
	if (currentCount_ >= endCount_)
	{
		currentMode_ = eMode::NONE;

		// 実行中に次のフェードが登録されても、現在の関数の寿命を保つ。
		auto onComplete = std::move(onFadeComplete_);
		onFadeComplete_ = nullptr;
		if (onComplete != nullptr)
		{
			onComplete();
		}
		return;
	}

	currentCount_++;
	float alpha = 0.0f;
	switch (currentMode_)
	{
	case Transition::NONE :
		break;
	case Transition::FADE_IN:
		alpha = 1.0f - (float)currentCount_ / endCount_;
		break;
	case Transition::FADE_OUT:
		alpha = (float)currentCount_ / endCount_;
		break;
	default:
		break;
	}

	MATERIAL material{};
	material.Diffuse = XMFLOAT4(0.0f, 0.0f, 0.0f, alpha);
	material.TextureEnable = false;
	sprite_->SetMaterial(material);

}

void Transition::FadeIn(int frameCount, std::function<void()> onFadeInComplete)
{
	currentMode_ = eMode::FADE_IN;
	currentCount_ = 0;
	endCount_ = frameCount;
	onFadeComplete_ = onFadeInComplete;
}

void Transition::FadeOut(int frameCount, std::function<void()> onFadeOutComplete)
{
	currentMode_ = eMode::FADE_OUT;
	currentCount_ = 0;
	endCount_ = frameCount;
	onFadeComplete_ = onFadeOutComplete;
}
