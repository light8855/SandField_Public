#include "common.hlsl"
#include "sandMaterialIO.hlsli"
#include "sandMaterialConstants.hlsli"
#include "shadowSampling.hlsli"
#include "sandNoise.hlsli"
#include "sandGranular.hlsli"

Texture2D SandGrainTexture : register(t0);
SamplerState SandSampler : register(s0);
Texture2D<float4> GeneratedAlbedo : register(t3);
Texture2D<float4> GeneratedNormal : register(t4);
Texture2D<float> GeneratedRoughness : register(t5);

#include "sandRipples.hlsli"

float GeneratedNormalFilteredStrength(float3 normal, float2 dx, float2 dy, float3 worldPosition)
{
	float footprint = max(length(dx), length(dy));
	float strength = GeneratedNormalStrength * (1.0 - smoothstep(6.0, 28.0, footprint));
	float3 toEye = 0.0;
	float distanceSquared = 0.0;
	[branch]
	if (AdaptiveGeneratedNormal != 0 || GeneratedDistanceFade != 0)
	{
		const float3 eye = mul(-View[3].xyz, transpose((float3x3)View));
		toEye = eye - worldPosition;
		distanceSquared = dot(toEye, toEye);
	}
	[branch]
	if (AdaptiveGeneratedNormal != 0)
	{
		float a = dot(dx, dx), b = dot(dx, dy), c = dot(dy, dy);
		float majorSquared = 0.5 * (a + c + sqrt((a - c) * (a - c) + 4.0 * b * b));
		float determinant = abs(dx.x * dy.y - dx.y * dy.x);
		float anisotropy = majorSquared / max(determinant, 1e-6);
		toEye *= rsqrt(max(distanceSquared, 1e-8));
		float grazing = rcp(max(0.05, saturate(dot(normal, toEye))));
		float severity = max(anisotropy, grazing);
		strength *= 1.0 - smoothstep(GeneratedFadeStart, max(GeneratedFadeStart + 0.1, GeneratedFadeEnd), severity);
	}
	// 距離はワールド単位。画素フットプリントと視線角の減衰とは別に調整する。
	[branch]
	if (GeneratedDistanceFade != 0)
		strength *= 1.0 - smoothstep(GeneratedDistanceFadeStart,
			max(GeneratedDistanceFadeStart + 0.1, GeneratedDistanceFadeEnd), sqrt(distanceSquared));
	return strength;
}

float3 GeneratedWorldNormal(float3 normal, float2 uv, float3 worldPosition)
{
	float3 sampled;
	[branch]
	if (GeneratedNormalMipBias == 0.0)
		sampled = GeneratedNormal.Sample(SandSampler, uv).xyz;
	else
		sampled = GeneratedNormal.SampleBias(SandSampler, uv, GeneratedNormalMipBias).xyz;
	float3 detail = sampled * 2.0 - 1.0;
	uint width, height;
	GeneratedNormal.GetDimensions(width, height);
	float2 texels = uv * float2(width, height);
	float2 dx = ddx(texels), dy = ddy(texels);
	float strength = GeneratedNormalFilteredStrength(normal, dx, dy, worldPosition);
	// +U follows increasing grid X, and +V points down the image (towards -Z).
	float3 tangent = normalize(float3(max(normal.y, 1e-5), -normal.x, 0.0));
	float3 bitangent = cross(normal, tangent);
	return normalize(normal + strength * (tangent * detail.x + bitangent * detail.y) / max(detail.z, 0.25));
}

float GeneratedSpecular(float3 position, float3 normal, float3 light, float noL, float roughness)
{
	float3 eye = mul(-View[3].xyz, transpose((float3x3)View));
	float3 view = eye - position;
	view *= rsqrt(max(dot(view, view), 1e-8));
	float3 halfway = view + light;
	halfway *= rsqrt(max(dot(halfway, halfway), 1e-8));
	float noV = saturate(dot(normal, view));
	float noH = saturate(dot(normal, halfway));
	float voH = saturate(dot(view, halfway));
	float alpha = roughness * roughness;
	float alphaSquared = alpha * alpha;
	float denominator = lerp(1.0, alphaSquared, noH * noH);
	float distribution = alphaSquared / (3.14159265 * denominator * denominator);
	float maskingL = noV * sqrt(lerp(alphaSquared, 1.0, noL * noL));
	float maskingV = noL * sqrt(lerp(alphaSquared, 1.0, noV * noV));
	float smith = 0.5 / max(maskingL + maskingV, 1e-4);
	float f = 1.0 - voH;
	float fresnel = 0.04 + 0.96 * f * f * f * f * f;
	return distribution * smith * fresnel * noL * saturate(8.0 * noV);
}

