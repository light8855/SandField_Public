#pragma once
#include "InstanceVertexBuffer.h"
#include "DistanceFog.h"
#include "SandBuild.h"
#include <array>
#include <cstdint>
#include <functional>
#include <random>
#include <span>
#include <string_view>

struct WindSettings
{
	float speed = 2.2f;       // ワールド単位/秒
	float variation = .20f;  // 緩やかな風速変化の基準風速に対する割合
	float gust = 1.4f;       // 突風の追加速度

	bool operator==(const WindSettings&) const = default;
};

XMFLOAT2 EvaluateWind(XMFLOAT2 baseDirection, const WindSettings& wind, double seconds);

struct GroundDustSettings
{
	bool enabled = false;
	float spawnRate = 2.4f;
	float length = 3.7f;
	float height = .60f;
	float opacity = .23f;
	float lifetime = 7.f;
	float clearance = .40f;
	float follow = 6.f;
	float lift = .55f;
	float gravity = 2.4f;
	bool operator==(const GroundDustSettings&) const = default;
};

enum class GroundDustAppearanceMode { Baseline, Streamer, FlowingStreamer };
enum class GroundDustLook { Baseline, Streamer, Flowing, Adjusted, Irregular, Fragmented, Layered, Natural };
enum class GroundDustPresentation { Current, Subtle, Natural, StrongWind };
enum class GroundDustFinish { Subtle, Natural, Readable, LightAndShade, StrongWind };

struct GroundDustAppearance
{
	GroundDustAppearanceMode mode = GroundDustAppearanceMode::Baseline;
	float elongation = 1.55f;
	float meander = .52f;
	float flowSpeed = .8f;
	float noiseScale = 1.f;
	float lengthScale = 1.f, heightScale = 1.f, opacityScale = 1.f;
	float widthVariation{}, densityVariation{}, fragmentation{}, edgeVariation{}, individuality{};
	float coreDensity = 1.f, hazeSpread = 1.4f, hazeOpacity{}, hazeSoftness = .50f;

	bool operator==(const GroundDustAppearance&) const = default;
};

GroundDustAppearance MakeGroundDustAppearance(GroundDustLook look);

enum class GroundDustAirMode { Off, Approximate, Sampled, Dissolve };
enum class GroundDustAirPreset { Off, Approximate, Soft, Natural, Strong, Spread, Fade, Scatter, QuickScatter };
enum class GroundDustColorMode { Legacy, Sand, LightSand, Dust, Custom };
enum class GroundDustLightMode { Legacy, AmbientBalanced, SoftShadow, SimpleScattering };
enum class GroundDustPresence { Subtle, Natural, Strong };

struct GroundDustAirborne
{
	GroundDustAirMode mode = GroundDustAirMode::Off;
	float bend = .50f, response = 6.f, spread = 0.f;
	float dissolveGap = .35f, dissolveDelay = .20f, dissolveSeconds = .72f;
	bool operator==(const GroundDustAirborne&) const = default;
};

struct GroundDustColor
{
	GroundDustColorMode mode = GroundDustColorMode::Legacy;
	float materialMix = .85f, lift = 0.f;
	XMFLOAT3 custom{.88f,.73f,.53f};
	bool operator==(const GroundDustColor& other) const
	{
		return mode == other.mode && materialMix == other.materialMix && lift == other.lift &&
			custom.x == other.custom.x && custom.y == other.custom.y && custom.z == other.custom.z;
	}
};

struct GroundDustLighting
{
	GroundDustLightMode mode = GroundDustLightMode::Legacy;
	float strength = .4f;
	bool operator==(const GroundDustLighting&) const = default;
};

GroundDustAirborne MakeGroundDustAirborne(GroundDustAirPreset preset);
GroundDustColor MakeGroundDustColor(GroundDustColorMode mode);
bool ParseGroundDustHex(std::string_view text, XMFLOAT3& color);
GroundDustLighting MakeGroundDustLighting(GroundDustLightMode mode);

