#include "FootprintRecording.h"

#ifdef _DEBUG
#include "../Rendering/SandField.h"
#include "../Core/GameObject.h"
#include "AnimBlendController.h"
#include "FileIO.h"
#include "json.hpp"
#include <ctime>
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace
{
	using Json = nlohmann::json;

	Json Vec(const XMFLOAT3& v) { return {v.x, v.y, v.z}; }
	Json Vec(const XMFLOAT2& v) { return {v.x, v.y}; }
	const char* Method(FootprintMethod method) { return method == FootprintMethod::SoleBox ? "B" : "A"; }
	std::string PathForDisplay(const std::filesystem::path& p)
	{
		const auto text = p.u8string();
		return {text.begin(),text.end()};
	}

	Json Bone(const std::optional<XMFLOAT4X4>& matrix)
	{
		if (!matrix) return nullptr;
		const auto& m = *matrix;
		return {{"right", {m._11,m._12,m._13}}, {"up", {m._21,m._22,m._23}},
			{"forward", {m._31,m._32,m._33}}, {"position", {m._41,m._42,m._43}}};
	}

	Json State(const FootprintContact& state)
	{
		constexpr const char* phases[]{"uninitialized", "air", "contact", "held", "lifted"};
		return {{"phase", phases[static_cast<int>(state.phase)]}, {"down", state.Down()},
			{"referencedId", state.markId}, {"placed", state.placed}, {"anchorXZ", Vec(state.anchor)},
			{"relativeAnchorXZ", Vec(state.relativeAnchor)}, {"flight", state.flight},
			{"previousGap", state.lastGap}, {"peakGap", state.highGap}, {"supportHeight", state.supportHeight},
			{"traceSegments",state.traced},
			{"mapWrites",state.deformation.writes},
			{"mapNormalWrites",state.deformation.normalWrites}, {"mapTraceWrites",state.deformation.traceWrites},
			{"mapRefreshWrites",state.deformation.refreshWrites},
			{"mapDownhillHeld",state.deformation.pressed && state.deformation.downhillHeld},
			{"mapContact",state.deformation.pressed && !state.deformation.suppressed},
			{"mapSuppressed",state.deformation.suppressed},
			{"mapCenter",state.deformation.pressed ? Vec(state.deformation.last.center) : Json()},
			{"intentionalSuppression", state.suppress == FootprintResult::Held ? Json() : Json(FootprintResultName(state.suppress))}};
	}

	Json Mark(const std::optional<SandFootprints::Mark>& mark)
	{
		if (!mark) return nullptr;
		return {{"id", mark->id}, {"held", mark->held}, {"center", Vec(mark->center)}, {"forward", Vec(mark->forward)},
			{"born", mark->born}, {"lastSupport", mark->lastSupport}, {"editTime", mark->editTime},
			{"beforeEdit", mark->beforeEdit}, {"afterEdit", mark->afterEdit}, {"contactMask", mark->contactMask}};
	}

	Json Settings(const SandFootprints::Settings& s)
	{
		Json profiles = Json::array();
		for (const auto& p : s.sole)
			profiles.push_back({{"width",p.width},{"length",p.length},{"thickness",p.thickness},
				{"enter",p.enter},{"exit",p.exit},{"offset",Vec(p.offset)},{"rotationRadians",Vec(p.rotation)}});
		return {{"method",Method(s.rendering == FootprintRendering::DeformationMap ? FootprintMethod::SoleBox : s.method)}, {"enabled",s.enabled}, {"speciesEnabled",s.actors},
			{"maximum",s.maximum}, {"lifetime",s.lifetime}, {"fade",s.fade}, {"soleProfiles",std::move(profiles)},
			{"solePenetration",s.solePenetration}, {"soleFollow",s.soleFollow}, {"soleDeadband",s.soleDeadband},
			{"contactRise",s.contactRise}, {"contactTolerance",s.contactTolerance}, {"minimumSpeed",s.minimumSpeed},
			{"minimumInterval",s.minimumInterval}, {"minimumSpacing",s.minimumSpacing},
			{"stampSize",{Vec(s.size[0]),Vec(s.size[1])}}, {"relief",s.relief}, {"depression",s.depression},
			{"rim",s.rim}, {"color",s.color}, {"micro",s.micro}, {"ripple",s.ripple},
			{"glitter",s.glitter}, {"roughness",s.roughness},
			{"shape",static_cast<int>(s.shape)}, {"sliding",static_cast<int>(s.sliding)},
			{"traceSpacing",s.traceSpacing}, {"traceStrength",s.traceStrength},
			{"renderingMethod",s.rendering == FootprintRendering::DeformationMap ? "deformation_map" : "individual_stamps"},
			{"mapResolution",s.mapResolution}, {"partialContact",s.partialContact},
			{"imprintDepth",s.mapDepth}, {"edgeSoftness",s.mapSoftness},
			{"playerDownhill",static_cast<int>(s.playerDownhill)}, {"downhillGrade",s.downhillGrade},
			{"shadePreset",static_cast<int>(s.shadePreset)}, {"shadeColor",s.shadeColor}, {"shadeAo",s.shadeAo},
			{"monkeyMap",{{"preset",static_cast<int>(s.monkeyMap.preset)}, {"spacing",s.monkeyMap.spacing}, {"interval",s.monkeyMap.interval},
				{"holdContact",s.monkeyMap.holdContact}, {"trace",s.monkeyMap.trace},
				{"traceStrength",s.monkeyMap.traceStrength}}}};
	}

	Json FootData(const FootprintRecording::Foot& f, bool left)
	{
		const auto* mark = f.markAfter ? &*f.markAfter : nullptr;
		const auto& draw = f.draw;
		const auto distance = [&](const XMFLOAT3& p) { return std::hypot(p.x-f.center.x, p.z-f.center.z); };
		Json angle, markDistance;
		if (f.pose && mark)
		{
			markDistance = distance(mark->center);
			const float angleDot = mark->forward.x*f.heading.x + mark->forward.z*f.heading.z;
			const float length = std::hypot(mark->forward.x, mark->forward.z);
			if (length > 0.f) angle = XMConvertToDegrees(std::acos(std::clamp(angleDot/length,-1.f,1.f)));
		}

		Json samples = Json::array();
		for (unsigned i = 0; i < f.sampleCount; ++i)
		{
			const auto& s = f.samples[i];
			samples.push_back({{"point",Vec(s.point)},{"result",s.result},
				{"physicalY",s.inside ? Json(s.physical) : Json()},
				{"displayY",s.inside ? Json(s.display) : Json()}, {"decisionGap",s.inside ? Json(s.gap) : Json()}});
		}

		const bool generated = f.before.generated != f.after.generated;
		const bool updated = f.before.updated != f.after.updated;
		const bool finalized = f.before.finalized != f.after.finalized;
		return {{"side",left ? "L" : "R"}, {"before",State(f.before)}, {"after",State(f.after)},
			{"ankle",Bone(f.ankle)}, {"toeBase",Bone(f.toe)}, {"sole",f.pose ? Vec(f.center) : Json()},
			{"heading",f.pose ? Vec(f.heading) : Json()},
			{"boxAxes",f.box ? Json{{"across",Vec(f.boxAcross)},{"up",Vec(f.boxUp)},{"forward",Vec(f.boxForward)}} : Json()},
			{"physicalY",f.centerInside ? Json(f.physical) : Json()}, {"displayY",f.centerInside ? Json(f.display) : Json()},
			{"measured",f.measured}, {"contactGap",f.measured ? Json(f.gap) : Json()}, {"heightCorrection",f.correction},
			{"bodyOnSand",f.bodyOnSand}, {"samples",std::move(samples)}, {"contactMask",f.mask},
			{"contactRegion",f.box ? Json(SoleContactName(SandFootprints::ClassifySole(static_cast<uint16_t>(f.mask)))) : Json()},
			{"travelXZ",f.travel}, {"anchorDistanceXZ",f.anchorDistance}, {"relativeTravelXZ",f.relativeTravel},
			{"lastStampDistanceXZ",f.pose && f.lastStampCenter ? Json(distance(*f.lastStampCenter)) : Json()},
			{"secondsSinceAttempt",f.sinceAttempt}, {"enter",f.enter}, {"exit",f.exit}, {"penetration",f.penetration},
			{"methodSwitched",f.switched}, {"began",f.began}, {"pivot",f.pivot}, {"shifted",f.shifted}, {"settling",f.settling},
			{"weightTransfer",f.weightTransfer}, {"restep",f.restep}, {"retryCapacity",f.retryCapacity},
			{"result",FootprintResultName(f.result)}, {"decision",f.decision}, {"generated",generated},
			{"updated",updated}, {"finalized",finalized},
			{"finalizeReason",!finalized ? Json() : generated ? Json("new_mark_replaced_previous") : Json(f.decision)},
			{"markBefore",Mark(f.markBefore)}, {"markAfter",Mark(f.markAfter)},
			{"markDistanceXZ",markDistance}, {"markAngleXZDegrees",angle},
			{"draw",{{"id",draw.id},{"exists",draw.exists},{"buffered",draw.buffered},{"speciesEnabled",draw.speciesEnabled},
				{"centerTile",draw.centerTile},{"candidateTiles",draw.candidateTiles},{"registeredTiles",draw.registeredTiles},
				{"excludedTiles",draw.candidateTiles-draw.registeredTiles},
				{"editVisibility",draw.exists ? Json(draw.editVisibility) : Json()}, {"age",draw.exists ? Json(draw.age) : Json()}}}};
	}

	Json ActorData(const FootprintRecording::Actor& a, float dt)
	{
		return {{"id",a.id},{"kind",a.kind == FootprintKind::Player ? "player" : "monkey"}, {"track",a.call},
			{"root",Vec(a.position)}, {"rotationRadians",Vec(a.rotation)}, {"preSnapRoot",Vec(a.input.beforeSnap)},
			{"postCollisionRoot",a.collisionObserved ? Vec(a.afterCollision) : Json()},
			{"rootDelta",a.hasRootDelta ? Vec(a.rootDelta) : Json()},
			{"measuredRootSpeedXZ",a.hasRootDelta && dt > 0 ? Json(std::hypot(a.rootDelta.x,a.rootDelta.z)/dt) : Json()},
			{"destroyedAfterUpdate",a.destroyed},
			{"rootPhysicalY",a.rootPhysical ? Json(*a.rootPhysical) : Json()},
			{"rootDisplayY",a.rootDisplay ? Json(*a.rootDisplay) : Json()}, {"bodyOnSand",a.bodyOnSand},
			{"rigidBodyVelocity",Vec(a.input.velocity)}, {"moveAxis",a.input.moveAxis ? Json(*a.input.moveAxis) : Json()},
			{"grounded",a.input.grounded ? Json(*a.input.grounded) : Json()}, {"actorState",a.input.state},
			{"airborne",a.airborne}, {"groundOffset",a.groundOffset}, {"animationTick",a.input.animationTick},
			{"animation",{{"from",a.from},{"to",a.to},{"fromFrame",a.fromFrame},{"toFrame",a.toFrame},
				{"blend",a.blend},{"blending",a.blending}}},
			{"markCountAfterTrack",a.tracked ? Json(a.markCount) : Json()},
			{"feet",a.tracked ? Json::array({FootData(a.feet[0],true),FootData(a.feet[1],false)}) : Json()}};
	}
}

