float3 ScreenToView(float2 pixel, float depth, float2 inverseSize, float4x4 inverseProjection)
{
	float2 clip = pixel * inverseSize * float2(2.0, -2.0) + float2(-1.0, 1.0);
	float4 view = mul(float4(clip, depth, 1.0), inverseProjection);
	return view.xyz / view.w;
}

float DistanceTransmittance(float distanceFromEye, float density, float start)
{
	return exp(-density * max(0.0, distanceFromEye - start));
}
