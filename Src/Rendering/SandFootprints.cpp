#include "SandFootprints.h"

#ifdef SAND_FOOTPRINTS
#include "SandField.h"
#include "SandSurfaceInterpolation.h"
#include "SkinmeshModel.h"
#include "../Core/Scene.h"
#include "../Utils/AnimBlendController.h"
#ifdef _DEBUG
#include "../Utils/FootprintRecording.h"
#endif
#include "../Physics/Ray.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

using Microsoft::WRL::ComPtr;

namespace
{
#ifdef _DEBUG
	std::optional<XMFLOAT4X4> BoneTrace(const aiMatrix4x4* bone, FXMMATRIX world)
	{
		if (!bone) return std::nullopt;
		const auto& b = *bone;
		XMFLOAT4X4 m;
		XMStoreFloat4x4(&m, XMMatrixSet(b.a1,b.b1,b.c1,0, b.a2,b.b2,b.c2,0,
			b.a3,b.b3,b.c3,0, b.a4,b.b4,b.c4,1) * world);
		return m;
	}
#endif

	bool Finite(const XMFLOAT3& p)
	{
		return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
	}

	// 実モデルのスキニング済み足裏頂点から、姿勢ごとのFootローカル軸・底面中心を校正。
	// プレイヤーはIdle、猿は左右のWalk支持相。寸法と中心オフセットは独立に調整する。
	struct SoleBind { XMFLOAT3 up, forward, bottom; };
	constexpr SoleBind SoleBinds[]{
		{{-0.062791f, -0.680604f, -0.729956f}, {-0.058324f, 0.732652f, -0.678100f}, {0.000768f, 0.130657f, 0.044320f}},
		{{0.061434f, -0.689688f, -0.721495f}, {0.058513f, 0.724106f, -0.687202f}, {-0.003767f, 0.137072f, 0.036392f}},
		{{-0.063908f, -0.651970f, -0.755547f}, {-0.054951f, 0.758245f, -0.649650f}, {0.020794f, 0.122866f, 0.058272f}},
		{{-0.047652f, -0.667745f, -0.742863f}, {-0.042749f, 0.744390f, -0.666376f}, {-0.020773f, 0.124906f, 0.057346f}}
	};

	struct SoleBox
	{
		XMVECTOR bottom, across, up, forward;
	};

	SoleBox MakeSoleBox(const aiMatrix4x4& socket, FXMVECTOR ankle, FXMMATRIX world,
		const SandFootprints::SoleProfile& profile, size_t kind, int side)
	{
		const auto& fit = SoleBinds[kind * 2 + side];
		const auto transform = [&](XMFLOAT3 p) {
			return XMVector3TransformNormal(XMVectorSet(
				socket.a1*p.x+socket.a2*p.y+socket.a3*p.z,
				socket.b1*p.x+socket.b2*p.y+socket.b3*p.z,
				socket.c1*p.x+socket.c2*p.y+socket.c3*p.z,0),world);
		};
		const XMVECTOR forward = XMVector3Normalize(transform(fit.forward));
		const XMVECTOR across = XMVector3Normalize(XMVector3Cross(transform(fit.up), forward));
		const XMVECTOR up = XMVector3Cross(forward, across);
		const XMMATRIX basis(across, up, forward, XMVectorSet(0,0,0,1));
		const XMMATRIX rotated = XMMatrixRotationRollPitchYawFromVector(XMLoadFloat3(&profile.rotation)) * basis;
		const float scale = kind == 0 ? .15f : .40f;
		const XMVECTOR offset = transform({fit.bottom.x/scale,fit.bottom.y/scale,fit.bottom.z/scale});
		const XMVECTOR bottom = ankle + offset + XMVector3TransformNormal(XMLoadFloat3(&profile.offset),basis);
		return {bottom,rotated.r[0],rotated.r[1],rotated.r[2]};
	}

	bool PlaceMark(SandFootprints::Mark& mark, XMFLOAT3 center, XMFLOAT3 heading, XMFLOAT3 normal)
	{
		if (!Finite(center) || !Finite(heading) || !Finite(normal) || normal.y < .3f ||
			std::abs(center.x) > 31.5f || std::abs(center.z) > 31.5f) return false;
		const XMVECTOR n = XMVector3Normalize(XMLoadFloat3(&normal));
		if (!(XMVectorGetY(n) >= .3f)) return false;
		const XMVECTOR direction = XMLoadFloat3(&heading);
		const XMVECTOR tangent = direction - n * XMVector3Dot(direction, n);
		if (XMVectorGetX(XMVector3LengthSq(tangent)) < 1e-6f) return false;
		const XMVECTOR forward = XMVector3Normalize(tangent);
		mark.center = center;
		XMStoreFloat3(&mark.forward, forward);
		XMStoreFloat3(&mark.across, XMVector3Cross(n, forward));
		return true;
	}

}

void SandFootprints::Update(float dt)
{
	time_ += std::isfinite(dt) ? std::clamp(dt, 0.f, .25f) : 0.f;
#ifdef _DEBUG
	probeCount_ = 0;
#endif
#ifdef SAND_MATERIAL_COMPARISON
	deformation_.BeginFrame();
#endif
	// 非アクティブ化・破棄で追跡が途絶えた場合も、最後に接地していた時刻からフェードを始める。
	for (auto& mark : marks_)
	{
		if (!mark.held || time_ - mark.lastSupport <= .25f) continue;
#ifdef _DEBUG
		FootprintRecording::Get().MarkEvent(mark, "support_timeout");
#endif
		mark.held = false;
		mark.born = mark.lastSupport;
		dirty_ = true;
	}
	const auto oldCount = marks_.size();
	std::erase_if(marks_, [&](const Mark& m) {
		const bool aged = !m.held && time_ - m.born >= settings_.lifetime;
		const bool edited = m.afterEdit == 0.f && time_ - m.editTime >= EditFade;
#ifdef _DEBUG
		if (aged || edited) FootprintRecording::Get().MarkEvent(m, edited ? "edit_removed" : "lifetime");
#endif
		return aged || edited;
	});
	const auto capacity = static_cast<size_t>(std::clamp(settings_.maximum, 1, MaxMarks));
	// 上限を下げたときも接地中の凹みを残す。全件が接地中なら離地を待つ。
	while (marks_.size() > capacity && EvictOldestTrail()) {}
	dirty_ |= oldCount != marks_.size();
}

void SandFootprints::PrepareDeformation(const SandField& field)
{
	if (rendering_ != settings_.rendering)
	{
		marks_.clear();
		dirty_ = true;
		deformation_.Reset();
		rendering_ = settings_.rendering;
	}
	if (rendering_ == FootprintRendering::DeformationMap && settings_.enabled &&
		deformation_.Configure(field,settings_.mapResolution) && deformationActors_ != settings_.actors)
	{
		// 単一の圧力場で種別を混合しているため、種類を切り替えると現在の接触から描き直す。
		deformationActors_ = settings_.actors;
		deformation_.Clear(true);
	}
}

void SandFootprints::ApplyPresetSettings(const SandField& field, const Settings& settings, SandDeformationMap* prepared)
{
	settings_ = settings;
	if (!prepared)
	{
		PrepareDeformation(field);
		return;
	}
	// 新しい地形・素材が確定してから、準備済みの圧力場へ一度だけ差し替える。
	marks_.clear();
	dirty_ = true;
	rendering_ = settings_.rendering;
	deformationActors_ = settings_.actors;
	deformation_.AdoptPrepared(std::move(*prepared));
}

void SandFootprints::ApplyShadePreset(FootprintShadePreset preset)
{
	settings_.shadePreset = preset;
	settings_.shadeColor = preset == FootprintShadePreset::BaseColor ? .15f :
		preset == FootprintShadePreset::Combined ? .09f : 0.f;
	settings_.shadeAo = preset == FootprintShadePreset::AmbientOcclusion ? .24f :
		preset == FootprintShadePreset::Combined ? .17f : 0.f;
}

void SandFootprints::ApplyMonkeyPreset(MonkeyFootprintPreset preset)
{
	auto& map = settings_.monkeyMap;
	map = {};
	map.preset = preset;
	switch (preset)
	{
	case MonkeyFootprintPreset::Spaced:
		map.spacing = .30f;
		map.interval = .10f;
		break;
	case MonkeyFootprintPreset::ReducedTrace:
		map.traceStrength = .10f;
		break;
	case MonkeyFootprintPreset::PerContact:
	case MonkeyFootprintPreset::Recommended:
		map.holdContact = true;
		map.trace = false;
		map.traceStrength = 0.f;
		break;
	case MonkeyFootprintPreset::Current:
		break;
	}
}

