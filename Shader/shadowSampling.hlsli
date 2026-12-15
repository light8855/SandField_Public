Texture2DArray g_ShadowMap : register(t1);
SamplerComparisonState g_ShadowSampler : register(s1);

bool GetShadowCoordinates(float4 shadowPosition, float2 margin, out float3 coordinates)
{
	float safeW = max(shadowPosition.w, 0.00001f);
	float3 projected = shadowPosition.xyz / safeW;
	float2 uv = projected.xy * float2(0.5f, -0.5f) + 0.5f;
	coordinates = float3(uv, projected.z);
	return shadowPosition.w > 0.0f &&
		all(uv > margin) && all(uv < 1.0f - margin) &&
		projected.z > 0.0f && projected.z < 1.0f;
}

float SampleShadowMap(float3 coordinates, uint cascade)
{
	// 3x3 PCF。比較サンプラーの bilinear filtering と合わせて硬い輪郭を和らげる。
	float pcfVisibility = 0.0f;
	const float receiverDepth = coordinates.z - ShadowDepthBias;
	[unroll]
	for (int y = -1; y <= 1; ++y)
	{
		[unroll]
		for (int x = -1; x <= 1; ++x)
		{
			float2 offset = float2((float)x, (float)y) * ShadowTexelSize;
			pcfVisibility += g_ShadowMap.SampleCmpLevelZero(g_ShadowSampler, float3(coordinates.xy + offset, cascade), receiverDepth);
		}
	}
	pcfVisibility /= 9.0f;

	// Ambient は維持し、Directional Light の直射成分だけを弱める。
	return lerp(1.0f - ShadowStrength, 1.0f, pcfVisibility);
}

float CalculateShadowVisibility(float4 nearPosition, float4 farPosition, float viewDepth)
{
	float visibility = 1.0f;
	[branch]
	if (ShadowEnabled != 0)
	{
		float3 nearCoordinates = 0.0f;
		bool useNear = false;
		[branch]
		if (viewDepth < ShadowSplitDepth)
		{
			// 近距離の端ではPCFの1テクセルと線形補間の半テクセルを確保する。
			useNear = GetShadowCoordinates(nearPosition, 1.5f * ShadowTexelSize, nearCoordinates);
		}
		[branch]
		if (useNear)
		{
			visibility = SampleShadowMap(nearCoordinates, NEAR_SHADOW_CASCADE);
		}
		[branch]
		if (!useNear || viewDepth > ShadowBlendStart)
		{
			float farVisibility = 1.0f;
			float3 farCoordinates;
			[branch]
			if (GetShadowCoordinates(farPosition, float2(0.0f, 0.0f), farCoordinates))
			{
				farVisibility = SampleShadowMap(farCoordinates, FAR_SHADOW_CASCADE);
			}
			if (useNear)
			{
				const float blend = saturate((viewDepth - ShadowBlendStart) / (ShadowSplitDepth - ShadowBlendStart));
				visibility = lerp(visibility, farVisibility, blend);
			}
			else
			{
				visibility = farVisibility;
			}
		}
	}
	return visibility;
}

