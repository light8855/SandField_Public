#include "SceneStageEdit.h"
#include "../GameObjects/EditorCamera.h"
#include "../Rendering/SkyBox.h"
#include "../Rendering/EnemyCountUI.h"
#include "../Rendering/SandField.h"
#include "../Utils/SandScenePresets.h"

void SceneStageEdit::Init()
{
	// 3D編集用オブジェクトの初期化
	AddGameObject<EditorCamera>();
	AddGameObject<SkyBox>();
#ifdef SAND_FORMAL_RENDERING
	ApplyStageLight();
	auto* sand = AddGameObject<SandField>();
	StageEnvironment environment{};
	std::string sandError;
	if (!SandScenePresets::ApplyFormalStartup(*sand, environment, SandScenePresets::FormalScene::Background, sandError))
		OutputDebugStringA(("Formal sand (stage editor): " + sandError + "\n").c_str());
#else
	AddGameObject<SandField>();
#endif
}