void SandFootprints::ApplyLook(FootprintLook look)
{
	settings_.enabled = look != FootprintLook::Baseline;
	if (!settings_.enabled) return;

	const Settings natural{};
	const float multiplier = look == FootprintLook::Soft ? .56f : (look == FootprintLook::Strong ? 1.55f : 1.f);
	settings_.depression = natural.depression * multiplier;
	settings_.rim = natural.rim * multiplier;
	settings_.color = natural.color * multiplier;
	settings_.micro = std::min(1.f, natural.micro * multiplier);
	settings_.ripple = std::min(1.f, natural.ripple * multiplier);
	settings_.glitter = std::min(1.f, natural.glitter * multiplier);
	settings_.roughness = natural.roughness * multiplier;
}

void SandFootprints::Clear()
{
#ifdef _DEBUG
	if (auto& recorder = FootprintRecording::Get(); recorder.Recording())
		for (const auto& mark : marks_) recorder.MarkEvent(mark, "clear");
#endif
	marks_.clear();
	deformation_.Clear();
	++clearVersion_;
	dirty_ = true;
}

void SandFootprints::Reset()
{
	Clear();
	deformation_.Reset();
	time_ = 0.f;
	constantAllocationFailed_ = false;
	stampAllocationFailed_ = false;
	constants_.Reset();
	markView_.Reset();
	tileView_.Reset();
	markBuffer_.Reset();
	tileBuffer_.Reset();
}

float SandFootprints::EditVisibility(const Mark& mark) const
{
	const float t = std::clamp((time_ - mark.editTime) / EditFade, 0.f, 1.f);
	return std::lerp(mark.beforeEdit, mark.afterEdit, t * t * (3.f - 2.f * t));
}

bool SandFootprints::Add(XMFLOAT3 center, XMFLOAT3 heading, XMFLOAT3 normal, FootprintKind kind, bool left)
{
	const size_t profile = static_cast<size_t>(kind);
	if (!settings_.enabled || !settings_.actors[profile] ||
		marks_.size() >= static_cast<size_t>(std::clamp(settings_.maximum, 1, MaxMarks)))
		return false;

	Mark mark{center, {}, {}, kind, left, time_};
	if (!PlaceMark(mark, center, heading, normal)) return false;
	AppendMark(mark);
	return true;
}

void SandFootprints::AppendMark(const Mark& mark)
{
	if (marks_.capacity() == 0) marks_.reserve(MaxMarks);
	marks_.push_back(mark);
	dirty_ = true;
}

bool SandFootprints::EvictOldestTrail(bool tracesOnly)
{
	auto oldest = marks_.end();
	for (auto it = marks_.begin(); it != marks_.end(); ++it)
	{
		if (it->held || (tracesOnly && !it->trace)) continue;
		if (oldest == marks_.end() || (it->trace && !oldest->trace) ||
			(it->trace == oldest->trace && it->born < oldest->born)) oldest = it;
	}
	if (oldest == marks_.end()) return false;
#ifdef _DEBUG
	FootprintRecording::Get().MarkEvent(*oldest, "capacity_removed");
#endif
	marks_.erase(oldest);
	dirty_ = true;
	return true;
}

void SandFootprints::AppendActive(FootprintContact& foot, Mark& mark)
{
	mark.id = nextMarkId_++;
	mark.held = true;
	mark.lastSupport = time_;
	AppendMark(mark);
	foot.markId = mark.id;
	foot.markIndex = marks_.size()-1;
	++foot.generated;
}

bool SandFootprints::MakeRoomForActive()
{
	const auto capacity = static_cast<size_t>(std::clamp(settings_.maximum, 1, MaxMarks));
	if (marks_.size() < capacity) return true;
	return marks_.size() == capacity && EvictOldestTrail();
}

SoleContact SandFootprints::ClassifySole(uint16_t mask)
{
	mask &= 0x1ff;
	if (!mask) return SoleContact::Air;
	if ((mask & 0x1c0) == 0 && (mask & 0x007)) return SoleContact::Heel;
	if ((mask & 0x007) == 0 && (mask & 0x1c0)) return SoleContact::Toe;
	if ((mask & 0x007) && (mask & 0x038) && (mask & 0x1c0) && std::popcount(mask) >= 6)
		return SoleContact::Full;
	return SoleContact::Partial;
}

#ifdef _DEBUG
const char* SoleContactName(SoleContact contact)
{
	switch (contact)
	{
	case SoleContact::Air: return "air";
	case SoleContact::Heel: return "heel";
	case SoleContact::Toe: return "toe";
	case SoleContact::Partial: return "partial";
	case SoleContact::Full: return "full";
	}
	return "";
}
#endif

bool SandFootprints::UpdateContact(FootprintContact& foot, float gap, float enter, float exit)
{
	const bool wasDown = foot.Down();
	if (!std::isfinite(gap) || gap > (wasDown ? exit : enter))
	{
		foot.phase = wasDown ? FootprintPhase::Lifted : FootprintPhase::Air;
		return false;
	}
	foot.phase = wasDown ? FootprintPhase::Held : FootprintPhase::Contact;
	return !wasDown;
}

SandFootprints::Mark* SandFootprints::FindMark(FootprintContact& foot)
{
	if (foot.markId == 0) return nullptr;
	if (foot.markIndex < marks_.size() && marks_[foot.markIndex].id == foot.markId)
		return &marks_[foot.markIndex];
	for (size_t i = 0; i < marks_.size(); ++i)
	{
		if (marks_[i].id != foot.markId) continue;
		foot.markIndex = i;
		return &marks_[i];
	}
	foot.markId = 0;
	return nullptr;
}

#ifdef _DEBUG
const SandFootprints::Mark* SandFootprints::InspectMark(const FootprintContact& foot) const
{
	if (!foot.markId) return nullptr;
	if (foot.markIndex < marks_.size() && marks_[foot.markIndex].id == foot.markId) return &marks_[foot.markIndex];
	const auto found = std::find_if(marks_.begin(),marks_.end(),[&](const Mark& mark){ return mark.id == foot.markId; });
	return found == marks_.end() ? nullptr : &*found;
}
#endif

bool SandFootprints::BakeTrace(FootprintContact& foot, const Mark& end, bool final)
{
	if (!foot.tracing || !settings_.enabled || settings_.sliding != FootprintSliding::Continuous ||
		!settings_.actors[static_cast<size_t>(end.kind)] || end.editTime >= 0.f) return false;
	const float dx = end.center.x-foot.traceStart.x, dz = end.center.z-foot.traceStart.z;
	const float turn = std::atan2(foot.traceHeading.x*end.forward.z-foot.traceHeading.z*end.forward.x,
		foot.traceHeading.x*end.forward.x+foot.traceHeading.z*end.forward.z);
	const float travel = std::hypot(dx,dz);
	const float spacing = final ? .045f : settings_.traceSpacing;
	if (travel < spacing && std::abs(turn) < (final ? .16f : .24f)) return false;

	// 擦れ跡には全体枠の一部だけを使い、追加時に通常の足跡を押し出さない。
	const int capacity = std::clamp(settings_.maximum,1,MaxMarks);
	if (travel > .34f || marks_.size() > static_cast<size_t>(capacity)) return false;

	// 直線に近い隣接区間を延長して、1タイル内に小さな区間が並びすぎないようにする。
	if (foot.traceId && std::abs(turn) < .12f)
	{
		const auto last = std::find_if(marks_.rbegin(),marks_.rend(),[&](const Mark& m){return m.id == foot.traceId;});
		if (last != marks_.rend() && last->editTime < 0.f &&
			std::abs(last->center.x-foot.traceStart.x) < 1e-4f &&
			std::abs(last->center.z-foot.traceStart.z) < 1e-4f &&
			std::abs(last->traceTurn+turn) < .12f)
		{
			const float ax = last->center.x-last->traceStart.x, az = last->center.z-last->traceStart.z;
			const float length = std::hypot(ax,az);
			if (length+travel <= .52f && ax*dx+az*dz >= .985f*length*travel && travel > .02f)
			{
				last->center = end.center;
				last->forward = end.forward;
				last->across = end.across;
				last->traceTurn += turn;
				dirty_ = true;
#ifdef _DEBUG
				FootprintRecording::Get().MarkEvent(*last,"trace_extended",travel);
#endif
				return true;
			}
		}
	}
	const auto count = std::count_if(marks_.begin(),marks_.end(),[](const Mark& m){ return m.trace; });
	Mark stroke = end;
	if ((marks_.size() >= static_cast<size_t>(capacity) || count >= std::max(1,capacity/5)) &&
		!EvictOldestTrail(true)) return false;
	stroke.id = nextMarkId_++;
	stroke.held = false;
	stroke.born = time_;
	stroke.trace = true;
	stroke.traceStart = foot.traceStart;
	stroke.traceTurn = turn;
	AppendMark(stroke);
	foot.traceId = stroke.id;
	++foot.traced;
#ifdef _DEBUG
	FootprintRecording::Get().MarkEvent(stroke,"trace_committed",travel);
#endif
	return true;
}

