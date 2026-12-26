#include "alien.h"
#include "citygl.h"
#include "cityinput.h"
#include "cityshaders.h"
#include "explorergl.h"
#include "miniz.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace OpenApoc
{
namespace
{
// partOf() in alien/terrain.mjs, as the shader baker numbers it. Zero stands on its own.
enum AlienPart
{
	Loose,
	Rock,
	Pillar,
	Tube,
	Organism
};

// FNV-1a over the layout that city-alien.bin was baked from.
constexpr uint64_t MAP = 0xf9012d72ebefd249;

uint64_t fingerprint(const std::vector<int> &layout)
{
	uint64_t hash = 0xcbf29ce484222325;
	for (int id : layout)
		for (int byte : {id & 255, id >> 8})
			hash = (hash ^ uint64_t(byte)) * 0x100000001b3;
	return hash;
}

BakedCity open(const std::string &file)
{
	std::ifstream input(file, std::ios::binary);
	const std::string packed{std::istreambuf_iterator<char>(input), {}};
	// A gzip header without extras is 10 bytes long.
	constexpr size_t header = 10;
	if (packed.size() < 18 || packed.compare(0, 4, std::string("\x1f\x8b\x08\x00", 4)))
		throw std::runtime_error("Cannot read " + file);
	size_t size = 0;
	std::unique_ptr<void, decltype(&mz_free)> data{
	    tinfl_decompress_mem_to_heap(packed.data() + header, packed.size() - header, &size, 0),
	    &mz_free};
	if (!data)
		throw std::runtime_error("Cannot unpack " + file);
	std::istringstream scene(std::string(static_cast<const char *>(data.get()), size));
	data.reset();
	return BakedCity::decode(scene);
}

constexpr int steps[] = {1, -1, 100, -100, 10000};
// The neighbour of a cell in one of the directions of CityMesh::Face, or -1.
int beside(int cell, int direction)
{
	const int at[] = {cell % 100, cell / 100 % 100, cell / 10000};
	const int axis = direction / 2, end = axis == 2 ? 9 : 99;
	return at[axis] == (direction % 2 ? 0 : end) ? -1 : cell + steps[direction];
}
} // namespace

AlienCity::AlienCity(const std::string &file, const CityTile *tiles,
                     const std::vector<Colour> &palette, const std::vector<int> &untouched)
    : untouched(untouched), parts(std::begin(alienParts), std::end(alienParts))
{
	if (fingerprint(untouched) != MAP)
		throw std::runtime_error("the Alien Dimension has another map than " + file);
	whole = std::move(open(file).mesh);
	loadCityTiles(whole, tiles, nullptr, 0);
	whole.unroll(palette);
	claim();
}

// Find what each shape stands for. One that sits in the middle of a tile belongs to that tile:
// to the rock of its column, to the pillar on it, or to the part at its own height. The others
// span several cells, and every surface goes with the cell it lies in.
void AlienCity::claim()
{
	std::vector<bool> taken(cells);
	for (int p = 0; p < cells; p++)
		if (parts[untouched[p]] == Rock)
			summit[p % 10000] = p / 10000;
	std::vector<const City3D::Instance *> wide;
	for (auto &item : whole.scene.instances)
	{
		const auto &at = item.center;
		const int x = int(at.x) / 32, y = int(at.y) / 32, column = 100 * y + x;
		if (at.x != 32 * x + 16 || at.y != 32 * y + 16)
		{
			wide.push_back(&item);
			continue;
		}
		int low = int(at.z) / 16;
		const auto part = [&](int z) { return z > 9 ? 0 : untouched[10000 * z + column]; };
		// Moss lies on top of its own tile.
		if (low && !part(low))
			low--;
		int high = low;
		if (!at.z)
		{
			rock[column] = true;
			high = summit[column];
		}
		else if (parts[part(low)] == Pillar)
			while (parts[part(high + 1)] == Pillar)
				high++;
		item.levels = 1 + low + 10 * high;
		for (int z = low; z <= high; z++)
			taken[10000 * z + column] = true;
	}

	owner.assign(cells, -1);
	std::vector<int> reach(cells, INT_MAX), touched;
	for (const auto *item : wide)
	{
		item->visit(touched);
		// Its own cells are those that no single tile claims. A crater in the rock has none.
		const auto own = [&](bool shared)
		{
			std::vector<int> found;
			for (int cell : touched)
				if (untouched[cell] && (shared || !taken[cell]))
					found.push_back(cell);
			return found;
		};
		auto mine = own(false);
		if (mine.empty())
			mine = own(true);
		for (int cell : touched)
			for (int other : mine)
			{
				const int x = cell % 100 - other % 100, y = cell / 100 % 100 - other / 100 % 100,
				          z = cell / 10000 - other / 10000, distance = x * x + y * y + z * z;
				if (distance < reach[cell])
				{
					reach[cell] = distance;
					owner[cell] = cells + other;
				}
			}
	}
}

CityMesh AlienCity::build(const std::vector<int> &layout) const
{
	auto mesh = whole;
	mesh.layout = layout;
	for (int cell = 0; cell < cells; cell++)
	{
		const int id = layout[cell];
		if (!id)
			continue;
		const bool same = intact(cell, layout);
		if (!same)
			mesh.expose(cell, 4, -1); // its inside
		for (int direction = 0; direction < 5; direction++)
		{
			const int next = beside(cell, direction);
			if (!same)
			{
				mesh.expose(cell, direction, next < 0 ? 0 : layout[next]);
				continue;
			}
			if (next < 0 || intact(next, layout))
				continue;
			// The shapes have no surface where parts of one thing met, nor where plants grew in
			// place of the rock below them.
			const int kind = parts[id], other = parts[untouched[next]];
			if (kind != Loose && (kind == other || (kind == Rock && !rock[cell % 10000])))
				mesh.expose(cell, direction, layout[next]);
		}
	}
	return mesh;
}

std::vector<uint8_t> AlienCity::cleared(const std::vector<int> &layout) const
{
	std::vector<uint8_t> out(cells);
	for (int i = 0; i < cells; i++)
		out[i] = untouched[i] && !layout[i];
	return out;
}

std::vector<uint8_t> AlienCity::standing(const std::vector<int> &latest,
                                         const std::vector<int> &built) const
{
	std::vector<uint8_t> out(2 * cells);
	for (int i = 0; i < cells; i++)
	{
		// A damaged part keeps its old look until the city is built again.
		out[i] = !built[i] ? 0 : latest[i] ? 1 : 2;
		out[cells + i] = !untouched[i] ? 0 : latest[i] && intact(i, built) ? 1 : 2;
	}
	return out;
}

bool Murk::prepare()
{
	if (program)
		return true;
	program = ExplorerGL::link(murkVertex, murkFragment);
	if (!program)
		return false;
	glGenVertexArrays(1, &plain);
	glUseProgram(program);
	for (auto [name, unit] : {std::pair{"depthMap", 12}, {"cloudMap", 13}, {"bounce", 9}})
		glUniform1i(glGetUniformLocation(program, name), unit);
	// Seamless turbulence, see cloudTile() in reflections.js.
	constexpr int size = 512;
	std::vector<uint8_t> pixels(size * size);
	uint32_t seed = 177;
	double weight = 103;
	const auto fade = [](double x) { return x * x * (3 - 2 * x); };
	for (int side = 4; side <= 256; side *= 2, weight *= .6)
	{
		std::vector<float> grid(side * side);
		for (auto &value : grid)
		{
			seed = seed * 1664525u + 1013904223u;
			value = float(seed / 4294967296.);
		}
		for (int p = 0; p < size * size; p++)
		{
			const double u = double(p % size) * side / size, v = double(p / size) * side / size;
			const int i = int(u), j = int(v), k = (i + 1) % side, a = j * side,
			          b = (j + 1) % side * side;
			const double s = fade(u - i), t = fade(v - j),
			             top = grid[a + i] * (1 - s) + grid[a + k] * s,
			             bottom = grid[b + i] * (1 - s) + grid[b + k] * s;
			pixels[p] += uint8_t(std::floor(weight * (top * (1 - t) + bottom * t) + .5));
		}
	}
	glGenTextures(1, &clouds);
	glActiveTexture(GL_TEXTURE13);
	glBindTexture(GL_TEXTURE_2D, clouds);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, size, size, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glGenerateMipmap(GL_TEXTURE_2D);
	return glGetError() == GL_NO_ERROR;
}

bool Murk::draw(const CityCamera &camera, Vec2<int> size, float night)
{
	if (!prepare())
		return false;
	using namespace std::chrono;
	static const auto start = steady_clock::now();
	const double yaw = camera.yaw * City3D::pi / 180, pitch = camera.pitch * City3D::pi / 180;
	const auto at = [this](const char *name) { return glGetUniformLocation(program, name); };
	glUseProgram(program);
	glUniform1f(at("time"), duration<float>(steady_clock::now() - start).count());
	glUniform1f(at("night"), night);
	glUniform1i(at("steps"), 18);
	glUniform3f(at("camera"), camera.center.x, camera.center.y, camera.center.z);
	glUniform4f(at("basis"), std::cos(yaw), std::sin(yaw), std::sin(pitch), std::cos(pitch));
	glUniform2f(at("scale"), 2 * camera.scale / size.x, 2 * camera.scale / size.y);
	// The craft may use this unit for their own textures.
	glActiveTexture(GL_TEXTURE13);
	glBindTexture(GL_TEXTURE_2D, clouds);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glBindVertexArray(plain);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glDisable(GL_BLEND);
	return glGetError() == GL_NO_ERROR;
}
} // namespace OpenApoc
