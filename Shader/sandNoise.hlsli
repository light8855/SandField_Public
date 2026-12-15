float HashSandCell(float3 cell)
{
	// Float hash avoids trigonometric work in each of the eight corners.
	float3 p = frac(cell * float3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yxz + 33.33);
	return frac((p.x + p.y) * p.z);
}

// Smooth value noise and its analytic gradient in the input coordinate system.
float4 SandNoise(float3 position)
{
	float3 cell = floor(position);
	float3 f = frac(position);
	float3 t = f * f * (3.0 - 2.0 * f);
	float3 dt = 6.0 * f * (1.0 - f);
	float a = HashSandCell(cell);
	float b = HashSandCell(cell + float3(1, 0, 0));
	float c = HashSandCell(cell + float3(0, 1, 0));
	float d = HashSandCell(cell + float3(1, 1, 0));
	float e = HashSandCell(cell + float3(0, 0, 1));
	float f1 = HashSandCell(cell + float3(1, 0, 1));
	float g = HashSandCell(cell + float3(0, 1, 1));
	float h = HashSandCell(cell + float3(1, 1, 1));
	float ab = lerp(a, b, t.x);
	float cd = lerp(c, d, t.x);
	float ef = lerp(e, f1, t.x);
	float gh = lerp(g, h, t.x);
	float low = lerp(ab, cd, t.y);
	float high = lerp(ef, gh, t.y);
	float dx = lerp(lerp(b - a, d - c, t.y), lerp(f1 - e, h - g, t.y), t.z);
	float dy = lerp(cd - ab, gh - ef, t.z);
	return float4(lerp(low, high, t.z) - 0.5, dt * float3(dx, dy, high - low));
}

float SandBandVisibility(float footprint, float frequency)
{
	return 1.0 - smoothstep(0.25, 0.70, footprint * frequency);
}

float4 SandGrainBand(float3 position, float footprint, float frequency)
{
	float visibility = SandBandVisibility(footprint, frequency);
	float4 value = 0.0;
	[branch]
	if (visibility > 0.0)
		value = SandNoise(position * frequency) * visibility;
	return value;
}