void SandFootprints::ReleaseMark(FootprintContact& foot)
{
	auto* mark = FindMark(foot);
	if (mark && mark->held && BakeTrace(foot,*mark,true)) mark = FindMark(foot);
	foot.BreakTrace();
	if (mark && mark->held)
	{
		mark->held = false;
		mark->born = time_;
		++foot.finalized;
		dirty_ = true;
	}
}

template<class Prepare, class CheckSpan>
FootprintResult SandFootprints::PlantSole(FootprintContact& foot, const SolePlant& plant,
	const Prepare& prepare, const CheckSpan& checkSpan)
{
	const XMFLOAT2 position{plant.center.x, plant.center.z};
	auto* mark = FindMark(foot);
	const auto distance = [&](XMFLOAT2 from) { return std::hypot(position.x-from.x, position.y-from.y); };
	const auto reanchor = [&] {
		foot.anchor = position;
		foot.relativeAnchor = plant.relative;
		foot.bodyHeading = plant.bodyHeading;
		foot.highGap = plant.gap;
	};

	if (mark && mark->held && mark->editTime >= 0.f)
	{
		foot.suppress = FootprintResult::Edited;
		foot.suppressionCenter = {mark->center.x,mark->center.z};
		ReleaseMark(foot);
	}
	if (foot.suppress != FootprintResult::Held)
	{
		if (!(plant.began && !plant.switching) && distance(foot.suppressionCenter) < settings_.soleFollow)
			return foot.suppress;
		foot.suppress = FootprintResult::Held;
	}

	if (!settings_.enabled || !settings_.actors[static_cast<size_t>(plant.kind)])
	{
		foot.BreakTrace();
		if (mark && mark->held) mark->lastSupport = time_;
		return FootprintResult::Disabled;
	}
	const bool active = mark && mark->held;
	const bool traceAllowed = plant.traceAllowed && settings_.sliding == FootprintSliding::Continuous;
	if (!active || !traceAllowed) foot.BreakTrace();
	const float shift = mark ? distance({mark->center.x,mark->center.z}) : 0.f;
	const float yaw = mark ? mark->forward.x*plant.heading.x + mark->forward.z*plant.heading.z : 0.f;
	const bool rotated = mark && yaw < .997f*std::hypot(mark->forward.x,mark->forward.z);
	if (active && shift < settings_.soleDeadband && !rotated)
	{
		mark->lastSupport = time_;
		mark->contactMask = plant.mask;
		mark->contact = ClassifySole(plant.mask);
		if (plant.switching) reanchor();
		return FootprintResult::Held;
	}

	Mark stamp{plant.center, {}, {}, plant.kind, plant.left, time_};
	const auto fit = prepare(stamp);
	if (fit != FootprintResult::Contact)
	{
		ReleaseMark(foot);
		return fit;
	}
	stamp.contactMask = plant.mask;
	stamp.contact = ClassifySole(plant.mask);
	stamp.lastSupport = time_;
	stamp.held = true;
	foot.supportHeight = stamp.center.y;

	const float minimumSeparation = std::max(.03f,settings_.minimumSpacing*.35f);
	// 踏み直し条件は痕跡を残す条件にだけ使う。滑り中は同じ凹みを移動する。
	const bool restep = active && plant.restep && shift >= minimumSeparation &&
		time_ - foot.lastAttempt >= settings_.minimumInterval && MakeRoomForActive();
	if (restep)
	{
		// ここでは次の接地用の空き枠を先に確保している。直前までの区間だけを残す。
		foot.BreakTrace();
		ReleaseMark(foot);
		mark = nullptr;
	}
	const bool reuse = mark && !active && mark->editTime < 0.f && !foot.flight && shift < minimumSeparation;
	if ((active && !restep) || reuse)
	{
		if (traceAllowed && active)
		{
			const float angle = mark->forward.x*stamp.forward.x+mark->forward.z*stamp.forward.z;
			const float lengths = std::hypot(mark->forward.x,mark->forward.z)*std::hypot(stamp.forward.x,stamp.forward.z);
			// 急な位置・回転の飛びは、接地判定が続いていても擦れ跡で接続しない。
			if (shift > .26f || angle < .80f*lengths || (shift > .03f && !checkSpan(*mark,stamp)))
				foot.BreakTrace();
			else
			{
				if (!foot.tracing)
				{
					foot.traceStart = mark->center;
					foot.traceHeading = mark->forward;
					foot.tracing = true;
				}
				const float ax = mark->center.x-foot.traceStart.x, az = mark->center.z-foot.traceStart.z;
				const float bx = stamp.center.x-mark->center.x, bz = stamp.center.z-mark->center.z;
				if (ax*bx+az*bz < -.001f)
				{
					const Mark previous = *mark;
					if (BakeTrace(foot,previous,true)) mark = FindMark(foot);
					foot.traceStart = previous.center;
					foot.traceHeading = previous.forward;
					foot.traceId = 0;
				}
				// 枠不足や急な移動の後に、長い区間をまとめて描かない。
				const bool tooLong = std::hypot(stamp.center.x-foot.traceStart.x,stamp.center.z-foot.traceStart.z) > .34f;
				if (tooLong) foot.traceId = 0;
				if (tooLong || BakeTrace(foot,stamp,false))
				{
					foot.traceStart = stamp.center;
					foot.traceHeading = stamp.forward;
					mark = FindMark(foot);
				}
			}
		}
		mark->center = stamp.center;
		mark->forward = stamp.forward;
		mark->across = stamp.across;
		mark->held = true;
		mark->lastSupport = time_;
		mark->contactMask = stamp.contactMask;
		mark->contact = stamp.contact;
		++foot.updated;
		if (reuse) foot.lastAttempt = time_;
		if (reuse || plant.switching) reanchor();
		dirty_ = true;
		return reuse ? FootprintResult::Reused : shift >= settings_.soleFollow ?
			FootprintResult::Recentered : FootprintResult::Followed;
	}
	if (!restep && !MakeRoomForActive()) return FootprintResult::Capacity;

	AppendActive(foot,stamp);
	foot.lastAttempt = time_;
	const auto result = restep ? FootprintResult::Restep : foot.flight ? FootprintResult::Landing :
		!foot.placed ? FootprintResult::Initial : plant.began ? FootprintResult::Contact : FootprintResult::Restored;
	foot.placed = true;
	foot.flight = false;
	reanchor();
	return result;
}

