#pragma once

#include "library/vec.h"
#include <array>
#include <cstdint>
#include <future>
#include <string>
#include <vector>

namespace OpenApoc
{
// What a century has left of Toronto around Mega-Primus. The file is that of
// tools/bake_toronto.py, and the coordinates are those of CityCamera.
class Toronto
{
  public:
	static constexpr int MIDDLE = 1600; // of the city, where the land's own coordinates start
	static constexpr int GROUND = 16;   // the height of the bare land
	struct Vertex
	{
		int16_t x, y, z;       // quarter units from the middle and the ground
		uint8_t light;         // that reaches this corner from the sky
		uint8_t kind;          // see ruin() in wasteland.js
		int16_t along, across; // on a road or track, in sixteenths of a unit
	};
	// Ruins that stand together, for leaving out what is not in the picture. Four vertices make
	// a surface.
	struct Block
	{
		double x, y, radius, height;
		std::vector<Vertex> vertices;
		// Where the walls that face east, west, south and north start and end. What comes before
		// shows from every side.
		std::array<int, 5> walls;
		double drop = 0;      // how far it has come down, for what is falling
		uint64_t version = 0; // another number when the vertices are others

	  private:
		friend class Toronto;
		int level, left, top;      // which chunks
		std::vector<Vertex> lines; // roads, tracks and trains, which come first in `vertices`
		double since = 0;
	};
	struct Hit
	{
		Vec3<float> at;
		float power;
	};
	int side = 0, half = 0;
	std::vector<uint8_t> map;  // shore, streets and foundations for each texel
	std::vector<Block> blocks; // what is falling comes last
	int standing = 0;          // how many are not
	int strikes = 0;           // how many hits they have taken

	// `open` has 1 for each of the city's 100x100 tiles that lies bare. Ruins stand only there.
	// The hits are those that the ruins took before.
	Toronto(const std::string &file, const std::vector<uint8_t> &open,
	        const std::vector<Hit> &hits = {});

	enum Struck
	{
		Nothing,
		Earth,
		Ruin
	};
	// The first thing on the way from one place to another, and where.
	Struck trace(Vec3<float> from, Vec3<float> to, Vec3<float> &at) const;
	// Break what is around a hit. What then has too little left to stand on comes down. Returns how
	// many cells did. The blocks change later, see advance().
	int strike(const Hit &hit);
	// Let what is loose fall until this time in seconds, and take over the blocks that are ready.
	// Returns whether the picture changes.
	bool advance(double seconds);

	// The bare tiles of a city that join the land around it.
	static std::vector<uint8_t> openLand(const std::vector<int> &layout);

  private:
	// Cells of one size. Near the city they are 5 units wide, and 10 further out.
	static constexpr int CHUNK = 32, GROUP = 4, SIDE = CHUNK * GROUP;
	static constexpr int WIDE = SIDE + 3; // with one more cell before and two after
	static int columnAt(int x, int y) { return (y & (CHUNK - 1)) * CHUNK + (x & (CHUNK - 1)); }
	struct Chunk
	{
		int height = 0;
		// For each cell 0 for air, 1 for what fell and 2 for what stands, then where the corner
		// before each cell really is, and the height of the rubble in each column.
		std::vector<uint8_t> state, corners, rubble;
	};
	struct Level
	{
		int cell, first, count; // chunks along a side
		std::vector<Chunk> chunks;
		Chunk *at(int x, int y);
		const Chunk *at(int x, int y) const { return const_cast<Level *>(this)->at(x, y); }
	};
	std::array<Level, 2> levels;

	using Cell = std::array<int, 3>;
	struct Loose
	{
		int level;
		Cell cell;
	};
	// What the worker needs to build a block, so that the cells may change meanwhile.
	struct Piece
	{
		int index = -1; // of the block, or -1 for what falls
		int level, left, top, height = 0;
		std::vector<uint8_t> cells;
		std::vector<float> heaps;
		std::vector<Vertex> lines;
	};
	std::array<std::vector<int>, 2> where; // the block of each group of chunks, or -1
	std::vector<int> dirty;                // blocks to build again
	std::vector<Loose> loose;              // what came down since the last were built
	uint64_t versions = 0;

	void cut(const std::vector<uint8_t> &open);
	uint8_t *state(int level, Cell cell);
	Piece gather(int level, int left, int top) const;
	Block build(Piece piece) const;
	std::vector<Cell> collapse(int level, const std::vector<Cell> &broken);
	void touch(int level, Cell cell);
	// Last, so that the rest outlives the worker.
	std::future<std::vector<std::pair<int, Block>>> job;
};
} // namespace OpenApoc