enum class GroundDustFollow { Legacy, Direct, Smooth, WindPriority };
enum class GroundDustSpeed { Legacy, Constant, SmoothWind, IndividualVariation };
enum class GroundDustSlopeLimit { Off, LocalGrade, LookAhead, ClimbCapacity };
enum class GroundDustTerrainSamples { Center, CenterFront, FrontCenterRear };
enum class GroundDustRidge { LegacyLift, ReducedLift, NoLift };
enum class GroundDustDispersal { Fade, SpreadFade, UpwardScatter, ProgressiveFade, ProgressiveScatter };
enum class GroundDustStop { None, Bounds, Obstacle, SteepSlope, GroundOverlap, ExcessSeparation };
enum class GroundDustMovePreset { Legacy, DirectFollow, SmoothFollow, WindPriority, SlopeDissipation, Combined };

struct GroundDustMovement
{
	GroundDustFollow follow = GroundDustFollow::Legacy;
	GroundDustSpeed speed = GroundDustSpeed::Legacy;
	GroundDustSlopeLimit slopeLimit = GroundDustSlopeLimit::Off;
	GroundDustTerrainSamples samples = GroundDustTerrainSamples::Center;
	GroundDustRidge ridge = GroundDustRidge::LegacyLift;
	GroundDustDispersal dispersal = GroundDustDispersal::Fade;
	float strength = 4.f;
	float maxRise = 1.65f;
	float maxDescent = .65f;
	float response = 5.f;
	float probeDistance = 1.20f;
	float maxSeparation = 2.1f;
	float slopeDegrees = 30.f;
	float slopeMinRise = .15f;
	float slopeHold = .12f;
	float fadeSeconds = .4f;
	float sweepRate = 1.f, scatterRange = .70f, scatterDensity = .25f, scatterLift = .12f;
	bool tipFade = false;

	bool operator==(const GroundDustMovement&) const = default;
};

GroundDustMovement MakeGroundDustMovement(GroundDustMovePreset preset);
void SetGroundDustDispersal(GroundDustMovement& motion, GroundDustDispersal effect);
void SetGroundDustMovePreset(GroundDustMovement& motion, GroundDustMovePreset preset);
void SetGroundDustPresence(GroundDustSettings& dust, GroundDustPresence preset);

struct GroundDustEnvironment
{
	WindSettings wind;
	GroundDustSettings dust;
	GroundDustAppearance appearance;
	GroundDustMovement movement;
	GroundDustAirborne airborne;
	GroundDustColor color;
	GroundDustLighting lighting;
	bool operator==(const GroundDustEnvironment&) const = default;
};

void ApplyGroundDustPresentation(GroundDustEnvironment& environment, GroundDustPresentation preset);
void ApplyGroundDustFinish(GroundDustEnvironment& environment, GroundDustFinish preset);
void ApplyGroundDustLookPreset(GroundDustEnvironment& environment, GroundDustFinish preset);

struct GroundDustObstacle { XMFLOAT3 min, max; };

#ifdef SAND_MATERIAL_COMPARISON
enum class GroundDustSpawnResult { NotRequested, Spawned, Capacity, Obstacle, NoGroundInView, Disabled };
#endif

class GroundDustMotion
{
public:
	static constexpr size_t maxPuffs = 64;
	struct Puff
	{
		XMFLOAT3 position{}, velocity{};
		float age{}, lifetime{}, size{}, opacity{}, seed{}, drift{}, speed{};
		float wallFade = 1.f;
		float grade{}, slopeSeconds{}, separationSeconds{}, verticalStep{};
		float frontFade = 1.f;
		float stopFadeRate = 2.5f;
		XMFLOAT4 stopShape{}; // 進行曲線、拡散幅、密度、上向きの最大変位
		GroundDustStop stop = GroundDustStop::None;
		GroundDustDispersal stopEffect = GroundDustDispersal::Fade;
		bool airborne = false;
		bool blocked = false;
		struct Ribbon
		{
			GroundDustAirMode mode{};
			std::array<float,3> drop{}, timeOffGround{}, alpha{1.f,1.f,1.f}; // 後端、中央、先端
			std::array<float,3> dissolve{};
			float approximate{}, spread{};
		} ribbon;
	};
	using Height = std::function<float(float, float)>;
#ifdef SAND_MATERIAL_COMPARISON
	struct SpawnCounts
	{
		uint64_t attempts{}, spawned{}, capacity{}, bounds{}, obstacle{}, blockedCandidates{};
	};
#endif