template<class Prepare, class CheckSpan>
FootprintResult SandFootprints::PaintSole(FootprintContact& foot, const SolePlant& plant, float seconds,
	float rootTravel, float travel, const Prepare& prepare, const CheckSpan& checkSpan)
{
	auto& brush = foot.deformation;
	const auto* monkey = plant.kind == FootprintKind::Monkey ? &settings_.monkeyMap : nullptr;
	const bool spaced = monkey && (monkey->spacing > 0.f || monkey->interval > 0.f);
	const float traceStrength = monkey && monkey->traceStrength >= 0.f ? monkey->traceStrength : settings_.traceStrength;
	const bool playerTrial = plant.kind == FootprintKind::Player &&
		settings_.playerDownhill == PlayerDownhillPreset::ContactImprint;
	const bool traceOff = traceStrength <= 0.f || (monkey && !monkey->trace);
	const bool canAnchor = playerTrial || traceOff || (monkey && (monkey->holdContact || spaced));
	if (brush.allocation != deformation_.Generation())
	{
#ifdef SAND_MATERIAL_COMPARISON
		const auto counts = brush;
#endif
		brush = {};
#ifdef SAND_MATERIAL_COMPARISON
		brush.writes = counts.writes;
		brush.normalWrites = counts.normalWrites;
		brush.traceWrites = counts.traceWrites;
		brush.refreshWrites = counts.refreshWrites;
#endif
		brush.allocation = deformation_.Generation();
		brush.clearVersion = clearVersion_;
	}
	if (!settings_.enabled || !settings_.actors[static_cast<size_t>(plant.kind)])
	{
		brush.continuous = false;
		brush.pressed = false;
		return FootprintResult::Disabled;
	}
	if (!deformation_.Resolution()) return FootprintResult::MapUnavailable;
	const float shift = std::hypot(plant.center.x-brush.last.center.x,plant.center.z-brush.last.center.z);
	const auto half = HalfSize(plant.kind);
	const float radius = std::hypot(half.x,half.y);
	const XMFLOAT2 reach{radius,radius};
	const auto edit = brush.pressed ? deformation_.EditRevision(brush.last,reach) : brush.terrainRevision;
	if (brush.pressed && (brush.clearVersion != clearVersion_ || edit != brush.terrainRevision))
	{
		if (!brush.suppressed && (monkey || canAnchor))
			brush.suppressionCenter = {plant.center.x,plant.center.z};
		brush.suppressed = true;
		brush.continuous = false;
	}
	brush.clearVersion = clearVersion_;
	brush.terrainRevision = edit;
	if (brush.suppressed)
	{
		const float sinceSuppression = canAnchor ?
			std::hypot(plant.center.x-brush.suppressionCenter.x,plant.center.z-brush.suppressionCenter.y) : shift;
		if (!plant.began && sinceSuppression < settings_.soleFollow) return FootprintResult::Edited;
		brush.suppressed = brush.pressed = false;
	}

	const float yaw = brush.heading.x*plant.heading.x+brush.heading.y*plant.heading.z;
	const float headingLength = std::hypot(brush.heading.x,brush.heading.y);
	const float angle = headingLength > 1e-6f ? std::acos(std::clamp(yaw/headingLength,-1.f,1.f)) : 0.f;
	const bool newContact = !brush.pressed || plant.began;
	const bool hold = monkey && monkey->holdContact && !newContact;
	// 下り始めから同じ接地が続く間は描き足さない。停止で足裏が落ち着いたら通常の追従へ戻す。
	const bool wasDownhillHeld = brush.downhillHeld && !newContact;
	const bool settled = rootTravel <= .20f*seconds && travel <= .35f*seconds;
	brush.downhillHeld = playerTrial && !newContact && !settled && (plant.downhill || wasDownhillHeld);
	const bool reseat = wasDownhillHeld && !brush.downhillHeld;
	const float age = time_-brush.lastPaint;
	uint16_t mask = settings_.partialContact ? plant.mask : 511;
	if (hold || brush.downhillHeld) mask |= brush.last.mask;
	const bool moved = shift >= settings_.soleDeadband || angle >= .038f;
	const bool moving = travel > .06f*seconds || angle >= .038f;
	const bool refresh = age >= (brush.moving && !moving ? .10f : .24f);
	// 接地開始は間隔制限の対象外。既存の凹みを維持する更新も新しい位置に描かない。
	const bool spacingHold = !newContact && spaced && (shift < monkey->spacing || time_-brush.lastCenterPaint < monkey->interval);
	const bool anchor = hold || brush.downhillHeld || spacingHold ||
		(!newContact && !spaced && traceOff && moving && !reseat);
	if (!newContact && (anchor || !moved) && brush.last.mask == mask && !refresh)
		return FootprintResult::Held;

	Mark stamp{plant.center,{}, {},plant.kind,plant.left,time_};
	const auto fit = prepare(stamp);
	if (fit != FootprintResult::Contact)
	{
		brush.pressed = brush.continuous = false;
		return fit;
	}
	const auto normal = XMVector3Cross(XMLoadFloat3(&stamp.forward),XMLoadFloat3(&stamp.across));
	const float sx = -XMVectorGetX(normal)/XMVectorGetY(normal), sz = -XMVectorGetZ(normal)/XMVectorGetY(normal);
	SandDeformationMap::Pose next{stamp.center,
		{(stamp.across.x+stamp.across.y*sx)/half.x,(stamp.across.z+stamp.across.y*sz)/half.x},
		{(stamp.forward.x+stamp.forward.y*sx)/half.y,(stamp.forward.z+stamp.forward.y*sz)/half.y},mask};

	// 判定が連続する区間だけ補間する。地形や障害物をまたぐ場合は現在の足形だけを描く。
	if (anchor)
	{
		next = brush.last;
		next.mask = mask;
	}
	const bool candidate = moved && !anchor && !reseat && !traceOff && brush.pressed && brush.continuous && !plant.began && !plant.switching &&
		rootTravel <= .26f && shift <= .26f && angle <= .65f;
	bool sweep = candidate;
	if (sweep && shift > .025f)
	{
		Mark previous = stamp;
		previous.center = brush.last.center;
		sweep = checkSpan(previous,stamp);
	}
	const unsigned count = sweep ? unsigned(std::clamp(std::ceil(std::max(shift/.018f,angle/.065f)),1.f,15.f)) : 0;
	const float strength = sweep && moving ? std::clamp(traceStrength,.05f,1.f) : 1.f;
	const float code = (plant.left ? -1.f : 1.f)*(plant.kind == FootprintKind::Player ? 1.f : 2.f);
	const auto& from = sweep ? brush.last : next;
	if (!deformation_.Stamp(from,next,count,half,float(settings_.shape),code,
		strength*std::clamp(settings_.relief[static_cast<size_t>(plant.kind)],.05f,1.f),settings_.mapSoftness,DeformationTiming()))
		return FootprintResult::MapUnavailable;

#ifdef SAND_MATERIAL_COMPARISON
	if (sweep) ++brush.traceWrites;
	else if (!newContact && (anchor || !moved)) ++brush.refreshWrites;
	else ++brush.normalWrites;
	++brush.writes;
#endif
	brush.last = next;
	if (!anchor)
	{
		brush.heading = {plant.heading.x,plant.heading.z};
		brush.lastCenterPaint = time_;
	}
	brush.terrainRevision = deformation_.EditRevision(next,reach);
	brush.lastPaint = time_;
	brush.pressed = true;
	brush.continuous = true;
	brush.moving = moving;
	foot.placed = true;
	foot.flight = false;
	return FootprintResult::MapStamped;
}

#ifdef _DEBUG
const char* FootprintResultName(FootprintResult result)
{
	switch (result)
	{
	case FootprintResult::Initial: return "initial";
	case FootprintResult::Contact: return "contact";
	case FootprintResult::Landing: return "landing";
	case FootprintResult::Restep: return "restep";
	case FootprintResult::Held: return "held";
	case FootprintResult::Air: return "airborne";
	case FootprintResult::BodyGap: return "body gap";
	case FootprintResult::FootGap: return "foot gap";
	case FootprintResult::Outside: return "outside sand";
	case FootprintResult::Bone: return "missing pose";
	case FootprintResult::Disabled: return "disabled";
	case FootprintResult::Obstacle: return "obstacle";
	case FootprintResult::SameSpot: return "same spot";
	case FootprintResult::Sliding: return "slide / same plant";
	case FootprintResult::Interval: return "interval";
	case FootprintResult::Capacity: return "capacity";
	case FootprintResult::Slope: return "slope";
	case FootprintResult::Followed: return "active_follow";
	case FootprintResult::Recentered: return "active_recenter_after_slide";
	case FootprintResult::Restored: return "active_restored";
	case FootprintResult::Reused: return "active_reused_at_touchdown";
	case FootprintResult::Cleared: return "active_clear_suppressed";
	case FootprintResult::Edited: return "active_terrain_edit_suppressed";
	case FootprintResult::MapStamped: return "deformation_stamped";
	case FootprintResult::MapUnavailable: return "deformation_unavailable";
	}
	return "";
}
#endif

