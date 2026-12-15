#include "SceneClear.h"
#include "../GameObjects/UI/UI_ClearTime.h"
#include "../GameObjects/UI/UI_BlinkingSprite.h"

// 3D背景・キャラ表示用のインクルード
#include "../GameObjects/OrbitCamera.h"
#include "../Rendering/SandField.h"
#include "../Utils/SandScenePresets.h"
#include "../Rendering/SkyBox.h"
#include "../Utils/StageFile.h"
#include "../GameObjects/EndingPlayer.h"
#include "../GameObjects/SceneTransition.h"
#include "../Input/Input.h"

namespace
{
	// --- 評価ランク（残り時間）の閾値 ---
	constexpr float RANK_TIME_S = 120.0f; // 2分台（最高評価）
	constexpr float RANK_TIME_A = 60.0f;  // 1分台（普通評価）

	// --- 画像ファイルパス ---
	constexpr const char* TEX_LOGO_S = "Asset\\Texture\\SpeedClear.png";
	constexpr const char* TEX_LOGO_A = "Asset\\Texture\\FieldClear.png";
	constexpr const char* TEX_LOGO_B = "Asset\\Texture\\LastClear.png";
	constexpr const char* TEX_PRESS_SPACE = "Asset\\Texture\\PressSpace.png";

	// --- 評価ロゴ UIの設定 ---
	constexpr float LOGO_POS_Y = -100.0f;
	constexpr float LOGO_SCALE = 0.6f;
	constexpr float LOGO_BLINK_SPEED = 0.0f; // 点滅なし

	// --- PRESS SPACE UIの設定 ---
	constexpr float PRESS_SPACE_POS_Y = 570.0f;
	constexpr float PRESS_SPACE_SCALE = 0.2f;
	constexpr float PRESS_SPACE_BLINK_SPEED = 3.0f;
	constexpr float PRESS_SPACE_OFFSET_X = 490.0f;
}

void SceneClear::Init()
{
	// --- 3D背景の描画 ---
	auto* cam = AddGameObject<OrbitCamera>();
	cam->Setup(5.0f, 10.0f, { 0.0f, 9.5f, 0.0f }, 0.5f);

#ifdef SAND_FORMAL_RENDERING
	ApplyStageLight();
	auto* sand = AddGameObject<SandField>();
	StageEnvironment environment{};
	std::string sandError;
	if (!SandScenePresets::ApplyFormalStartup(*sand, environment, SandScenePresets::FormalScene::Background, sandError))
		OutputDebugStringA(("Formal sand (clear): " + sandError + "\n").c_str());
#else
	AddGameObject<SandField>();
#endif
	AddGameObject<SkyBox>();
	StageFile::LoadStageProps(this, "main.json");

	// --- 踊るプレイヤーの描画 ---
	auto* player = AddGameObject<EndingPlayer>();
	player->Setup("Asset\\Motion\\Arrebola\\Hip Hop Dancing.fbx", "Dance", { 0.0f, 7.5f, 0.0f });

	// クリアタイム（残り時間）に応じた評価ロゴ画像を決定
	std::string logoPath;
	if (clearTime_ >= RANK_TIME_S) {
		logoPath = TEX_LOGO_S;
	} else if (clearTime_ >= RANK_TIME_A) {
		logoPath = TEX_LOGO_A;
	} else {
		logoPath = TEX_LOGO_B;
	}

	// 評価ロゴの表示
	auto* logo = AddGameObject<UI_BlinkingSprite>(eLayer::UI);
	logo->Setup(logoPath, LOGO_POS_Y, LOGO_SCALE, LOGO_BLINK_SPEED);

	// クリアタイム表示枠＋数字
	auto* timeUI = AddGameObject<UI_ClearTime>(eLayer::UI);
	timeUI->SetClearTime(clearTime_);

	// PRESS SPACE 点滅表示
	auto* pressSpace = AddGameObject<UI_BlinkingSprite>(eLayer::UI);
	pressSpace->Setup(TEX_PRESS_SPACE, PRESS_SPACE_POS_Y, PRESS_SPACE_SCALE, PRESS_SPACE_BLINK_SPEED, PRESS_SPACE_OFFSET_X);
}

void SceneClear::Update()
{
	Scene::Update();

	if (isTransitioning_) return;

	if (Input::GetKeyTrigger(VK_SPACE))
	{
		isTransitioning_ = true;
		SceneTransition::Change(eScene::TITLE);
	}
}
