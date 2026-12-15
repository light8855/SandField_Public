#pragma once
#include "Scene.h"
#include <chrono>
#include <string>

class Manager
{
private:
	static class Scene* s_scene;
	static class Scene* s_nextScene;
	static bool s_isChangeScene;
	static class Transition* s_transition;
	static std::chrono::high_resolution_clock::time_point s_prevTime;
	static float s_deltaTime;
	static float s_timeScale;
	static void SoundsLoad();
	static void ApplySceneInputState();
	static void HandleGlobalInput();

public:
	static bool Init(std::wstring& error);
	static void Uninit();
	static void Update();
	static void Draw();

	/// <summary>
	/// 50フレームのフェードイン演出を開始する
	/// </summary>
	static void FadeIn(std::function<void()> onFadeComplete);

	/// <summary>
	/// 内部で固定した50フレームの既定演出でフェードアウトする
	/// </summary>
	static void FadeOut(std::function<void()> onFadeComplete);

	/// <summary>
	/// 次フレーム先頭でのScene切替を予約する
	/// </summary>
	/// <param name="newScene">Managerへ所有権を移す未初期化Scene</param>
	static void ChangeScene(Scene* newScene);

	/// <summary>
	/// 通常のウィンドウ終了経路へ終了要求を送る。
	/// </summary>
	static void RequestExit();

	static Scene* GetScene() { return s_scene; }
	static float GetDeltaTime() { return s_deltaTime; }
	static void SetTimeScale(float scale) { s_timeScale = scale; }
	static float GetTimeScale() { return s_timeScale; }
};