void SandFootprints::Track(SandField& field, Scene& scene, GameObject& actor, SkinmeshModel& model,
	FootprintActorState& state, const AnimBlendController& anim, FootprintBody body, FootprintKind kind, float dt)
{
	const auto root = actor.GetPosition();
	const auto flatHeading = actor.GetForward();
	const auto previousRoot = state.previousRoot;
	const float rootTravel = state.sampledRoot ? std::hypot(root.x - previousRoot.x, root.z - previousRoot.y) : 0.f;
	state.previousRoot = {root.x, root.z};
	state.sampledRoot = true;
	const float frameSeconds = std::clamp(dt, 0.f, .10f);
	const bool sand = field.GetSurfaceType() == SurfaceType::Sand;
	const float limit = settings_.contactTolerance;
	const float halfX = (field.GetnWidth() - 1) * field.GetCellSize() * .5f;
	const float halfZ = (field.GetnHeight() - 1) * field.GetCellSize() * .5f;
	const auto inside = [&](const XMFLOAT3& p) {
		return std::abs(p.x) <= halfX && std::abs(p.z) <= halfZ;
	};
	const bool canSupport = sand && inside(root) && !body.airborne;
	const float bodyGround = canSupport ? field.GetHeight(root) : 0.f;
	const bool bodyOnSand = canSupport && std::abs(root.y + body.groundOffset - bodyGround) <= .10f;

	// 静止と着地の実データではつま先・足首ともソケットが足裏より上にある。
	// 前足部と、足首の少し後ろに置いたかかとの近似点を個別に地形と比較する。
	if (settings_.rendering != rendering_ || settings_.rendering == FootprintRendering::DeformationMap)
		PrepareDeformation(field);
	const bool paintMap = rendering_ == FootprintRendering::DeformationMap;
	const bool monkey = kind == FootprintKind::Monkey;
	const auto method = paintMap ? FootprintMethod::SoleBox : settings_.method;
	const bool boxMethod = method == FootprintMethod::SoleBox;
	// 物理面の実際の進行方向の落差を利用する。接触判定の閾値と描画面の補正には触れない。
	const XMFLOAT3 previous{previousRoot.x,0.f,previousRoot.y};
	const bool downhill = paintMap && bodyOnSand && !monkey &&
		settings_.playerDownhill == PlayerDownhillPreset::ContactImprint &&
		rootTravel > std::max(.001f,.55f*frameSeconds) && rootTravel < .80f && inside(previous) &&
		field.GetHeight(previous) - bodyGround >= settings_.downhillGrade*rootTravel;
	const bool switching = state.method != method;
	state.method = method;
	const auto profileIndex = static_cast<size_t>(kind);
	const auto& profile = settings_.sole[profileIndex];
	const float enter = boxMethod ? profile.enter : (monkey ? .017f : .025f);
	const float exit = boxMethod ? std::max(enter, profile.exit) :
		enter + settings_.contactRise * (monkey ? .23f : .53f);
	const float correction = boxMethod && bodyOnSand ?
		.5f * std::clamp(field.GetFootprintDisplayHeight(root) - bodyGround, -.08f, .08f) : 0.f;
#ifdef _DEBUG
	const bool collectProbe = showDiagnostics;
	auto& recorder = FootprintRecording::Get();
	auto* actorTrace = recorder.Wants(kind) ? recorder.FindActor(actor) : nullptr;
	if (actorTrace)
	{
		actorTrace->tracked = true;
		actorTrace->call = "tracked";
		actorTrace->bodyOnSand = bodyOnSand;
		if (inside(root) && Finite(root))
		{
			actorTrace->rootPhysical = canSupport ? bodyGround : field.GetHeight(root);
			actorTrace->rootDisplay = field.GetFootprintDisplayHeight(root);
		}
	}
#else
	constexpr bool collectProbe = false;
#endif
	const auto world = actor.GetWorldMatrix();
	constexpr const char* ankles[]{ "mixamorig:LeftFoot", "mixamorig:RightFoot" };
	constexpr const char* toes[]{ "mixamorig:LeftToeBase", "mixamorig:RightToeBase" };
	for (int side = 0; side < 2; ++side)
	{
		auto& foot = state.feet[side];
		if (body.airborne) foot.flight = true;
		FootprintResult result = FootprintResult::Held;
		XMFLOAT3 sole = root;
		float gap = 0.f, travel = 0.f;
		bool measured = false;
		bool buried = false;
		uint16_t mask = 0;
#ifdef _DEBUG
		FootProbe* diagnostic = collectProbe && probeCount_ < probes_.size() ? &probes_[probeCount_++] : nullptr;
		if (diagnostic) { diagnostic->hasBox = false; diagnostic->hasReference = false; }
		auto* trace = actorTrace ? &actorTrace->feet[side] : nullptr;
		const char* decision = nullptr;
		if (trace)
		{
			trace->before = foot;
			if (const auto* mark = InspectMark(foot)) trace->markBefore = *mark;
			trace->enter = enter; trace->exit = exit;
			trace->penetration = boxMethod ? settings_.solePenetration : limit;
			trace->switched = switching;
			trace->sinceAttempt = time_ - foot.lastAttempt;
		}
#endif
		const auto report = [&] {
#ifndef _DEBUG
			(void)anim;
#else
			if (trace)
			{
				trace->after = foot;
				if (const auto* mark = InspectMark(foot)) trace->markAfter = *mark;
				trace->gap = gap; trace->measured = measured; trace->travel = travel;
				trace->bodyOnSand = bodyOnSand; trace->mask = mask; trace->correction = correction;
				trace->result = result; trace->decision = decision ? decision : FootprintResultName(result);
				recorder.SaveStampPosition(*actorTrace,side,*trace);
				actorTrace->markCount = marks_.size();
			}
			if (diagnostic)
			{
				auto& p = *diagnostic;
				p.decision = decision ? decision : FootprintResultName(result);
				if (const auto* mark = InspectMark(foot))
				{
					p.hasReference = true;
					p.referenceCenter = mark->center;
					p.referenceHeld = mark->held;
				}
				if (paintMap && foot.deformation.pressed && !foot.deformation.suppressed)
				{
					p.hasReference = p.referenceHeld = true;
					p.referenceCenter = foot.deformation.last.center;
				}
				p.position = sole; p.kind = kind; p.left = side == 0;
				p.down = foot.Down(); p.bodyOnSand = bodyOnSand; p.measured = measured;
				p.phase = foot.phase; p.result = result; p.gap = gap; p.travel = travel;
				p.generated = foot.generated; p.updated = foot.updated; p.finalized = foot.finalized;
				p.frame = anim.GetFrame(anim.Current()); p.nextFrame = anim.GetFrame(anim.Next());
				p.blend = anim.BlendRate(); p.animation = anim.Current();
				p.nextAnimation = anim.IsBlending() ? anim.Next() : std::string{};
				p.contactMask = mask; p.soleContact = ClassifySole(mask);
				p.heightCorrection = correction;
			}
#endif
		};
		const auto leave = [&](FootprintResult why) {
			UpdateContact(foot, 1.f, enter, exit);
			if (boxMethod) foot.suppress = FootprintResult::Held;
			foot.sampled = false;
			foot.penetrationMiss = false;
			foot.deformation.pressed = foot.deformation.continuous = foot.deformation.suppressed = false;
			ReleaseMark(foot);
			result = why;
			report();
		};

		const auto* socket = bodyOnSand || collectProbe ? model.GetBoneModelMatrix(ankles[side]) : nullptr;
#ifdef _DEBUG
		if (trace)
		{
			// 空中など本体条件で既存判定が骨を読まない場合にも、観測用の姿勢だけ残す。
			trace->ankle = BoneTrace(socket ? socket : model.GetBoneModelMatrix(ankles[side]),world);
			trace->toe = BoneTrace(model.GetBoneModelMatrix(toes[side]),world);
		}
#endif
		aiVector3D toe{};
		if (!socket || (!boxMethod && !model.GetBoneModelPosition(toes[side], toe)))
		{
			leave(!bodyOnSand ? (body.airborne ? FootprintResult::Air : FootprintResult::BodyGap) : FootprintResult::Bone);
			continue;
		}
		const auto a = XMVector3TransformCoord(XMVectorSet(socket->a4, socket->b4, socket->c4, 1), world);
		XMFLOAT3 heading, front, heel;
		if (!boxMethod)
		{
			const auto b = XMVector3TransformCoord(XMVectorSet(toe.x, toe.y, toe.z, 1), world);
			XMStoreFloat3(&sole, XMVectorLerp(a, b, .68f));
			XMStoreFloat3(&heading, b - a);
			heading.y = 0.f;
			if (heading.x * heading.x + heading.z * heading.z < .001f) heading = flatHeading;
			XMStoreFloat3(&heading, XMVector3Normalize(XMVectorSet(heading.x, 0, heading.z, 0)));
			XMStoreFloat3(&front, b);
			XMStoreFloat3(&heel, a);
			front.y -= monkey ? .010f : .012f;
			heel.x -= .035f * heading.x;
			heel.z -= .035f * heading.z;
			heel.y -= monkey ? .120f : .133f;
		}
		else
		{
			const auto box = MakeSoleBox(*socket, a, world, profile, profileIndex, side);
			const bool upright = XMVectorGetY(box.up) > .05f;
			XMStoreFloat3(&sole, box.bottom);
			XMStoreFloat3(&heading, XMVectorSetY(box.forward, 0));
			if (heading.x * heading.x + heading.z * heading.z < .001f) heading = flatHeading;
			XMStoreFloat3(&heading, XMVector3Normalize(XMVectorSet(heading.x, 0, heading.z, 0)));
			front = sole;
			gap = std::numeric_limits<float>::infinity();
#ifdef _DEBUG
			if (trace)
			{
				trace->box = true;
				trace->sampleCount = 9;
				XMStoreFloat3(&trace->boxAcross,box.across);
				XMStoreFloat3(&trace->boxUp,box.up);
				XMStoreFloat3(&trace->boxForward,box.forward);
			}
#endif
#ifdef _DEBUG
			if (diagnostic)
			{
				diagnostic->hasBox = true;
				diagnostic->validMask = diagnostic->boundaryMask = 0;
				for (int i = 0; i < 8; ++i)
					XMStoreFloat3(&diagnostic->corners[i], box.bottom +
						box.across * ((i & 1) ? .5f * profile.width : -.5f * profile.width) +
						box.forward * ((i & 2) ? .5f * profile.length : -.5f * profile.length) +
						box.up * ((i & 4) ? profile.thickness : 0.f));
			}
#endif
			// 底面内部の3×3を調べる。格子で近似し、描画面とのずれは最大4cmだけ補正する。
			for (int i = 0; i < 9; ++i)
			{
				XMFLOAT3 p;
				XMStoreFloat3(&p, box.bottom + box.across * ((i % 3 - 1) * .39f * profile.width) +
					box.forward * ((i / 3 - 1) * .42f * profile.length));
#ifdef _DEBUG
				if (diagnostic) diagnostic->samples[i] = p;
#endif
#ifdef _DEBUG
				if (trace) { trace->samples[i].point = p; trace->samples[i].result = "outside_or_invalid"; }
#endif
				if (!inside(p) || !Finite(p)) continue;
				const float surface = field.GetFootprintDisplayHeight(p);
				const float depth = p.y - surface + correction;
#ifdef _DEBUG
				if (trace)
				{
					const char* why = !upright ? "box_not_upright" : depth < -settings_.solePenetration ? "penetration" :
						!bodyOnSand ? "body_not_on_sand" : depth <= (foot.Down() ? exit : enter) ? "contact" : "above_threshold";
					trace->samples[i] = {p,field.GetHeight(p),surface,depth,why,true};
				}
#endif
				const uint16_t bit = static_cast<uint16_t>(1u << i);
#ifdef _DEBUG
				if (diagnostic)
				{
					diagnostic->validMask |= bit;
					diagnostic->surfacePoints[i] = {p.x,surface,p.z};
					if (depth >= -settings_.solePenetration && depth <= exit) diagnostic->boundaryMask |= bit;
				}
#endif
				if (!upright) continue;
				if (depth < -settings_.solePenetration)
				{
					buried = true;
					continue;
				}
				gap = std::min(gap, depth);
				if (bodyOnSand && depth <= (foot.Down() ? exit : enter)) mask |= bit;
			}
		}
#ifdef _DEBUG
		if (trace)
		{
			trace->pose = Finite(sole) && Finite(heading);
			trace->center = sole; trace->heading = heading;
		}
#endif
		if (!Finite(sole) || !inside(sole))
		{
			leave(FootprintResult::Outside);
			continue;
		}
		const auto sample = [&](const XMFLOAT3& point) {
			const float invalid = std::numeric_limits<float>::infinity();
			if (!inside(point)) return invalid;
			const float delta = point.y - field.GetHeight(point);
			return delta >= -limit ? delta : invalid;
		};
		if (!boxMethod) gap = std::min(sample(front), sample(heel));
#ifdef _DEBUG
		if (trace)
		{
			trace->centerInside = true;
			trace->physical = field.GetHeight(sole); trace->display = field.GetFootprintDisplayHeight(sole);
			if (!boxMethod)
			{
				trace->sampleCount = 2;
				const XMFLOAT3 points[]{front,heel};
				for (int i = 0; i < 2; ++i)
				{
					const auto& p = points[i];
					trace->samples[i] = {p,0,0,0,"outside_or_invalid",false};
					if (!inside(p) || !Finite(p)) continue;
					const float physical = field.GetHeight(p), depth = p.y-physical;
					const char* why = depth < -limit ? "penetration" : !bodyOnSand ? "body_not_on_sand" :
						depth <= (foot.Down() ? exit : enter) ? "contact" : "above_threshold";
					trace->samples[i] = {p,physical,field.GetFootprintDisplayHeight(p),depth,why,true};
				}
			}
		}
#endif
		measured = std::isfinite(gap);
		const auto distance = [](XMFLOAT2 lhs, XMFLOAT2 rhs) {
			return std::hypot(lhs.x - rhs.x, lhs.y - rhs.y);
		};
		const XMFLOAT2 position{sole.x, sole.z}, relative{sole.x - root.x, sole.z - root.z};
		const XMFLOAT2 bodyHeading{flatHeading.x, flatHeading.z};
		travel = foot.sampled && !switching ? distance(foot.lastSample, position) : 0.f;
		if (boxMethod && foot.clearVersion != clearVersion_)
		{
			// Clearの直前に接地していた場所だけは、同じ接地中にすぐ復元しない。
			foot.clearVersion = clearVersion_;
			if (foot.placed && foot.Down() && foot.sampled)
			{
				foot.suppress = FootprintResult::Cleared;
				foot.suppressionCenter = foot.lastSample;
			}
		}
		foot.lastSample = position;
		foot.sampled = true;
		if (!bodyOnSand)
		{
			leave(body.airborne ? FootprintResult::Air : FootprintResult::BodyGap);
			continue;
		}
		// 新規の足跡と、接地中に位置を変える足跡の下に砂より高い支持物がないか確認する。
		const auto blockedByObstacle = [&] {
			const float ground = field.GetHeight(sole);
			const Ray ray{{sole.x, std::max({front.y, ground, root.y + body.groundOffset}) + .1f, sole.z},
				{0.f, -1.f, 0.f}};
			RaycastHit hit{};
			return scene.Raycast(ray, ray.origin.y - ground + .02f, hit, &actor) &&
				hit.point.y > ground + .02f;
		};
		// 深く入ったサンプルしかないフレームでは凹みを動かさず、一度だけ接地状態を保留する。
		// 斜面を通過中に1フレームだけ全点がめり込み、同じ一歩が分割されるのを防ぐ。
		if (boxMethod && !switching && foot.Down() && !foot.penetrationMiss && buried && !measured)
		{
			foot.penetrationMiss = true;
			foot.deformation.continuous = false;
			foot.BreakTrace();
#ifdef _DEBUG
			decision = "single_frame_penetration_hold";
#endif
			if (auto* mark = FindMark(foot); mark && mark->held) mark->lastSupport = time_;
			result = FootprintResult::FootGap;
			report();
			continue;
		}
		foot.penetrationMiss = false;
		const bool began = UpdateContact(foot, gap, enter, exit);
#ifdef _DEBUG
		if (trace) trace->began = began;
#endif
		if (!boxMethod && switching && foot.Down() && foot.placed)
		{
			// 方式差による中心の移動を一歩として扱わず、既存の接地状態だけを引き継ぐ。
#ifdef _DEBUG
			decision = "method_switch_keep_contact";
#endif
			foot.anchor = position;
			foot.relativeAnchor = relative;
			foot.bodyHeading = bodyHeading;
			if (auto* mark = FindMark(foot); mark && mark->held) mark->lastSupport = time_;
			report();
			continue;
		}
		if (!foot.Down())
		{
			foot.deformation.pressed = foot.deformation.continuous = foot.deformation.suppressed = false;
			if (boxMethod) foot.suppress = FootprintResult::Held;
			ReleaseMark(foot);
			result = FootprintResult::FootGap;
			report();
			continue;
		}

		foot.highGap = began ? gap : std::max(foot.highGap, gap);
		const bool settling = foot.highGap >= .010f && foot.highGap - gap >= .009f && gap < foot.lastGap;
		foot.lastGap = gap;
		const float spacing = settings_.minimumSpacing;
		const float moved = distance(foot.anchor, position);
		const bool turned = foot.bodyHeading.x * bodyHeading.x + foot.bodyHeading.y * bodyHeading.y < .80f;
		const bool pivot = turned && moved >= std::max(.055f, spacing * .45f);
		const bool shifted = moved >= spacing && distance(foot.relativeAnchor, relative) >= spacing * .65f;
		// 走行中に支持脚が後方へ滑って見える区間では、同じ接地で足跡を増やさない。
		const bool weightTransfer = rootTravel <= .35f * frameSeconds && shifted && settling;
		const bool restep = !began && !switching && (pivot || weightTransfer) && gap <= enter &&
			travel >= settings_.minimumSpeed * frameSeconds;
#ifdef _DEBUG
		const bool retryCapacity = boxMethod && foot.lastResult == FootprintResult::Capacity;
#endif
#ifdef _DEBUG
		if (trace)
		{
			trace->anchorDistance = moved; trace->relativeTravel = distance(foot.relativeAnchor,relative);
			trace->pivot = pivot; trace->shifted = shifted; trace->settling = settling;
			trace->weightTransfer = weightTransfer; trace->restep = restep; trace->retryCapacity = retryCapacity;
		}
#endif
		if (boxMethod)
		{
			const bool canTrace = !began && !switching && std::popcount(mask) >= 3 &&
				rootTravel <= 2.f*frameSeconds;
			const SolePlant plant{sole,heading,relative,bodyHeading,kind,gap,mask,side == 0,began,restep,switching,canTrace,downhill};
			const auto prepare = [&](Mark& stamp) {
				if (blockedByObstacle()) return FootprintResult::Obstacle;
				auto center = sole;
				center.y = field.GetFootprintDisplayHeight(center);
				const auto normal = field.GetFootprintDisplayNormal(center);
				auto direction = heading;
				// 接平面へ沿わせても、上から見たときの足裏方向を保つ。
				if (normal.y >= .3f) direction.y = -(normal.x*heading.x + normal.z*heading.z)/normal.y;
				return PlaceMark(stamp,center,direction,normal) ? FootprintResult::Contact : FootprintResult::Slope;
			};
			const auto checkSpan = [&](const Mark& from, const Mark& to) {
				const XMFLOAT3 mid{.5f*(from.center.x+to.center.x),.5f*(from.center.y+to.center.y),.5f*(from.center.z+to.center.z)};
				if (std::abs(field.GetFootprintDisplayHeight(mid)-mid.y) > .04f) return false;
				const float ground = field.GetHeight(mid);
				const Ray ray{{mid.x,std::max(mid.y,ground)+.1f,mid.z},{0,-1,0}};
				RaycastHit hit{};
				return !scene.Raycast(ray,ray.origin.y-ground+.02f,hit,&actor) || hit.point.y <= ground+.02f;
			};
			result = paintMap ? PaintSole(foot,plant,frameSeconds,rootTravel,travel,prepare,checkSpan) :
				PlantSole(foot,plant,prepare,checkSpan);
			foot.lastResult = result;
			report();
			continue;
		}
		if (!began && !restep)
		{
			if (moved >= spacing)
			{
				ReleaseMark(foot);
				result = FootprintResult::Sliding;
#ifdef _DEBUG
				decision = "anchor_exceeds_follow_or_spacing";
#endif
			}
			else
			{
#ifdef _DEBUG
				decision = "continuous_contact_without_active_mark";
#endif
				if (auto* mark = FindMark(foot); mark && mark->held)
				{
					mark->lastSupport = time_;
#ifdef _DEBUG
					decision = "A_keeps_origin";
#endif
				}
				result = foot.lastResult;
			}
			report();
			continue;
		}
		if (restep && time_ - foot.lastAttempt < settings_.minimumInterval)
		{
			if (auto* mark = FindMark(foot); mark && mark->held) mark->lastSupport = time_;
			result = FootprintResult::Interval;
#ifdef _DEBUG
			decision = "restep_before_minimum_interval";
#endif
			report();
			continue;
		}

		const bool returningFromJump = foot.flight;
		const bool first = !foot.placed;
		const bool samePlace = !first && !returningFromJump && !pivot &&
			moved < std::max(.03f, spacing * .35f);
		foot.flight = false;
		foot.anchor = position;
		foot.relativeAnchor = relative;
		foot.bodyHeading = bodyHeading;
		foot.placed = true;
		foot.lastAttempt = time_;
		foot.highGap = gap;
		if (samePlace)
		{
			// 既に消えた足跡は復元しない。残っている同じ足跡だけ接地中へ戻す。
#ifdef _DEBUG
			decision = "same_spot_without_reusable_mark";
#endif
			if (auto* mark = FindMark(foot); mark && mark->afterEdit > 0.f)
			{
				dirty_ |= !mark->held;
				mark->held = true;
#ifdef _DEBUG
				decision = "same_spot_reused_previous_mark";
#endif
				mark->lastSupport = time_;
			}
			result = FootprintResult::SameSpot;
		}
		else
		{
			ReleaseMark(foot);
			foot.markId = 0;
			const auto profile = static_cast<size_t>(kind);
			if (!settings_.enabled || !settings_.actors[profile])
				result = FootprintResult::Disabled;
			else if (blockedByObstacle())
				result = FootprintResult::Obstacle;
			else
			{
				sole.y = field.GetFootprintDisplayHeight(sole);
				const auto normal = field.GetFootprintDisplayNormal(sole);
				Mark stamp{sole, {}, {}, kind, side == 0, time_};
				if (!PlaceMark(stamp,sole,heading,normal)) result = FootprintResult::Slope;
				else if (!MakeRoomForActive()) result = FootprintResult::Capacity;
				else
				{
					AppendActive(foot,stamp);
					result = returningFromJump ? FootprintResult::Landing :
						(first ? FootprintResult::Initial : (restep ? FootprintResult::Restep : FootprintResult::Contact));
				}
			}
		}
		switch (result)
		{
		case FootprintResult::Initial: case FootprintResult::Contact:
		case FootprintResult::Landing: case FootprintResult::Restep:
			foot.lastResult = FootprintResult::Held;
			break;
		default:
			foot.lastResult = result;
			break;
		}
		report();
	}
}



