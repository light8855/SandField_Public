
#include "common.hlsl"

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

void main(in VS_IN In, out LIT_PS_IN Out)
{

	matrix wvp;
	wvp = mul(World, View);
	wvp = mul(wvp, Projection);
	
	float4 worldNormal, normal;
	normal = float4(In.Normal.xyz, 0.0);
	worldNormal = mul(normal, World);
	worldNormal = normalize(worldNormal);

	float light = -dot(Light.Direction.xyz, worldNormal.xyz) * 0.5 + 0.5;
	light = saturate(light);

	Out.DirectDiffuse = In.Diffuse * Material.Diffuse * light * Light.Diffuse;
	Out.Diffuse = Out.DirectDiffuse;
	Out.Diffuse += In.Diffuse * Material.Ambient * Light.Ambient;
	Out.Diffuse += Material.Emission;
	Out.Diffuse.a = In.Diffuse.a * Material.Diffuse.a;
	Out.DirectDiffuse.a = 0.0f;

	float4 worldPosition = mul(In.Position, World);
	Out.Position = mul(In.Position, wvp);
	Out.TexCoord = In.TexCoord;
	Out.NearShadowPosition = mul(worldPosition, LightViewProjection[NEAR_SHADOW_CASCADE]);
	Out.FarShadowPosition = mul(worldPosition, LightViewProjection[FAR_SHADOW_CASCADE]);
	Out.ViewDepth = mul(worldPosition, View).z;

}