float3 GeneratedGlitterReflection(SAND_PS_IN input, float3 geometricNormal, float visibility);

float3 ComposeGeneratedSandReflections(float3 baseColor, float3 ggx, float3 glitter)
{
	const float peak = max(glitter.r, max(glitter.g, glitter.b));
	[branch]
	if (GlitterGgxSeparation > 0.0 && peak > 0.0)
	{
		// 反射点の外ではGGXを保ち、粒のピーク付近だけ面反射を弱める。
		ggx *= 1.0 - GlitterGgxSeparation * (peak / (peak + 0.2));
	}
	const float3 reflection = ggx + glitter;
	float3 result = baseColor + (1.0 - saturate(baseColor)) * reflection / (1.0 + reflection);
	[branch]
	if (GlitterPeakPreservation > 0.0 && peak > 0.0)
	{
		// 面反射を先に合成し、粒のピークを反射色へ滑らかに寄せる。
		const float3 surface = baseColor + (1.0 - saturate(baseColor)) * ggx / (1.0 + ggx);
		const float3 target = max(surface, glitter / peak);
		const float3 highlight = lerp(surface, target, peak / (peak + 0.5));
		// 弱い粒は従来の合成を保ち、強い粒でも既存の各チャンネルを下回らない。
		const float weight = GlitterPeakPreservation * smoothstep(0.10, 0.65, peak);
		result = lerp(result, max(result, highlight), weight);
	}
	return result;
}

float3 GeneratedSandAlbedo(float2 fixedUV, float2 uv)
{
	const bool hasMap = (GeneratedMaps & 1u) != 0u;
	float3 albedo;
	[branch]
	if (hasMap && GeneratedColorVariant == 0u)
		albedo = GeneratedAlbedo.Sample(SandSampler, uv).rgb; // _SRGB view decodes to linear.
	else
	{
		const float3 color = saturate(SandColor);
		albedo = lerp(color / 12.92, pow((color + 0.055) / 1.055, 2.4), step(0.04045, color));
		[branch]
		if (hasMap && GeneratedColorVariation > 0.0)
		{
			// DDSの平均を基準色で割り、線形RGBの相対色差だけを加える。
			const float3 reference = pow((float3(202.0, 167.0, 117.0) / 255.0 + 0.055) / 1.055, 2.4);
			const float3 sampleColor = GeneratedAlbedo.Sample(SandSampler, fixedUV * (2.0 * GeneratedColorRepeats)).rgb;
			albedo *= max(0.0, 1.0 + GeneratedColorVariation * (sampleColor / reference - 1.0));
		}
	}
	return albedo;
}

#include "sandProjection.hlsli"
#include "sandFootprints.hlsli"