FootprintRecording& FootprintRecording::Get()
{
	static FootprintRecording recorder;
	return recorder;
}

bool FootprintRecording::Wants(FootprintKind kind) const
{
	return HasFrame() && (kind == FootprintKind::Player || monkeys_);
}

bool FootprintRecording::Start(const SandField& field, bool monkeys)
{
	if (recording_ || Pending()) return false;
	try
	{
		std::error_code ec;
		const auto path = std::filesystem::absolute(DefaultDirectory(),ec);
		pathDisplay_ = ec ? DefaultDirectory() : PathForDisplay(path);
		frames_.clear();
		actors_.clear();
		events_.clear();
		history_.clear();
		frames_.reserve(FrameLimit);
		actors_.reserve(ActorLimit);
		events_.reserve(EventLimit);
		initial_ = {};
		initial_.settings = field.Footprints().Options();
		initial_.subdivision = field.GetSurfaceSubdivision();
		initial_.interpolation = static_cast<int>(field.GetSurfaceInterpolation());
		initial_.material = static_cast<int>(field.GetSandMaterialMode());
		monkeys_ = monkeys;
		frameLimit_ = frameOpen_ = exported_ = false;
		droppedActors_ = droppedEvents_ = 0;
		lastFrame_ = 0;
		started_ = std::chrono::steady_clock::now();
		status_ = "Recording";
		recording_ = true;
		return true;
	}
	catch (const std::exception&)
	{
		status_ = "Could not allocate recording buffer";
		return false;
	}
}

