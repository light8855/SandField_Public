#include "common.hlsl"

Texture2D SkyTexture : register(t0);
SamplerState SkySampler : register(s0);

cbuffer SkySunBuffer : register(b10)
{
	float4x4 SunInverseProjection;
	float4 SunViewport;
	float4 SunColorBrightness;
	float4 SunDisc;
	float4 SunGlow;
	float4 SunStar;
	float4 SunScreen;
};

float RayProfile(float along,float across)
{
	const float t = abs(along)/max(.00001,SunStar.x);
	const float profileWidth = SunStar.y*lerp(1.0,.24,saturate(t));
	const float2 footprint = abs(SunViewport.zw*SunScreen.zw);
	// 光条がサブピクセル幅になる先端は、画素幅に広げた分だけ濃さを下げる。
	const float width = max(profileWidth,max(footprint.x,footprint.y)*.85);
	const float narrow = across/width;
	return (1.0-smoothstep(.05,1.0,t))*exp2(-3.0*narrow*narrow)*(profileWidth/width);
}

float4 main(PS_IN input) : SV_Target
{
	float4 sky = input.Diffuse;
	if (Material.TextureEnable) sky = SkyTexture.Sample(SkySampler,input.TexCoord) * input.Diffuse;
	const float3 travel = Light.Direction.xyz;
	if (!Light.Enable || dot(travel,travel) < 0.0001) return sky;

	// Light.Directionは光の進行方向。地上から太陽を見る方角は逆向き。
	const float3 toSun = normalize(mul(float4(-travel,0.0),View).xyz);
	const float2 ndc = (input.Position.xy-SunViewport.xy)*SunViewport.zw+float2(-1.0,1.0);
	const float3 ray = normalize(mul(float4(ndc,1.0,1.0),SunInverseProjection).xyz);
	const float sine = length(cross(ray,toSun));
	const float edge = max(fwidth(sine)*0.65,0.00001);
	const float disc = 1.0-smoothstep(max(0.0,SunDisc.x-edge),SunDisc.x+edge,sine);
	const float halo = (1.0-smoothstep(SunDisc.x,SunDisc.y,sine))*SunDisc.z;
	const float nearSide = step(0.0,dot(ray,toSun));
	const float brightness = SunColorBrightness.w*nearSide;
	if (SunGlow.x <= 0.0 && SunStar.z <= 0.0)
	{
		sky.rgb = lerp(sky.rgb,SunColorBrightness.rgb,max(disc,halo)*brightness);
		return sky;
	}

	// LDRでは円盤、内側の白い発光、外側の暖色を別々に空色へ混ぜる。
	const float broad = 1.0-smoothstep(SunDisc.x,max(SunGlow.x,SunDisc.x+.00001),sine);
	const float outer = broad*broad*SunGlow.y;
	float rays = 0.0;
	[branch] if (SunStar.z > 0.0)
	{
		const float2 offset = (ndc-SunScreen.xy)*SunScreen.zw;
		const float live = 1.0-smoothstep(SunStar.x*.70,SunStar.x,sine);
		rays = max(RayProfile(offset.x,offset.y),RayProfile(offset.y,offset.x)) * live * SunStar.z;
	}
	sky.rgb = lerp(sky.rgb,SunColorBrightness.rgb,outer*brightness);
	sky.rgb = lerp(sky.rgb,float3(1.0,.96,.87),max(halo,rays)*brightness);
	sky.rgb = lerp(sky.rgb,float3(1.0,.997,.985),disc*brightness);
	return sky;
}