float4 DrawGeneratedSand(SAND_PS_IN input, float3 geometricNormal)
{
	float2 uv = input.FixedUV * (2.0 * GeneratedRepeats);
	float3 albedo = GeneratedSandAlbedo(input.FixedUV, uv);
	float3 normal = geometricNormal;
	[branch]
	if ((GeneratedMaps & 2u) && GeneratedNormalStrength > 0.0)
		normal = GeneratedWorldNormal(geometricNormal, uv, input.WorldPosition);
	[branch]
	if (GeneratedProjectionEnabled != 0u)
		ApplySandSlopeProjection(input, geometricNormal, albedo, normal);
	const SandImprint imprint = ReadSandImprint(input.WorldPosition.xz);
	[branch]
	if (imprint.interior > 0.0)
	{
		albedo *= 1.0 - FootprintSurface.x * imprint.interior;
		if (FootprintSurface.y > 0.0)
			normal = normalize(lerp(normal, geometricNormal, FootprintSurface.y * imprint.interior));
	}
	[branch]
	if (RippleEnabled != 0u && RippleStrength > 0.0 && RippleCoverage > 0.0)
	{
		const float3 ripple = ApplySandRipples(input.WorldPosition.xz, geometricNormal, normal);
		normal = imprint.interior > 0.0 && FootprintSurface.z > 0.0 ?
			normalize(lerp(ripple, normal, FootprintSurface.z * imprint.interior)) : ripple;
	}
	float3 light = -Light.Direction.xyz;
	light *= rsqrt(max(dot(light, light), 1e-8));
	float noL = saturate(dot(normal, light));
	float visibility = CalculateShadowVisibility(input.NearShadowPosition, input.FarShadowPosition, input.ViewDepth);
	float directVisibility = 1.0;
	if (ShadowEnabled != 0 && ShadowStrength > 0.0)
		directVisibility = saturate(1.0 + (visibility - 1.0) / ShadowStrength);
	const bool preserveMacroLighting = GeneratedLightingMode == GENERATED_MACRO_PRESERVATION;
	float finalDiffuse = noL * visibility;
	[branch]
	if (GeneratedLightingMode != 0u)
	{
		const float signedTerrainNoL = dot(geometricNormal, light);
		const float terrainNoL = saturate(signedTerrainNoL);
		float diffuseNoL = noL;
		if (preserveMacroLighting)
			diffuseNoL = lerp(terrainNoL, noL, GeneratedMacroDiffuseInfluence);
		else if (GeneratedLightingMode & 1u)
			diffuseNoL = lerp(terrainNoL, noL, GeneratedDiffuseNormalInfluence);
		const float diffuseBeforeSuppression = diffuseNoL;
		if ((GeneratedLightingMode & 2u) || preserveMacroLighting)
		{
			// 地形本来の明るさを下回る分だけ補正し、微小な明暗差は残す。
			float deficit = max(terrainNoL - diffuseNoL, 0.0);
			const float suppression = preserveMacroLighting ? GeneratedMacroDarkGrainSuppression : GeneratedDarkGrainSuppression;
			diffuseNoL += suppression * deficit * smoothstep(0.0, 0.08, deficit);
		}
		if (preserveMacroLighting)
		{
			// 地形の拡散には既存の影係数を使い、粒による増減は直射が届く面だけに加える。
			const float facing = smoothstep(0.0, max(GeneratedMacroTransitionWidth, 0.01), signedTerrainNoL);
			finalDiffuse = visibility * terrainNoL + directVisibility * facing * (diffuseNoL - terrainNoL);
		}
		else
		{
			// PCF可視率は暗部補正の適用量にだけ使い、拡散影響度は遮光時も維持する。
			finalDiffuse = lerp(diffuseBeforeSuppression, diffuseNoL, directVisibility) * visibility;
		}
	}
	[branch]
	if (any(imprint.gradient != 0.0))
	{
		// 足跡の起伏は粒陰影の補正対象から外す。地形の向きとPCFは従来どおり直射の上限を決める。
		float3 gradient = float3(imprint.gradient.x, 0.0, imprint.gradient.y);
		gradient -= geometricNormal * dot(gradient, geometricNormal);
		gradient *= min(1.0, 0.95 * rsqrt(max(dot(gradient, gradient), 1e-6)));
		const float3 reliefNormal = normalize(geometricNormal - gradient);
		const float terrainLight = dot(geometricNormal, light);
		const float facing = smoothstep(0.0, .12, terrainLight);
		finalDiffuse = max(0.0, finalDiffuse + directVisibility * facing *
			(saturate(dot(reliefNormal, light)) - saturate(terrainLight)));
		normal = normalize(normal + reliefNormal - geometricNormal);
		noL = saturate(dot(normal, light));
	}
	float ambientVisibility = 1.0;
	[branch]
	if (imprint.interior > 0.0 && any(FootprintShade.xy > 0.0))
	{
		// PCFの連続した遮光率を使い、圧痕の色差を主に影の中で見えるようにする。
		const float shade = 1.0 - directVisibility;
		const float compression = smoothstep(.04, .78, imprint.interior);
		albedo *= 1.0 - FootprintShade.x * (.20 + .80 * shade) * compression;
		// 環境光のみを遮る。凹みの中央と、法線勾配のある壁で遮蔽量を変える。
		const float wall = saturate(.7 * length(imprint.gradient));
		ambientVisibility -= FootprintShade.y * shade * compression * (.60 + .40 * wall);
	}
	float3 color = albedo * input.Diffuse.rgb * Material.Ambient.rgb * Light.Ambient.rgb;
	color *= ambientVisibility;
	if (Light.Enable)
		color += albedo * input.Diffuse.rgb * Material.Diffuse.rgb * Light.Diffuse.rgb * finalDiffuse;
	float3 reflection = 0.0;
	const bool roughnessMap = (GeneratedMaps & 4u) != 0u;
	const bool ggxEnabled = GeneratedGgxMode == 0u ? roughnessMap : GeneratedGgxMode == 1u;
	[branch]
	if (Light.Enable && ggxEnabled && GeneratedReflectionStrength > 0.0)
	{
		float roughness = GeneratedBaseRoughness;
		[branch]
		if (roughnessMap && (GeneratedGgxMode == 0u || GeneratedRoughnessVariation > 0.0))
		{
			const float sampled = GeneratedRoughness.Sample(SandSampler, uv);
			roughness = GeneratedGgxMode == 0u ? sampled :
				GeneratedBaseRoughness + (sampled - GeneratedRoughnessReference) * GeneratedRoughnessVariation;
		}
		roughness = clamp(roughness + FootprintTime.w * imprint.interior, 0.24, 1.0);
		float3 specularNormal = normal;
		float specularNoL = noL;
		const float specularInfluence = preserveMacroLighting ? GeneratedMacroSpecularInfluence : GeneratedSpecularNormalInfluence;
		[branch]
		if (((GeneratedLightingMode & 1u) || preserveMacroLighting) && specularInfluence < 1.0)
		{
			specularNormal = specularInfluence == 0.0 ? geometricNormal :
				normalize(lerp(geometricNormal, normal, specularInfluence));
			specularNoL = saturate(dot(specularNormal, light));
		}
		float geometryFacing = saturate(8.0 * dot(geometricNormal, light));
		reflection = Light.Diffuse.rgb * (GeneratedReflectionStrength * geometryFacing * directVisibility
			* GeneratedSpecular(input.WorldPosition, specularNormal, light, specularNoL, roughness));
	}
	float3 glitter = 0.0;
	[branch]
	if (Light.Enable && GeneratedGlitterEnabled != 0u && GlitterStrength > 0.0 && GlitterDensity > 0.0)
		glitter = GeneratedGlitterReflection(input, geometricNormal, visibility) *
			(1.0 - FootprintSurface.w * imprint.interior);
	color = ComposeGeneratedSandReflections(color, reflection, glitter);
	// The existing swap chain is UNORM, so encode only this linear material for display.
	color = saturate(color);
	float3 display = lerp(12.92 * color, 1.055 * pow(color, 1.0 / 2.4) - 0.055, step(0.0031308, color));
	return float4(display, input.Diffuse.a * Material.Diffuse.a);
}