	void Update(float elapsed, XMFLOAT2 direction, const GroundDustEnvironment& environment,
		XMFLOAT2 halfExtent, const Height& height, std::span<const GroundDustObstacle> obstacles);
#ifdef SAND_MATERIAL_COMPARISON
	GroundDustSpawnResult ForceSpawnInView(FXMMATRIX view, CXMMATRIX projection, XMFLOAT2 direction,
		const GroundDustEnvironment& environment, XMFLOAT2 halfExtent, const Height& height,
		std::span<const GroundDustObstacle> obstacles);
#endif
	double Time() const { return ticks_ / 60.0; }
	std::span<const Puff> Puffs() const { return {puffs_.data(), count_}; }
#ifdef SAND_MATERIAL_COMPARISON
	const SpawnCounts& Spawns() const { return spawns_; }
	void ResetSpawnCounts() { spawns_ = {}; }
#endif

private:
	void Step(XMFLOAT2 direction, const GroundDustEnvironment& environment,
		XMFLOAT2 halfExtent, const Height& height, std::span<const GroundDustObstacle> obstacles);

	std::array<Puff, maxPuffs> puffs_{};
	size_t count_ = 0;
	double accumulator_ = 0.0;
	uint64_t ticks_ = 0;
	float spawnCarry_ = 0.f;
	std::mt19937 random_{0x53414e44};
#ifdef SAND_MATERIAL_COMPARISON
	SpawnCounts spawns_;
#endif
};

#ifdef SAND_MATERIAL_COMPARISON
struct GroundDustDebugOptions
{
	bool disableSoft{}, disableLighting{}, disableDepthTest{}, forceOpaque{}, markers{}, showSoftFade{};
	bool showAirborneFade{};
};
#endif

class GroundDustPass
{
public:
#ifdef SAND_MATERIAL_COMPARISON
	struct DrawCounts
	{
		UINT inView{}, outsideView{}, distanceCulled{}, alphaCulled{}, submitted{};
		bool softActive{};
		const char* status = "Not drawn";
	};
#endif

	bool Prepare(ID3D11Device* device);
	void Draw(ID3D11DeviceContext* context, const SceneDepth& depth, FXMMATRIX view, CXMMATRIX projection,
		const GroundDustMotion& motion, const GroundDustEnvironment& environment, XMFLOAT2 baseWind,
		const DistanceFogSettings* fog,
#ifdef SAND_MATERIAL_COMPARISON
		const GroundDustDebugOptions& debug = {},
#endif
		XMFLOAT3 sandColor = { .68f, .49f, .31f });
#ifdef SAND_MATERIAL_COMPARISON
	void ResetDrawCounts(const char* status) { drawCounts_ = {}; drawCounts_.status = status; }
	const DrawCounts& LastDraw() const { return drawCounts_; }
	const char* SetupStatus() const { return setupStatus_; }
#endif

private:
	struct Instance
	{
		XMFLOAT4 positionLength;
		XMFLOAT4 shapeAge;
		XMFLOAT4 directionSeed;
		XMFLOAT4 dispersal;
		XMFLOAT4 ribbonDrop;
		XMFLOAT4 ribbonAlpha;
	};
	InstanceVertexBuffer<Instance> instances_;
	Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
	Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
	Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_;
#ifdef SAND_MATERIAL_COMPARISON
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> noDepthTest_;
#endif
	bool attempted_ = false;
	const char* setupStatus_ = "Not prepared";
#ifdef SAND_MATERIAL_COMPARISON
	DrawCounts drawCounts_;
#endif
};
