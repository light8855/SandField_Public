

#include "common.hlsl"


Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);
#include "shadowSampling.hlsli"

struct LIT_PS_IN
{
	float4 Position : SV_POSITION;
	float4 Diffuse : COLOR0;
	float4 DirectDiffuse : COLOR1;
	float2 TexCoord : TEXCOORD0;
	float4 NearShadowPosition : TEXCOORD1;
	float4 FarShadowPosition : TEXCOORD2;
	float ViewDepth : TEXCOORD3;
};

void main(in LIT_PS_IN In, out float4 outDiffuse : SV_Target)
{
	float shadowVisibility = CalculateShadowVisibility(In.NearShadowPosition, In.FarShadowPosition, In.ViewDepth);
	float4 lighting = In.Diffuse - In.DirectDiffuse + In.DirectDiffuse * shadowVisibility;

	if (Material.TextureEnable)
	{
		outDiffuse = g_Texture.Sample(g_SamplerState, In.TexCoord);
		outDiffuse *= lighting;
	}
	else
	{
		outDiffuse = lighting;
	}
	outDiffuse.a = In.Diffuse.a;
}

