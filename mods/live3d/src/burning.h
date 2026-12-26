#pragma once

#include <cmath>

namespace OpenApoc::Burning
{
// Same draft as ground/burning.js. Keep the game clock in double precision:
// rounding campaign time to float makes neighbouring frames jump together.
inline double draft(double t, double seed)
{
	return .92 + .16 * std::sin(t * (2.7 + seed) + seed * 39) +
	       .12 * std::sin(t * (6.3 + seed * 3) + seed * 71) + .07 * std::sin(t * 13.7 + seed * 113);
}

inline float source(const float *p)
{
	const double v = std::sin(p[0] * 12.9898 + p[1] * 78.233 + p[2] * 37.7) * 43758.5453;
	return float(v - std::floor(v));
}

// The rising field repeats at 256 cells, not at the end of a smoke puff.
inline float field(double clock, double seed)
{
	return float(std::floor(seed * 96) + std::fmod(clock * 3.9 / 256, 1.));
}

struct Tongue
{
	float x, y, size, gas, spark, smoke;
};

inline Tongue tongue(double t, double source, int n, float radius, float surge)
{
	const double seed = std::fmod(source * 17 + n * .618034, 1.);
	const double clock = t * (.74 + .61 * seed), angle = source * 6.28 + n * 2.4;
	const double d = radius * std::sqrt(n) * .23;
	return {float(std::cos(angle) * d),
	        float(std::sin(angle) * d),
	        float(radius * (1.12 - .105 * n) * (.45 * surge + .55 * draft(clock, seed))),
	        field(clock, seed),
	        float(std::fmod(clock * .83 + seed, 1.)),
	        float(std::fmod(clock * .38 + seed, 1.))};
}
} // namespace OpenApoc::Burning
