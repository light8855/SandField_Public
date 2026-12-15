#include "SceneInGame.h"
#include "../Utils/SandScenePresets.h"
#include "../Rendering/EnemyCountUI.h"
#include "../GameObjects/Camera.h"
#include "../GameObjects/Bomb.h"
#include "../GameObjects/Player.h"
#include "../GameObjects/EnemyManager.h"
#include "../GameObjects/Score.h"
#include "../Rendering/SandField.h"
#include "../Rendering/SkyBox.h"
#include "../Rendering/Renderer.h"
#include "../Utils/StageFile.h"
#include "../Core/Manager.h"
#include "../GameObjects/StageProp.h"
#include "../Physics/BoxCollider.h"
#include "../GameObjects/Timer.h"
#include "../GameObjects/UI/TutorialUI.h"
#include <initializer_list>

namespace
{
	// --- 定数定義 ---
	// ステージ・地形
	constexpr const char* STAGE_FILE_PATH = "main.json";

	// DangerMapのコスト設定
	constexpr float DANGER_COST_OBSTACLE = 1.0f;

	float DustHeight(SandField& sand, float x, float z)
	{
#ifdef SAND_SURFACE_RENDERING
		return sand.GetFootprintDisplayHeight({x,0.f,z});
#else
		return sand.GetHeight({x,0.f,z});
#endif
	}

	XMFLOAT2 DustBounds(const SandField& sand)
	{
		const float halfCell = sand.GetCellSize() * .5f;
		return {(sand.GetnWidth()-1)*halfCell,(sand.GetnHeight()-1)*halfCell};
	}

	// デバッグ用
#ifdef _DEBUG
	constexpr float DEBUG_ENEMY_SPAWN_OFFSET = 2.0f;
#endif
}

void SceneInGame::Init()
{
	ApplyStageLight();

	AddGameObject<EnemyCountUI>();
	Score* score = AddGameObject<Score>(eLayer::UI);
	AddGameObject<Camera>();
	SandField* sand = AddGameObject<SandField>();
#ifdef SAND_FORMAL_RENDERING
	std::string sandError;
	if (!SandScenePresets::ApplyFormalStartup(*sand, environment_, SandScenePresets::FormalScene::Gameplay, sandError))
		OutputDebugStringA(("Formal sand (gameplay): " + sandError + "\n").c_str());
#elif defined(SAND_MATERIAL_COMPARISON)
	sand->SetBaseWindDirection(environment_.baseWindDirection);
#endif

	StageFile::LoadStageProps(this, STAGE_FILE_PATH);
	AddGameObject<Player>(eLayer::PLAYER);

	// Timer の初期値（180秒）で本編ごとのカウントダウンを開始する。
	AddGameObject<Timer>(eLayer::UI);

	// 敵の管理と生成を行うマネージャーを配置
	EnemyManager* enemyManager = AddGameObject<EnemyManager>();

	// 敵の初期数を設定
	score->AddCount(enemyManager->GetInitialEnemyCount());

	AddGameObject<SkyBox>()->SetSunSettings(environment_.sun);
	AddGameObject<TutorialUI>(eLayer::UI);

	// 障害物をDangerMapに反映
	if (sand != nullptr)
	{
		TerrainData* terrain = sand->GetTerrain();
		if (terrain != nullptr)
		{
			// 全StagePropを取得して反映
			auto props = GetGameObjects<StageProp>();
			for (auto* prop : props)
			{
				BoxCollider* col = prop->GetComponent<BoxCollider>();
				if (col != nullptr)
				{
					// BoxColliderはAABB（回転しない軸平行境界箱）なので、
					// halfSize/offsetは常にワールドXYZ軸に平行な値として保存されている。
					// GetHalfSize()は既にscale済み、GetCenterOffset()も既にscale済み。
					XMFLOAT3 center = prop->GetPosition();
					XMFLOAT3 offset = col->GetCenterOffset();
					XMFLOAT3 half   = col->GetHalfSize();

					XMFLOAT3 minPos = { center.x + offset.x - half.x, center.y + offset.y - half.y, center.z + offset.z - half.z };
					XMFLOAT3 maxPos = { center.x + offset.x + half.x, center.y + offset.y + half.y, center.z + offset.z + half.z };

					terrain->AddDangerInAABB(minPos, maxPos, DANGER_COST_OBSTACLE);
				}
			}
		}
	}
}

void SceneInGame::Update()
{
	Scene::Update();
	AdvanceGroundDust(Manager::GetDeltaTime());
}

void SceneInGame::AdvanceGroundDust(float elapsed)
{
	auto* sand = GetGameObject<SandField>();
	if (!sand) return;
#ifdef SAND_SURFACE_RENDERING
	// 既存のUI・プリセットによる形成済み風紋の方向を、共通風の基準とする。
	environment_.baseWindDirection = sand->GetBaseWindDirection();
#endif
	CollectDustObstacles();
	dustMotion_.Update(elapsed,environment_.baseWindDirection,environment_.groundDust,DustBounds(*sand),
		[sand](float x, float z) { return DustHeight(*sand,x,z); },dustObstacles_);
}

void SceneInGame::CollectDustObstacles()
{
	dustObstacles_.clear();
	if (!environment_.groundDust.dust.enabled) return;
	for (auto* object : gameObjectList_[static_cast<int>(eLayer::DEFAULT)])
	{
		auto* prop = dynamic_cast<StageProp*>(object);
		if (!prop || !prop->GetActive() || prop->IsDestroy()) continue;
		auto* collider = prop->GetComponent<BoxCollider>();
		if (!collider || !collider->IsEnabled()) continue;
		const auto p = prop->GetPosition(), offset = collider->GetCenterOffset(), half = collider->GetHalfSize();
		const XMFLOAT3 center{p.x+offset.x,p.y+offset.y,p.z+offset.z};
		dustObstacles_.push_back({{center.x-half.x,center.y-half.y,center.z-half.z},
			{center.x+half.x,center.y+half.y,center.z+half.z}});
	}
}

