#pragma once

#ifdef _DEBUG
#include "../Rendering/SandFootprints.h"
#include <chrono>
#include <filesystem>
#include <optional>
#include <unordered_map>

class FootprintRecording
{
public:
	static constexpr size_t FrameLimit = 1800;
	static constexpr size_t ActorLimit = 4096;
	static constexpr size_t EventLimit = 4096;

	struct Sample
	{
		XMFLOAT3 point{};
		float physical = 0, display = 0, gap = 0;
		const char* result = "not_sampled";
		bool inside = false;
	};

	struct Foot
	{
		FootprintContact before, after;
		std::optional<SandFootprints::Mark> markBefore, markAfter;
		std::optional<XMFLOAT3> lastStampCenter;
		std::optional<XMFLOAT4X4> ankle, toe;
		XMFLOAT3 center{}, heading{}, boxUp{}, boxAcross{}, boxForward{};
		std::array<Sample, 9> samples{};
		bool pose = false, centerInside = false, box = false, measured = false, bodyOnSand = false, switched = false;
		bool began = false, pivot = false, shifted = false, settling = false, weightTransfer = false;
		bool restep = false, retryCapacity = false;
		unsigned sampleCount = 0, mask = 0;
		float gap = 0, physical = 0, display = 0, correction = 0;
		float enter = 0, exit = 0, penetration = 0, travel = 0, anchorDistance = 0, relativeTravel = 0, sinceAttempt = 0;
		const char* decision = "not_called";
		FootprintResult result = FootprintResult::Held;
		struct Draw
		{
			uint64_t id = 0;
			bool exists = false, buffered = false, speciesEnabled = false, centerTile = false;
			unsigned candidateTiles = 0, registeredTiles = 0;
			float editVisibility = 0, age = 0;
		} draw;
	};

	struct ActorInput
	{
		std::optional<float> moveAxis;
		std::optional<bool> grounded;
		const char* state = "";
		XMFLOAT3 beforeSnap{}, velocity{};
		float animationTick = 1;
	};

	struct Actor
	{
		GameObject* object = nullptr;
		size_t id = 0;
		FootprintKind kind{};
		ActorInput input{};
		XMFLOAT3 position{}, rotation{}, afterCollision{}, rootDelta{};
		bool collisionObserved = false, hasRootDelta = false, destroyed = false, tracked = false;
		bool airborne = false, blending = false;
		std::optional<float> rootPhysical, rootDisplay;
		bool bodyOnSand = false;
		float groundOffset = 0, fromFrame = 0, toFrame = 0, blend = 1;
		std::string from, to;
		const char* call = "not_called";
		size_t markCount = 0;
		std::array<Foot, 2> feet{};
	};

	static FootprintRecording& Get();
	bool Recording() const { return recording_; }
	bool Wants(FootprintKind kind) const;
	bool HasFrame() const { return recording_ && frameOpen_; }
	bool Pending() const { return !frames_.empty() && !exported_; }
	size_t Frames() const { return frames_.size(); }
	bool Truncated() const { return frameLimit_ || droppedActors_ || droppedEvents_; }
	size_t DroppedActors() const { return droppedActors_; }
	size_t DroppedEvents() const { return droppedEvents_; }
	const std::string& OutputPath() const { return pathDisplay_; }
	const std::string& Status() const { return status_; }
	static const char* DefaultDirectory() { return "FootprintLogs"; }

	bool Start(const SandField& field, bool monkeys);
	bool StopAndExport(const std::filesystem::path& folder = DefaultDirectory());
	void BeginFrame(uint64_t number, float dt, const char* scene, const SandField* field,
		const char* playerObject = "unobserved");
	void ActorUpdated(GameObject& actor, FootprintKind kind, const AnimBlendController& anim,
		const ActorInput& input, FootprintBody body, const char* call);
	Actor* FindActor(const GameObject& object);
	void AfterCollision();
	void EndFrame();
	void MarkEvent(const SandFootprints::Mark& mark, const char* reason, float detail = 0);
	void SaveStampPosition(Actor& actor, int side, Foot& foot);
	void TerrainDraw(const char* reason, size_t count, bool uploaded);
	std::span<Actor> FrameActors();

private:
	struct Frame
	{
		uint64_t number = 0;
		double elapsed = 0;
		float dt = 0;
		const char* scene = "";
		const char* playerObject = "unobserved";
		std::optional<SandFootprints::Settings> settings;
		int subdivision = 0, interpolation = -1, material = -1;
		size_t firstActor = 0, actors = 0, markCount = 0;
		const char* draw = "not_called";
		bool uploaded = false;
	};
	struct Event { uint64_t frame, mark; const char* reason; float detail; };
	struct History
	{
		size_t id = 0;
		std::optional<XMFLOAT3> root;
		std::array<std::optional<XMFLOAT3>, 2> stamps{};
	};

	std::vector<Frame> frames_;
	std::vector<Actor> actors_;
	std::vector<Event> events_;
	std::unordered_map<const GameObject*, History> history_;
	Frame initial_;
	std::chrono::steady_clock::time_point started_;
	uint64_t lastFrame_ = 0;
	bool recording_ = false, frameOpen_ = false, monkeys_ = false, frameLimit_ = false, exported_ = false;
	size_t droppedActors_ = 0, droppedEvents_ = 0;
	std::string pathDisplay_, status_ = "Idle";
};
#endif
