float FilteredSandGlitter(float2 fixedUV, float3 normal, SandReflectionGeometry geometry, float viewDepth)
{
	const float2 p = fixedUV * (2.0 * GlitterCellFrequency);
	const float2 dx = ddx(p), dy = ddy(p);
	const float footprint = max(length(dx), length(dy));
	const float depthStart = GlitterFadeStart < 0.0 ? GlitterFadeEnd * 0.45 : GlitterFadeStart;
	const float distanceFade = GlitterDistanceFade != 0u ?
		1.0 - smoothstep(depthStart, max(depthStart + 0.1, GlitterFadeEnd), viewDepth) : 1.0;
	const float resolutionFade = GlitterFootprintFade != 0u ?
		1.0 - smoothstep(0.65 * GlitterCoverageFarLimit, GlitterCoverageFarLimit, footprint) : 1.0;
	float result = 0.0;
	[branch]
	if (distanceFade * resolutionFade > 0.0 && geometry.directGain > 0.0)
	{
		// 支持域の共分散に画素の箱フィルタ分を加える。地表距離補正は元の円の逆計量へ入れる。
		const float2 slope = SandGlitterSlope(normal);
		float radiusSq = GlitterRadius * GlitterRadius;
		const float unscaledRadius = GlitterRadius;
		float radiusCap = GlitterCoverageRadiusCap;
		const float2 ss = slope * sqrt(GlitterShapeStrength);
		const float inverse = rcp(1.0 + dot(ss, ss));
		float3 filter = GlitterCoverageFilter * (float3(dx.x * dx.x, dx.x * dx.y, dx.y * dx.y)
			+ float3(dy.x * dy.x, dy.x * dy.y, dy.y * dy.y));
		[branch]
		if (GlitterTightness > 0.0)
		{
			const float coreScale = 1.0 - 0.65 * GlitterTightness;
			const float supportScale = SandGlitterSupportScale(coreScale, footprint);
			radiusSq *= coreScale * coreScale;
			radiusCap *= supportScale;
			filter *= supportScale * supportScale;
		}
		const float3 core = radiusSq * (float3(1.0, 0.0, 1.0) - inverse * float3(ss.x * ss.x, ss.x * ss.y, ss.y * ss.y));
		const float axisSpan = length(float2(filter.x - filter.z, 2.0 * filter.y));
		const float major = 0.5 * (filter.x + filter.z + axisSpan);
		const float minor = max(0.0, major - axisSpan);
		// 細長い画素の短軸に小さな下限を入れ、点が画面上で筋状になるのを抑える。
		const float isotropic = max(0.0, 0.12 * major - minor);
		filter.xz += isotropic;
		const float cap = max(unscaledRadius, radiusCap);
		const float3 support = core + filter * min(1.0, (cap * cap - radiusSq) / max(major + isotropic, 1e-8));
		const float determinant = max(support.x * support.z - support.y * support.y, 1e-10);
		const float3 inverseSupport = float3(support.z, -2.0 * support.y, support.x) / determinant;
		const float area = sqrt((radiusSq * radiusSq * inverse) / determinant);
		// 面積補償を緩めたときは、小さな反射点を残す。増幅は無補償と比較して1以下、完全補償と比較して4倍以下に制限する。
		const float gain = lerp(min(1.0, 4.0 * area), area, GlitterAreaCompensation);

		const float jitter = 0.35 * (GlitterPositionJitter < 0.0 ? GlitterRandomness : GlitterPositionJitter);
		const float2 extent = sqrt(support.xz) + 0.5 * jitter;
		const int2 cell = int2(floor(p));
		const float2 centerOffset = frac(p) - 0.5;
		const int2 first = int2(ceil(centerOffset - extent));
		const int2 last = int2(floor(centerOffset + extent));
		float sum = 0.0;
		// 中心が支持域に入る可能性のあるセルだけを評価する。半径と中心のずれの上限により最大2×2セル。
		[loop]
		for (int y = first.y; y <= last.y; ++y)
		{
			[loop]
			for (int x = first.x; x <= last.x; ++x)
			{
				const int2 stepCell = int2(x, y);
				const uint key = SandGlitterCellKey(cell + stepCell);
				const float3 random = SandGlitterCellRandom(key);
				const float occupancy = smoothstep(0.0, 0.07, GlitterDensity - random.z);
				const float2 d = centerOffset - float2(stepCell) - (random.xy - 0.5) * jitter;
				const float spot = saturate(1.0 - dot(float3(d.x * d.x, d.x * d.y, d.y * d.y), inverseSupport));
				[branch]
				if (occupancy * spot > 0.0)
					sum += occupancy * spot * spot
						* pow(SandGlitterFacetAlignment(key, normal, geometry.halfway), GlitterPower);
			}
		}
		result = saturate(sum * gain) * distanceFade * resolutionFade;
	}
	return result;
}
