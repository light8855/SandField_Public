Texture2D<float4> RippleNormalMap : register(t6);

static const float RIPPLE_TAU = 6.28318530718;
static const float RIPPLE_PERIODS_PER_TILE = 4.0;

// 値と入力座標での勾配。セル境界で値と一次微分が連続する。
float3 RippleNoise(float2 position, float seed)
{
	float2 cell = floor(position);
	float2 f = frac(position);
	float2 t = f * f * (3.0 - 2.0 * f);
	float2 dt = 6.0 * f * (1.0 - f);
	float a = HashSandCell(float3(cell, seed));
	float b = HashSandCell(float3(cell + float2(1, 0), seed));
	float c = HashSandCell(float3(cell + float2(0, 1), seed));
	float d = HashSandCell(float3(cell + 1.0, seed));
	float low = lerp(a, b, t.x);
	float high = lerp(c, d, t.x);
	return float3(lerp(low, high, t.y), dt * float2(lerp(b - a, d - c, t.y), high - low));
}

float3 ApplySandRipples(float2 xz, float3 terrainNormal, float3 detailNormal)
{
	const float2 alongWind = RippleBaseWindDirection;
	const float2 acrossWind = float2(-alongWind.y, alongWind.x);
	const float2 p = float2(dot(xz, alongWind), dot(xz, acrossWind));
	const float2 dx = ddx(p), dy = ddy(p);
	const float wavelength = max(0.25, RippleWavelength);
	const float2 bendScale = RippleNoiseScale * float2(0.65, 1.25);
	const float2 patchScale = RippleNoiseScale * float2(1.12, 0.86);
	const float3 bend = RippleNoise(p * bendScale, 7.0);
	const float3 patch = RippleNoise(p * patchScale, 15.0);
	const float2 bendGrad = bend.yz * bendScale;
	const float2 patchGrad = patch.yz * patchScale;
	const float phase = p.x / wavelength + (bend.x - 0.5) * RippleDistortion
		+ (patch.x - 0.5) * (0.75 * RippleVariation);
	const float2 phaseGrad = float2(rcp(wavelength), 0.0) + RippleDistortion * bendGrad
		+ (0.75 * RippleVariation) * patchGrad;

	// 画面上の位相変化は波周期/画素。斜めからの強い縮小も含めて減衰させる。
	const float footprint = max(abs(dot(phaseGrad, dx)), abs(dot(phaseGrad, dy)));
	const float lod = 1.0 - smoothstep(RippleFootprintStart,
		max(RippleFootprintStart + 0.01, RippleFootprintEnd), footprint);
	const float slope = lerp(1.0, smoothstep(0.40, 0.88, terrainNormal.y), RippleSlopeFade);
	if (lod * slope <= 0.0)
		return detailNormal;

	const float cutoff = lerp(1.18, -0.18, RippleCoverage);
	const float t = saturate((patch.x - cutoff + 0.18) / 0.36);
	const float mask = t * t * (3.0 - 2.0 * t);
	const float maskDerivative = 6.0 * t * (1.0 - t) / 0.36;
	const float variationGain = lerp(1.0, 0.6 + 0.8 * patch.x, RippleVariation);
	const float envelope = mask * variationGain;
	if (envelope <= 0.0)
		return detailNormal;

	// 波の進行方向に位相を偏らせる。ヤコビアンも更新し、UとVの変形を法線に伝える。
	float phaseSin, phaseCos;
	sincos(RIPPLE_TAU * phase, phaseSin, phaseCos);
	const float skew = 0.52 * RippleSharpness;
	const float crest = phase + skew * phaseCos / RIPPLE_TAU;
	const float2 crestGrad = phaseGrad * (1.0 - skew * phaseSin);
	float2 gradient;
	[branch]
	if (RippleMethod == 1u)
	{
		const float crossPhase = p.y * (0.25 / wavelength) + 0.35 * (bend.x - 0.5);
		const float2 crossGrad = float2(0.0, 0.25 / wavelength) + 0.35 * bendGrad;
		const float2 uv = float2(crest, crossPhase) / RIPPLE_PERIODS_PER_TILE;
		const float2 uvDx = float2(dot(crestGrad, dx), dot(crossGrad, dx)) / RIPPLE_PERIODS_PER_TILE;
		const float2 uvDy = float2(dot(crestGrad, dy), dot(crossGrad, dy)) / RIPPLE_PERIODS_PER_TILE;
		const float3 normal = RippleNormalMap.SampleGrad(SandSampler, uv, uvDx, uvDy).xyz * 2.0 - 1.0;
		const float2 tileGradient = -normal.xy / max(normal.z, 0.35);
		gradient = envelope * (tileGradient.x * crestGrad + tileGradient.y * crossGrad);
	}
	else
	{
		float wave, height;
		sincos(RIPPLE_TAU * crest, wave, height);
		const float2 envelopeGrad = (maskDerivative * variationGain + mask * (0.8 * RippleVariation)) * patchGrad;
		gradient = -wave * envelope * crestGrad + height * envelopeGrad / RIPPLE_TAU;
	}
	const float2 gradientXZ = (gradient.x * alongWind + gradient.y * acrossWind)
		* (RippleStrength * wavelength * slope * lod);
	const float3 worldGradient = float3(gradientXZ.x, 0.0, gradientXZ.y);
	const float3 tangentGradient = worldGradient - terrainNormal * dot(terrainNormal, worldGradient);
	const float3 rippleNormal = normalize(terrainNormal - tangentGradient);

	// 地形法線から風紋法線への最短回転を砂粒法線にも適用し、微細凹凸を保持する。
	const float3 axis = cross(terrainNormal, rippleNormal);
	const float3 first = cross(axis, detailNormal);
	return normalize(detailNormal + first + cross(axis, first) / (1.0 + dot(terrainNormal, rippleNormal)));
}
