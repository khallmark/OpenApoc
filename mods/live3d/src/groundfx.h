#pragma once

#include "library/sp.h"
#include "library/vec.h"
#include <cstdint>
#include <vector>

namespace OpenApoc
{
struct GroundMesh;
struct GroundCamera;

// Render-only events for the browser demo. Never mutate the map or game state.
struct GroundFx
{
	struct Timeline;
	static sp<const Timeline> stage(const GroundMesh &map, int level, uint32_t seed);
	static GroundFx sample(const Timeline &scene, double seconds, const GroundCamera &camera);
	static double duration(const Timeline &scene);

	std::vector<uint32_t> removed;
	std::vector<std::vector<float>> suits;
	std::vector<float> boxes, sprites, beams, lights, tints, tails, scorch, burn;
	Vec2<double> shake{};
	size_t debrisCount = 0;
};
} // namespace OpenApoc