void FootprintRecording::BeginFrame(uint64_t number, float dt, const char* scene, const SandField* field,
	const char* playerObject)
{
	if (!recording_) return;
	lastFrame_ = number;
	if (frames_.size() >= FrameLimit)
	{
		frameLimit_ = true;
		frameOpen_ = false;
		return;
	}
	auto& f = frames_.emplace_back();
	f.number = number;
	f.dt = dt;
	f.elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now()-started_).count();
	f.scene = scene;
	f.playerObject = playerObject;
	f.firstActor = actors_.size();
	if (field)
	{
		f.settings = field->Footprints().Options();
		f.subdivision = field->GetSurfaceSubdivision();
		f.interpolation = static_cast<int>(field->GetSurfaceInterpolation());
		f.material = static_cast<int>(field->GetSandMaterialMode());
	}
	frameOpen_ = true;
}

void FootprintRecording::ActorUpdated(GameObject& actor, FootprintKind kind, const AnimBlendController& anim,
	const ActorInput& input, FootprintBody body, const char* call)
{
	if (!Wants(kind)) return;
	if (actors_.size() >= ActorLimit)
	{
		++droppedActors_;
		return;
	}
	auto [entry, created] = history_.try_emplace(&actor);
	auto& history = entry->second;
	if (created) history.id = actors_.size()+1;
	auto& a = actors_.emplace_back();
	++frames_.back().actors;
	a.object = &actor;
	a.id = history.id;
	a.kind = kind;
	a.input = input;
	a.position = actor.GetPosition();
	a.rotation = actor.GetRotation();
	if (history.root)
	{
		const auto& p = *history.root;
		a.rootDelta = {a.position.x-p.x,a.position.y-p.y,a.position.z-p.z};
		a.hasRootDelta = true;
	}
	history.root = a.position;
	a.airborne = body.airborne;
	a.groundOffset = body.groundOffset;
	a.blending = anim.IsBlending();
	a.blend = anim.BlendRate();
	a.from = anim.Current();
	a.to = anim.Next();
	a.fromFrame = anim.GetPlaybackFrame(a.from);
	a.toFrame = anim.GetPlaybackFrame(a.to);
	a.call = call;
}

