#pragma once

#include "GroundInfo.h"
#include "SurfaceType.h"

// 素材ID → 物性パラメータ
class SurfaceDatabase
{
public:
	static SurfaceParams GetParams(SurfaceType type);
};


