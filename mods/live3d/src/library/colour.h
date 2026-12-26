#pragma once

#include <cstdint>

namespace OpenApoc
{
struct Colour
{
	uint8_t r, g, b, a;
	constexpr Colour(uint8_t r = 0, uint8_t g = 0, uint8_t b = 0, uint8_t a = 255) noexcept
	    : r(r), g(g), b(b), a(a)
	{
	}
	constexpr bool operator==(const Colour &o) const noexcept
	{
		return r == o.r && g == o.g && b == o.b && a == o.a;
	}
	constexpr bool operator!=(const Colour &o) const noexcept { return !(*this == o); }
};
static_assert(sizeof(Colour) == 4);
} // namespace OpenApoc