XMFLOAT2 SandFootprints::HalfSize(FootprintKind kind) const
{
	const auto size = settings_.size[static_cast<size_t>(kind)];
	XMFLOAT2 half{.5f*std::clamp(size.x,.08f,.60f),.5f*std::clamp(size.y,.10f,.85f)};
	if (settings_.shape != FootprintShape::Baseline)
	{
		// 比較形状の初期寸法を、実モデルから計測した足裏の輪郭に寄せる。
		const bool player = kind == FootprintKind::Player;
		half.x *= player ? .56f : 1.55f;
		half.y *= player ? .82f : 1.16f;
	}
	return half;
}

XMFLOAT4 SandFootprints::MarkBounds(const Mark& mark) const
{
	const auto half = HalfSize(mark.kind);
	float ex = 1.34f*(std::abs(mark.across.x)*half.x + std::abs(mark.forward.x)*half.y);
	float ez = 1.34f*(std::abs(mark.across.z)*half.x + std::abs(mark.forward.z)*half.y);
	if (!mark.trace) return {mark.center.x-ex,mark.center.z-ez,mark.center.x+ex,mark.center.z+ez};
	// 回転中も外接矩形からはみ出ないよう、区間の両端を足形の外接円で包む。
	const float radius = 1.34f*std::hypot(half.x,half.y);
	return {std::min(mark.center.x,mark.traceStart.x)-radius,std::min(mark.center.z,mark.traceStart.z)-radius,
		std::max(mark.center.x,mark.traceStart.x)+radius,std::max(mark.center.z,mark.traceStart.z)+radius};
}