std::span<FootprintRecording::Actor> FootprintRecording::FrameActors()
{
	if (!HasFrame()) return {};
	return std::span<Actor>(actors_).subspan(frames_.back().firstActor, frames_.back().actors);
}

FootprintRecording::Actor* FootprintRecording::FindActor(const GameObject& object)
{
	for (auto& actor : FrameActors())
		if (actor.object == &object) return &actor;
	return nullptr;
}

void FootprintRecording::AfterCollision()
{
	for (auto& a : FrameActors())
	{
		if (!a.object) continue;
		a.afterCollision = a.object->GetPosition();
		a.destroyed = a.object->IsDestroy();
		a.collisionObserved = true;
		if (a.destroyed) history_.erase(a.object);
		a.object = nullptr;
	}
}

void FootprintRecording::EndFrame()
{
	frameOpen_ = false;
}

void FootprintRecording::SaveStampPosition(Actor& actor, int side, Foot& foot)
{
	auto& saved = history_.at(actor.object).stamps[side];
	if (!saved && foot.markBefore) saved = foot.markBefore->center;
	foot.lastStampCenter = saved;
	if (foot.markAfter && (foot.before.generated != foot.after.generated || foot.before.updated != foot.after.updated))
		saved = foot.markAfter->center;
}

void FootprintRecording::MarkEvent(const SandFootprints::Mark& mark, const char* reason, float detail)
{
	if (!recording_ || frameLimit_ || !mark.id || (mark.kind == FootprintKind::Monkey && !monkeys_)) return;
	if (events_.size() >= EventLimit)
	{
		++droppedEvents_;
		return;
	}
	events_.push_back({lastFrame_,mark.id,reason,detail});
}