#ifdef SAND_MATERIAL_COMPARISON
GroundDustSpawnResult SceneInGame::ForceGroundDust()
{
	auto* sand = GetGameObject<SandField>();
	auto* camera = GetGameObject<Camera>();
	if (!sand || !camera) return lastForcedDust_ = GroundDustSpawnResult::NoGroundInView;
	CollectDustObstacles();
	return lastForcedDust_ = dustMotion_.ForceSpawnInView(camera->GetViewMatrix(),camera->GetProjMatrix(),
		environment_.baseWindDirection,environment_.groundDust,DustBounds(*sand),
		[sand](float x, float z) { return DustHeight(*sand,x,z); },dustObstacles_);
}
#endif

void SceneInGame::Draw()
{
	auto* camera = GetGameObject<Camera>();
	if (camera) DrawShadowPass(camera->GetViewMatrix(), camera->GetProjMatrix());
	fogActive_ = camera && environment_.distanceFog.enabled &&
		Renderer::PrepareDistanceFog(camera->GetViewMatrix(), camera->GetProjMatrix(), environment_.distanceFog);
	const bool canDrawDust = environment_.groundDust.dust.enabled && camera && Renderer::GetSceneDepth().Writable();
	dustActive_ = canDrawDust && dustPass_.Prepare(Renderer::GetDevice());
#ifdef SAND_MATERIAL_COMPARISON
	const char* dustStatus = canDrawDust ? dustPass_.SetupStatus() :
		!environment_.groundDust.dust.enabled ? "Ground dust disabled" :
		!camera ? "No gameplay camera" : "No camera depth buffer";
	dustPass_.ResetDrawCounts(dustStatus);
#endif
	auto* sky = camera && environment_.sun.enabled && environment_.sun.effects.flareStrength > 0.f ?
		GetGameObject<SkyBox>() : nullptr;
	auto* flareSky = sky && sky->GetActive() && !sky->IsDestroy() && sky->PrepareSunFlare(Renderer::GetSceneDepth(),
		fogActive_ ? &environment_.distanceFog : nullptr) ? sky : nullptr;
	// 太陽が画面の端を横切っても、不透明・半透明・UIの描画順を切り替えない。
	if (fogActive_ || dustActive_ || (sky && Renderer::GetSceneDepth().ShaderView()))
		DrawWithEnvironment(*camera,flareSky);
	else Scene::Draw();
}

void SceneInGame::DrawWithEnvironment(Camera& camera, SkyBox* flareSky)
{
	const auto visible = [](GameObject* object) { return object->GetActive() && !object->IsDestroy(); };
	const auto hud = [](GameObject* object) { return dynamic_cast<EnemyCountUI*>(object) != nullptr; };
	camera.Draw();

	// 空の深度は1のままにして、ドーム半径をフォグ距離として扱わない。
	for (auto* object : gameObjectList_[static_cast<int>(eLayer::DEFAULT)])
	{
		if (!visible(object) || !dynamic_cast<SkyBox*>(object)) continue;
		Renderer::SetDepthEnable(false);
		object->Draw();
		Renderer::SetDepthEnable(true);
	}

	transparentDraws_.clear();
	ParticleEmitter::CollectTransparentDraws(&transparentDraws_);
	for (int layer = static_cast<int>(eLayer::DEFAULT); layer <= static_cast<int>(eLayer::BULLET); ++layer)
	{
		for (auto* object : gameObjectList_[layer])
		{
			if (!visible(object) || object == &camera || hud(object) || dynamic_cast<SkyBox*>(object)) continue;
			if (layer == static_cast<int>(eLayer::BULLET) || dynamic_cast<Bomb*>(object))
				transparentDraws_.emplace_back(object);
			else
				object->Draw();
		}
	}
	ParticleEmitter::CollectTransparentDraws(nullptr);

	if (fogActive_) Renderer::CompositeDistanceFog();
	// 爆弾ビルボードが深度を書き込む前に、砂煙は不透明面だけを参照する。
	if (dustActive_)
	{
		camera.Draw();
		XMFLOAT3 sandColor{.68f,.49f,.31f};
#ifdef SAND_SURFACE_RENDERING
		if (auto* sand = GetGameObject<SandField>()) sandColor = sand->GetSandMaterialSettings().color;
#endif
		dustPass_.Draw(Renderer::GetDeviceContext(),Renderer::GetSceneDepth(),camera.GetViewMatrix(),camera.GetProjMatrix(),
			dustMotion_,environment_.groundDust,environment_.baseWindDirection,
			fogActive_ ? &environment_.distanceFog : nullptr,
#ifdef SAND_MATERIAL_COMPARISON
			dustDebug_,
#endif
			sandColor);
	}
	for (const auto& item : transparentDraws_)
		std::visit([](auto* drawable) { drawable->Draw(); }, item);
	if (fogActive_) Renderer::EndFoggedTransparency();
	// フレアはカメラの光学効果として半透明の後、HUDの前に合成する。
	if (flareSky) flareSky->DrawSunFlare(Renderer::GetSceneDepth());

	// DEFAULTに登録されている画面固定HUDも、UIの元の相対順で描く。
	for (auto* object : gameObjectList_[static_cast<int>(eLayer::DEFAULT)])
		if (visible(object) && hud(object)) object->Draw();
	for (int layer = static_cast<int>(eLayer::BILLBOARD); layer <= static_cast<int>(eLayer::UI); ++layer)
		for (auto* object : gameObjectList_[layer])
			if (visible(object)) object->Draw();
}