// R is centered grain color. GB are the slopes along the two tile axes.
// Use the same world axes for both signs of a face. This avoids a UV flip
// as a normal crosses zero, and each gradient is mapped back to world space.
float4 TriplanarGrain(float3 position, float3 normal)
{
	float3 uvw = position / TileSize;
	float3 weights = pow(abs(normal), BlendSharpness);
	weights /= dot(weights, float3(1, 1, 1));
	float3 x = SandGrainTexture.Sample(SandSampler, uvw.yz).rgb - 0.5;
	float3 y = SandGrainTexture.Sample(SandSampler, uvw.xz).rgb - 0.5;
	float3 z = SandGrainTexture.Sample(SandSampler, uvw.xy).rgb - 0.5;
	float3 gradient = weights.x * float3(0, x.g, x.b)
		+ weights.y * float3(y.g, 0, y.b)
		+ weights.z * float3(z.g, z.b, 0);
	return float4(dot(weights, float3(x.r, y.r, z.r)), gradient * 2.0);
}

float4 ProceduralGrain(float3 position, float footprint)
{
	float4 low = SandGrainBand(position, footprint, NoiseFrequency);
	float4 high = SandGrainBand(position, footprint, NoiseFrequency * 2.0);
	// The second band's gradient includes the 2x frequency scale.
	return (0.72 * low + 0.28 * high * float4(1, 2, 2, 2)) * NoiseStrength;
}

float3 PerturbSandNormal(float3 normal, float3 worldOffset)
{
	float3 tangentOffset = worldOffset - normal * dot(normal, worldOffset);
	return normalize(normal + tangentOffset);
}

float SandDiffuse(float3 normal)
{
	return saturate(0.5 - 0.5 * dot(Light.Direction.xyz, normal));
}

struct SandReflectionGeometry
{
	float3 halfway;
	float directGain;
#ifdef SAND_TRIPLANAR_DEBUG
	float3 gates;
#endif
};

