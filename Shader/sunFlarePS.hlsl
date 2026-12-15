#include "sunFlareIO.hlsli"

float4 main(SunFlarePixel input) : SV_Target
{
	[branch] if (input.coverage < .0005) return 0.0;
	const float2 fromCenter = (input.position.xy-FlareViewport.xy-FlareViewport.zw*.5)/FlareViewport.w;
	const float2 sun = (FlareCenter.xy-FlareViewport.xy-FlareViewport.zw*.5)/FlareViewport.w;
	const float distanceToSun = length(fromCenter-sun);
	const float bloom = .33*(1.0-smoothstep(.015,.29,distanceToSun));
	const float r = length(fromCenter-sun*.45);
	const float ring = .125*(1.0-smoothstep(.007,.027,abs(r-.079)));
	const float cool = .18*(1.0-smoothstep(.012,.066,length(fromCenter+sun*.30)));
	const float opposite = .13*(1.0-smoothstep(.015,.093,length(fromCenter+sun*.80)));
	const float amount = bloom+ring+cool+opposite;
	const float3 rgb = (bloom*FlareColor.rgb+ring*float3(.99,.84,.63)+cool*float3(.68,.86,.89)+
		opposite*float3(.95,.80,.66))/max(.001,amount);
	return float4(rgb,min(.38,amount*input.coverage));
}
