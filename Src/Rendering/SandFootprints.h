#pragma once

#include "SandBuild.h"

#ifdef SAND_FOOTPRINTS
#include "Renderer.h"
#include "SandDeformationMap.h"
#include <algorithm>
#include <array>
#include <span>
#include <cstdint>
#ifdef _DEBUG
#include <string>
#endif
#include <vector>
#include <wrl/client.h>

class AnimBlendController;
class GameObject;
class SandField;
class Scene;
class SkinmeshModel;

enum class FootprintKind { Player, Monkey };
enum class FootprintMethod { Points, SoleBox };
enum class FootprintShape { Baseline, Simple, Detailed };
enum class FootprintSliding { Baseline, Continuous };
enum class FootprintRendering { IndividualStamps, DeformationMap };
enum class PlayerDownhillPreset { Current, ContactImprint };
enum class FootprintShadePreset { Baseline, BaseColor, AmbientOcclusion, Combined };
enum class MonkeyFootprintPreset { Current, Spaced, PerContact, ReducedTrace, Recommended };
enum class SoleContact { Air, Heel, Toe, Partial, Full };
#ifdef _DEBUG
const char* SoleContactName(SoleContact contact);
#endif

enum class FootprintLook { Baseline, Soft, Natural, Strong };
enum class FootprintPhase { Uninitialized, Air, Contact, Held, Lifted };
enum class FootprintResult
{
	Initial, Contact, Landing, Restep, Held, Air, BodyGap, FootGap, Outside,
	Bone, Disabled, Obstacle, SameSpot, Sliding, Interval, Capacity, Slope,
	Followed, Recentered, Restored, Reused, Cleared, Edited, MapStamped, MapUnavailable
};

#ifdef _DEBUG
const char* FootprintResultName(FootprintResult result);
#endif

struct FootprintBody
{
	bool airborne;
	float groundOffset;
};

struct FootprintContact
{
	FootprintPhase phase = FootprintPhase::Uninitialized;
	FootprintResult lastResult = FootprintResult::Held;
	bool placed = false;
	bool sampled = false;
	bool flight = false;
	bool penetrationMiss = false;
	float lastAttempt = -100.f;
	float lastGap = 0.f;
	float highGap = 0.f;
	XMFLOAT2 anchor{};
	XMFLOAT2 relativeAnchor{};
	XMFLOAT2 bodyHeading{};
	XMFLOAT2 lastSample{};
	uint64_t markId = 0;
	size_t markIndex = 0;
	unsigned generated = 0, updated = 0, finalized = 0;
	float supportHeight = 0.f;
	uint64_t clearVersion = 0;
	FootprintResult suppress = FootprintResult::Held;
	XMFLOAT2 suppressionCenter{};
	XMFLOAT3 traceStart{};
	XMFLOAT3 traceHeading{};
	bool tracing = false;
	unsigned traced = 0;
	uint64_t traceId = 0;

	struct DeformationContact
	{
		SandDeformationMap::Pose last{};
		XMFLOAT2 heading{};
		uint64_t allocation = 0, clearVersion = 0;
		uint32_t terrainRevision = 0;
		float lastPaint = -1.f, lastCenterPaint = -1.f;
		unsigned writes = 0, normalWrites = 0, traceWrites = 0, refreshWrites = 0;
		XMFLOAT2 suppressionCenter{};
		bool pressed = false, continuous = false, suppressed = false, moving = false;
		bool downhillHeld = false;
	} deformation;

	void BreakTrace() { tracing = false; traceId = 0; }
	bool Down() const { return phase == FootprintPhase::Contact || phase == FootprintPhase::Held; }
};

struct FootprintActorState
{
	std::array<FootprintContact, 2> feet{};
	XMFLOAT2 previousRoot{};
	bool sampledRoot = false;
	FootprintMethod method = FootprintMethod::Points;
};

class SandFootprints
{
public:
	static constexpr int MaxMarks = 512;

	struct SoleProfile
	{
		float width, length, thickness;
		float enter, exit;
		XMFLOAT3 offset{}, rotation{};
	};

	// 猿の変形マップ専用。距離・時間の制限は接地中の追加描き込みにだけ適用する。
	struct MonkeyMapSettings
	{
		float spacing = 0.f;
		float interval = 0.f;
		float traceStrength = -1.f; // 負値は共通のTrace Strengthを使用する。
		bool holdContact = false;
		bool trace = true;
		MonkeyFootprintPreset preset = MonkeyFootprintPreset::Current;
	};

