#include "UI_ClearTime.h"
#include "../../Rendering/SpriteRenderer.h"
#include "../../Rendering/Shader.h"
#include "UI_NumberRenderer.h"
#include "../../main.h"

namespace
{
	// --- クリアタイム枠の定数 ---
	constexpr float FRAME_SCALE = 0.4f;
	constexpr float FRAME_POS_Y = 390.0f; // 画面上からのY位置

	// --- タイマー数字描画の定数 ---
	constexpr float TIMER_BASE_OFFSET_X = 43.0f; // 枠の中心からの数字の開始位置（右側へずらす）
	constexpr float TIMER_BASE_Y = 583.5f;        // 数字のY座標

	constexpr float DIGIT_WIDTH = 40.0f;   // 数字の横幅
	constexpr float DIGIT_HEIGHT = 40.0f;  // 数字の縦幅
	constexpr float DIGIT_GAP = 50.0f;     // 数字を右にずらす間隔
	constexpr float MIN_SEC_GAP = 75.5f; // 分と秒の間隔

	// コロンの設定
	constexpr float COLON_WIDTH = 113.5f;  
	constexpr float COLON_HEIGHT = 90.5f; 
	constexpr float COLON_OFFSET_X = 25.5f; 
	constexpr float COLON_OFFSET_Y = -21.5f;  
}

void UI_ClearTime::Init()
{
	// 3D背景の影の影響を受けないよう、2DUI用のアンリットシェーダーをアタッチ
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");

	// 枠の読み込み
	timeFrameSprite_ = new SpriteRenderer(this);
	timeFrameSprite_->InitTexture("Asset\\Texture\\ClearTime.png");

	// コロン画像
	colonSprite_ = new SpriteRenderer(this);
	colonSprite_->InitTexture("Asset\\Texture\\Colon.png");

	// 数字描画コンポーネント
	numberRenderer_ = new UI_NumberRenderer();
	numberRenderer_->Init();
	numberRenderer_->Setup("Asset\\Texture\\time.png", 13, 1);
	
	numberRenderer_->SetPosition(TIMER_BASE_OFFSET_X, TIMER_BASE_Y);
	numberRenderer_->SetFormat(4, true); 
	numberRenderer_->SetScale(DIGIT_WIDTH, DIGIT_HEIGHT, DIGIT_GAP, MIN_SEC_GAP);
}

void UI_ClearTime::Uninit()
{
	if (timeFrameSprite_) { timeFrameSprite_->Uninit(); delete timeFrameSprite_; timeFrameSprite_ = nullptr; }
	if (colonSprite_) { colonSprite_->Uninit(); delete colonSprite_; colonSprite_ = nullptr; }
	if (numberRenderer_) { numberRenderer_->Uninit(); delete numberRenderer_; numberRenderer_ = nullptr; }
	GameObject::Uninit();
}

void UI_ClearTime::Draw()
{
	GameObject::Draw();

	// 枠の描画 (本当のサイズを取得して中央揃え)
	float frameW = timeFrameSprite_->GetWidth() * FRAME_SCALE;
	float frameH = timeFrameSprite_->GetHeight() * FRAME_SCALE;
	float frameX = (SCREEN_WIDTH - frameW) / 2.0f;
	if (timeFrameSprite_) timeFrameSprite_->DrawEx(frameX, FRAME_POS_Y, frameW, frameH);

	// 数字とコロンの描画
	float numX = (SCREEN_WIDTH / 2.0f) + TIMER_BASE_OFFSET_X;
	if (numberRenderer_) 
	{
		numberRenderer_->SetValue(static_cast<int>(clearTime_));
		numberRenderer_->SetPosition(numX, TIMER_BASE_Y);
		numberRenderer_->Draw();
	}
	if (colonSprite_) 
	{
		colonSprite_->DrawEx(numX + COLON_OFFSET_X, TIMER_BASE_Y + COLON_OFFSET_Y, COLON_WIDTH, COLON_HEIGHT);
	}
}