void SandFootprints::TerrainEdited(SandField& field, int x0, int z0, int x1, int z1)
{
	if (settings_.rendering == FootprintRendering::DeformationMap)
	{
		PrepareDeformation(field);
		deformation_.TerrainEdited(field,x0,z0,x1,z1);
		return;
	}
	if (marks_.empty()) return;
	const int width = field.GetnWidth(), height = field.GetnHeight();
	const float cell = field.GetCellSize();
	const float halfX = (width - 1) * .5f, halfZ = (height - 1) * .5f;
	const auto& old = field.GetVertexBufferCPU();
	const auto& next = field.GetHeightBuffer();
	// 実際の高さ差をサンプルし、ブラシの外や高さ制限で変化しなかった地点を保護する。
	const auto difference = [&](float px, float pz) {
		const float gx = std::clamp(px / cell + halfX, 0.f, float(width - 1));
		const float gz = std::clamp(-pz / cell + halfZ, 0.f, float(height - 1));
		const int x = std::min(int(gx), width - 2), z = std::min(int(gz), height - 2);
		if (x + 1 < x0 || x > x1 || z + 1 < z0 || z > z1) return 0.f;
		const int i = z * width + x;
		const auto delta = [&](int v) { return std::abs(next[v] - old[v].Position.y); };
		return SandSurface::TriangleHeight(delta(i), delta(i + 1), delta(i + width),
			delta(i + width + 1), gx - x, gz - z);
	};
	for (auto& mark : marks_)
	{
		if (mark.afterEdit == 0.f) continue;
		const auto half = HalfSize(mark.kind);
		float change = 0.f;
		const int sections = mark.trace ? 3 : 1;
		for (int i = 0; i < sections; ++i)
		{
			const float t = .5f*i;
			const float x = std::lerp(mark.center.x,mark.traceStart.x,t);
			const float z = std::lerp(mark.center.z,mark.traceStart.z,t);
			change = std::max(change,difference(x,z));
			for (float side : {-1.f,1.f})
			{
				change = std::max(change,difference(x+side*half.x*mark.across.x,z+side*half.x*mark.across.z));
				change = std::max(change,difference(x+side*half.y*mark.forward.x,z+side*half.y*mark.forward.z));
			}
		}
		if (change < .0005f) continue;
		mark.beforeEdit = EditVisibility(mark);
		mark.afterEdit *= std::exp(-12.f * change);
		if (mark.afterEdit < .035f) mark.afterEdit = 0.f;
		mark.editTime = time_;
#ifdef _DEBUG
		FootprintRecording::Get().MarkEvent(mark,"terrain_edit",mark.afterEdit);
#endif
		dirty_ = true;
	}
}

