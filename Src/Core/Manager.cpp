#include "../main.h"
#include "Manager.h"
#include "../Rendering/Renderer.h"
#include "../GameObjects/Camera.h"
#include "../Scenes/SceneInGame.h"
#include "../Input/Input.h"
#include <time.h>
#include "../Scenes/SceneTitle.h"
#include "../Audio/Audio.h"
#include "../Audio/SoundManager.h"
#ifdef _DEBUG
#include "../Utils/DebugSystem.h"
#include "../Utils/FootprintRecording.h"
#include "../Rendering/SandField.h"
#include "../GameObjects/Player.h"
#include <typeinfo>
#endif
#if defined(_DEBUG) || defined(SAND_BENCHMARK_SUBDIVISION)
#include "../Utils/FPSDisplay.h"
#endif
#include "../Utils/Transition.h"
#include "../Physics/Physics.h"
#include "../Rendering/ModelResourceManager.h"
#include "../Utils/AssetArchive.h"

#if defined(_DEBUG) || defined(SAND_BENCHMARK_SUBDIVISION)
static FPSDisplay* g_fpsDisplay = nullptr;
#endif

Scene* Manager::s_scene = nullptr;
Scene* Manager::s_nextScene = nullptr;
bool Manager::s_isChangeScene = false;
Transition* Manager::s_transition = nullptr;
std::chrono::high_resolution_clock::time_point Manager::s_prevTime;
float Manager::s_deltaTime = 0.016f; // デフォルト値（60FPS）
float Manager::s_timeScale = 1.0f; // タイムスケール

bool Manager::Init(std::wstring& error)
{
	if (!AssetArchive::Instance().Initialize("GameAssets.pak"))
	{
		error = L"GameAssets.pak を読み込めません。";
		return false;
	}
	if (!Renderer::Init())
	{
		error = L"Direct3D 11 のデバイスまたは描画先を作成できません。";
		Renderer::Uninit();
		return false;
	}
	if (!Renderer::ValidateStartupShaders(error))
	{
		Renderer::Uninit();
		return false;
	}
	Input::Init();

	s_transition = new Transition();
	s_transition->Init();
	if (Audio::InitMaster()) SoundsLoad();

	s_prevTime = std::chrono::high_resolution_clock::now();

	s_scene = new SceneTitle();
	s_scene->Init();
	ApplySceneInputState();

#if defined(_DEBUG) || defined(SAND_BENCHMARK_SUBDIVISION)
	g_fpsDisplay = new FPSDisplay();
#endif
#ifdef _DEBUG
	DebugSystem::GetInstance()->Init();
#endif
	return true;
}

void Manager::Uninit()
{
#ifdef _DEBUG
	DebugSystem::GetInstance()->Uninit();
#endif

	if (s_nextScene != nullptr && s_nextScene != s_scene)
	{
		delete s_nextScene;
	}
	s_nextScene = nullptr;
	s_isChangeScene = false;

	if (s_scene != nullptr)
	{
		s_scene->Uninit();
		delete s_scene;
		s_scene = nullptr;
	}

	if (s_transition != nullptr)
	{
		s_transition->Uninit();
		delete s_transition;
		s_transition = nullptr;
	}

	ModelResourceManager::UnloadAll();

#if defined(_DEBUG) || defined(SAND_BENCHMARK_SUBDIVISION)
	delete g_fpsDisplay;
	g_fpsDisplay = nullptr;
#endif

	SoundManager::Instance().Uninit();
	Audio::UninitMaster();
	Input::Uninit();

	Renderer::Uninit();
}

