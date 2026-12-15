#pragma once

#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>

#define NOMINMAX
#include <windows.h>
#include <assert.h>
#include <functional>

#include <d3d11.h>
#pragma comment (lib, "d3d11.lib")


#include <DirectXMath.h>
using namespace DirectX;


#include "../DirectXTex/DirectXTex.h"

#if defined(_DEBUG)
#  pragma comment(lib, "DirectXTex_Debug.lib")
#else
#  pragma comment(lib, "DirectXTex_Release.lib")
#endif

#pragma comment (lib, "winmm.lib")


#define SCREEN_WIDTH	(1280)
#define SCREEN_HEIGHT	(720)
#define PI (3.141592f)

#define SAFE_RELEASE(p) if(p){ (p)->Release(); (p)=nullptr; }

HWND GetWindow();

void Invoke(std::function<void()> Function, int Time);

