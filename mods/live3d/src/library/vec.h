#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace OpenApoc
{
template <typename T> using Vec3 = glm::vec<3, T, glm::highp>;
template <typename T> using Vec2 = glm::vec<2, T, glm::highp>;

template <typename T> static inline T clamp(const T &v, const T &min, const T &max)
{
	return v < min ? min : v > max ? max : v;
}
} // namespace OpenApoc

namespace glm
{
// To sort by.
template <typename T> bool operator<(const vec<3, T, highp> &a, const vec<3, T, highp> &b)
{
	return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z;
}
template <typename T> bool operator<(const vec<2, T, highp> &a, const vec<2, T, highp> &b)
{
	return a.x != b.x ? a.x < b.x : a.y < b.y;
}
} // namespace glm
