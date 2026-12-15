#include "distanceFogCommon.hlsli"

Texture2D<float> SceneDepthTexture : register(t10);

float4 main(float4 screenPosition : SV_Position) : SV_Target
{
	float depth = SceneDepthTexture.Load(int3(int2(screenPosition.xy), 0));
	if (depth < 1.0)
	{
		float distanceFromEye = length(ReconstructViewPosition(screenPosition.xy, depth));
		return float4(FogColorDensity.rgb, 1.0 - FogTransmittance(distanceFromEye));
	}

	// 空は地平付近を霞ませ、仰角が大きい方向では既存の空色を残す。
	float3 viewRay = normalize(ReconstructViewPosition(screenPosition.xy, 0.5));
	float skyY = mul(float4(viewRay, 0.0), FogInverseView).y;
	float haze = (1.0 - FogTransmittance(FogViewParameters.w)) *
		lerp(1.0, 0.25, smoothstep(0.04, 0.42, skyY));
	return float4(FogColorDensity.rgb, haze);
}