	struct Settings
	{
		bool enabled = true;
		std::array<bool, 2> actors{ true, true };
		int maximum = 256;
		float lifetime = 14.f;
		float fade = 5.f;
		// 実モデルのスケールを基準にした靴底／足裏の幅・長さ。
		std::array<XMFLOAT2, 2> size{ XMFLOAT2{ .22f, .34f }, XMFLOAT2{ .15f, .25f } };
		std::array<float, 2> relief{ 1.f, .8f };
		float depression = .043f;
		float rim = .012f;
		float color = .027f;
		float micro = .38f;
		float ripple = .83f;
		float glitter = .78f;
		float roughness = .025f;
		FootprintMethod method = FootprintMethod::Points;
		// 猿のWalkの遊脚は浮きが小さいため、靴底より離地を早めに判定する。
		std::array<SoleProfile, 2> sole{{ {.115f,.266f,.023f,.030f,.048f}, {.275f,.302f,.019f,.020f,.032f} }};
		float solePenetration = .052f;
		float soleFollow = .065f;
		float soleDeadband = .006f;
		float contactRise = .085f;
		float contactTolerance = .27f;
		float minimumSpeed = .22f;
		float minimumInterval = .14f;
		float minimumSpacing = .16f;
		FootprintShape shape = FootprintShape::Baseline;
		FootprintSliding sliding = FootprintSliding::Baseline;
		float traceSpacing = .14f;
		float traceStrength = .35f;
		FootprintRendering rendering = FootprintRendering::IndividualStamps;
		int mapResolution = 4096;
		bool partialContact = false;
		float mapDepth = 1.f;
		float mapSoftness = .12f;
		PlayerDownhillPreset playerDownhill = PlayerDownhillPreset::Current;
		float downhillGrade = .10f;
		FootprintShadePreset shadePreset = FootprintShadePreset::Baseline;
		float shadeColor = 0.f, shadeAo = 0.f;
		MonkeyMapSettings monkeyMap{0.f, 0.f, 0.f, true, false, MonkeyFootprintPreset::Recommended};
	};

	struct Mark
	{
		XMFLOAT3 center;
		XMFLOAT3 forward;
		XMFLOAT3 across;
		FootprintKind kind;
		bool left;
		float born;
		float editTime = -1.f;
		float beforeEdit = 1.f;
		float afterEdit = 1.f;
		uint64_t id = 0;
		bool held = false;
		float lastSupport = 0.f;
		uint16_t contactMask = 0;
		SoleContact contact = SoleContact::Air;
		bool trace = false;
		XMFLOAT3 traceStart{};
		float traceTurn = 0.f;
	};

	Settings& Options() { return settings_; }
	const Settings& Options() const { return settings_; }
	std::span<const Mark> Marks() const { return marks_; }
	float Time() const { return time_; }
	void Update(float dt);
	void PrepareDeformation(const SandField& field);
	void ApplyPresetSettings(const SandField& field, const Settings& settings, SandDeformationMap* prepared = nullptr);
	SandDeformationMap& Deformation() { return deformation_; }
	const SandDeformationMap& Deformation() const { return deformation_; }
	XMFLOAT3 DeformationTiming() const { return {time_,settings_.lifetime,std::min(settings_.lifetime,settings_.fade)}; }
	void ApplyLook(FootprintLook look);
	void ApplyMonkeyPreset(MonkeyFootprintPreset preset);
	void ApplyShadePreset(FootprintShadePreset preset);
	void Clear();
	void Reset();
	bool Add(XMFLOAT3 center, XMFLOAT3 heading, XMFLOAT3 normal, FootprintKind kind, bool left);
	void TerrainEdited(SandField& field, int x0, int z0, int x1, int z1);
	void Track(SandField& field, Scene& scene, GameObject& actor, SkinmeshModel& model,
		FootprintActorState& state, const AnimBlendController& anim, FootprintBody body, FootprintKind kind, float dt);
	void Bind(ID3D11Device* device, ID3D11DeviceContext* context, bool generated);
	void Unbind(ID3D11DeviceContext* context) const;

