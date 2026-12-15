#pragma once
#include "../Rendering/DistanceFog.h"
#include "../Rendering/GroundDust.h"
#include "../Rendering/SkyBox.h"

struct StageEnvironment
{
	// ワールドXZで風の吹いていく方向。形成済みの風紋はこの基本風向を参照する。
	DirectX::XMFLOAT2 baseWindDirection{ 0.8660254f, 0.5f };
	DistanceFogSettings distanceFog;
	GroundDustEnvironment groundDust;
	SkySunSettings sun;
};
