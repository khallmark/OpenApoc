#pragma once

#include "citymesh.h"
#include "scene.h"
#include <array>
#include <string>
#include <vector>

namespace OpenApoc
{
// The viewer's scene of the Alien Dimension, and which part of the map each surface stands for.
// Its shapes show the untouched map. What is destroyed is left out of them, and the game's own
// tiles close the cut.
class AlienCity
{
	CityMesh whole;
	std::vector<int> untouched;
	std::vector<uint8_t> parts;          // AlienPart of each tile
	std::array<bool, 10000> rock{};      // columns whose rock has a shape
	std::array<uint8_t, 10000> summit{}; // the highest level of rock in each column

	void claim();

  public:
	static constexpr int cells = 100000;
	// Which cell a surface that spans several asks, in the second half of standing().
	std::vector<int> owner;
	// Throws when the file is missing or was made from another map.
	AlienCity(const std::string &file, const CityTile *tiles, const std::vector<Colour> &palette,
	          const std::vector<int> &untouched);
	CityMesh build(const std::vector<int> &layout) const;
	// Cells that lost what the light map knows of the viewer's shapes.
	std::vector<uint8_t> cleared(const std::vector<int> &layout) const;
	// CityGL's `gone`: first for the game's tiles in the city as built, then for the shapes.
	std::vector<uint8_t> standing(const std::vector<int> &latest,
	                              const std::vector<int> &built) const;
	bool intact(int cell, const std::vector<int> &layout) const
	{
		return layout[cell] == untouched[cell];
	}
};

// The fog over the finished picture, see murk.js.
class Murk
{
	unsigned program = 0, clouds = 0, plain = 0;
	bool prepare();

  public:
	// Needs the scene's depth on unit 12 and the bounced light on unit 9.
	bool draw(const CityCamera &camera, Vec2<int> size, float night);
};
} // namespace OpenApoc