SandReflectionGeometry SandReflection(float3 position, float3 normal, float visibility)
{
	// View is a rigid world-to-view transform. Undo its translation and rotation.
	float3 eye = mul(-View[3].xyz, transpose((float3x3)View));
	float3 toEye = normalize(eye - position);
	float3 toLight = -Light.Direction.xyz;
	toLight *= rsqrt(max(dot(toLight, toLight), 1e-8));
	float3 halfway = toEye + toLight;
	halfway *= rsqrt(max(dot(halfway, halfway), 1e-8));
	float facingLight = saturate(dot(normal, toLight));
	float facingViewer = saturate(8.0 * dot(normal, toEye));
	// Diffuse shadows retain a brightness floor. Recover PCF coverage so that
	// the direct reflection disappears in fully occluded pixels.
	float directVisibility = 1.0;
	if (ShadowEnabled != 0 && ShadowStrength > 0.0)
		directVisibility = saturate(1.0 + (visibility - 1.0) / ShadowStrength);
	SandReflectionGeometry geometry;
	geometry.halfway = halfway;
	geometry.directGain = facingLight * facingViewer * directVisibility;
#ifdef SAND_TRIPLANAR_DEBUG
	geometry.gates = float3(facingLight, facingViewer, directVisibility);
#endif
	return geometry;
}

uint HashGlitterCell(uint key)
{
	key ^= key >> 16;
	key *= 0x7feb352du;
	key ^= key >> 15;
	key *= 0x846ca68bu;
	return key ^ (key >> 16);
}

float2 GlitterFacetSlope(uint facet)
{
	float2 sampleUV = float2(uint2(facet, facet >> 8) & 255u) / 256.0;
	// 正方形の角が最大傾斜になる。旧係数はそのまま評価して丸めも維持する。
	float2 slope;
	[branch]
	if (GlitterDistribution == 0u)
	{
		float boxScale = GlitterFacetMaxAngle < 0.0 ? 0.98 * GlitterRandomness :
			1.41421356237 * tan(radians(clamp(GlitterFacetMaxAngle, 0.0, 80.0)));
		slope = (sampleUV - 0.5) * boxScale;
	}
	else
	{
		const float maxSlope = GlitterFacetMaxAngle < 0.0 ? 0.69296464556 * GlitterRandomness :
			tan(radians(clamp(GlitterFacetMaxAngle, 0.0, 80.0)));
		sampleUV += 0.5 / 256.0;
		const float phi = 6.28318530718 * sampleUV.y;
		float radialSlope = maxSlope * sqrt(sampleUV.x);
		if (GlitterDistribution == 2u)
		{
			// 立体角の面積要素に従って cos(theta) を一様に選ぶ。
			float cosTheta = lerp(1.0, rsqrt(1.0 + maxSlope * maxSlope), sampleUV.x);
			radialSlope = sqrt(saturate(1.0 - cosTheta * cosTheta)) / cosTheta;
		}
		slope = float2(cos(phi), sin(phi)) * radialSlope;
	}
	return slope;
}

uint SandGlitterCellKey(int2 cell)
{
	const uint2 bits = asuint(cell);
	return bits.x * 0x9e3779b9u + bits.y * 0x85ebca6bu;
}

float3 SandGlitterCellRandom(uint key)
{
	const uint value = HashGlitterCell(key);
	return float3(uint3(value, value >> 8, value >> 16) & 255u) / 256.0;
}

float SandGlitterFacetAlignment(uint key, float3 normal, float3 halfway)
{
	const uint facet = HashGlitterCell(key ^ 0xa511e9b3u);
	const float2 slope = GlitterFacetSlope(facet);
	// 高さ場の地形法線を基準に、傾斜した粒の向きを接平面へ移す。
	const float3 up = float3(0.0, 1.0, 0.0);
	const float3 tilt = float3(slope.x, 0.0, slope.y) -
		(normal + up) * (dot(normal.xz, slope) / max(1.0 + normal.y, 1e-4));
	return saturate(dot(normalize(normal + tilt), halfway));
}

float2 SandGlitterSlope(float3 normal)
{
	// 固定UVの第2軸は世界-Z。極端な斜面での縮みには上限を設ける。
	return GlitterShapeEnabled != 0u ? normal.xz * float2(1.0, -1.0) / max(normal.y, 0.22) : 0.0;
}

float SandGlitterSupportScale(float coreScale, float footprint)
{
	// 縮小時はフィルタの支持域を従来サイズへ戻し、物理コアだけを細く保つ。
	return lerp(coreScale, 1.0, smoothstep(0.12, 0.72, footprint));
}

