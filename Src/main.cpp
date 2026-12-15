

#include "main.h"
#include "Core/Manager.h"
#include <thread>
#ifdef _DEBUG
#include "../IMGUI/imgui_impl_win32.h"
#endif
#include "Input/Input.h"
#include "Rendering/CompiledShaderPath.h"
#include "Utils/SandScenePresets.h"
#ifdef SAND_BENCHMARK_SUBDIVISION
#include "Rendering/SandMaterial.h"
#endif


const wchar_t* CLASS_NAME = L"AppClass";
const wchar_t* WINDOW_NAME = L"DX11ゲーム";


LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);


HWND g_window;

HWND GetWindow()
{
	return g_window;
}


int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
#ifdef SAND_BENCHMARK_SUBDIVISION
	if (!ConfigureSandMaterialBenchmark(lpCmdLine))
	{
		MessageBoxW(nullptr, L"Use --sand-material=legacy, solid, triplanar, procedural, detail-normal, stable-granular, soft-specular, glitter, glitter-soft, generated-fine, generated-coarse, generated-mixed, or generated-normal-a/b/c/d.",
			L"SandField benchmark", MB_OK | MB_ICONERROR);
		return 1;
	}
#endif


#ifdef _WIN64
	const auto& executableDir = StartupPaths::ExecutableDirectory();
	std::error_code pathError;
	const auto workingDir = std::filesystem::current_path(pathError);
	const auto assetDir = StartupPaths::AssetDirectory(executableDir, workingDir);
	const auto shaderDir = StartupPaths::ShaderOutputDirectory(executableDir);
	const auto missing = StartupPaths::MissingStartupFile(assetDir, shaderDir);
	if (executableDir.empty() || !missing.empty())
	{
		const std::wstring message = executableDir.empty() ? L"実行ファイルの場所を取得できません。" :
			L"起動に必要なファイルがありません。\n" + missing.wstring();
		MessageBoxW(nullptr, message.c_str(), L"SandField 起動エラー", MB_OK | MB_ICONERROR);
		return 1;
	}
	// 既存のモデル・テクスチャ・設定はプロジェクト／配布ルートを基準に読む。
	std::filesystem::current_path(assetDir, pathError);
	if (pathError)
	{
		const auto message = L"アセットの作業ディレクトリを設定できません。\n" + assetDir.wstring();
		MessageBoxW(nullptr, message.c_str(), L"SandField 起動エラー", MB_OK | MB_ICONERROR);
		return 1;
	}
#ifdef SAND_FORMAL_RENDERING
	SandScenePresets::Snapshot startup;
	std::string presetError;
	if (!SandScenePresets::ReadFormalStartup(startup, presetError))
	{
		OutputDebugStringA(presetError.c_str());
		MessageBoxW(nullptr, L"Asset/Config/FormalStartup.json を読み込めません。", L"SandField 起動エラー", MB_OK | MB_ICONERROR);
		return 1;
	}
#endif
#endif

	WNDCLASSEXW wcex{};
	{
		wcex.cbSize = sizeof(WNDCLASSEXW);
		wcex.style = 0;
		wcex.lpfnWndProc = WndProc;
		wcex.cbClsExtra = 0;
		wcex.cbWndExtra = 0;
		wcex.hInstance = hInstance;
		wcex.hIcon = nullptr;
		wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
		wcex.hbrBackground = nullptr;
		wcex.lpszMenuName = nullptr;
		wcex.lpszClassName = CLASS_NAME;
		wcex.hIconSm = nullptr;

		RegisterClassExW(&wcex);


		RECT rc = { 0, 0, (LONG)SCREEN_WIDTH, (LONG)SCREEN_HEIGHT };
		AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

		g_window = CreateWindowExW(0, CLASS_NAME, WINDOW_NAME, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
			rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hInstance, nullptr);
	}

	if (!g_window)
		return 1;

	const HRESULT comResult = CoInitializeEx(nullptr, COINITBASE_MULTITHREADED);
	std::wstring startupError;
	if (FAILED(comResult) || !Manager::Init(startupError))
	{
		MessageBoxW(g_window, startupError.empty() ? L"COM の初期化に失敗しました。" : startupError.c_str(),
			L"SandField 起動エラー", MB_OK | MB_ICONERROR);
		DestroyWindow(g_window);
		UnregisterClassW(CLASS_NAME, wcex.hInstance);
		if (SUCCEEDED(comResult)) CoUninitialize();
		return 1;
	}



	ShowWindow(g_window, nCmdShow);
	UpdateWindow(g_window);




	DWORD dwExecLastTime;
	DWORD dwCurrentTime;
	timeBeginPeriod(1);
	dwExecLastTime = timeGetTime();
	dwCurrentTime = 0;



	MSG msg;
	while(1)
	{
		if(PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			if(msg.message == WM_QUIT)
			{
				break;
			}
			else
			{
				TranslateMessage(&msg);
				DispatchMessageW(&msg);
			}
		}
		else
		{
			dwCurrentTime = timeGetTime();

			if((dwCurrentTime - dwExecLastTime) >= (1000 / 60))
			{
				dwExecLastTime = dwCurrentTime;

				Manager::Update();
				Manager::Draw();
			}
		}
	}

	timeEndPeriod(1);

	UnregisterClassW(CLASS_NAME, wcex.hInstance);

	Manager::Uninit();

	CoUninitialize();

	return (int)msg.wParam;
}

#ifdef _DEBUG
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	// ImGuiの処理結果に関係なく、ウィンドウの状態変更を入力側へ通知する。
	switch (uMsg)
	{
	case WM_ACTIVATEAPP:
		if (!wParam)
		{
			Input::OnFocusLost();
		}
		break;
	case WM_KILLFOCUS:
	case WM_ENTERSIZEMOVE:
	case WM_ENTERMENULOOP:
		Input::OnFocusLost();
		break;
	case WM_SIZE:
		if (wParam == SIZE_MINIMIZED)
		{
			Input::OnFocusLost();
		}
		else
		{
			Input::OnWindowBoundsChanged();
		}
		break;
	case WM_MOVE:
		Input::OnWindowBoundsChanged();
		break;
	case WM_DESTROY:
		Input::OnFocusLost();
		PostQuitMessage(0);
		break;
	default:
		break;
	}
#ifdef _DEBUG
	if (ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam))
	{
		return true;
	}
#endif

	switch(uMsg)
	{
	case WM_MOUSEWHEEL:
		{
			int delta = GET_WHEEL_DELTA_WPARAM(wParam);
			Input::AddMouseWheelDelta(delta);
		}
		break;

	default:
		break;
	}

	return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

