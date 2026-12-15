#include "FPSDisplay.h"

#ifdef SAND_BENCHMARK_SUBDIVISION
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../Rendering/SandField.h"
#include <algorithm>
#endif

FPSDisplay::FPSDisplay()
{
	hWnd_ = GetWindow();
	wchar_t buf[256]{};
	GetWindowTextW(hWnd_, buf, 256);
	baseTitle_ = buf;
#ifdef SAND_BENCHMARK_SUBDIVISION
	static_assert(SAND_BENCHMARK_SUBDIVISION == 1 || SAND_BENCHMARK_SUBDIVISION == 2 ||
		SAND_BENCHMARK_SUBDIVISION == 4 || SAND_BENCHMARK_SUBDIVISION == 8);
	baseTitle_ += SAND_BENCHMARK_SUBDIVISION == 1 ? L" | Triangle x" : L" | Monotone Bicubic x";
	baseTitle_ += std::to_wstring(SAND_BENCHMARK_SUBDIVISION);
	baseTitle_ += L" | ";
	baseTitle_ += GetSandMaterialBenchmarkLabel();
	SetWindowTextW(hWnd_, baseTitle_.c_str());
#endif
	prevFrame_ = Clock::now();
	prevLabel_ = baseTitle_; // 初期表示用
}

void FPSDisplay::Update()
{
	using namespace std::chrono;
	auto now = Clock::now();
	duration<double> dt = now - prevFrame_;
	prevFrame_ = now;

	// 移動平均用の蓄積
	accumSec_ += dt.count();
	accumFrames_ += 1;
#ifdef SAND_BENCHMARK_SUBDIVISION
	maxFrameSec_ = std::max(maxFrameSec_, dt.count());
#endif

	// 表示は約2秒ごとに更新
	if (accumSec_ >= 2.0f) {
		double avgFrameSec = accumSec_ / (double)accumFrames_;
		double fps = (avgFrameSec > 0.0) ? (1.0 / avgFrameSec) : 0.0;
		wchar_t rhs[192];
#ifdef SAND_BENCHMARK_SUBDIVISION
		auto* scene = Manager::GetScene();
		const auto* sand = scene ? scene->GetGameObject<SandField>() : nullptr;
		const double meshMs = sand ? sand->GetMeshUpdateMs() : -1.0;
		wchar_t meshLabel[48] = L"--";
		if (meshMs >= 0.0) swprintf_s(meshLabel, L"%.3f ms", meshMs);
		const double currentFps = dt.count() > 0.0 ? 1.0 / dt.count() : 0.0;
		swprintf_s(rhs, L"FPS %.1f (%.2f ms) | 2s avg %.1f FPS / max %.2f ms | Mesh CPU %ls",
			currentFps, dt.count() * 1000.0, fps, maxFrameSec_ * 1000.0, meshLabel);
		maxFrameSec_ = 0.0;
#else
		swprintf_s(rhs, L"FPS: %.0f (%.1f ms)", fps, avgFrameSec * 1000.0);
#endif

		std::wstring label = baseTitle_ + L"  |  " + rhs;

		// 文字列が変わらないなら SetWindowTextW しない
		if (label != prevLabel_) {
			SetWindowTextW(hWnd_, label.c_str());
			prevLabel_ = std::move(label);
		}

		accumSec_ = 0.0;
		accumFrames_ = 0;
	}
}
