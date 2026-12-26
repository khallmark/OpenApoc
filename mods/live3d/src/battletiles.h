#pragma once

#include "battlescene.h"
#include "groundgl.h"
#include <boost/property_tree/ptree_fwd.hpp>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace OpenApoc
{
// One tileset from the pack written by tools/bake_battle3d.py: the shape and picture of every
// part, and how neighbouring parts join. Follows scene() in ground/model.js, which places the
// same parts for the web viewer's authored layouts.
class BattleTiles
{
  public:
	// Throws when the pack is missing or damaged. The pictures are those of all props.
	BattleTiles(const std::string &pack, const std::string &pictures);
	// Place these parts. Changes only what a layout holds: size, instances and batches.
	void place(const BattleFrame &frame);
	// The parts between tiles, which change on every frame.
	void move(const BattleFrame &frame);
	GroundMesh map;
	// What the pack was baked from, see ground/stamps.mjs. Empty in older packs.
	std::string stamp;

  private:
	// What a prop draws in one tile.
	struct Piece
	{
		struct Moving
		{
			GroundMesh::Motion motion;
			float alpha;
			GroundMesh::Level shape;
		};
		std::vector<GroundMesh::Level> levels;
		std::vector<float> errors;
		std::vector<Moving> moving;
		int shared;
	};
	// A prop over several tiles, as wholes() in ground/props.js knows them.
	struct Whole
	{
		struct Tile
		{
			Vec3<int> origin;
			bool optional;
			std::unordered_set<std::string> tags;
			int piece;
		};
		std::vector<Tile> tiles;
		size_t anchor = 0;
	};
	std::vector<Piece> pieces;
	std::vector<Whole> wholes;
	std::unordered_map<std::string, int> singles;
	std::unordered_map<std::string, int> fixtures; // what hangs on a wall, which stays
	int piece(const boost::property_tree::ptree &levels, const boost::property_tree::ptree &moving,
	          int shared);
	void loadProps(const boost::property_tree::ptree &props, const std::string &pictures);
	// The piece that each tile's feature belongs to.
	std::unordered_map<int, int> props(const std::vector<uint32_t> &records, Vec3<int> size) const;
	struct Shape
	{
		int start, count;
		bool glass, field;
		int texture, group, loose, underColumn, onPad;
		std::string effect;
	};
	struct Part
	{
		int sprite = 0, shape = -1;
		bool cutout = false;
		std::string tag;
	};
	std::vector<Shape> shapes;
	std::array<Part, 1024> parts;
	int tube = -1, joined = -1;
	std::array<int, 3> faces{-1, -1, -1};
	bool office = false;
	// The walls at rest, as tile * 4 + kind.
	std::unordered_set<int> walls;
	// Floors that show another height than they block. See plainFloors in groundmesh.cpp.
	bool plain(int sprite) const;
};
} // namespace OpenApoc
