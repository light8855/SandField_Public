#include "common.hlsl"
#include "groundDustIO.hlsli"

DustPixel main(uint vertex : SV_VertexID, float4 positionLength : DUST_POSITION,
	float4 shapeAge : DUST_SHAPE, float4 directionSeed : DUST_DIRECTION, float4 dispersal : DUST_DISPERSAL,
	float4 drop : DUST_RIBBON_DROP, float4 support : DUST_RIBBON_ALPHA)
{
	DustPixel output;
	float2 corner = float2((vertex & 1) * 2.0 - 1.0, 1.0 - ((vertex >> 1) & 1) * 2.0);
	output.ribbon = float3(1.0,0.0,0.0);
	float bend = 0.0;
	[branch] if (DustAirAndLight.x != 0.0)
	{
		// 後端から先端まで5断面のストリップ。断面間は滑らかに補間する。
		corner = float2((vertex >> 1)*0.5-1.0,1.0-(vertex & 1)*2.0);
		if (DustAirAndLight.x == 1.0) bend = -drop.w*corner.x*corner.x;
		else
		{
			float u = smoothstep(0.0,1.0,abs(corner.x));
			float local = lerp(drop.y,corner.x < 0.0 ? drop.x : drop.z,u);
			output.ribbon.xy = float2(lerp(support.y,corner.x < 0.0 ? support.x : support.z,u),support.w);
			if (DustAirAndLight.x == 3.0) output.ribbon.z = local;
			else bend = -local;
		}
	}
	float3 center = mul(float4(positionLength.xyz,1.0),View).xyz;
	float3 world;
	[branch] if (DustBaseWindMode.z != 0.0)
	{
		const float3 along = float3(DustBaseWindMode.x,0.0,DustBaseWindMode.y);
		float3 across = float3(-along.z,0.0,along.x);
		const float3 toEye = -mul(center,transpose((float3x3)View));
		const float side = dot(toEye,across);
		// 長軸は地面と基準風向に固定し、横方向だけを視点側へ緩やかに傾ける。
		across.y = -0.62 * side / (abs(side) + max(0.6,abs(toEye.y)));
		float3 offset = along * (corner.x * positionLength.w * 0.5) +
			normalize(across) * (corner.y * shapeAge.w);
		offset.y += bend;
		if (dispersal.x >= 0.0) offset.y += directionSeed.x * (0.5 + 0.5 * corner.x);
		world = positionLength.xyz + offset;
		output.viewPosition = mul(float4(world,1.0),View).xyz;
	}
	else
	{
		float3 wind = mul(float4(directionSeed.x,0.0,directionSeed.y,0.0),View).xyz;
		float horizontal = abs(wind.x) / max(0.01,length(wind));
		float shear = clamp(wind.y / max(0.2, length(wind)), -0.22, 0.22);
		float2 offset = float2(corner.x * positionLength.w * lerp(0.55,1.0,horizontal) * 0.5,
			corner.y * shapeAge.x * 0.5 + corner.x * shapeAge.x * shear);
		output.viewPosition = center + float3(offset,0.0);
		world = positionLength.xyz + mul(float3(offset,0.0),transpose((float3x3)View));
	}
	output.position = mul(float4(output.viewPosition,1.0),Projection);
	output.nearShadow = mul(float4(world,1.0),LightViewProjection[NEAR_SHADOW_CASCADE]);
	output.farShadow = mul(float4(world,1.0),LightViewProjection[FAR_SHADOW_CASCADE]);
	output.uv = corner;
	output.motion = float3(shapeAge.y, shapeAge.z, directionSeed.z);
	output.terrain = directionSeed.w;
	output.dispersal = dispersal;
	return output;
}
