#include "GroundDust.h"
#include "CompiledShaderPath.h"
#include "Renderer.h"
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

using Microsoft::WRL::ComPtr;

namespace
{
	constexpr double step = 1.0 / 60.0;
	constexpr float dt = static_cast<float>(step);

	bool MeetsObstacle(const XMFLOAT3& from, const XMFLOAT3& to, float pad, float height,
		std::span<const GroundDustObstacle> obstacles)
	{
		for (const auto& box : obstacles)
		{
			if (std::max(from.y, to.y) + height < box.min.y ||
				std::min(from.y, to.y) - height > box.max.y) continue;
			float enter = 0.f, leave = 1.f;
			const auto overlaps = [&](float origin, float change, float min, float max)
			{
				if (std::abs(change) < .00001f) return origin >= min && origin <= max;
				float a = (min - origin) / change, b = (max - origin) / change;
				if (a > b) std::swap(a, b);
				enter = std::max(enter, a);
				leave = std::min(leave, b);
				return enter <= leave;
			};
			if (overlaps(from.x, to.x - from.x, box.min.x - pad, box.max.x + pad) &&
				overlaps(from.z, to.z - from.z, box.min.z - pad, box.max.z + pad)) return true;
		}
		return false;
	}

	float Fade(float t)
	{
		t = std::clamp(t, 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	XMFLOAT2 UnitHeading(XMFLOAT2 direction)
	{
		const float length = std::hypot(direction.x,direction.y);
		return length > .001f ? XMFLOAT2{direction.x/length,direction.y/length} : XMFLOAT2{1.f,0.f};
	}

	XMFLOAT2 TargetVelocity(const GroundDustEnvironment& environment, XMFLOAT2 along, XMFLOAT2 wind,
		const GroundDustMotion::Puff& puff)
	{
		switch (environment.movement.speed)
		{
		case GroundDustSpeed::Constant:
			return {along.x*environment.wind.speed,along.y*environment.wind.speed};
		case GroundDustSpeed::SmoothWind:
			return wind;
		case GroundDustSpeed::IndividualVariation:
			return {along.x*environment.wind.speed*puff.speed,along.y*environment.wind.speed*puff.speed};
		default:
			return {wind.x*puff.speed-wind.y*puff.drift,wind.y*puff.speed+wind.x*puff.drift};
		}
	}

	XMFLOAT2 DustDimensions(const GroundDustEnvironment& env)
	{
		return {env.dust.length*env.appearance.lengthScale,env.dust.height*env.appearance.heightScale};
	}

	float DustHalfLength(float length, const GroundDustMotion::Puff& puff)
	{
		return length * (puff.size * (1.f + .35f * puff.age / puff.lifetime)) * .5f;
	}

	bool Progressive(GroundDustDispersal mode)
	{
		return mode == GroundDustDispersal::ProgressiveFade || mode == GroundDustDispersal::ProgressiveScatter;
	}

	float SmoothedHeight(const GroundDustMotion::Height& height, float x, float z, float r)
	{
		return .5f * height(x,z) + .125f * (height(x-r,z) + height(x+r,z) + height(x,z-r) + height(x,z+r));
	}

	float RidgeLift(const GroundDustSettings& dust, GroundDustRidge ridge)
	{
		return ridge == GroundDustRidge::LegacyLift ? dust.lift :
			ridge == GroundDustRidge::ReducedLift ? dust.lift*.25f : 0.f;
	}

	GroundDustStop FollowLegacy(GroundDustMotion::Puff& p, XMFLOAT3& next, float target, float ground,
		const GroundDustSettings& dust, GroundDustRidge ridge)
	{
		const float clearance = next.y - target;
		if (!p.airborne && clearance > .25f)
		{
			p.airborne = true;
			if (ridge != GroundDustRidge::NoLift)
				p.velocity.y = std::max(0.f,p.velocity.y)+RidgeLift(dust,ridge);
		}
		if (p.airborne)
			p.velocity.y -= dust.gravity * dt;
		else
		{
			const float desired = std::clamp(-clearance * dust.follow, -1.1f, 5.f);
			p.velocity.y += (desired - p.velocity.y) * (1.f - std::exp(-10.f * dt));
		}
		next.y += p.velocity.y * dt;
		const float floor = ground + dust.clearance * .55f;
		if (floor - p.position.y > 1.4f) return GroundDustStop::GroundOverlap;
		if (next.y <= (p.airborne ? std::max(target, floor) : floor))
		{
			next.y = p.airborne ? std::max(target, floor) : floor;
			p.velocity.y = 0.f;
			p.airborne = false;
		}
		return GroundDustStop::None;
	}

	GroundDustStop ProbeSlope(GroundDustMotion::Puff& p, const XMFLOAT3& next, XMFLOAT2 axis, float ground,
		XMFLOAT2 bounds, const GroundDustEnvironment& environment, const GroundDustMotion::Height& height)
	{
		const auto& motion = environment.movement;
		const auto& dust = environment.dust;
		const float speed = std::hypot(p.velocity.x,p.velocity.z);
		const XMFLOAT2 heading = speed > .01f ? XMFLOAT2{p.velocity.x/speed,p.velocity.z/speed} : axis;
		const float distance = motion.slopeLimit == GroundDustSlopeLimit::LocalGrade ?
			std::min(.45f,motion.probeDistance) : motion.probeDistance;
		const float span = motion.samples == GroundDustTerrainSamples::Center ? 0.f :
			DustHalfLength(DustDimensions(environment).x,p);
		const auto sample = [&](float x, float z)
		{
			return height(std::clamp(x,-bounds.x,bounds.x),std::clamp(z,-bounds.y,bounds.y));
		};
		const float center = sample(next.x + heading.x*distance,next.z + heading.y*distance);
		float rise = center - ground;
		float top = center;
		const auto probeEnd = [&](float offset)
		{
			const float x = next.x + axis.x*offset, z = next.z + axis.y*offset;
			const float start = sample(x,z);
			const float end = sample(x + heading.x*distance,z + heading.y*distance);
			rise = std::max(rise,end-start);
			top = std::max(top,std::max(start,end));
			return start;
		};
		float tip = 1.f;
		if (span > 0.f)
		{
			const float front = probeEnd(span);
			if (motion.tipFade) tip = Fade((next.y-front-.02f)/.30f);
			if (motion.samples == GroundDustTerrainSamples::FrontCenterRear) probeEnd(-span);
		}
		p.frontFade += (tip-p.frontFade) * (1.f-std::exp(-12.f*dt));
		const float grade = rise / distance;
		p.grade = std::atan(grade);
		const bool tooSteep = motion.slopeLimit == GroundDustSlopeLimit::ClimbCapacity ?
			speed*grade > motion.maxRise : grade > std::tan(XMConvertToRadians(motion.slopeDegrees));
		const bool contactAhead = top >= next.y-dust.clearance*.3f;
		if (motion.slopeLimit != GroundDustSlopeLimit::Off && speed > .01f && tooSteep &&
			rise >= motion.slopeMinRise && contactAhead)
		{
			p.slopeSeconds += dt;
			if (p.slopeSeconds >= motion.slopeHold) return GroundDustStop::SteepSlope;
		}
		else p.slopeSeconds = 0.f;
		return GroundDustStop::None;
	}

	GroundDustStop FollowTerrain(GroundDustMotion::Puff& p, XMFLOAT3& next, float target, float ground,
		const GroundDustEnvironment& environment)
	{
		const auto& motion = environment.movement;
		const auto& dust = environment.dust;
		float error = target-next.y;
		float launch = 0.f;
		if (!p.airborne && error < -.25f)
		{
			launch = RidgeLift(dust,motion.ridge);
			p.airborne = true;
		}
		else if (error > -.15f) p.airborne = false;
		if (motion.follow == GroundDustFollow::WindPriority)
		{
			// 短い下りや小さな段差では一定高度を保ち、長い下りだけ緩やかに追う。
			error = error < 0.f ? std::min(0.f,error+.22f) : std::max(0.f,error-.06f);
		}
		const bool direct = motion.follow == GroundDustFollow::Direct;
		const float desired = std::clamp(error*(direct ? 1.f/dt : motion.strength),-motion.maxDescent,motion.maxRise);
		const float response = direct ? 1.f : 1.f-std::exp(-motion.response*dt);
		p.velocity.y = std::clamp(p.velocity.y+(desired-p.velocity.y)*response,-motion.maxDescent,motion.maxRise);
		if (launch > 0.f) p.velocity.y = std::min(motion.maxRise,std::max(0.f,p.velocity.y)+launch);
		next.y += p.velocity.y*dt;
		// 表面へ強制移動せず、中心が追従不能なら最後に有効だった位置で霧散する。
		if (next.y < ground+.025f) return GroundDustStop::GroundOverlap;
		p.separationSeconds = next.y-ground > motion.maxSeparation ? p.separationSeconds+dt : 0.f;
		if (p.separationSeconds >= .45f) return GroundDustStop::ExcessSeparation;
		return GroundDustStop::None;
	}

	void BeginDispersal(GroundDustMotion::Puff& puff, GroundDustStop reason, const GroundDustMovement& motion)
	{
		puff.blocked = true;
		puff.stop = reason;
		puff.stopEffect = motion.dispersal;
		puff.stopFadeRate = 1.f/motion.fadeSeconds;
		if (Progressive(motion.dispersal))
		{
			const bool scatter = motion.dispersal == GroundDustDispersal::ProgressiveScatter;
			puff.stopShape = {motion.sweepRate,scatter ? motion.scatterRange : 0.f,
				scatter ? motion.scatterDensity : 0.f,scatter ? motion.scatterLift : 0.f};
		}
	}

	void UpdateRibbon(GroundDustMotion::Puff& p, const GroundDustEnvironment& environment,
		XMFLOAT2 axis, XMFLOAT2 bounds, float centerHeight, const GroundDustMotion::Height& height)
	{
		auto& ribbon = p.ribbon;
		const auto& air = environment.airborne;
		const auto mode = environment.appearance.mode == GroundDustAppearanceMode::Baseline ? GroundDustAirMode::Off : air.mode;
		if (ribbon.mode != mode) { ribbon = {}; ribbon.mode = mode; }
		if (mode == GroundDustAirMode::Off) return;
		const float clearance = environment.dust.clearance;
		const float approach = 1.f-std::exp(-air.response*dt);
		const float centerGap = p.position.y-centerHeight-clearance;
		if (mode == GroundDustAirMode::Approximate)
		{
			// 中央の離隔だけで両端を下げる比較用。斜面の方向は推定しない。
			ribbon.approximate += (air.bend*Fade((centerGap-.12f)/.85f)-ribbon.approximate)*approach;
			return;
		}

		const float halfLength = DustHalfLength(DustDimensions(environment).x,p);
		const auto sampleEnd = [&](float side)
		{
			return height(std::clamp(p.position.x+axis.x*halfLength*side,-bounds.x,bounds.x),
				std::clamp(p.position.z+axis.y*halfLength*side,-bounds.y,bounds.y));
		};
		const std::array ground{sampleEnd(-1.f),centerHeight,sampleEnd(1.f)};
		if (mode == GroundDustAirMode::Dissolve)
		{
			for (size_t i = 0; i < ground.size(); ++i)
			{
				const float separation = p.position.y-ground[i];
				const float gap = separation-clearance;
				auto& airborneTime = ribbon.timeOffGround[i];
				auto& dissolve = ribbon.dissolve[i];
				if (dissolve == 0.f)
				{
					// 小さな起伏を除外し、判定境界の揺れで離隔タイマーが途切れないようにする。
					const float threshold = air.dissolveGap*(airborneTime > 0.f ? .80f : 1.f);
					airborneTime = gap >= threshold ? airborneTime+dt : 0.f;
					if (airborneTime >= air.dissolveDelay && airborneTime > 0.f)
						dissolve = std::min(1.f,dt/air.dissolveSeconds);
				}
				else
				{
					// 霧散が始まった砂は再接近しても筋に戻さない。
					dissolve = std::min(1.f,dissolve+dt/air.dissolveSeconds);
				}
				ribbon.alpha[i] = Fade((separation-.02f)/.22f);
			}
			ribbon.spread = air.spread;
			return;
		}
		std::array<float,3> localDrop{};
		float maxAir = 0.f;
		for (size_t i = 0; i < ground.size(); ++i)
		{
			const float gap = p.position.y-ground[i]-clearance;
			// 地面から先に離れた箇所だけ落差を取り込む。接近した箇所は滑らかに戻す。
			ribbon.timeOffGround[i] = std::clamp(ribbon.timeOffGround[i]+(gap > .14f ? dt : -2.f*dt),0.f,.45f);
			const float weight = Fade(ribbon.timeOffGround[i]/.33f);
			localDrop[i] = std::min(air.bend,std::max(0.f,gap)*.58f)*weight;
			maxAir = std::max(maxAir,weight*Fade((gap-.12f)/.65f));
		}
		// 全箇所が同じだけ離れた場合は共通分を引き、移動中心の高さを保つ。
		const float common = std::min({localDrop[0],localDrop[1],localDrop[2]});
		for (size_t i = 0; i < ground.size(); ++i)
		{
			const float wanted = localDrop[i]-common;
			ribbon.drop[i] += (wanted-ribbon.drop[i])*approach;
			const float safeDrop = std::max(0.f,p.position.y-ground[i]-.09f);
			ribbon.drop[i] = std::min({ribbon.drop[i],air.bend,safeDrop});
			ribbon.alpha[i] = Fade((p.position.y-ground[i]-ribbon.drop[i]-.02f)/.22f);
		}
		ribbon.spread += (air.spread*maxAir-ribbon.spread)*approach;
	}

	struct alignas(16) DustConstants
	{
		XMFLOAT4X4 inverseProjection;
		XMFLOAT4 depthParameters; // 画面サイズの逆数、交差を柔らかくする距離
		XMFLOAT4 fogColorDensity;
		XMFLOAT4 fogStart;
		XMFLOAT4 passOptions; // x: 深度フェード。yzw: 照明切替、可視化モード、不透明化。
		XMFLOAT4 appearance;
		XMFLOAT4 baseWindMode;
		XMFLOAT4 variation;
		XMFLOAT4 layers;
		XMFLOAT4 detail;
		XMFLOAT4 airAndLight;
		XMFLOAT4 tint;
	};
	static_assert(sizeof(DustConstants) == 240);
}

XMFLOAT2 EvaluateWind(XMFLOAT2 baseDirection, const WindSettings& wind, double seconds)
{
	const float t = static_cast<float>(seconds);
	const float length = std::hypot(baseDirection.x, baseDirection.y);
	if (length < .001f) return {};
	// 風紋用の基準ベクトルは変更せず、瞬間速度だけを算出する。
	const float gust = Fade((std::sin(t * .41f + 1.3f) - .55f) / .45f) * wind.gust;
	const float speed = std::max(0.f, wind.speed * (1.f + wind.variation * std::sin(t * .65f)) + gust);
	return {baseDirection.x / length * speed, baseDirection.y / length * speed};
}

GroundDustMovement MakeGroundDustMovement(GroundDustMovePreset preset)
{
	GroundDustMovement motion;
	if (preset == GroundDustMovePreset::Legacy) return motion;
	motion.ridge = GroundDustRidge::NoLift;
	motion.follow = GroundDustFollow::Smooth;
	if (preset == GroundDustMovePreset::DirectFollow)
	{
		motion.follow = GroundDustFollow::Direct;
		motion.maxRise = 4.f;
		motion.maxDescent = 2.f;
	}
	if (preset == GroundDustMovePreset::WindPriority || preset == GroundDustMovePreset::Combined)
	{
		motion.follow = GroundDustFollow::WindPriority;
		motion.speed = preset == GroundDustMovePreset::Combined ? GroundDustSpeed::SmoothWind : GroundDustSpeed::Constant;
		motion.maxDescent = .85f;
		motion.maxSeparation = 2.25f;
	}
	if (preset == GroundDustMovePreset::SlopeDissipation || preset == GroundDustMovePreset::Combined)
	{
		motion.slopeLimit = GroundDustSlopeLimit::LookAhead;
		motion.samples = GroundDustTerrainSamples::CenterFront;
		motion.dispersal = GroundDustDispersal::SpreadFade;
		motion.fadeSeconds = .5f;
		motion.tipFade = true;
	}
	return motion;
}

GroundDustAppearance MakeGroundDustAppearance(GroundDustLook look)
{
	GroundDustAppearance a;
	if (look == GroundDustLook::Baseline) return a;
	a.mode = look == GroundDustLook::Streamer ? GroundDustAppearanceMode::Streamer : GroundDustAppearanceMode::FlowingStreamer;
	if (look == GroundDustLook::Adjusted)
	{
		a.elongation = 1.10f; a.meander = .65f; a.flowSpeed = 1.20f; a.noiseScale = 1.50f;
		a.lengthScale = 3.50f/4.30f; a.heightScale = .90f/.76f; a.opacityScale = .40f/.31f;
	}
	else if (look == GroundDustLook::Irregular || look == GroundDustLook::Fragmented || look == GroundDustLook::Natural)
	{
		a.widthVariation = .54f; a.densityVariation = .62f; a.edgeVariation = .48f; a.individuality = .45f;
		a.fragmentation = look == GroundDustLook::Fragmented ? .82f : look == GroundDustLook::Natural ? .38f : 0.f;
	}
	if (look == GroundDustLook::Layered || look == GroundDustLook::Natural)
	{
		a.hazeOpacity = look == GroundDustLook::Layered ? .24f : .22f;
		a.coreDensity = .90f;
	}
	return a;
}

GroundDustAirborne MakeGroundDustAirborne(GroundDustAirPreset preset)
{
	switch (preset)
	{
	case GroundDustAirPreset::Approximate: return {GroundDustAirMode::Approximate,.48f,6.f,0.f};
	case GroundDustAirPreset::Soft: return {GroundDustAirMode::Sampled,.28f,5.f,0.f};
	case GroundDustAirPreset::Natural: return {GroundDustAirMode::Sampled,.55f,6.f,0.f};
	case GroundDustAirPreset::Strong: return {GroundDustAirMode::Sampled,.88f,7.f,0.f};
	case GroundDustAirPreset::Spread: return {GroundDustAirMode::Sampled,.55f,6.f,.38f};
	case GroundDustAirPreset::Fade: return {GroundDustAirMode::Dissolve,.50f,6.f,0.f,.35f,.20f,.72f};
	case GroundDustAirPreset::Scatter: return {GroundDustAirMode::Dissolve,.50f,6.f,.50f,.35f,.20f,.72f};
	case GroundDustAirPreset::QuickScatter: return {GroundDustAirMode::Dissolve,.50f,6.f,.62f,.34f,.13f,.48f};
	default: return {};
	}
}

GroundDustColor MakeGroundDustColor(GroundDustColorMode mode)
{
	switch (mode)
	{
	case GroundDustColorMode::Sand: return {mode,.88f,0.f};
	case GroundDustColorMode::LightSand: return {mode,.85f,.32f};
	case GroundDustColorMode::Dust: return {mode,.70f,.20f};
	case GroundDustColorMode::Custom: return {mode};
	default: return {};
	}
}

bool ParseGroundDustHex(std::string_view text, XMFLOAT3& color)
{
	if (text.size() != 7 || text.front() != '#') return false;
	unsigned value = 0;
	for (const auto c : text.substr(1))
	{
		const auto digit = std::string_view("0123456789abcdef").find(c >= 'A' && c <= 'F' ? c+('a'-'A') : c);
		if (digit == std::string_view::npos) return false;
		value = value*16+static_cast<unsigned>(digit);
	}
	color = {static_cast<float>(value >> 16)/255.f,static_cast<float>((value >> 8)&255)/255.f,
		static_cast<float>(value&255)/255.f};
	return true;
}

GroundDustLighting MakeGroundDustLighting(GroundDustLightMode mode)
{
	switch (mode)
	{
	case GroundDustLightMode::AmbientBalanced: return {mode,.38f};
	case GroundDustLightMode::SoftShadow: return {mode,.48f};
	case GroundDustLightMode::SimpleScattering: return {mode,.45f};
	default: return {};
	}
}

void SetGroundDustDispersal(GroundDustMovement& motion, GroundDustDispersal effect)
{
	motion.dispersal = effect;
	motion.fadeSeconds = effect == GroundDustDispersal::Fade ? .40f : .50f;
	motion.sweepRate = effect == GroundDustDispersal::ProgressiveFade ? .85f : 1.f;
	motion.scatterRange = .70f;
	motion.scatterDensity = .25f;
	motion.scatterLift = .12f;
}

void SetGroundDustMovePreset(GroundDustMovement& motion, GroundDustMovePreset preset)
{
	auto chosen = MakeGroundDustMovement(preset);
	// 霧散の比較設定は移動プリセットと独立させる。
	chosen.dispersal = motion.dispersal;
	chosen.fadeSeconds = motion.fadeSeconds;
	chosen.sweepRate = motion.sweepRate;
	chosen.scatterRange = motion.scatterRange;
	chosen.scatterDensity = motion.scatterDensity;
	chosen.scatterLift = motion.scatterLift;
	motion = chosen;
}

void SetGroundDustPresence(GroundDustSettings& dust, GroundDustPresence preset)
{
	constexpr float opacity[]{.28f,.33f,.39f}, rate[]{5.f,6.5f,8.f};
	const auto i = static_cast<size_t>(preset);
	dust.opacity = opacity[i];
	dust.spawnRate = rate[i];
}

void ApplyGroundDustFinish(GroundDustEnvironment& environment, GroundDustFinish preset)
{
	struct Finish
	{
		GroundDustColor color;
		GroundDustLighting light;
		float opacity, core, densityVariation, hazeOpacity, hazeSpread;
	};
	constexpr Finish finishes[]{
		{{GroundDustColorMode::Dust,.74f,.17f},{GroundDustLightMode::AmbientBalanced,.30f},.30f,.90f,.53f,.17f,1.35f},
		{{GroundDustColorMode::Dust,.73f,.23f},{GroundDustLightMode::AmbientBalanced,.44f},.39f,1.06f,.58f,.25f,1.46f},
		{{GroundDustColorMode::LightSand,.78f,.50f},{GroundDustLightMode::AmbientBalanced,.85f},.51f,1.21f,.60f,.29f,1.45f},
		{{GroundDustColorMode::Dust,.77f,.30f},{GroundDustLightMode::SimpleScattering,.56f},.45f,1.16f,.78f,.25f,1.46f},
		{{GroundDustColorMode::LightSand,.80f,.32f},{GroundDustLightMode::SoftShadow,.44f},.52f,1.26f,.65f,.34f,1.60f}
	};
	const auto& chosen = finishes[static_cast<size_t>(preset)];
	// 風、地形追従、長さ、離地霧散を保ち、画面に見える濃淡だけを調整する。
	const auto customColor = environment.color.custom;
	environment.color = chosen.color;
	environment.color.custom = customColor;
	environment.lighting = chosen.light;
	environment.dust.opacity = chosen.opacity;
	auto& appearance = environment.appearance;
	appearance.coreDensity = chosen.core;
	appearance.densityVariation = chosen.densityVariation;
	appearance.hazeOpacity = chosen.hazeOpacity;
	appearance.hazeSpread = chosen.hazeSpread;
}

void ApplyGroundDustLookPreset(GroundDustEnvironment& environment, GroundDustFinish preset)
{
	SetGroundDustMovePreset(environment.movement,GroundDustMovePreset::Combined);
	environment.appearance = MakeGroundDustAppearance(GroundDustLook::Natural);
	environment.airborne = MakeGroundDustAirborne(GroundDustAirPreset::Scatter);
	ApplyGroundDustFinish(environment,preset);
}

void ApplyGroundDustPresentation(GroundDustEnvironment& environment, GroundDustPresentation preset)
{
	constexpr GroundDustLook looks[]{GroundDustLook::Flowing,GroundDustLook::Irregular,
		GroundDustLook::Natural,GroundDustLook::Natural};
	const auto i = static_cast<size_t>(preset);
	environment.appearance = MakeGroundDustAppearance(looks[i]);
	if (preset == GroundDustPresentation::Current)
	{
		environment.dust.opacity = .31f;
		environment.dust.spawnRate = 8.f;
	}
	else SetGroundDustPresence(environment.dust,static_cast<GroundDustPresence>(i-1));
	environment.dust.enabled = true;
	constexpr GroundDustAirPreset air[]{GroundDustAirPreset::Off,GroundDustAirPreset::Soft,
		GroundDustAirPreset::Natural,GroundDustAirPreset::Spread};
	constexpr GroundDustColorMode color[]{GroundDustColorMode::Legacy,GroundDustColorMode::LightSand,
		GroundDustColorMode::Dust,GroundDustColorMode::Dust};
	constexpr GroundDustLightMode light[]{GroundDustLightMode::Legacy,GroundDustLightMode::AmbientBalanced,
		GroundDustLightMode::AmbientBalanced,GroundDustLightMode::SimpleScattering};
	environment.airborne = MakeGroundDustAirborne(air[i]);
	const auto customColor = environment.color.custom;
	environment.color = MakeGroundDustColor(color[i]);
	environment.color.custom = customColor;
	environment.lighting = MakeGroundDustLighting(light[i]);
	const GroundDustMovement defaults;
	auto& movement = environment.movement;
	movement.dispersal = preset == GroundDustPresentation::Current ? GroundDustDispersal::SpreadFade :
		preset == GroundDustPresentation::Subtle ? GroundDustDispersal::ProgressiveFade : GroundDustDispersal::ProgressiveScatter;
	movement.fadeSeconds = preset == GroundDustPresentation::StrongWind ? .70f : .50f;
	movement.sweepRate = defaults.sweepRate;
	movement.scatterRange = defaults.scatterRange;
	movement.scatterDensity = defaults.scatterDensity;
	movement.scatterLift = defaults.scatterLift;
}

void GroundDustMotion::Update(float elapsed, XMFLOAT2 direction, const GroundDustEnvironment& environment,
	XMFLOAT2 halfExtent, const Height& height, std::span<const GroundDustObstacle> obstacles)
{
	if (!environment.dust.enabled)
	{
		count_ = 0;
		spawnCarry_ = 0.f;
	}
	accumulator_ += std::clamp(static_cast<double>(elapsed), 0.0, .2);
	while (accumulator_ + 1.e-8 >= step)
	{
		accumulator_ -= step;
		++ticks_;
		if (environment.dust.enabled) Step(direction, environment, halfExtent, height, obstacles);
	}
}

void GroundDustMotion::Step(XMFLOAT2 direction, const GroundDustEnvironment& environment,
	XMFLOAT2 halfExtent, const Height& height, std::span<const GroundDustObstacle> obstacles)
{
	const auto& dust = environment.dust;
	const auto& motion = environment.movement;
	const auto dimensions = DustDimensions(environment);
	const auto wind = EvaluateWind(direction, environment.wind, Time());
	const auto axis = UnitHeading(direction);
	const bool legacy = motion.follow == GroundDustFollow::Legacy;
	const float smoothingRadius = legacy ? .48f : std::clamp(motion.probeDistance*.4f,.16f,.80f);
	const float speedApproach = motion.speed == GroundDustSpeed::Constant ? 1.f :
		(1.f-std::exp(-(motion.speed == GroundDustSpeed::SmoothWind ? 1.15f : 2.5f)*dt));
	for (size_t i = 0; i < count_;)
	{
		auto& p = puffs_[i];
		p.age += dt;
		if (p.blocked)
		{
			p.wallFade -= p.stopFadeRate*dt;
			p.verticalStep = p.stopEffect == GroundDustDispersal::UpwardScatter ?
				std::min(.42f,.20f*p.stopFadeRate)*Fade(p.wallFade) : 0.f;
			p.position.y += p.verticalStep*dt;
		}
		if (p.age >= p.lifetime || p.wallFade <= 0.f)
		{
			p = puffs_[--count_];
			continue;
		}
		++i;
		if (p.blocked) continue;

		const auto velocity = TargetVelocity(environment,axis,wind,p);
		p.velocity.x += (velocity.x-p.velocity.x)*speedApproach;
		p.velocity.z += (velocity.y-p.velocity.z)*speedApproach;
		XMFLOAT3 next{p.position.x + p.velocity.x*dt, p.position.y, p.position.z + p.velocity.z*dt};
		if (std::abs(next.x) >= halfExtent.x || std::abs(next.z) >= halfExtent.y)
		{
			BeginDispersal(p,GroundDustStop::Bounds,motion);
			continue;
		}

		const float ground = height(next.x,next.z);
		GroundDustStop reason = GroundDustStop::None;
		if (!legacy || motion.slopeLimit != GroundDustSlopeLimit::Off ||
			motion.samples != GroundDustTerrainSamples::Center)
			reason = ProbeSlope(p,next,axis,ground,halfExtent,environment,height);
		else
			p.frontFade = 1.f;
		if (reason == GroundDustStop::SteepSlope && Progressive(motion.dispersal) &&
			environment.appearance.mode != GroundDustAppearanceMode::Baseline)
		{
			// 予測した斜面まで描画先端が近づいてから崩す。中心のめり込み判定は引き続き毎ステップ行う。
			const float tip = DustHalfLength(dimensions.x,p)*.90f;
			const float tx = std::clamp(next.x+axis.x*tip,-halfExtent.x,halfExtent.x);
			const float tz = std::clamp(next.z+axis.y*tip,-halfExtent.y,halfExtent.y);
			if (next.y-height(tx,tz) > dust.clearance*.45f) reason = GroundDustStop::None;
		}
		if (reason == GroundDustStop::None)
		{
			const float target = SmoothedHeight(height,next.x,next.z,smoothingRadius)+dust.clearance;
			reason = legacy ? FollowLegacy(p,next,target,ground,dust,motion.ridge) :
				FollowTerrain(p,next,target,ground,environment);
		}
		if (reason == GroundDustStop::None &&
			MeetsObstacle(p.position,next,dimensions.x*p.size*.70f,dimensions.y*p.size,obstacles))
			reason = GroundDustStop::Obstacle;
		if (reason != GroundDustStop::None)
		{
			BeginDispersal(p,reason,motion);
			p.verticalStep = 0.f;
			continue;
		}
		p.verticalStep = (next.y-p.position.y)/dt;
		p.position = next;
		if (environment.airborne.mode != GroundDustAirMode::Off || p.ribbon.mode != GroundDustAirMode::Off)
			UpdateRibbon(p,environment,axis,halfExtent,ground,height);
		if (p.ribbon.mode == GroundDustAirMode::Dissolve &&
			std::all_of(p.ribbon.dissolve.begin(),p.ribbon.dissolve.end(),[](float v){ return v >= 1.f; }))
		{
			p = puffs_[--count_];
			--i;
		}
	}

	spawnCarry_ += dust.spawnRate * dt;
	while (spawnCarry_ >= 1.f)
	{
		spawnCarry_ -= 1.f;
#ifdef SAND_MATERIAL_COMPARISON
		++spawns_.attempts;
#endif
		if (count_ == maxPuffs)
		{
#ifdef SAND_MATERIAL_COMPARISON
			++spawns_.capacity;
#endif
			continue;
		}
		const float margin = dimensions.x * .70f;
		if (halfExtent.x <= margin || halfExtent.y <= margin)
		{
#ifdef SAND_MATERIAL_COMPARISON
			++spawns_.bounds;
#endif
			continue;
		}
		const auto unit = [&] { return std::generate_canonical<float, 24>(random_); };
		Puff p{};
		bool found = false;
		// 建物に重なった候補だけ再抽選する。1回の発生枠から増える砂煙は最大1つ。
		for (int candidate = 0; candidate < 4; ++candidate)
		{
			p.position.x = (2.f * unit() - 1.f) * (halfExtent.x - margin);
			p.position.z = (2.f * unit() - 1.f) * (halfExtent.y - margin);
			p.position.y = std::max(SmoothedHeight(height,p.position.x,p.position.z,.48f) + dust.clearance,
				height(p.position.x,p.position.z) + dust.clearance * .55f);
			p.size = .73f + .54f * unit();
			if (!MeetsObstacle(p.position,p.position,dimensions.x*p.size*.70f,dimensions.y*p.size,obstacles))
			{
				found = true;
				break;
			}
#ifdef SAND_MATERIAL_COMPARISON
			++spawns_.blockedCandidates;
#endif
		}
		if (!found)
		{
#ifdef SAND_MATERIAL_COMPARISON
			++spawns_.obstacle;
#endif
			continue;
		}
		p.lifetime = dust.lifetime * (.77f + .46f * unit());
		p.opacity = .70f + .30f * unit();
		p.seed = 97.f * unit();
		p.speed = .78f + .44f * unit();
		p.drift = (2.f * unit() - 1.f) * .16f;
		const auto velocity = TargetVelocity(environment,axis,wind,p);
		p.velocity = {velocity.x,0.f,velocity.y};
		puffs_[count_++] = p;
#ifdef SAND_MATERIAL_COMPARISON
		++spawns_.spawned;
#endif
	}
}

#ifdef SAND_MATERIAL_COMPARISON
GroundDustSpawnResult GroundDustMotion::ForceSpawnInView(FXMMATRIX view, CXMMATRIX projection, XMFLOAT2 direction,
	const GroundDustEnvironment& environment, XMFLOAT2 halfExtent, const Height& height,
	std::span<const GroundDustObstacle> obstacles)
{
	using Result = GroundDustSpawnResult;
	const auto& dust = environment.dust;
	const auto dimensions = DustDimensions(environment);
	if (!dust.enabled) return Result::Disabled;
	if (count_ == maxPuffs) return Result::Capacity;
	const auto inverseView = XMMatrixInverse(nullptr, view);
	const auto inverseProjection = XMMatrixInverse(nullptr, projection);
	const auto eye = inverseView.r[3];
	bool blocked = false;
	// 画面中央から下側へ砂面を探す。建物に重なる場合は左右の候補も試す。
	for (const float screenY : {0.f,-.3f,-.58f,-.83f})
	{
		for (const float screenX : {0.f,-.42f,.42f})
		{
			const auto ray = XMVector3Normalize(XMVector3TransformNormal(
				XMVector3TransformCoord(XMVectorSet(screenX,screenY,1.f,1.f), inverseProjection), inverseView));
			if (XMVectorGetY(ray) >= 0.f) continue;
			for (float distance = 3.5f; distance <= 24.f; distance += .25f)
			{
				Puff p{};
				XMStoreFloat3(&p.position, eye + ray * distance);
				if (std::abs(p.position.x) >= halfExtent.x || std::abs(p.position.z) >= halfExtent.y) continue;
				const float ground = height(p.position.x,p.position.z);
				if (p.position.y > ground + dust.clearance || p.position.y < ground - .5f) continue;
				p.position.y = ground + dust.clearance;
				if (MeetsObstacle(p.position,p.position,dimensions.x*.70f,dimensions.y,obstacles))
				{
					blocked = true;
					break;
				}
				const auto wind = EvaluateWind(direction,environment.wind,Time());
				p.age = 1.15f;
				p.lifetime = dust.lifetime + p.age;
				p.size = p.opacity = p.speed = 1.f;
				const auto velocity = TargetVelocity(environment,UnitHeading(direction),wind,p);
				p.velocity = {velocity.x,0.f,velocity.y};
				p.seed = static_cast<float>((ticks_ + count_) % 97);
				puffs_[count_++] = p;
				return Result::Spawned;
			}
		}
	}
	return blocked ? Result::Obstacle : Result::NoGroundInView;
}
#endif

bool GroundDustPass::Prepare(ID3D11Device* device)
{
	if (attempted_) return constants_ != nullptr;
	if (!device)
	{
		setupStatus_ = "No D3D11 device";
		return false;
	}
	attempted_ = true;
	const auto read = [](const char* path)
	{
		std::ifstream stream(CompiledShaderPath(path),std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
	};
	const auto vs = read("Shader/groundDustVS.cso"), ps = read("Shader/groundDustPS.cso");
	if (vs.empty() || ps.empty())
	{
		setupStatus_ = vs.empty() ? "Cannot read Shader/groundDustVS.cso" : "Cannot read Shader/groundDustPS.cso";
		OutputDebugStringA(setupStatus_);
		OutputDebugStringA("\n");
		return false;
	}
	const D3D11_INPUT_ELEMENT_DESC inputs[]{
		{"DUST_POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
		{"DUST_SHAPE",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
		{"DUST_DIRECTION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32,D3D11_INPUT_PER_INSTANCE_DATA,1},
		{"DUST_DISPERSAL",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,48,D3D11_INPUT_PER_INSTANCE_DATA,1},
		{"DUST_RIBBON_DROP",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,64,D3D11_INPUT_PER_INSTANCE_DATA,1},
		{"DUST_RIBBON_ALPHA",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,80,D3D11_INPUT_PER_INSTANCE_DATA,1},
	};
	D3D11_BLEND_DESC blend{};
	blend.RenderTarget[0] = {TRUE,D3D11_BLEND_SRC_ALPHA,D3D11_BLEND_INV_SRC_ALPHA,D3D11_BLEND_OP_ADD,
		D3D11_BLEND_ONE,D3D11_BLEND_ZERO,D3D11_BLEND_OP_ADD,
		D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE};
	D3D11_RASTERIZER_DESC rasterizer{};
	rasterizer.FillMode = D3D11_FILL_SOLID;
	rasterizer.CullMode = D3D11_CULL_NONE;
	rasterizer.DepthClipEnable = TRUE;
	const D3D11_BUFFER_DESC cb{sizeof(DustConstants),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
#ifdef SAND_MATERIAL_COMPARISON
	D3D11_DEPTH_STENCIL_DESC noDepth{};
	noDepth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	noDepth.DepthFunc = D3D11_COMPARISON_ALWAYS;
#endif
	const char* failed = nullptr;
	if (FAILED(device->CreateVertexShader(vs.data(),vs.size(),nullptr,&vertex_))) failed = "Create dust vertex shader";
	else if (FAILED(device->CreatePixelShader(ps.data(),ps.size(),nullptr,&pixel_))) failed = "Create dust pixel shader";
	else if (FAILED(device->CreateInputLayout(inputs, ARRAYSIZE(inputs),vs.data(),vs.size(),&layout_))) failed = "Create dust input layout";
	else if (FAILED(device->CreateBlendState(&blend,&blend_))) failed = "Create dust blend state";
	else if (FAILED(device->CreateRasterizerState(&rasterizer,&rasterizer_))) failed = "Create dust rasterizer state";
#ifdef SAND_MATERIAL_COMPARISON
	else if (FAILED(device->CreateDepthStencilState(&noDepth,&noDepthTest_))) failed = "Create diagnostic depth state";
#endif
	else if (FAILED(device->CreateBuffer(&cb,nullptr,&constants_))) failed = "Create dust constant buffer";
	else if (!instances_.Ensure(device, static_cast<UINT>(GroundDustMotion::maxPuffs))) failed = "Create dust instance buffer";
	if (failed)
	{
		*this = {};
		attempted_ = true;
		setupStatus_ = failed;
		OutputDebugStringA(setupStatus_);
		OutputDebugStringA("\n");
		return false;
	}
	setupStatus_ = "Ready";
	return true;
}

void GroundDustPass::Draw(ID3D11DeviceContext* context, const SceneDepth& depth, FXMMATRIX view, CXMMATRIX projection,
	const GroundDustMotion& motion, const GroundDustEnvironment& environment, XMFLOAT2 baseWind, const DistanceFogSettings* fog,
#ifdef SAND_MATERIAL_COMPARISON
	const GroundDustDebugOptions& debug,
#endif
	XMFLOAT3 sandColor)
{
#ifdef SAND_MATERIAL_COMPARISON
	ResetDrawCounts("No living puffs");
#endif
	if (motion.Puffs().empty()) return;
	if (!constants_ || !context || !depth.Writable())
	{
#ifdef SAND_MATERIAL_COMPARISON
		drawCounts_.status = "Dust resources or writable depth missing";
#endif
		return;
	}
	const bool canSampleDepth = depth.ReadOnly() && depth.ShaderView();
#ifdef SAND_MATERIAL_COMPARISON
	const bool useSoft = canSampleDepth && !debug.disableSoft && !debug.markers;
	const bool markers = debug.markers;
	drawCounts_.softActive = useSoft;
#else
	const bool useSoft = canSampleDepth;
	constexpr bool markers = false;
#endif
	const auto& dust = environment.dust;
	const auto& appearance = environment.appearance;
	const auto dimensions = DustDimensions(environment);
	const bool streamer = appearance.mode != GroundDustAppearanceMode::Baseline;
	const auto airMode = streamer ? environment.airborne.mode : GroundDustAirMode::Off;
	struct Sorted { Instance instance; float z; };
	std::array<Sorted, GroundDustMotion::maxPuffs> sorted;
	UINT count = 0;
	for (const auto& puff : motion.Puffs())
	{
		const auto camera = XMVector3TransformCoord(XMLoadFloat3(&puff.position),view);
		const float z = XMVectorGetZ(camera);
		const float distance = XMVectorGetX(XMVector3Length(camera));
		const float scale = puff.size * (1.f + .35f * puff.age / puff.lifetime);
		const float spread = puff.blocked && puff.stopEffect == GroundDustDispersal::SpreadFade ?
			1.f + .65f * Fade(1.f-puff.wallFade) : 1.f;
		const bool progressive = puff.blocked && Progressive(puff.stopEffect);
		const float progress = progressive ? std::clamp(1.f-puff.wallFade,0.f,1.f) : -1.f;
		const float sweep = progressive ? std::pow(progress,1.f/puff.stopShape.x) : 0.f;
		const float lift = streamer && progressive ?
			puff.stopShape.w*Fade(progress/.38f)*Fade((1.f-progress)/.29f) : 0.f;
		const float length = DustHalfLength(dimensions.x,puff)*2.f, height = dimensions.y * scale * spread;
		const auto clip = XMVector4Transform(XMVectorSetW(camera,1.f),projection);
		const float w = XMVectorGetW(clip);
		const float px = std::abs(XMVectorGetX(projection.r[0])), py = std::abs(XMVectorGetY(projection.r[1]));
		const float halfWidth = std::min(length*.24f,height*.90f / appearance.elongation);
		// 筋の奥行き方向の広がりも含める。従来ビルボードでは画面XYの外接矩形を使用する。
		const bool ribbonActive = airMode == puff.ribbon.mode && airMode != GroundDustAirMode::Off;
		const float bend = ribbonActive ? std::max({puff.ribbon.drop[0],puff.ribbon.drop[1],
			puff.ribbon.drop[2],puff.ribbon.approximate}) : 0.f;
		const auto& ribbonData = airMode == GroundDustAirMode::Dissolve ? puff.ribbon.dissolve : puff.ribbon.drop;
		const float radius = streamer ? std::hypot(length*.5f,halfWidth)+lift+bend : 0.f;
		const float dx = streamer ? radius * std::hypot(px,1.f) : length*.5f*px;
		const float dy = streamer ? radius * std::hypot(py,1.f) : height*.72f*py;
		const float pz = XMVectorGetZ(projection.r[2]), pw = XMVectorGetW(projection.r[2]);
		if (w <= -radius || XMVectorGetZ(clip) < -radius*std::abs(pz) ||
			XMVectorGetZ(clip) > w + radius*std::abs(pz-pw) ||
			std::abs(XMVectorGetX(clip)) > w + dx || std::abs(XMVectorGetY(clip)) > w + dy)
		{
#ifdef SAND_MATERIAL_COMPARISON
			++drawCounts_.outsideView;
#endif
			continue;
		}
#ifdef SAND_MATERIAL_COMPARISON
		++drawCounts_.inView;
#endif
		if (!markers && (z < 1.1f || distance > 82.f))
		{
#ifdef SAND_MATERIAL_COMPARISON
			++drawCounts_.distanceCulled;
#endif
			continue;
		}
		const float fade = Fade(puff.age / 1.15f) * Fade((puff.lifetime - puff.age) / 1.8f) *
			Fade((distance - 2.5f) / 3.f) * Fade((82.f - distance) / 21.f);
		const float opacity = std::min(.55f,dust.opacity*appearance.opacityScale);
		const float alpha = opacity * puff.opacity * (progressive ? 1.f : std::max(0.f,puff.wallFade)) * fade / spread;
		if (!markers && alpha < .002f)
		{
#ifdef SAND_MATERIAL_COMPARISON
			++drawCounts_.alphaCulled;
#endif
			continue;
		}
		sorted[count++] = {{{puff.position.x,puff.position.y,puff.position.z,length},
			{height,alpha,puff.age,halfWidth}, {streamer && progressive ? lift : puff.velocity.x,puff.velocity.z,puff.seed,
				puff.blocked ? -1.f-puff.frontFade : puff.frontFade},
			{progress,sweep,puff.stopShape.y,puff.stopShape.z},
			ribbonActive ? XMFLOAT4{ribbonData[0],ribbonData[1],ribbonData[2],puff.ribbon.approximate} : XMFLOAT4{},
			ribbonActive ? XMFLOAT4{puff.ribbon.alpha[0],puff.ribbon.alpha[1],puff.ribbon.alpha[2],puff.ribbon.spread} :
				XMFLOAT4{1.f,1.f,1.f,0.f}}, z};
	}
	if (!count)
	{
#ifdef SAND_MATERIAL_COMPARISON
		drawCounts_.status = "No drawable puffs after CPU culling";
#endif
		return;
	}
	std::sort(sorted.begin(),sorted.begin() + count,[](const auto& a,const auto& b){ return a.z > b.z; });
	D3D11_MAPPED_SUBRESOURCE map{};
	if (FAILED(context->Map(instances_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)))
	{
#ifdef SAND_MATERIAL_COMPARISON
		drawCounts_.status = "Map dust instance buffer failed";
#endif
		return;
	}
	auto* destination = static_cast<Instance*>(map.pData);
	for (UINT i = 0; i < count; ++i) std::memcpy(destination + i, &sorted[i].instance, sizeof(Instance));
	context->Unmap(instances_.Get(),0);

	DustConstants cb{};
	XMStoreFloat4x4(&cb.inverseProjection,XMMatrixTranspose(XMMatrixInverse(nullptr,projection)));
	cb.depthParameters = {1.f / SCREEN_WIDTH,1.f / SCREEN_HEIGHT,.65f,0.f};
	cb.passOptions.x = useSoft ? 1.f : 0.f;
#ifdef SAND_MATERIAL_COMPARISON
	cb.passOptions = {cb.passOptions.x,debug.disableLighting ? 0.f : 1.f,
		debug.markers ? 1.f : debug.showAirborneFade ? 3.f : debug.showSoftFade ? 2.f : 0.f,debug.forceOpaque ? 1.f : 0.f};
#endif
	cb.appearance = {appearance.meander,appearance.flowSpeed,appearance.noiseScale,0.f};
	const float windLength = std::hypot(baseWind.x,baseWind.y);
	if (windLength > .001f) { baseWind.x /= windLength; baseWind.y /= windLength; }
	else baseWind = {1.f,0.f};
	cb.baseWindMode = {baseWind.x,baseWind.y,static_cast<float>(appearance.mode),0.f};
	cb.variation = {appearance.widthVariation,appearance.densityVariation,appearance.fragmentation,appearance.edgeVariation};
	cb.layers = {appearance.coreDensity,appearance.hazeSpread,appearance.hazeOpacity,appearance.hazeSoftness};
	const bool enhanced = appearance.widthVariation > 0.f || appearance.densityVariation > 0.f ||
		appearance.fragmentation > 0.f || appearance.edgeVariation > 0.f || appearance.individuality > 0.f ||
		appearance.hazeOpacity > 0.f || appearance.coreDensity != 1.f;
	cb.detail = {appearance.individuality,enhanced ? 1.f : 0.f,0.f,0.f};
	cb.airAndLight = {static_cast<float>(airMode),static_cast<float>(environment.lighting.mode),
		environment.lighting.strength,static_cast<float>(environment.color.mode)};
	const auto& color = environment.color;
	cb.tint = { .88f,.73f,.53f,0.f };
	if (color.mode == GroundDustColorMode::Custom)
		cb.tint = {color.custom.x,color.custom.y,color.custom.z,0.f};
	else if (color.mode != GroundDustColorMode::Legacy)
	{
		const auto channel = [&](float base,float sand)
		{
			const float mixed = base+(sand-base)*color.materialMix;
			return mixed+(1.f-mixed)*color.lift;
		};
		cb.tint = {channel(.88f,sandColor.x),channel(.73f,sandColor.y),channel(.53f,sandColor.z),0.f};
		if (color.mode == GroundDustColorMode::Dust)
		{
			const float gray = cb.tint.x*.2126f+cb.tint.y*.7152f+cb.tint.z*.0722f;
			cb.tint.x += (gray-cb.tint.x)*.58f;
			cb.tint.y += (gray-cb.tint.y)*.58f;
			cb.tint.z += (gray-cb.tint.z)*.58f;
		}
	}
	if (fog)
	{
		cb.fogColorDensity = {fog->color.x,fog->color.y,fog->color.z,fog->density};
		cb.fogStart.x = fog->start;
	}
	context->UpdateSubresource(constants_.Get(),0,nullptr,&cb,0,0);

	constexpr UINT cbSlot = 9, depthSlot = 10;
	ComPtr<ID3D11RenderTargetView> target;
	ComPtr<ID3D11DepthStencilView> oldDsv;
	ComPtr<ID3D11DepthStencilState> oldDepth;
	ComPtr<ID3D11BlendState> oldBlend;
	ComPtr<ID3D11RasterizerState> oldRasterizer;
	ComPtr<ID3D11VertexShader> oldVs;
	ComPtr<ID3D11PixelShader> oldPs;
	ComPtr<ID3D11InputLayout> oldLayout;
	ComPtr<ID3D11Buffer> oldVertex, oldCb, oldVertexCb;
	ComPtr<ID3D11ShaderResourceView> oldSrv;
	D3D11_PRIMITIVE_TOPOLOGY oldTopology{};
	UINT oldStride{}, oldOffset{}, oldStencil{}, oldMask{};
	float oldFactor[4]{};
	context->OMGetRenderTargets(1,&target,&oldDsv);
	context->OMGetDepthStencilState(&oldDepth,&oldStencil);
	context->OMGetBlendState(&oldBlend,oldFactor,&oldMask);
	context->RSGetState(&oldRasterizer);
	context->VSGetShader(&oldVs,nullptr,nullptr);
	context->PSGetShader(&oldPs,nullptr,nullptr);
	context->IAGetInputLayout(&oldLayout);
	context->IAGetPrimitiveTopology(&oldTopology);
	context->IAGetVertexBuffers(0,1,&oldVertex,&oldStride,&oldOffset);
	context->VSGetConstantBuffers(cbSlot,1,&oldVertexCb);
	context->PSGetConstantBuffers(cbSlot,1,&oldCb);
	context->PSGetShaderResources(depthSlot,1,&oldSrv);

	// Soft Particleは不透明パスの深度を読み、同じ深度でテストする。
	context->OMSetRenderTargets(1,target.GetAddressOf(),useSoft ? depth.ReadOnly() : depth.Writable());
#ifdef SAND_MATERIAL_COMPARISON
	if (debug.disableDepthTest) context->OMSetDepthStencilState(noDepthTest_.Get(),0);
	else
#endif
		Renderer::SetDepthEnable(false);
	context->OMSetBlendState(blend_.Get(),nullptr,UINT_MAX);
	context->RSSetState(rasterizer_.Get());
	auto* srv = useSoft ? depth.ShaderView() : nullptr;
	context->PSSetShaderResources(depthSlot,1,&srv);
	context->VSSetConstantBuffers(cbSlot,1,constants_.GetAddressOf());
	context->PSSetConstantBuffers(cbSlot,1,constants_.GetAddressOf());
	const UINT stride = sizeof(Instance), offset = 0;
	auto* buffer = instances_.Get();
	context->IASetVertexBuffers(0,1,&buffer,&stride,&offset);
	context->IASetInputLayout(layout_.Get());
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	context->VSSetShader(vertex_.Get(),nullptr,0);
	context->PSSetShader(pixel_.Get(),nullptr,0);
	context->DrawInstanced(airMode == GroundDustAirMode::Off ? 4 : 10,count,0,0);
#ifdef SAND_MATERIAL_COMPARISON
	drawCounts_.submitted = count;
	drawCounts_.status = "DrawInstanced issued";
#endif

	ID3D11ShaderResourceView* noSrv = nullptr;
	context->PSSetShaderResources(depthSlot,1,&noSrv);
	context->OMSetRenderTargets(1,target.GetAddressOf(),oldDsv.Get());
	context->PSSetShaderResources(depthSlot,1,oldSrv.GetAddressOf());
	context->OMSetDepthStencilState(oldDepth.Get(),oldStencil);
	context->OMSetBlendState(oldBlend.Get(),oldFactor,oldMask);
	context->RSSetState(oldRasterizer.Get());
	context->VSSetShader(oldVs.Get(),nullptr,0);
	context->PSSetShader(oldPs.Get(),nullptr,0);
	context->IASetInputLayout(oldLayout.Get());
	context->IASetPrimitiveTopology(oldTopology);
	context->IASetVertexBuffers(0,1,oldVertex.GetAddressOf(),&oldStride,&oldOffset);
	context->VSSetConstantBuffers(cbSlot,1,oldVertexCb.GetAddressOf());
	context->PSSetConstantBuffers(cbSlot,1,oldCb.GetAddressOf());
}
