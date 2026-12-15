cbuffer SandFootprintBuffer : register(b7)
{
	float4 FootprintTime;       // 現在時刻、寿命、時間フェード、粗さの差
	float4 FootprintRelief;     // 凹み、縁、靴底・猿の凹凸倍率。負値は種類別OFF
	float4 FootprintSurface;    // 色、微細法線、風紋、Glitter
	float4 FootprintBounds;
	float4 FootprintMap;       // 解像度、幅、奥行き、圧痕深さの倍率。
	float4 FootprintOptions;    // 形状、擦れ跡モード、擦れ跡の強度
	float4 FootprintShade;      // 色差と環境光遮蔽の強さ。
};

struct SandPrint
{
	float4 centerAcross;
	float4 alongTimeKind;
	float4 erosion;
	float4 sweep;              // 始点のXZ差、相対回転、擦れ跡フラグ
};

StructuredBuffer<SandPrint> SandPrints : register(t7);
StructuredBuffer<uint4> SandPrintTiles : register(t8);
Texture2D<uint> SandDeformation : register(t9);

struct SandImprint
{
	float2 gradient;
	float interior;
};

#include "sandFootprintShape.hlsli"
#include "sandDeformationField.hlsli"

float2 SandPrintRotate(float2 p, float angle)
{
	float sn, cs;
	sincos(angle,sn,cs);
	return float2(cs*p.x-sn*p.y,sn*p.x+cs*p.y);
}

float3 SandPrintWorldShape(float2 delta, float2 u, float2 v, float code, float2 sweep, float2 rotation)
{
	const float3 shape = SandPrintShape(float2(dot(delta,u),dot(delta,v)),code,FootprintOptions.x,sweep,rotation);
	return float3(shape.x,shape.y*u+shape.z*v);
}

float3 SandPrintSweepPose(SandPrint mark, float2 delta, float2 u, float2 v, float t)
{
	const float angle = mark.sweep.z*t;
	float3 sampleShape = SandPrintWorldShape(SandPrintRotate(delta-mark.sweep.xy*t,angle),u,v,mark.alongTimeKind.w,0.0,0.0);
	sampleShape.yz = SandPrintRotate(sampleShape.yz,-angle);
	return sampleShape;
}

float3 SandPrintSweep(SandPrint mark, float2 delta, float2 u, float2 v, float2 q)
{
	const float2 span = float2(dot(mark.sweep.xy,u),dot(mark.sweep.xy,v));
	const float spanSq = dot(span,span);
	const float t = spanSq > 1e-6 ? saturate(dot(q,span)/spanSq) : .5;
	if (any(abs(q-t*span) > 2.6)) return float3(4,0,0);
	// 楕円を並べず、各楕円の中心が通る区間全体を評価する。回転した場合も圧痕を連続させる。
	if (FootprintOptions.x > .5 || abs(mark.alongTimeKind.w) > 1.5)
	{
		const float angle = mark.sweep.z*.5;
		const float2 sweep = SandPrintRotate(mark.sweep.xy,angle);
		const float aspect = length(u)/max(length(v),1e-5);
		const float2 rotation = sin(angle)*float2(aspect,-1.0/max(aspect,1e-5));
		float3 shape = SandPrintWorldShape(SandPrintRotate(delta,angle),u,v,mark.alongTimeKind.w,
			float2(dot(sweep,u),dot(sweep,v)),rotation);
		shape.yz = SandPrintRotate(shape.yz,-angle);
		return shape;
	}

	// 区間上の最近接姿勢と両端を比較する。回転が大きい場合は中間姿勢も評価する。
	float3 shape = SandPrintSweepPose(mark,delta,u,v,t);
	if (spanSq > 1e-6 && t > 0.0 && t < 1.0)
		shape.yz -= (span.x*u+span.y*v)*(dot(shape.yz,mark.sweep.xy)/spanSq);
	const float3 first = SandPrintSweepPose(mark,delta,u,v,0);
	const float3 last = SandPrintSweepPose(mark,delta,u,v,1);
	if (first.x < shape.x) shape = first;
	if (last.x < shape.x) shape = last;
	if (abs(mark.sweep.z) > .14)
	{
		const float3 middle = SandPrintSweepPose(mark,delta,u,v,.5);
		if (middle.x < shape.x) shape = middle;
	}
	return shape;
}