void FootprintRecording::TerrainDraw(const char* reason, size_t count, bool uploaded)
{
	if (!HasFrame()) return;
	auto& f = frames_.back();
	f.draw = reason;
	f.markCount = count;
	f.uploaded = uploaded;
}

bool FootprintRecording::StopAndExport(const std::filesystem::path& folder)
{
	recording_ = frameOpen_ = false;
	if (!Pending())
	{
		status_ = "No frames to export";
		return false;
	}
	try
	{
		std::error_code ec;
		const auto directory = std::filesystem::absolute(folder,ec);
		if (ec) throw std::runtime_error("output path");
		std::filesystem::create_directories(directory,ec);
		if (ec) throw std::runtime_error("create directory");

		std::time_t now = std::time(nullptr);
		std::tm stamp{};
		localtime_s(&stamp,&now);
		char name[48]{};
		std::strftime(name,sizeof(name),"Footprints-%Y%m%d-%H%M%S",&stamp);
		const auto fieldData = [](const Frame& f) -> Json {
			if (!f.settings) return nullptr;
			return {{"subdivision",f.subdivision},{"interpolation",f.interpolation},{"material",f.material},
				{"footprints",Settings(*f.settings)}};
		};
		#ifdef _WIN64
		constexpr auto build = "Debug x64";
#else
		constexpr auto build = "Debug Win32";
#endif
		const Json metadata{{"schema",1},{"build",build},{"frames",frames_.size()},
			{"initial",fieldData(initial_)},{"recordMonkeys",monkeys_},{"frameLimit",FrameLimit},
			{"actorLimit",ActorLimit},{"eventLimit",EventLimit},{"frameLimitReached",frameLimit_},
			{"droppedActorRows",droppedActors_},{"droppedEvents",droppedEvents_},
			{"tileCapacity",8},{"bodyContactGap",.10},{"rotationFollowCos",.997}};
		std::string content = "{\"metadata\":"+metadata.dump()+",\"frames\":[\n";
		for (const auto& f : frames_)
		{
			Json actors = Json::array();
			bool playerUpdated = false, playerTracked = false;
			for (const auto& a : std::span<const Actor>(actors_).subspan(f.firstActor, f.actors))
			{
				actors.push_back(ActorData(a,f.dt));
				if (a.kind == FootprintKind::Player)
				{
					playerUpdated = true;
					playerTracked |= a.tracked;
				}
			}
			const Json frame{{"frame",f.number},{"elapsedSeconds",f.elapsed},{"deltaTime",f.dt},{"scene",f.scene},
				{"terrain",fieldData(f)},{"playerObject",f.playerObject},{"playerUpdated",playerUpdated},{"playerTracked",playerTracked},
				{"drawStage",f.draw},{"markCountAtDraw",f.markCount},{"uploadedThisFrame",f.uploaded},{"actors",std::move(actors)}};
			if (&f != &frames_.front()) content += ",\n";
			content += frame.dump();
		}
		content += "],\"managementEvents\":[\n";
		for (const auto& e : events_)
		{
			if (&e != &events_.front()) content += ",\n";
			content += Json{{"frame",e.frame},{"markId",e.mark},{"reason",e.reason},{"detail",e.detail}}.dump();
		}
		content += "]}\n";
		for (int suffix = 0; suffix < 1000; ++suffix)
		{
			const std::string filename = name + (suffix ? "-"+std::to_string(suffix) : "") + ".json";
			const auto path = directory / filename;
			if (std::filesystem::exists(path)) continue;
			pathDisplay_ = PathForDisplay(path);
			if (FileIO::WriteFileAtomically(path,content,false))
			{
				exported_ = true;
				status_ = Truncated() ? "Exported (incomplete)" : "Exported";
				return true;
			}
			if (!std::filesystem::exists(path)) break;
		}
	}
	catch (const std::exception&) {}
	status_ = "Export failed (recording retained; retry export)";
	return false;
}
#endif
