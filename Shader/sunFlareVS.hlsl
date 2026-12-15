#include "common.hlsl"
#include "sunFlareIO.hlsli"

Texture2D<float> CameraDepth : register(t10);

float SkyAt(int2 p,int2 size)
{
	if (any(p < 0) || any(p >= size)) return 0.0;
	return step(0.999992,CameraDepth.Load(int3(p,0)));
}

float FilteredSky(float2 p,int2 size)
{
	// 深度値を補間すると建物の深度が空へ漏れるため、空かどうかを比較した後に補間する。
	int2 i = int2(floor(p-.5));
	float2 f = frac(p-.5);
	float a = lerp(SkyAt(i,size),SkyAt(i+int2(1,0),size),f.x);
	float b = lerp(SkyAt(i+int2(0,1),size),SkyAt(i+1,size),f.x);
	return lerp(a,b,f.y);
}

SunFlarePixel main(uint vertex : SV_VertexID)
{
	SunFlarePixel output;
	float2 corner = float2((vertex << 1) & 2,vertex & 2);
	output.position = float4(corner*float2(2,-2)+float2(-1,1),0,1);
	uint width,height;
	CameraDepth.GetDimensions(width,height);
	const int2 size = int2(width,height);
	float visibility = 0.0;
	[branch] if (Light.Enable)
	{
		const float2 rings[8] = {float2(1,0),float2(.707,.707),float2(0,1),float2(-.707,.707),
			float2(-1,0),float2(-.707,-.707),float2(0,-1),float2(.707,-.707)};
		visibility = .20*FilteredSky(FlareCenter.xy,size);
		[unroll] for (int i = 0; i < 8; ++i)
			visibility += .10*FilteredSky(FlareCenter.xy+rings[i]*max(2.5,FlareCenter.z*.84),size);
	}
	output.coverage = smoothstep(.025,.94,visibility)*FlareCenter.w;
	return output;
}
