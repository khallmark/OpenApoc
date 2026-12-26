#pragma once

#include "citymesh.h"
#include <vector>

namespace OpenApoc
{
// The light of one frame, shared by the city, the craft and the reflections. A port of
// cityLight() in tools/city-explorer/scene-light.js.
struct CityLight
{
	static constexpr float rise = 0.81649658f; // vertical voxels to equal axes
	// A shot or a blast that lights what is around it.
	struct Source
	{
		Vec3<float> position, tail;
		float radius;
		Vec3<float> color;
		float power;
	};
	// Along the map's axes for shadows, and along equal axes for shading.
	Vec3<float> toSun, sun;
	Vec3<float> sunColor, sky, ground;
	float direction, night;
	bool wet;
	std::vector<Source> sources;
	// The local sun map's origin and size, or zero for the whole city. The city pass sets it.
	Vec3<float> shadow{0, 0, 0};

	static CityLight at(double hour, bool wet);
};

// What the light needs to know about a built city, see lighting.js and study.js.
struct CityLightMap
{
	static constexpr int lampSlots = 8;
	// 400 x 400 x 24 cells: the surfaces, and the buildings filled from their lowest surface to
	// their top, which stop the light of a blast or an engine.
	std::vector<uint8_t> occupancy, solids;
	std::vector<uint8_t> lamps;    // 400 x 400 cells of lampSlots RGBA texels
	std::vector<uint8_t> radiance; // 200 x 200 x 12 RGBA
	std::vector<uint8_t> relief;   // the atlas's slopes, tone and evening glow, RGBA
	std::vector<Vec3<float>> rooftops;

	// `cleared` marks the cells of 100 x 100 x 10 that lost their surfaces.
	CityLightMap(const CityMesh &mesh, const std::vector<Colour> &day,
	             const std::vector<Colour> &dusk, const std::vector<uint8_t> *cleared = nullptr);
};
} // namespace OpenApoc
