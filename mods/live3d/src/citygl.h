#pragma once

#include "citylight.h"
#include "citymesh.h"
#include "scene.h"
#include <array>
#include <functional>
#include <iosfwd>
#include <string>

namespace OpenApoc
{
// Read the uncompressed MPD3 exterior used by the public WebGL viewer. It has
// no collision data and is only suitable for the GLES city pass.
struct BakedCity
{
	struct View
	{
		std::string key;
		City3D::Point center;
		double width, height, yaw, pitch;
	};
	CityMesh mesh;
	std::array<uint8_t, 10000> outside{};
	std::vector<View> views;
	static BakedCity decode(std::istream &input);
	static constexpr size_t spriteBytes = 2048 + 6400 * 3360;
	static void drawSprites(const std::vector<uint8_t> &image, const CityCamera &camera,
	                        Vec2<int> viewport, Vec2<int> size, bool dusk, Colour *pixels);
	int groundSet(int number, City3D::Point center) const;
};

// Keep the 3D context separate from the framework's 2D renderer. The scene is
// immutable while the explorer is open, so upload it and bake sunlight once.
struct Toronto;
class CityGL
{
	struct State;
	sp<State> state;

  public:
	// A part of the city on its way down.
	struct Falling
	{
		int cell;
		float drop;
	};
	struct Settings
	{
		CityMesh::Style style;
		bool lighting, dusk;
		// Draw more into the scene, with its depth buffer and its sun shadows (texture
		// unit 2) in place. It may change any GL state except the frame buffer.
		const std::function<void()> *extra = nullptr;
		// The viewer's Dynamic light. Needs the map of the same mesh and the day palette.
		CityLight *light = nullptr;
		const CityLightMap *map = nullptr;
		// Haze and street lamps follow the point looked at, wherever the camera is.
		Vec3<double> focus{};
		// With dynamic light: draw the finished picture from the scene's colour, normal and
		// depth textures. The target has no depth of its own yet.
		const std::function<void(const std::array<unsigned, 3> &)> *finish = nullptr;
		// Fill what the city leaves empty and lend the picture until the next call, instead
		// of copying it to `pixels`.
		const Colour **opaque = nullptr;
		// One byte for each of the city's cells: 0 empty, 1 standing, 2 gone since the mesh was
		// built. Only the live view hides those.
		const std::vector<uint8_t> *gone = nullptr;
		// With `gone`: the cell that each cell's hand-made surfaces stand and fall with, or -1.
		const std::vector<int> *owner = nullptr;
		// With `gone`: which of its parts are still falling. They cast their old shadow until the
		// last is down.
		const std::vector<Falling> *falling = nullptr;
		// With `gone`: SceneFrame::faded and its fades.
		const uint8_t *faded = nullptr;
		const std::vector<SceneFade> *fades = nullptr;
		// What lies around the city in the live view.
		const Toronto *outside = nullptr;
	};
	// Tell a shader with NEARBY_LIGHT about the frame's shots and blasts.
	static void nearby(unsigned program, const CityLight &light);
	bool render(const CityMesh &mesh, const CityCamera &camera, Vec2<int> size,
	            const std::vector<Colour> &palette, Colour *pixels, Settings settings);
};
} // namespace OpenApoc
