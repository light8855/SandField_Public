Texture3D SandGranularVolume : register(t2);
SamplerState SandVolumeSampler : register(s2);

float4 StableGranularGrain(float3 position, float viewDepth)
{
	// The generated volume contains 12 grain cells with eight voxels per cell.
	float3 grainSpace = position * float3(StableXZFrequency, StableYFrequency, StableXZFrequency);
	[branch]
	if (StableIrregularity > 0.0)
	{
		// An XZ-only warp breaks up repeated tiles without adding height sensitivity.
		float3 warpPosition = float3(grainSpace.x * 0.17, 7.31, grainSpace.z * 0.17);
		grainSpace.xz += StableIrregularity * SandNoise(warpPosition).yw;
	}

	float footprint = max(length(ddx(grainSpace)), length(ddy(grainSpace)));
	float filterFade = 1.0 - smoothstep(0.17, 0.57, footprint);
	float distanceFade = 1.0 - smoothstep(StableFadeEnd * 0.55, StableFadeEnd, viewDepth);
	float fade = filterFade * distanceFade;
	float4 grain = 0.0;
	[branch]
	if (fade > 0.0)
	{
		float lod = log2(max(1.0, footprint * 8.0));
		float4 field = SandGranularVolume.SampleLevel(SandVolumeSampler, grainSpace / 12.0, lod);
		float t = saturate(field.r * (1.5 / StableRadius));
		float cap = 1.0 - t * t * (3.0 - 2.0 * t);
		float3 gradient = (field.gba * 255.0 - 128.0) / 127.0;
		// Relative axis scales apply the chain rule without making bump strength
		// proportional to the selected grain density. The warp is deliberately small.
		gradient.y *= StableYFrequency / StableXZFrequency;
		float slope = 6.0 * t * (1.0 - t) / StableRadius;
		grain = float4(cap - 0.45, -gradient * slope * 0.18) * fade;
	}
	return grain;
}
