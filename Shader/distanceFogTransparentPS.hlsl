#include "common.hlsl"
#include "distanceFogCommon.hlsli"

Texture2D Albedo : register(t0);
SamplerState AlbedoSampler : register(s0);

float4 main(PS_IN input) : SV_Target
{
	float4 color = input.Diffuse;
	if (Material.TextureEnable)
		color *= Albedo.Sample(AlbedoSampler, input.TexCoord);
	float transmittance = FogTransmittance(length(ReconstructViewPosition(input.Position.xy, input.Position.z)));
	// Emission.w はこのPSを使う描画で、加算合成を指定する。
	color.rgb *= transmittance;
	if (Material.Emission.w == 0.0)
		color.rgb += FogColorDensity.rgb * (1.0 - transmittance);
	return color;
}