float SandPrintReliefSlope(float d)
{
	const float deep = saturate((d+.65)/.70);
	const float rim = saturate((d+.14)/.37);
	return FootprintRelief.x*(6.0/.70)*deep*(1.0-deep) +
		FootprintRelief.y*(32.0/.37)*rim*(1.0-rim)*(1.0-2.0*rim);
}

float4 PressureWeights(float t)
{
	const float a = 1.0-t;
	return float4(a*a*a,4.0-6.0*t*t+3.0*t*t*t,1.0+3.0*t+3.0*t*t-3.0*t*t*t,t*t*t)/6.0;
}

float4 PressureDerivatives(float t)
{
	const float a = 1.0-t;
	return float4(-.5*a*a,-2.0*t+1.5*t*t,.5+t-1.5*t*t,.5*t*t);
}

SandImprint ReadDeformationImprint(float2 worldXZ)
{
	SandImprint result = (SandImprint)0;
	const float2 screenSpan = float2(length(ddx(worldXZ)),length(ddy(worldXZ)));
	const float filter = 1.0-smoothstep(.055,.18,max(screenSpan.x,screenSpan.y));
	const float2 uv = worldXZ/FootprintMap.yz+.5;
	const float2 border = 2.0*FootprintMap.yz/FootprintMap.x;
	if (filter <= 0.0 || any(worldXZ < FootprintBounds.xy-border) || any(worldXZ > FootprintBounds.zw+border) ||
		any(uv < 0.0) || any(uv > 1.0)) return result;

	const float2 p = uv*FootprintMap.x-.5;
	const int2 cell = (int2)floor(p);
	const int maxIndex = (int)FootprintMap.x-1;
	const float2 f = frac(p);
	// 圧力場の補間と勾配を同じ三次Bスプラインから求め、セル境界の法線の飛びを抑える。
	const float4 wx = PressureWeights(f.x), wy = PressureWeights(f.y);
	const float4 dx = PressureDerivatives(f.x), dy = PressureDerivatives(f.y);
	float pressure = 0.0;
	float2 dp = 0.0;
	[unroll]
	for (int y=0;y<4;++y)
	{
		float4 row = 0.0;
		[unroll]
		for (int x=0;x<4;++x)
		{
			const uint packed = SandDeformation.Load(int3(clamp(cell+int2(x-1,y-1),0,maxIndex),0));
			row[x] = SandPressure(packed,FootprintTime.x,FootprintTime.y,FootprintTime.z);
		}
		const float weightedRow = dot(row,wx);
		pressure += weightedRow*wy[y];
		dp += float2(dot(row,dx)*wy[y],weightedRow*dy[y]);
	}
	dp *= FootprintMap.x/FootprintMap.yz;
	// 圧痕を最大値で合成した後の圧力場から、外周だけに盛り上がりを作る。
	const float deep = saturate((pressure-.12)/.78);
	const float rim = saturate(pressure/.30);
	const float dz = -FootprintRelief.x*FootprintMap.w*(6.0/.78)*deep*(1.0-deep) +
		FootprintRelief.y*(32.0/.30)*rim*(1.0-rim)*(1.0-2.0*rim);
	const float2 gradient = dz*dp;
	result.gradient = gradient*(filter/max(1.0,length(gradient)/1.4));
	result.interior = smoothstep(.15,.80,pressure)*filter;
	return result;
}

