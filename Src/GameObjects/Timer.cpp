#include "../main.h"
#include "../Core/Manager.h"
#include "Timer.h"
#include "../GameObjects/SceneTransition.h"
#include "../Rendering/SpriteRenderer.h"
#include "UI/UI_NumberRenderer.h"
#include <algorithm>

namespace
{
	// タイマーの数字を描画する基準位置
	constexpr float TIMER_BASE_X = 560.0f;
	constexpr float TIMER_BASE_Y = 30.0f;

	// --- UI_ClearTimeで調整した完璧な数値を適用 ---
	constexpr float DIGIT_WIDTH = 40.0f;
	constexpr float DIGIT_HEIGHT = 40.0f;
	constexpr float DIGIT_GAP = 50.0f;
	constexpr float MIN_SEC_GAP = 75.5f;

	// TimerBack (背景) の設定
	constexpr float BG_WIDTH = 2172.0f * 0.16f; 
	constexpr float BG_HEIGHT = 724.0f * 0.21f;
	constexpr float BG_X = TIMER_BASE_X - 70.0f;
	constexpr float BG_Y = TIMER_BASE_Y - 57.0f;

	// Colon の設定（クリア画面のオフセット値を基準位置に足す）
	constexpr float COLON_WIDTH = 113.5f;
	constexpr float COLON_HEIGHT = 90.5f;
	constexpr float COLON_X = TIMER_BASE_X + 25.5f;
	constexpr float COLON_Y = TIMER_BASE_Y - 21.5f;
}

void Timer::Init()
{
	// タイマー背景
	bgSprite_ = new SpriteRenderer(this);
	bgSprite_->InitTexture("Asset\\Texture\\TimerBack.png");

	// コロン画像
	colonSprite_ = new SpriteRenderer(this);
	colonSprite_->InitTexture("Asset\\Texture\\Colon.png");

	// 数字描画コンポーネント
	numberRenderer_ = new UI_NumberRenderer();
	numberRenderer_->Init();
	numberRenderer_->Setup("Asset\\Texture\\time.png", 13, 1);
	numberRenderer_->SetPosition(TIMER_BASE_X, TIMER_BASE_Y);
	numberRenderer_->SetFormat(4, true); // 4桁, MM:SS形式
	numberRenderer_->SetScale(DIGIT_WIDTH, DIGIT_HEIGHT, DIGIT_GAP, MIN_SEC_GAP);

	isTimeUp_ = false;
}

void Timer::Update()
{
	if (isTimeUp_) return;

	timeLeft_ -= Manager::GetDeltaTime();

	if (timeLeft_ <= 0.0f)
	{
		timeLeft_ = 0.0f;
		isTimeUp_ = true;

		// 遷移管理クラスに任せる
		SceneTransition::Change(eScene::GAME_OVER);
	}

	if (numberRenderer_)
	{
		numberRenderer_->SetValue(static_cast<int>(std::max(0.0f, timeLeft_)));
	}
}

void Timer::Uninit()
{
	if (bgSprite_) { bgSprite_->Uninit(); delete bgSprite_; bgSprite_ = nullptr; }
	if (colonSprite_) { colonSprite_->Uninit(); delete colonSprite_; colonSprite_ = nullptr; }
	if (numberRenderer_) { numberRenderer_->Uninit(); delete numberRenderer_; numberRenderer_ = nullptr; }
	GameObject::Uninit();
}

void Timer::Draw()
{
	GameObject::Draw();
	
	// 背景、数字、コロンの順で重ねて描画
	if (bgSprite_) bgSprite_->DrawEx(BG_X, BG_Y, BG_WIDTH, BG_HEIGHT);
	if (numberRenderer_) numberRenderer_->Draw();
	if (colonSprite_) colonSprite_->DrawEx(COLON_X, COLON_Y, COLON_WIDTH, COLON_HEIGHT);
}
