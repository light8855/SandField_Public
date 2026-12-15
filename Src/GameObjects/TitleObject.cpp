#include "TitleObject.h"
#include "../Rendering/SpriteRenderer.h"
#include "../Rendering/Shader.h"
#include "../Input/Input.h"
#include "../Core/Manager.h"
#include "../Scenes/SceneInGame.h"
#ifdef _DEBUG
#include "../Scenes/SceneStageEdit.h"
#endif
#include "../Audio/SoundManager.h"
#include "../GameObjects/SceneTransition.h"
#include "../main.h"
#include <cmath>

namespace
{
	// ロゴ画像の設定
	constexpr float kLogoScale = 0.6f;
	constexpr float kLogoOffsetY = -60.0f;

	// PRESS SPACE画像の設定
	constexpr float kPressScale = 0.4f;
	constexpr float kPressOffsetY = 380.0f;

	// アニメーション設定
	constexpr float kBlinkSpeed = 3.0f;
}

void TitleObject::Init()
{
	// テクスチャ描画用のシェーダを読み込み
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");

	// ロゴ画像の読み込み（動的描画用）
	logoSprite_ = new SpriteRenderer(this);
	logoSprite_->InitTexture("Asset\\Texture\\TitleLogo.png");

	// 点滅テキスト画像の読み込み（動的描画用）
	pressSprite_ = new SpriteRenderer(this);
	pressSprite_->InitTexture("Asset\\Texture\\PressSpace.png");
}

void TitleObject::Uninit()
{
	if (logoSprite_) {
		logoSprite_->Uninit();
		delete logoSprite_;
		logoSprite_ = nullptr;
	}
	if (pressSprite_) {
		pressSprite_->Uninit();
		delete pressSprite_;
		pressSprite_ = nullptr;
	}

	GameObject::Uninit();
}

void TitleObject::Update()
{
	// 時間の更新
	timeCount_ += Manager::GetDeltaTime();

	// すでに遷移が始まっていれば、以降の入力を無視する
	if (isStarted_) return;

	// スペースキーでゲームスタート
	if (Input::GetKeyTrigger(VK_SPACE))
	{
		isStarted_ = true; // フラグを立てて二度と入らないようにする
		
		// 遷移管理クラスに任せる
		SceneTransition::Change(eScene::IN_GAME);
	}

#ifdef _DEBUG
	// 編集用シーンへ（Debug用途）
	if (Input::GetKeyTrigger(VK_K))
	{
		isStarted_ = true;
		
		Manager::FadeOut(
			[]()
			{
				Manager::ChangeScene(new SceneStageEdit());
				Manager::FadeIn(nullptr);
			});
	}
#endif // _DEBUG
}

void TitleObject::Draw()
{
	// アタッチされたShaderコンポーネントを適用する
	GameObject::Draw();

	// 比率を崩さずにスケール（縮尺）をかけて表示します。
	// ロゴの描画
	float logoW = logoSprite_->GetWidth() * kLogoScale;
	float logoH = logoSprite_->GetHeight() * kLogoScale;
	float logoX = (SCREEN_WIDTH - logoW) / 2.0f;
	
	if (logoSprite_) {
		logoSprite_->DrawEx(logoX, kLogoOffsetY, logoW, logoH);
	}

	// PRESS SPACE の描画（点滅）
	float pressW = pressSprite_->GetWidth() * kPressScale;
	float pressH = pressSprite_->GetHeight() * kPressScale;
	float pressX = (SCREEN_WIDTH - pressW) / 2.0f;

	// サイン波を使って 0.0〜1.0 の間でアルファ値を変化
	float alpha = std::abs(std::sinf(timeCount_ * kBlinkSpeed)); 
	
	if (pressSprite_) {
		pressSprite_->DrawEx(pressX, kPressOffsetY, pressW, pressH, XMFLOAT4(1.0f, 1.0f, 1.0f, alpha));
	}
}
