#pragma once

#include "game/ui/tileview/citymesh.h"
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
struct FlightView;
class CityGL
{
	struct State;
	sp<State> state;

  public:
	struct Settings
	{
		CityMesh::Style style;
		bool lighting, dusk;
		const FlightView *flight = nullptr;
	};
	bool render(const CityMesh &mesh, const CityCamera &camera, Vec2<int> size,
	            const std::vector<Colour> &palette, Colour *pixels, Settings settings);
#ifdef CITY_FLIGHT
	bool renderCraft(int model, int facing, double bank, double pitch, Vec2<int> size,
	                 Colour *pixels);
#endif
};
} // namespace OpenApoc
