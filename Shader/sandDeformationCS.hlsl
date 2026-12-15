#include "sandFootprintShape.hlsli"
#include "sandDeformationField.hlsli"

cbuffer DeformationDispatch : register(b0)
{
	uint4 Rect;
	float4 Domain;   // 幅、奥行き、解像度、地形セル間隔。
	float4 FromPose; // 中心XZ、横軸。
	float4 FromAxis; // 縦軸。
	float4 ToPose;
	float4 ToAxis;
	float4 Style;    // 形状、左右と種類、強さ、境界幅。
	float4 Timing;   // 現在時刻、寿命、フェード。
	uint4 Brush;     // 操作、分割数、始点接触マスク、終点接触マスク。
	uint4 Grid;      // 物理グリッドの頂点数。
};

RWTexture2D<uint> Deformation : register(u0);
RWTexture2D<float4> Preview : register(u1);
Texture2D<float> TerrainDelta : register(t0);

float Coverage(float2 q, uint mask)
{
	float2 p = saturate(.5+.5*q)*2.0;
	uint2 c = min((uint2)p,uint2(1,1));
	const uint shift = c.x+3*c.y;
	const float2 f = smoothstep(0.0,1.0,p-c);
	const float4 present = float4((mask>>shift)&1u,(mask>>(shift+1))&1u,
		(mask>>(shift+3))&1u,(mask>>(shift+4))&1u);
	return lerp(lerp(present.x,present.y,f.x),lerp(present.z,present.w,f.x),f.y);
}

[numthreads(8,8,1)]
void main(uint3 thread : SV_DispatchThreadID)
{
	if (any(thread.xy >= Rect.zw)) return;
	const uint2 texel = Rect.xy+thread.xy;
	[branch]
	if (Brush.x == 2)
	{
		const float scale = Domain.z/(float)Rect.z;
		const int2 center = (int2)((thread.xy+.5)*scale);
		const int stride = max(1,(int)(scale*.25));
		float value = 0.0;
		[unroll]
		for (int y=-1;y<=1;++y)
			[unroll]
			for (int x=-1;x<=1;++x)
			{
				const int2 p = clamp(center+int2(x,y)*stride,0,(int)Domain.z-1);
				value = max(value,SandPressure(Deformation[p],Timing.x,Timing.y,Timing.z));
			}
		Preview[texel] = float4(value.xxx,1.0);
		return;
	}

	const uint old = Deformation[texel];
	const float2 uv = (texel+.5)/Domain.z;
	[branch]
	if (Brush.x == 1)
	{
		if ((old&255u) == 0) return;
		// 地形の三角形補間と同じ対角線で、頂点の実変化量を参照する。
		const float2 p = float2(uv.x,1.0-uv.y)*(Grid.xy-1);
		const int2 cell = min((int2)p,(int2)Grid.xy-2);
		const float2 f = p-cell;
		const float h0 = TerrainDelta.Load(int3(cell,0));
		const float h1 = TerrainDelta.Load(int3(cell+int2(1,0),0));
		const float h2 = TerrainDelta.Load(int3(cell+int2(0,1),0));
		const float h3 = TerrainDelta.Load(int3(cell+int2(1,1),0));
		const float delta = f.x+f.y<=1.0 ? h0+(h1-h0)*f.x+(h2-h0)*f.y :
			h3+(h2-h3)*(1.0-f.x)+(h1-h3)*(1.0-f.y);
		if (delta > .0005)
		{
			const float factor = exp(-12.0*delta);
			const uint reduced = factor < .035 ? 0u : (uint)floor((old&255u)*factor);
			Deformation[texel] = (old&0xffffff00u)|reduced;
		}
		return;
	}

	const float2 world = (uv-.5)*Domain.xy;
	float deposit = 0.0;
	[loop]
	for (uint i=0;i<=Brush.y;++i)
	{
		const float t = Brush.y ? (float)i/Brush.y : 1.0;
		const float2 delta = world-lerp(FromPose.xy,ToPose.xy,t);
		const float2 q = float2(dot(delta,lerp(FromPose.zw,ToPose.zw,t)),
			dot(delta,lerp(FromAxis.xy,ToAxis.xy,t)));
		if (any(abs(q)>1.45)) continue;
		const float s = SandPrintShape(q,Style.y,Style.x,0,0).x;
		const float edge = max(.02,Style.w);
		const float mask = (Brush.z==511u && Brush.w==511u) ? 1.0 :
			lerp(Coverage(q,Brush.z),Coverage(q,Brush.w),t);
		deposit = max(deposit,(1.0-smoothstep(-.24-edge,edge,s))*mask);
	}
	const float amount = saturate(deposit*Style.z);
	if (amount < .5/255.0) return;
	const uint value = (uint)round(255.0*max(amount,SandPressure(old,Timing.x,Timing.y,Timing.z)));
	const uint tick = (uint)(Timing.x*64.0)&0xffffffu;
	Deformation[texel] = (tick<<8)|value;
}