void Manager::Update()
{
	auto currentTime = std::chrono::high_resolution_clock::now();
	auto duration = std::chrono::duration_cast<std::chrono::microseconds>(currentTime - s_prevTime);
	s_deltaTime = (duration.count() / 1000000.0f) * s_timeScale; // 秒に変換し、タイムスケールを適用
	s_prevTime = currentTime;

	// デバッグ停止などの長いフレームで物理が暴走しないよう、通常フレーム相当へ戻す。
	if (s_deltaTime > 0.1f)
	{
		s_deltaTime = 0.016f; // 60FPS相当
	}

#ifdef _DEBUG
	g_fpsDisplay->Update();
#endif

	if (s_isChangeScene)
	{
		if (s_nextScene != nullptr && s_nextScene != s_scene)
		{
			s_scene->Uninit();
			delete s_scene;
			s_scene = s_nextScene;
			s_nextScene = nullptr;
			s_scene->Init();
			ApplySceneInputState();
		}
		else
		{
			s_nextScene = nullptr;
		}
		s_isChangeScene = false;
	}
	Input::Update();
	HandleGlobalInput();

#ifdef _DEBUG
	static uint64_t gameFrame = 0;
	++gameFrame;
	if (auto& recorder = FootprintRecording::Get(); recorder.Recording())
	{
		auto* player = s_scene->GetGameObject<Player>();
		const char* state = !player ? "absent" : player->IsDestroy() ? "destroy_pending" :
			player->GetActive() ? "active" : "inactive";
		recorder.BeginFrame(gameFrame, s_deltaTime, typeid(*s_scene).name(), s_scene->GetGameObject<SandField>(), state);
	}
#endif
	s_scene->Update();
	// 遷移完了コールバックはScene更新後に発火し、Sceneの交換は次フレーム先頭で行う。
	s_transition->Update();

#ifdef _DEBUG
	DebugSystem::GetInstance()->Update();
#endif
}

void Manager::Draw()
{
	Renderer::Begin();

	s_scene->Draw();
	s_transition->Draw();

#ifdef _DEBUG
	FootprintRecording::Get().EndFrame();
	DebugSystem::GetInstance()->Draw();
#endif
	Renderer::End();

#ifdef SAND_BENCHMARK_SUBDIVISION
	g_fpsDisplay->Update();
#endif
}

void Manager::FadeIn(std::function<void()> onFadeComplete)
{
	s_transition->FadeIn(50, onFadeComplete);
}

void Manager::FadeOut(std::function<void()> onFadeComplete)
{
	s_transition->FadeOut(50, onFadeComplete);
}

void Manager::ChangeScene(Scene* newScene)
{
	if (newScene == nullptr || newScene == s_scene)
	{
		return;
	}

	if (s_nextScene != nullptr && s_nextScene != s_scene && s_nextScene != newScene)
	{
		delete s_nextScene;
	}

	s_isChangeScene = true;
	s_nextScene = newScene;
}

void Manager::RequestExit()
{
	// WM_CLOSEはWndProcの既定処理でウィンドウを破棄し、WM_DESTROYからWM_QUITへ進む。
	// メインループ終了後のManager::Uninit()を通すため、プロセスは直接終了しない。
	PostMessage(GetWindow(), WM_CLOSE, 0, 0);
}

void Manager::SoundsLoad()
{
	SoundManager::Instance().Load("BGM", "Asset\\Audio\\kumori-noti-ame_1.wav");
	SoundManager::Instance().Load("EnemyDespawn", "Asset\\Audio\\Burst.wav");
	SoundManager::Instance().Load("Jump", "Asset\\Audio\\jump.wav");
	SoundManager::Instance().Load("Capture", "Asset\\Audio\\Capture.wav");
	SoundManager::Instance().Load("Bomb", "Asset\\Audio\\bomb.wav");
	SoundManager::Instance().Load("Throw", "Asset\\Audio\\Throw.wav");
	SoundManager::Instance().Load("Sand", "Asset\\Audio\\Sand.wav");
}

void Manager::ApplySceneInputState()
{
	Input::SetMouseCapture(s_scene != nullptr && s_scene->ShouldCaptureMouseOnEnter());
}

void Manager::HandleGlobalInput()
{
	// マウスキャプチャはCameraの有無に関係なく、ゲーム全体の入力として切り替える。
	if (Input::GetKeyTrigger(VK_TAB))
	{
		Input::SetMouseCapture(!Input::IsMouseCaptureRequested());
	}

	// Escの意味はSceneへ委譲する。WndProcはOSのウィンドウ寿命だけを扱う。
	if (Input::GetKeyTrigger(VK_ESCAPE) && s_scene != nullptr)
	{
		s_scene->OnEscapePressed();
	}
}
