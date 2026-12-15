#pragma once
#include "../Core/Scene.h"
#include "StageEnvironment.h"
#include "../Rendering/ParticleEmitter.h"

class Camera;

class SceneInGame : public Scene
{
	StageEnvironment environment_;
	ParticleEmitter::DrawQueue transparentDraws_;
	GroundDustMotion dustMotion_;
	GroundDustPass dustPass_;
	std::vector<GroundDustObstacle> dustObstacles_;
#ifdef SAND_MATERIAL_COMPARISON
	GroundDustDebugOptions dustDebug_;
	GroundDustSpawnResult lastForcedDust_ = GroundDustSpawnResult::NotRequested;
#endif
	bool fogActive_ = false;
	bool dustActive_ = false;

	void DrawWithEnvironment(Camera& camera, SkyBox* flareSky);
	void CollectDustObstacles();
public:
	void Init() override;
	void Update() override;
	void Draw() override;
#ifdef SAND_MATERIAL_COMPARISON
	DistanceFogSettings& DistanceFog() { return environment_.distanceFog; }
	bool IsDistanceFogActive() const { return fogActive_; }
	GroundDustEnvironment& GroundDust() { return environment_.groundDust; }
	SkySunSettings& Sun() { return environment_.sun; }
	const GroundDustMotion& DustMotion() const { return dustMotion_; }
	const GroundDustPass& DustDrawPass() const { return dustPass_; }
	size_t DustObstacleCount() const { return dustObstacles_.size(); }
	GroundDustDebugOptions& DustDebug() { return dustDebug_; }
	GroundDustSpawnResult ForceGroundDust();
	GroundDustSpawnResult LastForcedDust() const { return lastForcedDust_; }
	void ResetDustSpawnCounts() { dustMotion_.ResetSpawnCounts(); }
	bool IsGroundDustActive() const { return dustActive_; }
	XMFLOAT2 CurrentWind() const { return EvaluateWind(environment_.baseWindDirection, environment_.groundDust.wind, dustMotion_.Time()); }
#endif
	void AdvanceGroundDust(float elapsed);
	bool ShouldCaptureMouseOnEnter() const override { return true; }
};

