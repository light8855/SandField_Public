float3 SandSlopeProjectionWeights(float3 normal)
{
	const float lower = cos(radians(max(GeneratedProjectionStart + 1.0, GeneratedProjectionEnd)));
	const float upper = cos(radians(GeneratedProjectionStart));
	const float amount = 1.0 - smoothstep(lower, upper, normal.y);
	// ほぼ平行な軸の投影は極端に伸びるため、視線と無関係に重みを滑らかに落とす。
	const float3 axes = pow(saturate((abs(normal) - 0.2) / 0.8), GeneratedProjectionSharpness);
	return lerp(float3(0.0, 1.0, 0.0), axes / max(dot(axes, 1.0.xxx), 1e-6), amount);
}

float3 SandSideNormalOffset(float2 chart, float2 dx, float2 dy, float3 terrainNormal,
	float3 position, float3 uAxis, float3 vAxis)
{
	const float bias = exp2(GeneratedNormalMipBias);
	const float3 detail = GeneratedNormal.SampleGrad(SandSampler, chart, dx * bias, dy * bias).xyz * 2.0 - 1.0;
	uint width, height;
	GeneratedNormal.GetDimensions(width, height);
	const float2 size = float2(width, height);
	const float strength = GeneratedNormalFilteredStrength(terrainNormal, dx * size, dy * size, position);
	const float3 tilt = (uAxis * detail.x + vAxis * detail.y) * (strength / max(detail.z, 0.25));
	return tilt - terrainNormal * dot(terrainNormal, tilt);
}

void ApplySandSlopeProjection(SAND_PS_IN input, float3 terrainNormal, inout float3 albedo, inout float3 normal)
{
	const float3 weights = SandSlopeProjectionWeights(terrainNormal);
	const float2 xChart = float2(input.FixedUV.y * 2.0, input.WorldPosition.y);
	const float2 zChart = float2(input.FixedUV.x * 2.0, input.WorldPosition.y);
	// 両軸の微分は画素ごとの分岐より前に取得し、側面サンプルに明示的に渡す。
	const float2 xDx = ddx(xChart), xDy = ddy(xChart);
	const float2 zDx = ddx(zChart), zDy = ddy(zChart);
	[branch]
	if (weights.x + weights.z > 0.0)
	{
		const bool legacy = GeneratedColorVariant == 0u;
		const bool useColor = (GeneratedMaps & 1u) != 0u && (legacy || GeneratedColorVariation > 0.0);
		const bool useNormal = (GeneratedMaps & 2u) != 0u && GeneratedNormalStrength > 0.0;
		const float repeats = legacy ? GeneratedRepeats : GeneratedColorRepeats;
		if (useColor)
		{
			// 線形RGBをブレンドする。粗さと風紋は既存の座標を使う。
			const float3 reference = pow((float3(202.0, 167.0, 117.0) / 255.0 + 0.055) / 1.055, 2.4);
			const float3 baseColor = saturate(SandColor);
			const float3 baseLinear = lerp(baseColor / 12.92, pow((baseColor + 0.055) / 1.055, 2.4), step(0.04045, baseColor));
			float3 mixed = albedo * weights.y;
			[branch]
			if (weights.x > 0.0)
			{
				const float3 side = GeneratedAlbedo.SampleGrad(SandSampler, xChart * repeats, xDx * repeats, xDy * repeats).rgb;
				mixed += weights.x * (legacy ? side : baseLinear * max(0.0, 1.0 + GeneratedColorVariation * (side / reference - 1.0)));
			}
			[branch]
			if (weights.z > 0.0)
			{
				const float3 side = GeneratedAlbedo.SampleGrad(SandSampler, zChart * repeats, zDx * repeats, zDy * repeats).rgb;
				mixed += weights.z * (legacy ? side : baseLinear * max(0.0, 1.0 + GeneratedColorVariation * (side / reference - 1.0)));
			}
			albedo = mixed;
		}
		if (useNormal)
		{
			// XZの既存法線も地表接平面の傾きに戻してから、側面の傾きと合成する。
			float3 tilt = weights.y * (normal / max(dot(normal, terrainNormal), 1e-4) - terrainNormal);
			[branch]
			if (weights.x > 0.0)
				tilt += weights.x * SandSideNormalOffset(xChart * GeneratedRepeats, xDx * GeneratedRepeats,
					xDy * GeneratedRepeats, terrainNormal, input.WorldPosition, float3(0, 0, -1), float3(0, 1, 0));
			[branch]
			if (weights.z > 0.0)
				tilt += weights.z * SandSideNormalOffset(zChart * GeneratedRepeats, zDx * GeneratedRepeats,
					zDy * GeneratedRepeats, terrainNormal, input.WorldPosition, float3(1, 0, 0), float3(0, 1, 0));
			normal = normalize(terrainNormal + tilt);
		}
	}
}