	// 接地開始と離地の閾値は別にする。姿勢ブレンド中も前フレームの接地状態を参照する。
	static SoleContact ClassifySole(uint16_t mask);
	static bool UpdateContact(FootprintContact& foot, float gap, float enter, float exit);

#ifdef _DEBUG
	struct FootProbe
	{
		XMFLOAT3 position;
		FootprintKind kind;
		bool left, down, bodyOnSand, measured;
		FootprintPhase phase;
		FootprintResult result;
		float gap, travel;
		unsigned generated;
		int frame, nextFrame;
		float blend;
		std::string animation, nextAnimation;
		std::array<XMFLOAT3, 8> corners{};
		std::array<XMFLOAT3, 9> samples{}, surfacePoints{};
		uint16_t contactMask = 0, boundaryMask = 0, validMask = 0;
		SoleContact soleContact = SoleContact::Air;
		float heightCorrection = 0.f;
		unsigned updated = 0, finalized = 0;
		bool hasBox = false;
		bool hasReference = false, referenceHeld = false;
		XMFLOAT3 referenceCenter{};
		const char* decision = "";
	};
	void ObserveDraw(const char* reason, bool bound, bool uploaded) const;
	std::span<const FootProbe> Probes() const { return { probes_.data(), probeCount_ }; }
	bool showDiagnostics = false;
	bool showSoleBoxes = true, showSoleSamples = true, showActiveMarks = true, showPersistentMarks = true;
#endif

private:
	static constexpr int Tiles = 64;
	static constexpr int TileCapacity = 8;
	static constexpr float EditFade = .35f;

	struct GpuMark { XMFLOAT4 centerAcross, alongTimeKind, erosion, sweep; };
	struct alignas(16) Constants { XMFLOAT4 timeAndCount, reliefAndSurface, surface, bounds, map, options, shade; };
	static_assert(sizeof(GpuMark) == 64 && sizeof(Constants) == 112);

	struct SolePlant
	{
		XMFLOAT3 center, heading;
		XMFLOAT2 relative, bodyHeading;
		FootprintKind kind;
		float gap;
		uint16_t mask;
		bool left, began, restep, switching, traceAllowed, downhill;
	};

	template<class Prepare, class CheckSpan>
	FootprintResult PlantSole(FootprintContact& foot, const SolePlant& plant,
		const Prepare& prepare, const CheckSpan& checkSpan);
	template<class Prepare, class CheckSpan>
	FootprintResult PaintSole(FootprintContact& foot, const SolePlant& plant, float seconds, float rootTravel, float travel,
		const Prepare& prepare, const CheckSpan& checkSpan);
	bool BakeTrace(FootprintContact& foot, const Mark& end, bool final);
	XMFLOAT2 HalfSize(FootprintKind kind) const;
	XMFLOAT4 MarkBounds(const Mark& mark) const;
	void AppendMark(const Mark& mark);
	bool EvictOldestTrail(bool tracesOnly = false);
	void AppendActive(FootprintContact& foot, Mark& mark);
	bool MakeRoomForActive();
	bool EnsureBuffers(ID3D11Device* device, bool useMap);
	void Upload(ID3D11DeviceContext* context);
	float EditVisibility(const Mark& mark) const;
	Mark* FindMark(FootprintContact& foot);
#ifdef _DEBUG
	const Mark* InspectMark(const FootprintContact& foot) const;
#endif
	void ReleaseMark(FootprintContact& foot);

	Settings settings_;
	SandDeformationMap deformation_;
	FootprintRendering rendering_ = FootprintRendering::IndividualStamps;
	std::array<bool,2> deformationActors_{true,true};
	std::vector<Mark> marks_;
	float time_ = 0.f;
	uint64_t nextMarkId_ = 1;
	uint64_t clearVersion_ = 0;
	bool dirty_ = true;
	bool constantAllocationFailed_ = false;
	bool stampAllocationFailed_ = false;
	std::array<XMFLOAT2, 2> uploadedSizes_{};
	std::array<bool, 2> uploadedActors_{};
	FootprintShape uploadedShape_{};
	FootprintSliding uploadedSliding_{};
	std::array<std::array<uint32_t, 4>, Tiles * Tiles> tiles_{};
	std::array<GpuMark, MaxMarks> gpuMarks_{};
	XMFLOAT4 bounds_{};

	Microsoft::WRL::ComPtr<ID3D11Buffer> constants_, markBuffer_, tileBuffer_;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> markView_, tileView_;
#ifdef _DEBUG
	std::array<FootProbe, 128> probes_{};
	size_t probeCount_ = 0;
#endif
};

#endif