bool SandFootprints::EnsureBuffers(ID3D11Device* device, bool useMap)
{
	if (!device || constantAllocationFailed_) return false;
	if (!constants_)
	{
		const D3D11_BUFFER_DESC desc{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
		if (FAILED(device->CreateBuffer(&desc, nullptr, constants_.GetAddressOf())))
		{
			constantAllocationFailed_ = true;
			return false;
		}
	}
	// 圧力場は t9 を参照する。個別印用のバッファは比較で個別印を選んだ時だけ確保する。
	if (useMap || markView_) return true;
	if (stampAllocationFailed_) return false;

	ComPtr<ID3D11Buffer> marks, tiles;
	ComPtr<ID3D11ShaderResourceView> markView, tileView;
	const auto createView = [&](UINT count, UINT stride, ID3D11Buffer** buffer, ID3D11ShaderResourceView** view) {
		const D3D11_BUFFER_DESC desc{count * stride, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0,
			D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride};
		D3D11_SHADER_RESOURCE_VIEW_DESC resource{};
		resource.Format = DXGI_FORMAT_UNKNOWN;
		resource.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
		resource.Buffer.NumElements = count;
		return SUCCEEDED(device->CreateBuffer(&desc, nullptr, buffer)) &&
			SUCCEEDED(device->CreateShaderResourceView(*buffer, &resource, view));
	};
	if (!createView(MaxMarks, sizeof(GpuMark), &marks, &markView) ||
		!createView(Tiles * Tiles, sizeof(tiles_[0]), &tiles, &tileView))
	{
		stampAllocationFailed_ = true;
		return false;
	}
	markBuffer_ = std::move(marks);
	tileBuffer_ = std::move(tiles);
	markView_ = std::move(markView);
	tileView_ = std::move(tileView);
	dirty_ = true;
	return true;
}

void SandFootprints::Upload(ID3D11DeviceContext* context)
{
	tiles_.fill({});
	bounds_ = {32.f, 32.f, -32.f, -32.f};
	const auto tile = [](float u) { return std::clamp(int(std::floor(u + 32.f)), 0, Tiles - 1); };
	const auto registerMark = [&](size_t index) {
		const auto& mark = marks_[index];
		const auto normal = XMVector3Cross(XMLoadFloat3(&mark.forward), XMLoadFloat3(&mark.across));
		XMFLOAT3 n;
		XMStoreFloat3(&n, normal);
		const float sx = -n.x / n.y, sz = -n.z / n.y;
		const auto half = HalfSize(mark.kind);
		const float halfWidth = half.x, halfLength = half.y;
		const XMFLOAT2 u{(mark.across.x + mark.across.y * sx) / halfWidth,
			(mark.across.z + mark.across.y * sz) / halfWidth};
		const XMFLOAT2 v{(mark.forward.x + mark.forward.y * sx) / halfLength,
			(mark.forward.z + mark.forward.y * sz) / halfLength};
		const float code = (mark.left ? -1.f : 1.f) * (mark.kind == FootprintKind::Player ? 1.f : 2.f);
		// 接地中はシェーダーの寿命フェードを開始させない。離地時に通常の生成時刻へ戻す。
		constexpr float heldBirth = 1e12f;
		gpuMarks_[index] = {
			{ mark.center.x, mark.center.z, u.x, u.y },
			{ v.x, v.y, mark.held ? heldBirth : mark.born, code },
			{ mark.editTime, mark.beforeEdit, mark.afterEdit, 0.f },
			mark.trace ? XMFLOAT4{mark.traceStart.x-mark.center.x,mark.traceStart.z-mark.center.z,mark.traceTurn,1.f} : XMFLOAT4{}
		};
		if (!settings_.actors[static_cast<size_t>(mark.kind)] ||
			(mark.trace && settings_.sliding != FootprintSliding::Continuous)) return;
		const auto b = MarkBounds(mark);
		bounds_.x = std::min(bounds_.x,b.x);
		bounds_.y = std::min(bounds_.y,b.y);
		bounds_.z = std::max(bounds_.z,b.z);
		bounds_.w = std::max(bounds_.w,b.w);
		for (int z = tile(b.y); z <= tile(b.w); ++z)
			for (int x = tile(b.x); x <= tile(b.z); ++x)
			{
				auto& entries = tiles_[z * Tiles + x];
				for (int slot = 0; slot < TileCapacity; ++slot)
				{
					const int shift = (slot % 2) * 16;
					if (((entries[slot / 2] >> shift) & 0xffffu) == 0u)
					{
						entries[slot / 2] |= static_cast<uint32_t>(index + 1) << shift;
						break;
					}
				}
			}
	};
	// 現在の凹みを全て先に登録し、その後に新しい確定済みの足跡から埋める。
	for (int tier : {0,1,2})
		for (size_t index = marks_.size(); index-- > 0;)
		{
			const auto& mark = marks_[index];
			if ((mark.held ? 0 : mark.trace ? 2 : 1) == tier) registerMark(index);
		}
	const D3D11_BOX markRange{0, 0, 0, static_cast<UINT>(marks_.size() * sizeof(GpuMark)), 1, 1};
	context->UpdateSubresource(markBuffer_.Get(), 0, &markRange, gpuMarks_.data(), 0, 0);
	context->UpdateSubresource(tileBuffer_.Get(), 0, nullptr, tiles_.data(), 0, 0);
	uploadedSizes_ = settings_.size;
	uploadedActors_ = settings_.actors;
	uploadedShape_ = settings_.shape;
	uploadedSliding_ = settings_.sliding;
	dirty_ = false;
}

#ifdef _DEBUG
void SandFootprints::ObserveDraw(const char* reason, bool bound, bool uploaded) const
{
	auto& recorder = FootprintRecording::Get();
	if (!recorder.HasFrame()) return;
	recorder.TerrainDraw(reason,marks_.size(),uploaded);
	const auto tile = [](float u) { return std::clamp(int(std::floor(u + 32.f)),0,Tiles-1); };
	for (auto& actor : recorder.FrameActors())
	{
		if (!actor.tracked) continue;
		for (auto& foot : actor.feet)
		{
			auto& d = foot.draw;
			d.id = foot.after.markId ? foot.after.markId : foot.before.markId;
			const auto* mark = InspectMark(foot.after.markId ? foot.after : foot.before);
			if (!mark) continue;
			d.exists = true;
			d.age = mark->held ? 0.f : time_ - mark->born;
			d.editVisibility = EditVisibility(*mark);
			d.speciesEnabled = settings_.actors[static_cast<size_t>(mark->kind)];
			if (!bound) continue;
			d.buffered = true;
			const auto b = MarkBounds(*mark);
			const auto index = static_cast<uint32_t>(mark-marks_.data()+1);
			const int cx = tile(mark->center.x), cz = tile(mark->center.z);
			// Upload済みのCPUタイル配列をそのまま読む。GPUリードバックや画素判定は不要。
			for (int z = tile(b.y); z <= tile(b.w); ++z)
				for (int x = tile(b.x); x <= tile(b.z); ++x)
				{
					++d.candidateTiles;
					for (const auto packed : tiles_[z*Tiles+x])
					{
						if ((packed & 0xffffu) != index && (packed >> 16u) != index) continue;
						++d.registeredTiles;
						d.centerTile |= x == cx && z == cz;
						break;
					}
				}
		}
	}
}
#endif

void SandFootprints::Bind(ID3D11Device* device, ID3D11DeviceContext* context, bool generated)
{
	const bool map = rendering_ == FootprintRendering::DeformationMap;
	const bool empty = map ? !deformation_.HasPressure() : marks_.empty();
	if (!generated || !settings_.enabled || empty ||
		(!settings_.actors[0] && !settings_.actors[1]) || !EnsureBuffers(device, map))
	{
#ifdef _DEBUG
		ObserveDraw(!generated ? "different_material" : !settings_.enabled ? "disabled" : empty ? "empty" :
			(!settings_.actors[0] && !settings_.actors[1]) ? "all_species_disabled" : "buffer_unavailable",false,false);
#endif
		return;
	}
	if (!map)
	{
		for (size_t i = 0; i < uploadedSizes_.size(); ++i)
			dirty_ |= uploadedSizes_[i].x != settings_.size[i].x || uploadedSizes_[i].y != settings_.size[i].y;
		dirty_ |= uploadedActors_ != settings_.actors || uploadedShape_ != settings_.shape ||
			uploadedSliding_ != settings_.sliding;
	}
	const bool uploadStamps = !map && dirty_;
	if (uploadStamps) Upload(context);
	const Constants data{
		{time_, settings_.lifetime, std::min(settings_.lifetime, settings_.fade), settings_.roughness},
		{settings_.depression, settings_.rim, settings_.actors[0] ? settings_.relief[0] : -1.f,
			settings_.actors[1] ? settings_.relief[1] : -1.f},
		{settings_.color, settings_.micro, settings_.ripple, settings_.glitter},
		map ? deformation_.Bounds() : bounds_,
		map ? XMFLOAT4{float(deformation_.Resolution()),deformation_.Extent().x,deformation_.Extent().y,settings_.mapDepth} : XMFLOAT4{},
		{static_cast<float>(settings_.shape),static_cast<float>(settings_.sliding),settings_.traceStrength,0.f},
		{std::clamp(settings_.shadeColor,0.f,.30f),std::clamp(settings_.shadeAo,0.f,.40f),0.f,0.f}
	};
	context->UpdateSubresource(constants_.Get(), 0, nullptr, &data, 0, 0);
	ID3D11Buffer* constant = constants_.Get();
	ID3D11ShaderResourceView* views[]{map ? nullptr : markView_.Get(),map ? nullptr : tileView_.Get(),map ? deformation_.View() : nullptr};
	context->PSSetConstantBuffers(7, 1, &constant);
	context->PSSetShaderResources(7, 3, views);
#ifdef _DEBUG
	ObserveDraw(map ? "deformation_bound" : "bound",true,uploadStamps);
#endif
}

void SandFootprints::Unbind(ID3D11DeviceContext* context) const
{
	if (!constants_) return;
	ID3D11Buffer* constant = nullptr;
	ID3D11ShaderResourceView* views[3]{};
	context->PSSetConstantBuffers(7, 1, &constant);
	context->PSSetShaderResources(7, 3, views);
}
#endif

