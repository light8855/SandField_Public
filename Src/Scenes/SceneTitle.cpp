#include "SceneTitle.h"
#include "../GameObjects/TitleObject.h"
#include "../GameObjects/OrbitCamera.h"

#include "../Rendering/SandField.h"
#include "../Rendering/SkyBox.h"
#include "../Utils/StageFile.h"
#include "../Utils/SandScenePresets.h"

void SceneTitle::Init()
{
	// タイトルの演出はシーンごとに初期化する。風向は本編での調整から独立したXZの単位方向。
	environment_ = {};
	environment_.baseWindDirection = {0.8660254f,0.5f};
	environment_.groundDust.dust.enabled = false;
	environment_.distanceFog.enabled = false;
	environment_.sun.enabled = false;
	environment_.sun.effects.flareStrength = 0.f;

	auto* cam = AddGameObject<OrbitCamera>();
	cam->Setup(20.0f, 27.0f, { 0.0f, 5.0f, 0.0f }, 0.25f);
	
#ifdef SAND_FORMAL_RENDERING
	ApplyStageLight();
	auto* sand = AddGameObject<SandField>();
	std::string sandError;
	if (!SandScenePresets::ApplyFormalStartup(*sand, environment_, SandScenePresets::FormalScene::Background, sandError))
		OutputDebugStringA(("Formal sand (title): " + sandError + "\n").c_str());
#else
	AddGameObject<SandField>();
#endif
	AddGameObject<SkyBox>()->SetSunSettings(environment_.sun);

	StageFile::LoadStageProps(this, "main.json");

	AddGameObject<TitleObject>();
}
