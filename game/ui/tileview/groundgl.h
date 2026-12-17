#pragma once

#include "library/colour.h"
#include "library/sp.h"
#include "library/vec.h"
#include <array>
#include <string>
#include <vector>

namespace OpenApoc
{
struct GroundFx;
struct GroundCamera;
struct GroundMesh
{
	struct Batch
	{
		int start, count, copies, floor;
		size_t offset;
		bool glass = false;
		std::string effect = {};
	};
	Vec3<int> size;
	int level = 0;
	size_t layouts = 0;
	std::vector<std::string> titles, keys;
	std::string label;
	Vec2<int> atlasSize;
	std::vector<Colour> atlas;
	std::vector<float> vertices;
	std::vector<Batch> batches;
	std::vector<std::array<uint16_t, 4>> instances, sprites;
	static GroundMesh decode(const std::vector<uint8_t> &data, size_t layout);
	bool visibleEffect(const GroundCamera &camera, Vec2<int> viewport, bool lift) const;
	void drawMotion(const GroundCamera &camera, Vec2<int> viewport, Colour *pixels) const;
};

struct GroundCamera
{
	double yaw, pitch, zoom;
	Vec2<double> pan;
	int level;
	bool solo, walls, mesh;
	double spriteFraction;
	double milliseconds = -1;
	const GroundFx *effects = nullptr;
};

// One renderer per static layout. Floor cuts also change the shadow casters.
class GroundGL
{
	struct State;
	sp<State> state;

  public:
	bool render(const GroundMesh &mesh, const GroundCamera &camera, Vec2<int> size, Colour *pixels);
};
} // namespace OpenApoc