struct GlitterSample
{
	float intensity;
#ifdef SAND_TRIPLANAR_DEBUG
	float occupancy;
	float alignment;
	float footprintFade;
	float distanceFade;
	float coverage;
#endif
};

GlitterSample GlitterLobe(float2 fixedUV, float3 normal, SandReflectionGeometry geometry, float viewDepth, bool inspect)
{
	// Legacy UV changes by 0.5 per ground unit and is independent of sand height.
	float2 cellPosition = fixedUV * (2.0 * GlitterCellFrequency);
	const float footprint = max(length(ddx(cellPosition)), length(ddy(cellPosition)));
	const float footprintFade = GlitterFootprintFade != 0u ?
		1.0 - smoothstep(GlitterFootprintStart, max(GlitterFootprintStart + 0.01, GlitterFootprintEnd), footprint) : 1.0;
	const float depthStart = GlitterFadeStart < 0.0 ? GlitterFadeEnd * 0.45 : GlitterFadeStart;
	const float distanceFade = GlitterDistanceFade != 0u ?
		1.0 - smoothstep(depthStart, max(depthStart + 0.1, GlitterFadeEnd), viewDepth) : 1.0;
	const float fade = footprintFade * distanceFade;
	GlitterSample result = (GlitterSample)0;
#ifdef SAND_TRIPLANAR_DEBUG
	result.footprintFade = footprintFade;
	result.distanceFade = distanceFade;
#endif
	[branch]
	if ((fade > 0.0 && geometry.directGain > 0.0) || inspect)
	{
		const uint key = SandGlitterCellKey(int2(floor(cellPosition)));
		const float3 random = SandGlitterCellRandom(key);
		float occupancy = smoothstep(0.0, 0.07, GlitterDensity - random.z);
		float jitter = GlitterPositionJitter < 0.0 ? GlitterRandomness : GlitterPositionJitter;
		float2 offset = frac(cellPosition) - 0.5 - (random.xy - 0.5) * (0.35 * jitter);
		// 反射点の支持域をセル内に収め、隣のセルとの境界で点が切れないようにする。
		float radiusCap = min(GlitterFilterMaxRadius, 0.5 - 0.175 * jitter);
		float radiusSq = GlitterRadius * GlitterRadius;
		float expansion = GlitterRadiusExpansion * footprint * footprint;
		[branch]
		if (SandMode == 8u && GlitterTightness > 0.0)
		{
			const float core = 1.0 - 0.65 * GlitterTightness;
			const float support = SandGlitterSupportScale(core, footprint);
			radiusSq *= core * core;
			radiusCap *= support;
			expansion *= support * support;
		}
		float filteredSq = min(radiusCap * radiusCap, radiusSq + expansion);
		float distanceSq = dot(offset, offset);
		[branch]
		if (SandMode == 8u && GlitterShapeEnabled != 0u)
		{
			const float heightDelta = dot(SandGlitterSlope(normal), offset);
			distanceSq += GlitterShapeStrength * heightDelta * heightDelta;
		}
		float spot = saturate(1.0 - distanceSq / filteredSq);
		float ratio = radiusSq / filteredSq;
		float area = GlitterAreaCompensation == 1.0 ? ratio : lerp(1.0, ratio, GlitterAreaCompensation);
		float coverage = occupancy * spot * spot * area;
#ifdef SAND_TRIPLANAR_DEBUG
		result.occupancy = occupancy;
		result.coverage = coverage;
#endif
		[branch]
		if (coverage > 0.0 || inspect)
		{
			float alignment = SandGlitterFacetAlignment(key, normal, geometry.halfway);
			result.intensity = pow(alignment, GlitterPower) * coverage * fade;
#ifdef SAND_TRIPLANAR_DEBUG
			result.alignment = alignment;
#endif
		}
	}
	return result;
}

#include "sandGlitterCoverage.hlsli"

float3 SandHeadroom(float3 baseColor, float3 reflection)
{
	// The backbuffer is UNORM. Roll the added light off towards channel headroom.
	return baseColor + (1.0 - saturate(baseColor)) * (reflection / (1.0 + reflection));
}

float3 GlitterToLinear(float3 display)
{
	display = saturate(display);
	return lerp(display / 12.92, pow((display + 0.055) / 1.055, 2.4), step(0.04045, display));
}

