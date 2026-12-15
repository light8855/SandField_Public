#pragma once

#include <string>          // std::wstring
#include <chrono>
#include "../main.h"

class FPSDisplay
{
public:
	FPSDisplay();
	
	void Update();

private:
	using Clock = std::chrono::steady_clock;

	std::wstring baseTitle_, prevLabel_;

	HWND hWnd_ = nullptr;
	Clock::time_point prevFrame_{};
	double accumSec_ = 0.0;
	int    accumFrames_ = 0;
#ifdef SAND_BENCHMARK_SUBDIVISION
	double maxFrameSec_ = 0.0;
#endif
};
