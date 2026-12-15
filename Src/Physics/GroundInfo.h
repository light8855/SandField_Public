#pragma once

#include "../main.h"

// 地面（サーフェス）の物性パラメータ
// traction: 入力が地面に伝わる強さ（0=ツルツル、1=通常）
// friction: 速度減衰の強さ（大きいほど止まりやすい）
// slopeGravityScale: 坂方向重力の強さ（下り加速/上り減速の強調）
// maxSpeedScale: 最高速度の倍率
struct SurfaceParams
{
	float traction = 1.0f;
	float friction = 6.0f;
	float slopeGravityScale = 1.0f;
	float maxSpeedScale = 1.0f;
};

// 指定位置の地面情報（ワールド→地面サンプルの結果）
struct GroundInfo
{
	bool valid = false;
	float height = 0.0f;
	XMFLOAT3 normal = XMFLOAT3(0.0f, 1.0f, 0.0f);

	// 傾きの指標（normal.y = cos(theta)）
	float slopeCos = 1.0f;

	SurfaceParams surface{};
};


