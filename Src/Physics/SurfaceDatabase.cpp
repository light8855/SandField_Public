#include "SurfaceDatabase.h"

SurfaceParams SurfaceDatabase::GetParams(SurfaceType type)
{
	SurfaceParams p{};

	switch (type)
	{
	case SurfaceType::Sand:
		p.traction = 0.85f;
		p.friction = 7.5f;
		p.slopeGravityScale = 0.75f;
		p.maxSpeedScale = 1.0f;
		return p;

	case SurfaceType::Ice:
		p.traction = 0.25f;          // 入力が効きにくい
		p.friction = 1.0f;           // 止まりにくい
		p.slopeGravityScale = 1.25f; // 坂の影響が出やすい
		p.maxSpeedScale = 1.05f;
		return p;

	case SurfaceType::Water:
		p.traction = 0.6f;
		p.friction = 4.0f;
		p.slopeGravityScale = 0.5f;
		p.maxSpeedScale = 0.8f;
		return p;

	case SurfaceType::Mud:
		p.traction = 0.6f;
		p.friction = 10.0f;
		p.slopeGravityScale = 0.6f;
		p.maxSpeedScale = 0.75f;
		return p;

	default:
		return p;
	}
}