float3 GeneratedGlitterReflection(SAND_PS_IN input, float3 geometricNormal, float visibility)
{
	// 粒の基準と遮光判定には地形法線を使い、微細法線の変化で反射点が動くのを抑える。
	const SandReflectionGeometry geometry = SandReflection(input.WorldPosition, geometricNormal, visibility);
	float intensity;
	[branch]
	if (GlitterCoverageEnabled != 0u)
		intensity = FilteredSandGlitter(input.FixedUV, geometricNormal, geometry, input.ViewDepth);
	else
		intensity = GlitterLobe(input.FixedUV, geometricNormal, geometry, input.ViewDepth, false).intensity;
	return (GlitterStrength * intensity * geometry.directGain) * GlitterToLinear(GlitterColor)
		* max(Light.Diffuse.rgb, 0.0);
}

float3 ComposeGlitterLinear(float3 softBase, float3 lightGain, float intensity)
{
	float3 linearColor = saturate(GlitterToLinear(saturate(softBase)) +
		intensity * GlitterToLinear(GlitterColor) * lightGain);
	return lerp(12.92 * linearColor, 1.055 * pow(linearColor, 1.0 / 2.4) - 0.055, step(0.0031308, linearColor));
}

float3 AddSandReflections(float3 baseColor, SAND_PS_IN input, float3 normal, float visibility)
{
	SandReflectionGeometry geometry = SandReflection(input.WorldPosition, normal, visibility);
	float3 reflection = 0.0;
	bool glitterMode = SandMode == 7;
	bool softOn = glitterMode ? GlitterSoftEnabled != 0 : SpecularEnabled != 0;
	[branch]
	if (softOn)
	{
		float power = glitterMode ? GlitterSoftPower : SpecularPower;
		float strength = glitterMode ? GlitterSoftStrength : SpecularStrength;
		reflection = strength * pow(saturate(dot(normal, geometry.halfway)), power) * SpecularColor;
	}

	const float3 lightGain = geometry.directGain * max(Light.Diffuse.rgb, 0.0);
	bool inspect = false;
#ifdef SAND_TRIPLANAR_DEBUG
	inspect = glitterMode && GlitterDiagnostic != 0u;
#endif
	GlitterSample grain = (GlitterSample)0;
	[branch]
	if ((glitterMode && GlitterEnabled != 0 && GlitterStrength > 0.0 && GlitterDensity > 0.0) || inspect)
		grain = GlitterLobe(input.FixedUV, normal, geometry, input.ViewDepth, inspect);
	const float intensity = GlitterStrength * grain.intensity;

	float3 color;
#ifdef SAND_TRIPLANAR_DEBUG
	if (inspect)
	{
		switch (GlitterDiagnostic)
		{
		case 1u: color = grain.occupancy.xxx; break;
		case 2u: color = grain.alignment.xxx; break;
		case 3u: color = grain.footprintFade.xxx; break;
		case 4u: color = grain.distanceFade.xxx; break;
		case 5u: color = Light.Enable ? 4.0 * intensity * GlitterColor * lightGain : 0.0; break;
		case 6u: color = grain.coverage.xxx; break;
		default: color = geometry.gates; break;
		}
	}
	else
#endif
	{
		if (glitterMode && GlitterComposite != 0u && intensity > 0.0)
		{
			// 加算はsRGBを復号した線形RGBで行い、比較結果をsRGBへ戻す。
			const float3 additive = ComposeGlitterLinear(SandHeadroom(baseColor, reflection * lightGain), lightGain, intensity);
			if (GlitterComposite == 1u)
				color = additive;
			else
				color = lerp(SandHeadroom(baseColor, (reflection + intensity * GlitterColor) * lightGain),
					additive, GlitterHeadroomMix);
		}
		else
			color = SandHeadroom(baseColor, (reflection + intensity * GlitterColor) * lightGain);
	}
	return color;
}


float DetailLitDiffuse(SAND_PS_IN input, float3 normal)
{
	// Legacy UVs increase by 0.5 per world unit, toward +X and -Z.
	float2 uv = input.FixedUV * (2.0 / DetailTileSize);
	float mipScale = exp2(DetailMipBias);
	float2 dx = ddx(uv) * mipScale;
	float2 dy = ddy(uv) * mipScale;
	float fade = 1.0 - smoothstep(DetailFadeEnd * 0.4, DetailFadeEnd, input.ViewDepth);
	float diffuse = input.VertexLight;
	[branch]
	if (fade > 0.0)
	{
		// Signed RGB uses byte 128 for zero. Mips average the unnormalized vectors.
		float3 detail = (SandGrainTexture.SampleGrad(SandSampler, uv, dx, dy).rgb * 255.0 - 128.0) / 127.0;
		float3 offset = float3(detail.x, 0.0, -detail.y) / max(detail.z, 0.5);
		float3 perturbed = PerturbSandNormal(normal, offset * (DetailNormalStrength * fade));
		// Add only the grain-lighting delta to the Solid Color vertex lighting.
		diffuse = saturate(input.VertexLight + SandDiffuse(perturbed) - SandDiffuse(normal));
	}
	return diffuse;
}

