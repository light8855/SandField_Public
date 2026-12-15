#include "UI_BlinkingSprite.h"
#include "../../Rendering/SpriteRenderer.h"
#include "../../Rendering/Shader.h"
#include "../../Core/Manager.h"
#include "../../main.h"
#include <cmath>

void UI_BlinkingSprite::Init()
{
	sprite_ = new SpriteRenderer(this);

	// 3D背景の影の影響を受けないよう、2DUI用のアンリットシェーダーをアタッチ
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");
}

void UI_BlinkingSprite::Setup(const std::string& texturePath, float posY, float scale, float blinkSpeed, float offsetX)
{
	sprite_->InitTexture(texturePath.c_str());
	posY_ = posY;
	offsetX_ = offsetX;
	scale_ = scale;
	blinkSpeed_ = blinkSpeed;
}

void UI_BlinkingSprite::Update()
{
	timeCount_ += Manager::GetDeltaTime();
}

void UI_BlinkingSprite::Uninit()
{
	if (sprite_) { sprite_->Uninit(); delete sprite_; sprite_ = nullptr; }
	GameObject::Uninit();
}

void UI_BlinkingSprite::Draw()
{
	if (!sprite_) return;

	GameObject::Draw();
	
	// 画像サイズを取得して中央揃えを計算し、オフセットを足す
	float w = sprite_->GetWidth() * scale_;
	float h = sprite_->GetHeight() * scale_;
	float x = ((SCREEN_WIDTH - w) / 2.0f) + offsetX_;
	
	// blinkSpeed_をサイン波の角速度として使い、正の場合のみ点滅、0以下では常に不透明にする
	float alpha = 1.0f;
	if (blinkSpeed_ > 0.0f)
	{
		alpha = std::abs(std::sinf(timeCount_ * blinkSpeed_));
	}

	sprite_->DrawEx(x, posY_, w, h, DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, alpha));
}
