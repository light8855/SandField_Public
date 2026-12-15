#include "SceneGameOver.h"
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
	// --- 画像ファイルパス ---
	constexpr const char* TEX_LOGO = "Asset\\Texture\\GameOverLogo.png";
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

void SceneGameOver::Init()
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
		OutputDebugStringA(("Formal sand (game over): " + sandError + "\n").c_str());
#else
	AddGameObject<SandField>();
#endif
	AddGameObject<SkyBox>();
	StageFile::LoadStageProps(this, "main.json");

	// --- 倒れたプレイヤーの描画 ---
	auto* player = AddGameObject<EndingPlayer>();
	player->Setup("Asset\\Motion\\Arrebola\\Defeated.fbx", "Defeated", { 0.0f, 7.5f, 0.0f });

	// ゲームオーバーロゴの表示
	auto* logo = AddGameObject<UI_BlinkingSprite>(eLayer::UI);
	logo->Setup(TEX_LOGO, LOGO_POS_Y, LOGO_SCALE, LOGO_BLINK_SPEED);

	// PRESS SPACE 点滅表示
	auto* pressSpace = AddGameObject<UI_BlinkingSprite>(eLayer::UI);
	pressSpace->Setup(TEX_PRESS_SPACE, PRESS_SPACE_POS_Y, PRESS_SPACE_SCALE, PRESS_SPACE_BLINK_SPEED, PRESS_SPACE_OFFSET_X);
}

void SceneGameOver::Update()
{
	Scene::Update();

	if (isTransitioning_) return;

	if (Input::GetKeyTrigger(VK_SPACE))
	{
		isTransitioning_ = true;
		SceneTransition::Change(eScene::TITLE);
	}
}