SandImprint ReadSandImprint(float2 worldXZ)
{
	SandImprint result = (SandImprint)0;
	[branch]
	if (FootprintMap.x > 0.0)
		result = ReadDeformationImprint(worldXZ);
	else if (FootprintTime.y > 0.0)
	{
		const float2 dx = ddx(worldXZ), dy = ddy(worldXZ);
		[branch]
		if (all(worldXZ >= FootprintBounds.xy) && all(worldXZ <= FootprintBounds.zw))
		{
			const uint2 tile = (uint2)clamp(floor(worldXZ + 32.0), 0.0, 63.0);
			const uint4 entries = SandPrintTiles[tile.y * 64 + tile.x];
			float influence = 0.0;
			const bool envelope = FootprintOptions.x > .5 || FootprintOptions.y > .5;
			float outline = 4.0, outlineOpacity = 0.0;
			float2 outlineGradient = 0.0;
			[loop]
			for (uint slot = 0; slot < 8; ++slot)
			{
				const uint index = (entries[slot >> 1u] >> ((slot & 1u) * 16u)) & 65535u;
				if (index == 0u) break;
				const SandPrint mark = SandPrints[index - 1u];
				const float code = mark.alongTimeKind.w;
				const float strength = abs(code) < 1.5 ? FootprintRelief.z : FootprintRelief.w;
				if (strength < 0.0) continue;
				const float2 delta = worldXZ - mark.centerAcross.xy;
				const float2 u = mark.centerAcross.zw, v = mark.alongTimeKind.xy;
				const float2 q = float2(dot(delta, u), dot(delta, v));
				const bool isSweep = mark.sweep.w > .5;
				if (!isSweep && any(abs(q) > 1.33)) continue;
				const float2 qdx = float2(dot(dx,u),dot(dx,v)), qdy = float2(dot(dy,u),dot(dy,v));
				const float filter = 1.0 - smoothstep(.40, 1.50, max(length(qdx), length(qdy)));
				const float age = FootprintTime.x - mark.alongTimeKind.z;
				const float duration = max(FootprintTime.z, .01);
				const float life = 1.0 - smoothstep(FootprintTime.y - duration, FootprintTime.y, age);
				const float changed = smoothstep(0.0, .35, FootprintTime.x - mark.erosion.x);
				const float alpha = filter * life * lerp(mark.erosion.y, mark.erosion.z, changed) *
					(isSweep ? saturate(FootprintOptions.z) : 1.0);
				if (alpha <= 0.0) continue;
				[branch]
				if (envelope)
				{
					float3 surface;
					if (isSweep) surface = SandPrintSweep(mark,delta,u,v,q);
					else surface = SandPrintWorldShape(delta,u,v,code,0.0,0.0);
					if (surface.x > .38) continue;
					// 合成は外周で一度だけ行う。重複で輪郭を膨らませず、勾配の切替だけをなじませる。
					const float d = surface.x + (1.0-alpha)*.24;
					const float mixAmount = saturate(.5 + .5*(outline-d)/.12);
					outline = min(outline,d);
					outlineGradient = lerp(outlineGradient,surface.yz,mixAmount);
					outlineOpacity = lerp(outlineOpacity,strength*alpha,mixAmount);
					const float compressed = (1.0-smoothstep(-.34,.05,surface.x))*alpha;
					result.interior = max(result.interior,compressed);
					continue;
				}
				const float3 shape = SandPrintShape(q,code,0,0.0,0.0);
				const float deep = saturate((shape.x + .65) / .70);
				const float rim = saturate((shape.x + .14) / .37);
				const float bump = rim * (1.0 - rim);
				const float depressionSlope = FootprintRelief.x * (6.0 / .70) * deep * (1.0 - deep);
				const float rimSlope = FootprintRelief.y * (32.0 / .37) * bump * (1.0 - 2.0 * rim);
				result.gradient += (shape.y * u + shape.z * v) * ((depressionSlope + rimSlope) * strength * alpha);
				influence += (1.0 - smoothstep(.12, .24, shape.x)) * alpha;
				const float compressed = (1.0 - smoothstep(-.34, .05, shape.x)) * alpha;
				result.interior = max(result.interior, compressed);
			}
			if (envelope)
				result.gradient = outlineGradient*(outlineOpacity*SandPrintReliefSlope(outline));
			else
			{
				// 従来形状の比較用合成。
				result.gradient /= max(1.0, influence);
			}
		}
	}
	return result;
}