float4 main(SAND_PS_IN input) : SV_Target
{
	float3 normal = normalize(input.WorldNormal);
	[branch]
	if (SandMode == 8) return DrawGeneratedSand(input, normal);
	float3 albedo = SandColor;
	float diffuse;
	[branch]
	if (SandMode == 6 || SandMode == 7)
	{
		diffuse = input.VertexLight;
	}
	else if (SandMode == 4)
	{
		diffuse = DetailLitDiffuse(input, normal);
	}
	else if (SandMode == 5)
	{
		float3 position = input.WorldPosition;
		float4 grain = StableGranularGrain(position, input.ViewDepth);
		float mottle = 0.0;
		[branch]
		if (StableMottle > 0.0)
		{
			float2 xz = position.xz;
			float footprint = max(length(ddx(xz)), length(ddy(xz)));
			mottle = SandGrainBand(float3(xz.x, 19.1, xz.y), footprint, 0.38).x;
		}
		albedo *= 1.0 + StableGrainColor * grain.x + StableMottle * mottle;
		// Use the same macro lighting as Solid Color, adding only the grain's delta.
		diffuse = input.VertexLight;
		[branch]
		if (StableNormal > 0.0)
		{
			float3 perturbed = PerturbSandNormal(normal, -StableNormal * grain.yzw);
			diffuse = saturate(diffuse + SandDiffuse(perturbed) - SandDiffuse(normal));
		}
	}
	else
	{
		float3 position = input.WorldPosition;
		float dx = length(ddx(position));
		float dy = length(ddy(position));
		float footprint = max(dx, dy);
		float4 grain;
		[branch]
		if (SandMode == 2)
		{
#ifdef SAND_TRIPLANAR_DEBUG
			float3 projectionPosition = (TriplanarFlags & TRIPLANAR_FIXED_POSITION)
				? input.ReferencePosition : position;
			float3 projectionNormal = (TriplanarFlags & TRIPLANAR_FIXED_WEIGHTS)
				? normalize(input.ReferenceNormal) : normal;
			grain = TriplanarGrain(projectionPosition, projectionNormal);
#else
			grain = TriplanarGrain(position, normal);
#endif
		}
		else
			grain = ProceduralGrain(position, footprint);

#ifdef SAND_TRIPLANAR_DEBUG
		[branch]
		if (SandMode == 2 && (TriplanarFlags & TRIPLANAR_GRAIN_ONLY))
			return float4(albedo * (1.0 + GrainStrength * grain.x), input.Diffuse.a * Material.Diffuse.a);
#endif

		// Low frequency color is separate from grains and does not perturb normals.
		const float mottleFrequency = 0.55;
		float mottle = SandGrainBand(position + float3(19, 7, 13), footprint, mottleFrequency).x;
		albedo *= 1.0 + GrainStrength * grain.x + MottleStrength * mottle;
		[branch]
		if (NormalStrength > 0.0)
			normal = PerturbSandNormal(normal, -NormalStrength * grain.yzw);
		diffuse = SandDiffuse(normal);
	}
	float visibility = CalculateShadowVisibility(input.NearShadowPosition,
		input.FarShadowPosition, input.ViewDepth);
	float3 lighting = Material.Ambient.rgb * Light.Ambient.rgb
		+ Material.Diffuse.rgb * Light.Diffuse.rgb * diffuse * visibility;
	float3 color = albedo * (lighting * input.Diffuse.rgb + Material.Emission.rgb);
	[branch]
	if ((SandMode == 6 || SandMode == 7) && (Light.Enable
#ifdef SAND_TRIPLANAR_DEBUG
		|| (SandMode == 7 && GlitterDiagnostic != 0u)
#endif
		))
		color = AddSandReflections(color, input, normal, visibility);
	return float4(color, input.Diffuse.a * Material.Diffuse.a);
}
