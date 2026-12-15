#pragma once

#include <algorithm>

namespace SandSurface
{
	enum class Interpolation { Triangles, Bilinear, Bicubic };

	// The same diagonal as the index buffer, from (1, 0) to (0, 1).
	inline float TriangleHeight(float h00, float h10, float h01, float h11, float x, float z)
	{
		if (x + z <= 1.0f)
			return h00 * (1.0f - x - z) + h10 * x + h01 * z;
		return h11 * (x + z - 1.0f) + h10 * (1.0f - z) + h01 * (1.0f - x);
	}

	inline float MonotoneTangent(float left, float right)
	{
		if (left * right <= 0.0f) return 0.0f;
		return 2.0f * left * right / (left + right);
	}

	inline float CubicSegment(float a, float b, float c, float d, float t)
	{
		if (t == 0.0f) return b;
		if (t == 1.0f) return c;
		const float s = c - b;
		const float m0 = MonotoneTangent(b - a, s);
		const float m1 = MonotoneTangent(s, d - c);
		const float value = b + t * (m0 + t * ((3.0f * s - 2.0f * m0 - m1) + t * (m0 + m1 - 2.0f * s)));
		return std::clamp(value, std::min(b, c), std::max(b, c));
	}

	// x/z are the original cell indices and tx/tz are the fractions inside it.
	// The caller supplies the outer-edge policy through heightAt.
	template<class HeightAt>
	float SampleHeight(Interpolation mode, int x, int z, float tx, float tz, const HeightAt& heightAt)
	{
		if ((tx == 0.0f || tx == 1.0f) && (tz == 0.0f || tz == 1.0f))
			return heightAt(x + static_cast<int>(tx), z + static_cast<int>(tz));

		if (mode == Interpolation::Bicubic)
		{
			float rows[4];
			for (int row = 0; row < 4; ++row)
			{
				const int r = z + row - 1;
				rows[row] = CubicSegment(heightAt(x - 1, r), heightAt(x, r),
					heightAt(x + 1, r), heightAt(x + 2, r), tx);
			}
			return CubicSegment(rows[0], rows[1], rows[2], rows[3], tz);
		}

		const float h00 = heightAt(x, z);
		const float h10 = heightAt(x + 1, z);
		const float h01 = heightAt(x, z + 1);
		const float h11 = heightAt(x + 1, z + 1);
		if (mode == Interpolation::Bilinear)
		{
			const float top = h00 + (h10 - h00) * tx;
			const float bottom = h01 + (h11 - h01) * tx;
			return top + (bottom - top) * tz;
		}
		return TriangleHeight(h00, h10, h01, h11, tx, tz);
	}
}
