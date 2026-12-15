#include "common.hlsl"

struct ParticleVertex
{
	float4 position : POSITION0;
	float2 uv : TEXCOORD0;
	float4 positionSize : PARTICLE_POSITION0;
	float4 color : PARTICLE_COLOR0;
};

PS_IN main(ParticleVertex input)
{
	// Worldにはエミッタ共通のビルボード回転だけが入る。
	float size = input.positionSize.w;
	float4x4 world = float4x4(
		World[0] * size, World[1] * size, World[2] * size,
		float4(input.positionSize.xyz, 1.0f));

	PS_IN result;
	result.Position = mul(input.position, mul(mul(world, View), Projection));
	result.Diffuse = input.color;
	result.TexCoord = input.uv;
	return result;
}
