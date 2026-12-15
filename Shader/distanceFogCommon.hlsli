#include "sceneDepthMath.hlsli"

cbuffer DistanceFogBuffer : register(b8)
{
	float4x4 FogInverseProjection;
	float4x4 FogInverseView;
	float4 FogColorDensity;
	float4 FogViewParameters;
}

float3 ReconstructViewPosition(float2 pixel, float depth)
{
	return ScreenToView(pixel,depth,FogViewParameters.xy,FogInverseProjection);
}

float3 ReconstructWorldPosition(float2 pixel, float depth)
{
	return mul(float4(ReconstructViewPosition(pixel, depth), 1.0), FogInverseView).xyz;
}

float FogTransmittance(float distanceFromEye)
{
	return DistanceTransmittance(distanceFromEye,FogColorDensity.w,FogViewParameters.z);
}
