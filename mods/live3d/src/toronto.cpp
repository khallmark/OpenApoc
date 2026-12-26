#include "toronto.h"
#include "miniz.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <glm/geometric.hpp>
#include <iterator>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>

namespace OpenApoc
{
namespace
{
constexpr int CITY = 100, TILE = 32;
// Outside and inside walls, a broken top, a roof and rubble, and then the kinds in the file.
enum Kind : uint8_t
{
	Wall,
	Torn,
	Broken,
	Roof,
	Rubble,
	Road = 6,
	Concrete,
	Track,
	Train
};

int floorDiv(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }

// The same number for the same place in every game.
float chance(int a, int b, int c = 0)
{
	uint32_t n = uint32_t(a) * 1597334673u ^ uint32_t(b) * 3812015801u ^ uint32_t(c) * 2798796415u;
	n = (n ^ n >> 15) * 2246822519u;
	n = (n ^ n >> 13) * 3266489917u;
	return float((n ^ n >> 16) & 0xffffff) / 0xffffff;
}

float drift(float px, float py)
{
	const int x = int(std::floor(px)), y = int(std::floor(py));
	float u = px - x, v = py - y;
	u *= u * (3 - 2 * u);
	v *= v * (3 - 2 * v);
	return (chance(x, y) * (1 - u) + chance(x + 1, y) * u) * (1 - v) +
	       (chance(x, y + 1) * (1 - u) + chance(x + 1, y + 1) * u) * v;
}

int16_t quarter(float v) { return int16_t(std::lround(std::clamp(v * 4, -32767.f, 32767.f))); }

Vec3<float> place(const Toronto::Vertex &v)
{
	return Vec3<float>{v.x, v.y, v.z} * .25f +
	       Vec3<float>{Toronto::MIDDLE, Toronto::MIDDLE, Toronto::GROUND};
}

// Whether this piece of a road or railway is a train, or a road on pillars. The rest is ground.
bool stands(const Toronto::Vertex *v)
{
	return v->kind == Train || ((v->kind == Road || v->kind == Concrete) &&
	                            std::max({v[0].z, v[1].z, v[2].z, v[3].z}) > 6 * 4);
}

// How far a place is from the nearest tile that Mega-Primus has built on.
class Room
{
	const std::vector<uint8_t> &open;

  public:
	static constexpr int REACH = 12;
	explicit Room(const std::vector<uint8_t> &open) : open(open) {}
	float operator()(float x, float y) const
	{
		const int tx = int(std::floor(x / TILE)), ty = int(std::floor(y / TILE));
		float best = REACH * TILE;
		for (int j = std::max(0, ty - REACH); j <= std::min(CITY - 1, ty + REACH); j++)
			for (int i = std::max(0, tx - REACH); i <= std::min(CITY - 1, tx + REACH); i++)
				if (!open[j * CITY + i])
					best = std::min(best,
					                std::hypot(std::max({i * TILE - x, x - (i + 1) * TILE, 0.f}),
					                           std::max({j * TILE - y, y - (j + 1) * TILE, 0.f})));
		return best;
	}
};
} // namespace

std::vector<uint8_t> Toronto::openLand(const std::vector<int> &layout)
{
	const auto bare = [&](int i) { return layout[i] >= 169 && layout[i] <= 177; };
	std::vector<uint8_t> open(CITY * CITY);
	std::vector<int> next;
	const auto visit = [&](int x, int y)
	{
		const int i = y * CITY + x;
		if (x < 0 || y < 0 || x >= CITY || y >= CITY || open[i] || !bare(i))
			return;
		open[i] = 1;
		next.push_back(i);
	};
	for (int i = 0; i < CITY; i++)
		for (int end : {0, CITY - 1})
		{
			visit(i, end);
			visit(end, i);
		}
	while (!next.empty())
	{
		const int i = next.back(), x = i % CITY, y = i / CITY;
		next.pop_back();
		visit(x - 1, y);
		visit(x + 1, y);
		visit(x, y - 1);
		visit(x, y + 1);
	}
	return open;
}

Toronto::Chunk *Toronto::Level::at(int x, int y)
{
	x -= first;
	y -= first;
	return x < 0 || y < 0 || x >= count || y >= count ? nullptr : &chunks[y * count + x];
}

// Leave out what Mega-Primus was built over. What stands next to it stays low, so that it never
// hides the city: from the classic angle a ruin covers 1.41 times its height behind it.
void Toronto::cut(const std::vector<uint8_t> &open)
{
	const Room room{open};
	for (auto &level : levels)
		for (int i = 0; i < int(level.chunks.size()); i++)
		{
			auto &chunk = level.chunks[i];
			const int left = (level.first + i % level.count) * CHUNK * level.cell,
			          top = (level.first + i / level.count) * CHUNK * level.cell,
			          size = CHUNK * level.cell, reach = Room::REACH * TILE;
			if (chunk.rubble.empty() || left > CITY * TILE + reach || left + size < -reach ||
			    top > CITY * TILE + reach || top + size < -reach)
				continue;
			for (int y = 0; y < CHUNK; y++)
				for (int x = 0; x < CHUNK; x++)
				{
					const float px = left + (x + .5f) * level.cell,
					            py = top + (y + .5f) * level.cell, far = room(px, py);
					if (far >= reach)
						continue;
					const int column = y * CHUNK + x;
					const float most =
					    far < 10 ? 0
					             : 5 + (far - 10) / 1.45f * (.55f + .45f * drift(px / 34, py / 34));
					for (int z = std::max(0, int(std::ceil(most / level.cell))); z < chunk.height;
					     z++)
					{
						auto &state = chunk.state[z * CHUNK * CHUNK + column];
						state = std::min<uint8_t>(state, 1);
					}
					chunk.rubble[column] = std::min(chunk.rubble[column],
					                                uint8_t(std::min(255.f, far < 10 ? 0 : far)));
				}
		}
}

// A copy of the cells and the rubble of a group of chunks, and of what touches it.
Toronto::Piece Toronto::gather(int l, int left, int top) const
{
	const auto &level = levels[l];
	Piece piece;
	piece.level = l;
	piece.left = left;
	piece.top = top;
	std::array<const Chunk *, (GROUP + 2) * (GROUP + 2)> near{};
	for (int j = 0; j < GROUP + 2; j++)
		for (int i = 0; i < GROUP + 2; i++)
			if (const auto *chunk = near[j * (GROUP + 2) + i] = level.at(left + i - 1, top + j - 1))
				if (i <= GROUP && j <= GROUP)
					piece.height = std::max(piece.height, chunk->height);
	const auto chunkAt = [&](int x, int y)
	{ return near[(floorDiv(y, CHUNK) + 1) * (GROUP + 2) + floorDiv(x, CHUNK) + 1]; };

	// One layer of air below and above.
	piece.cells.resize(size_t(WIDE) * WIDE * (piece.height + 2));
	for (int y = -1; y < SIDE + 2; y++)
		for (int x = -1; x < SIDE + 2;)
		{
			// As far as the chunk goes.
			const int end = std::min(SIDE + 2, (floorDiv(x, CHUNK) + 1) * CHUNK);
			if (const auto *chunk = chunkAt(x, y))
				for (int z = 0; z < std::min(piece.height, chunk->height); z++)
					std::copy_n(&chunk->state[z * CHUNK * CHUNK + columnAt(x, y)], end - x,
					            &piece.cells[(size_t(z + 1) * WIDE + y + 1) * WIDE + x + 1]);
			x = end;
		}
	piece.heaps.resize((SIDE + 1) * (SIDE + 1));
	for (int y = 0; y <= SIDE; y++)
		for (int x = 0; x <= SIDE; x++)
			if (const auto *chunk = chunkAt(x, y); chunk && !chunk->rubble.empty())
				piece.heaps[y * (SIDE + 1) + x] =
				    chunk->rubble[columnAt(x, y)] / 8.f *
				    (.62f + .76f * chance(x + left * CHUNK, y + top * CHUNK, 3));
	return piece;
}

// The surfaces of a group of chunks.
Toronto::Block Toronto::build(Piece piece) const
{
	const auto &level = levels[piece.level];
	const int height = piece.height;
	Block block{};
	block.level = piece.level;
	block.left = piece.left;
	block.top = piece.top;
	block.vertices = std::move(piece.lines);
	auto &out = block.vertices;
	std::array<std::vector<Vertex>, 4> walls;
	constexpr int N = SIDE, W = WIDE;
	const int x0 = piece.left * CHUNK, y0 = piece.top * CHUNK;
	const float size = float(level.cell);
	const auto cell = [&](int x, int y, int z)
	{ return piece.cells[(size_t(z + 1) * W + y + 1) * W + x + 1]; };

	const auto corner = [&](int x, int y, int z)
	{
		std::array<float, 3> p{float(x), float(y), float(z)};
		int full = 0, stands = 0;
		for (int i = 0; i < 8; i++)
			if (const int state = cell(x - (i & 1), y - (i >> 1 & 1), z - (i >> 2)))
			{
				full++;
				stands += state == 2;
			}
		const auto *chunk =
		    level.at(piece.left + floorDiv(x, CHUNK), piece.top + floorDiv(y, CHUNK));
		if (chunk && z <= chunk->height && !chunk->corners.empty())
			if (int code = chunk->corners[z * CHUNK * CHUNK + columnAt(x, y)])
			{
				code--;
				for (float &v : p)
				{
					v += (code % 6 - 2.5f) * .3f;
					code /= 6;
				}
			}
		// What broke has no straight edges.
		if (stands < full)
		{
			const float rough = full < 8 ? .24f : .84f;
			p[0] += (chance(x + x0, y + y0, z) - .5f) * rough;
			p[1] += (chance(y + y0, z, x + x0 + 7) - .5f) * rough;
			p[2] += (chance(z, x + x0, y + y0 + 13) - .5f) * 1.1f;
		}
		return std::array<int16_t, 3>{quarter((p[0] + x0) * size - MIDDLE),
		                              quarter((p[1] + y0) * size - MIDDLE),
		                              quarter(std::max(0.f, p[2]) * size)};
	};

	constexpr int ways[5][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}};
	constexpr int ends[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
	for (int z = 0; z < height; z++)
		for (int y = 0; y < N; y++)
			for (int x = 0; x < N; x++)
			{
				if (cell(x, y, z) != 2)
					continue;
				for (int side = 0; side < 5; side++)
				{
					const auto &way = ways[side];
					auto &to = side < 4 ? walls[side] : out;
					const int X = x + way[0], Y = y + way[1], Z = z + way[2];
					const int beyond = cell(X, Y, Z);
					if (beyond == 2)
						continue;
					const bool up = way[2];
					const int axis = up       ? 2
					                 : way[0] ? 0
					                          : 1,
					          u = (axis + 1) % 3, v = (axis + 2) % 3;
					for (const auto &end : ends)
					{
						int c[3] = {x, y, z}, e[3]{}, f[3]{};
						c[axis] += way[axis] > 0;
						c[u] += end[0];
						c[v] += end[1];
						e[u] = end[0] * 2 - 1;
						f[v] = end[1] * 2 - 1;
						const auto solid = [&](int i, int j, int k)
						{ return k >= 0 && k < height && cell(i, j, k) == 2; };
						const int a = solid(X + e[0], Y + e[1], Z + e[2]),
						          b = solid(X + f[0], Y + f[1], Z + f[2]),
						          d = solid(X + e[0] + f[0], Y + e[1] + f[1], Z + e[2] + f[2]);
						const auto p = corner(c[0], c[1], c[2]);
						to.push_back({p[0], p[1], p[2],
						              uint8_t(a && b ? 0 : 255 - (a + b + d) * 85),
						              beyond ? (up ? Broken : Torn) : (up ? Roof : Wall), 0, 0});
					}
				}
			}

	const auto &heaps = piece.heaps;
	for (int y = 0; y < N && !heaps.empty(); y++)
		for (int x = 0; x < N; x++)
		{
			std::array<Vertex, 4> corners;
			float most = 0;
			for (int i = 0; i < 4; i++)
			{
				const int X = x + ends[i][0], Y = y + ends[i][1];
				const float h = heaps[Y * (N + 1) + X];
				most = std::max(most, h);
				const float loose = h > .3f ? .6f * size : 0;
				corners[i] = {
				    quarter((X + x0) * size + loose * (chance(X + x0, Y + y0, 5) - .5f) - MIDDLE),
				    quarter((Y + y0) * size + loose * (chance(X + x0, Y + y0, 6) - .5f) - MIDDLE),
				    quarter(h),
				    255,
				    Rubble,
				    0,
				    0};
			}
			if (most > size * .06f)
				out.insert(out.end(), corners.begin(), corners.end());
		}
	for (int i = 0; i < 4; i++)
	{
		block.walls[i] = int(out.size());
		out.insert(out.end(), walls[i].begin(), walls[i].end());
	}
	block.walls[4] = int(out.size());

	float low[2] = {INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, 0};
	for (const auto &v : out)
	{
		low[0] = std::min<float>(low[0], v.x);
		low[1] = std::min<float>(low[1], v.y);
		high[0] = std::max<float>(high[0], v.x);
		high[1] = std::max<float>(high[1], v.y);
		high[2] = std::max<float>(high[2], v.z);
	}
	if (!out.empty())
	{
		block.x = MIDDLE + (low[0] + high[0]) / 8;
		block.y = MIDDLE + (low[1] + high[1]) / 8;
		block.radius = std::hypot(high[0] - low[0], high[1] - low[1]) / 8;
		block.height = high[2] / 4;
	}
	return block;
}

uint8_t *Toronto::state(int l, Cell cell)
{
	const auto [x, y, z] = cell;
	auto *chunk = levels[l].at(floorDiv(x, CHUNK), floorDiv(y, CHUNK));
	return chunk && z >= 0 && z < chunk->height ? &chunk->state[z * CHUNK * CHUNK + columnAt(x, y)]
	                                            : nullptr;
}

Toronto::Struck Toronto::trace(Vec3<float> from, Vec3<float> to, Vec3<float> &at) const
{
	const auto way = to - from;
	const float length = glm::length(way);
	// What stands on roads and rails is no cell.
	float first = 2;
	for (const auto &block : blocks)
	{
		const Vec2<float> middle{block.x, block.y}, start{from.x, from.y}, along{way.x, way.y};
		const float run = glm::dot(along, along),
		            t = run > 0 ? clamp(glm::dot(middle - start, along) / run, 0.f, 1.f) : 0;
		if (block.lines.empty() || glm::length(start + along * t - middle) > block.radius)
			continue;
		for (size_t i = 0; i < block.lines.size(); i += 4)
		{
			const auto *v = &block.lines[i];
			if (!stands(v))
				continue;
			const auto a = place(v[0]);
			for (int k = 1; k < 3; k++)
			{
				// Where the line meets this half of the surface.
				const auto u = place(v[k]) - a, w = place(v[k + 1]) - a, p = glm::cross(way, w);
				const float area = glm::dot(u, p);
				if (std::abs(area) < 1e-6f)
					continue;
				const auto q = glm::cross(from - a, u);
				const float s = glm::dot(from - a, p) / area, r = glm::dot(way, q) / area,
				            far = glm::dot(w, q) / area;
				if (s >= 0 && r >= 0 && s + r <= 1 && far >= 0 && far <= 1)
					first = std::min(first, far);
			}
		}
	}
	const int steps = std::max(1, int(std::ceil(length / 1.5f)));
	for (int i = 0; i <= steps; i++)
	{
		const float t = float(i) / steps;
		if (t >= first)
			break;
		at = from + way * t;
		const float high = at.z - GROUND;
		if (high < 0)
		{
			// The city has a ground of its own.
			if (at.x >= 0 && at.y >= 0 && at.x < CITY * TILE && at.y < CITY * TILE)
				continue;
			return Earth;
		}
		for (const auto &level : levels)
		{
			const int x = int(std::floor(at.x / level.cell)),
			          y = int(std::floor(at.y / level.cell)), z = int(high / level.cell);
			const auto *chunk = level.at(floorDiv(x, CHUNK), floorDiv(y, CHUNK));
			if (!chunk || chunk->rubble.empty())
				continue;
			if (z < chunk->height && chunk->state[z * CHUNK * CHUNK + columnAt(x, y)] == 2)
				return Ruin;
			if (high < chunk->rubble[columnAt(x, y)] / 8.f)
				return Earth;
		}
	}
	if (first > 1)
		return Nothing;
	at = from + way * first;
	return Ruin;
}

// The blocks that show a cell also show how it meets its neighbors.
void Toronto::touch(int l, Cell cell)
{
	const auto &level = levels[l];
	const auto group = [&](int v) { return floorDiv(v, SIDE) - level.first / GROUP; };
	const int side = level.count / GROUP;
	for (int y = group(cell[1] - 2); y <= group(cell[1] + 1); y++)
		for (int x = group(cell[0] - 2); x <= group(cell[0] + 1); x++)
			if (x >= 0 && y >= 0 && x < side && y < side)
				if (const int i = where[l][y * side + x];
				    i >= 0 && std::find(dirty.begin(), dirty.end(), i) == dirty.end())
					dirty.push_back(i);
}

// What comes down once these cells are broken. A cell stands on the one below or leans on one
// beside it, but only so far from what stands. And a building does not balance on a remnant or a
// needle.
std::vector<Toronto::Cell> Toronto::collapse(int l, const std::vector<Cell> &broken)
{
	constexpr int LEAN = 3, FAR = 40, NONE = 255, SLENDER = 6;
	std::vector<Cell> down;
	if (broken.empty())
		return down;
	const auto stands = [&](int x, int y, int z)
	{
		const auto *cell = state(l, {x, y, z});
		return cell && *cell == 2;
	};
	Cell low = broken[0], high = broken[0];
	for (const auto &cell : broken)
		for (int k = 0; k < 3; k++)
		{
			low[k] = std::min(low[k], cell[k]);
			high[k] = std::max(high[k], cell[k]);
		}
	const Cell middle{(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, low[2]};

	// The floor right above, as far as it goes on, and the least that is left below it.
	std::vector<Cell> floor;
	std::set<std::pair<int, int>> known;
	const auto visit = [&](int x, int y)
	{
		if (stands(x, y, high[2] + 1) && known.insert({x, y}).second)
			floor.push_back({x, y, high[2] + 1});
	};
	for (const auto &cell : broken)
		visit(cell[0], cell[1]);
	bool whole = true;
	for (size_t i = 0; i < floor.size(); i++)
	{
		const auto [x, y, z] = floor[i];
		if (std::max(std::abs(x - middle[0]), std::abs(y - middle[1])) > FAR)
		{
			whole = false;
			break;
		}
		visit(x - 1, y);
		visit(x + 1, y);
		visit(x, y - 1);
		visit(x, y + 1);
	}
	if (whole && floor.size() >= 9)
	{
		std::vector<Cell> least;
		for (int z = low[2]; z <= high[2]; z++)
		{
			std::vector<Cell> left;
			for (const auto &cell : floor)
				if (stands(cell[0], cell[1], z))
					left.push_back({cell[0], cell[1], z});
			if (z == low[2] || left.size() < least.size())
				least = std::move(left);
		}
		if (least.size() * 20 < floor.size() * 9)
		{
			for (const auto &cell : least)
				*state(l, cell) = 1;
			down = least;
			for (const auto &cell : floor)
				for (int k = 0; k < 2; k++)
				{
					low[k] = std::min(low[k], cell[k]);
					high[k] = std::max(high[k], cell[k]);
				}
		}
	}

	// How far each cell leans, layer by layer, before and after. Past the box all stands.
	const int x0 = low[0] - LEAN - 2, y0 = low[1] - LEAN - 2, w = high[0] - x0 + LEAN + 3,
	          d = high[1] - y0 + LEAN + 3;
	int top = 0;
	for (int y = floorDiv(y0, CHUNK); y <= floorDiv(y0 + d, CHUNK); y++)
		for (int x = floorDiv(x0, CHUNK); x <= floorDiv(x0 + w, CHUNK); x++)
			if (const auto *chunk = levels[l].at(x, y))
				top = std::max(top, chunk->height);
	std::array<std::vector<uint8_t>, 2> lean, below;
	for (auto &layer : below)
		layer.assign(w * d, NONE);
	for (int y = 0; y < d; y++)
		for (int x = 0; x < w; x++)
			if (low[2] == 0 || stands(x0 + x, y0 + y, low[2] - 1))
				below[0][y * w + x] = below[1][y * w + x] = 0;
	std::vector<uint8_t> lost(w * d); // the columns that something is missing from
	std::vector<uint8_t> missing(size_t(w) * d * (high[2] - low[2] + 1));
	const auto miss = [&](const Cell &cell)
	{
		missing[(size_t(cell[2] - low[2]) * d + cell[1] - y0) * w + cell[0] - x0] = 1;
		lost[(cell[1] - y0) * w + cell[0] - x0] = 1;
	};
	for (const auto &cell : broken)
		miss(cell);
	for (const auto &cell : down)
		miss(cell);
	std::vector<int> next, here;
	for (int z = low[2]; z < top; z++)
	{
		bool any = false;
		for (int k = 0; k < 2; k++)
		{
			auto &now = lean[k];
			now.assign(w * d, NONE);
			std::vector<uint8_t> full(w * d);
			std::array<std::vector<int>, FAR + 1> order;
			for (int y = 0; y < d; y++)
				for (int x = 0; x < w; x++)
				{
					const int i = y * w + x;
					full[i] = stands(x0 + x, y0 + y, z) ||
					          (!k && z <= high[2] && missing[size_t(z - low[2]) * d * w + i]);
					if (!full[i])
						continue;
					any = true;
					const bool edge = !x || !y || x == w - 1 || y == d - 1;
					now[i] = edge ? 0 : below[k][i];
					if (now[i] <= FAR)
						order[now[i]].push_back(i);
				}
			for (int far = 0; far < FAR; far++)
				for (size_t n = 0; n < order[far].size(); n++)
				{
					const int i = order[far][n], x = i % w, y = i / w;
					if (now[i] != far)
						continue;
					for (const auto [to, inside] : {std::pair{i - 1, x > 0},
					                                {i + 1, x < w - 1},
					                                {i - w, y > 0},
					                                {i + w, y < d - 1}})
						if (inside && full[to] && now[to] > far + 1)
						{
							now[to] = uint8_t(far + 1);
							order[far + 1].push_back(to);
						}
				}
		}
		if (!any && z > high[2])
			break;
		for (int i = 0; i < w * d; i++)
		{
			if (!stands(x0 + i % w, y0 + i / w, z))
				continue;
			// Some of what the years have left hangs in the air as it is.
			const int before = lean[0][i], after = lean[1][i];
			if (after > std::max(LEAN, before) || (after == NONE && lost[i]))
			{
				const Cell cell{x0 + i % w, y0 + i / w, z};
				*state(l, cell) = 1;
				down.push_back(cell);
				lost[i] = 1;
				lean[1][i] = NONE;
			}
		}
		std::swap(below, lean);
	}

	// What a hit leaves too slender for its height breaks there. The lowest place goes first, and
	// that takes everything on it down.
	for (int z = low[2]; z < top; z++)
	{
		std::vector<uint8_t> seen(w * d);
		for (int first = 0; first < w * d; first++)
		{
			std::vector<int> part;
			const auto add = [&](int i)
			{
				if (!seen[i] && stands(x0 + i % w, y0 + i / w, z))
				{
					seen[i] = 1;
					part.push_back(i);
				}
			};
			add(first);
			bool whole = true, struck = false;
			for (size_t n = 0; n < part.size(); n++)
			{
				const int i = part[n], x = i % w, y = i / w;
				if (!x || !y || x == w - 1 || y == d - 1)
				{
					whole = false;
					continue;
				}
				for (int to : {i - 1, i + 1, i - w, i + w})
				{
					struck |= lost[to];
					add(to);
				}
			}
			if (!whole || !struck)
				continue;
			int high = z;
			for (int i : part)
				while (high + 1 < top && stands(x0 + i % w, y0 + i / w, high + 1))
					high++;
			if (high - z <= SLENDER * std::sqrt(float(part.size())))
				continue;
			std::vector<Cell> cut;
			for (int i : part)
			{
				cut.push_back({x0 + i % w, y0 + i / w, z});
				*state(l, cut.back()) = 1;
			}
			const auto more = collapse(l, cut);
			down.insert(down.end(), cut.begin(), cut.end());
			down.insert(down.end(), more.begin(), more.end());
			return down;
		}
	}
	return down;
}

int Toronto::strike(const Hit &hit)
{
	strikes++;
	const float reach = 5 + .22f * hit.power;
	int fallen = 0;
	for (int l = 0; l < 2; l++)
	{
		const int size = levels[l].cell;
		std::vector<Cell> broken;
		const auto from = (hit.at - Vec3<float>{0, 0, GROUND} - reach * 1.2f) / float(size),
		           to = (hit.at - Vec3<float>{0, 0, GROUND} + reach * 1.2f) / float(size);
		for (int z = std::max(0, int(from.z)); z <= int(std::floor(to.z)); z++)
			for (int y = int(std::floor(from.y)); y <= int(std::floor(to.y)); y++)
				for (int x = int(std::floor(from.x)); x <= int(std::floor(to.x)); x++)
				{
					auto *cell = state(l, {x, y, z});
					if (!cell || *cell != 2)
						continue;
					const auto middle = (Vec3<float>(x, y, z) + .5f) * float(size);
					const float far = glm::length(middle + Vec3<float>{0, 0, GROUND} - hit.at);
					if (far > size * .9f && far > reach * (.75f + .45f * chance(x, y, z + 77)))
						continue;
					*cell = 1;
					broken.push_back({x, y, z});
				}
		const auto down = collapse(l, broken);
		fallen += int(down.size());
		for (const auto *list : {&std::as_const(broken), &down})
			for (const auto &cell : *list)
			{
				touch(l, cell);
				// Three tenths of it end up as a heap, some of that a little to the side.
				const int x = cell[0] + int(chance(cell[0], cell[2], cell[1]) * 2.99f) - 1,
				          y = cell[1] + int(chance(cell[1], cell[0], cell[2]) * 2.99f) - 1;
				auto *chunk = levels[l].at(floorDiv(x, CHUNK), floorDiv(y, CHUNK));
				if (!chunk || chunk->rubble.empty())
					continue;
				auto &heap = chunk->rubble[columnAt(x, y)];
				// None on the city's own ground, where there was none before.
				if (heap || state(l, {x, y, 0}))
					heap = std::max(heap, uint8_t(std::min(200, heap + size * 8 * 3 / 10)));
				touch(l, {x, y, 0});
			}
		for (const auto &cell : down)
			loose.push_back({l, cell});
	}
	for (int i = 0; i < standing; i++)
	{
		auto &block = blocks[i];
		if (block.lines.empty() ||
		    std::hypot(block.x - hit.at.x, block.y - hit.at.y) > block.radius + reach + 32)
			continue;
		std::vector<Vertex> left;
		for (size_t k = 0; k < block.lines.size(); k += 4)
		{
			const auto *v = &block.lines[k];
			// The nearest point of this piece, which is nearly a rectangle.
			const auto a = place(v[0]), u = place(v[1]) - a, w = place(v[3]) - a, p = hit.at - a;
			const auto part = [&](Vec3<float> side)
			{ return clamp(glm::dot(p, side) / std::max(glm::dot(side, side), 1e-6f), 0.f, 1.f); };
			if (!stands(v) || glm::length(p - u * part(u) - w * part(w)) > reach)
				left.insert(left.end(), v, v + 4);
		}
		if (left.size() == block.lines.size())
			continue;
		block.lines = std::move(left);
		if (std::find(dirty.begin(), dirty.end(), i) == dirty.end())
			dirty.push_back(i);
	}
	return fallen;
}

bool Toronto::advance(double seconds)
{
	bool changed = false;
	for (size_t i = blocks.size(); i-- > size_t(standing);)
	{
		auto &block = blocks[i];
		const double time = seconds - block.since;
		const double drop = .5 * 150 * time * time;
		changed |= drop != block.drop;
		block.drop = drop;
		// Another game may have been loaded.
		if (time >= 0 && drop <= block.height)
			continue;
		blocks.erase(blocks.begin() + i);
		changed = true;
	}
	if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
	{
		for (auto &[index, block] : job.get())
		{
			block.version = ++versions;
			if (index < 0)
			{
				block.since = seconds;
				blocks.push_back(std::move(block));
				continue;
			}
			block.lines = std::move(blocks[index].lines);
			blocks[index] = std::move(block);
		}
		changed = true;
	}
	if (job.valid() || dirty.empty())
		return changed;

	std::vector<Piece> pieces;
	for (int i : dirty)
	{
		const auto &block = blocks[i];
		auto piece = gather(block.level, block.left, block.top);
		// The same cells again for what falls: that stands, and the rest is what it broke from.
		Piece part;
		for (const auto &[l, cell] : loose)
		{
			const int x = cell[0] - block.left * CHUNK, y = cell[1] - block.top * CHUNK;
			if (l != block.level || x < 0 || y < 0 || x >= SIDE || y >= SIDE)
				continue;
			if (part.cells.empty())
			{
				part = piece;
				part.heaps.clear();
				for (auto &state : part.cells)
					state = std::min<uint8_t>(state, 1);
			}
			part.cells[(size_t(cell[2] + 1) * WIDE + y + 1) * WIDE + x + 1] = 2;
		}
		if (!part.cells.empty())
			pieces.push_back(std::move(part));
		piece.index = i;
		piece.lines = block.lines;
		pieces.push_back(std::move(piece));
	}
	dirty.clear();
	loose.clear();
	job = std::async(std::launch::async,
	                 [this, pieces = std::move(pieces)]() mutable
	                 {
		                 std::vector<std::pair<int, Block>> done;
		                 for (auto &piece : pieces)
		                 {
			                 const int index = piece.index;
			                 done.emplace_back(index, build(std::move(piece)));
		                 }
		                 return done;
	                 });
	return changed;
}

Toronto::Toronto(const std::string &file, const std::vector<uint8_t> &open,
                 const std::vector<Hit> &hits)
{
	std::ifstream input(file, std::ios::binary);
	const std::string packed{std::istreambuf_iterator<char>(input), {}};
	size_t size = 0, at = 0;
	std::unique_ptr<void, decltype(&mz_free)> data{
	    tinfl_decompress_mem_to_heap(packed.data(), packed.size(), &size,
	                                 TINFL_FLAG_PARSE_ZLIB_HEADER),
	    &mz_free};
	const auto check = [&](bool good)
	{
		if (!good)
			throw std::runtime_error("Cannot read " + file);
	};
	const auto read = [&](void *to, size_t bytes)
	{
		check(data && bytes <= size - at);
		// A flat chunk has no layers, and an empty vector may hand over a null pointer.
		if (bytes)
			std::memcpy(to, static_cast<const char *>(data.get()) + at, bytes);
		at += bytes;
	};
	char magic[4];
	read(magic, 4);
	read(&side, 4);
	read(&half, 4);
	check(!std::memcmp(magic, "TOR2", 4) && side > 0 && side <= 8192 && half > 0 && half <= 8192);
	std::vector<Chunk *> order;
	for (auto &level : levels)
	{
		int32_t count;
		read(&level.cell, 4);
		read(&count, 4);
		check(level.cell > 0 && level.cell <= 64);
		level.first = floorDiv(floorDiv(MIDDLE - half, level.cell * CHUNK), GROUP) * GROUP;
		level.count = (floorDiv(floorDiv(MIDDLE + half, level.cell * CHUNK), GROUP) + 1) * GROUP -
		              level.first;
		level.chunks.resize(size_t(level.count) * level.count);
		for (int i = 0; i < count; i++)
		{
			int16_t x, y;
			uint16_t height;
			read(&x, 2);
			read(&y, 2);
			read(&height, 2);
			auto *chunk = level.at(x, y);
			check(chunk && height < 400);
			chunk->height = height;
			order.push_back(chunk);
		}
	}
	const size_t texels = size_t(side) * side;
	std::vector<uint8_t> plane(texels);
	map.resize(texels * 3);
	for (int k = 0; k < 3; k++)
	{
		read(plane.data(), texels);
		for (size_t i = 0; i < texels; i++)
			map[3 * i + k] = plane[i];
	}
	constexpr size_t layer = CHUNK * CHUNK;
	const auto fill = [&](auto member, int more)
	{
		for (auto *chunk : order)
		{
			auto &to = chunk->*member;
			to.resize(more < 0 ? layer : layer * (chunk->height + more));
			read(to.data(), to.size());
		}
	};
	fill(&Chunk::state, 0);
	fill(&Chunk::corners, 1);
	fill(&Chunk::rubble, -1);
	cut(open);

	// Tracks, roads and trains go with the ruins around them.
	std::vector<std::vector<Vertex>> lines(2 * 4096);
	const auto place = [&](int level, int x, int y) -> std::vector<Vertex> &
	{
		const auto &l = levels[level];
		const auto index = [&](int v)
		{
			return std::clamp(floorDiv(v, l.cell * CHUNK * GROUP) - l.first / GROUP, 0,
			                  l.count / GROUP - 1);
		};
		return lines[level * 4096 + index(y) * (l.count / GROUP) + index(x)];
	};
	for (const auto &level : levels)
		check(level.count / GROUP <= 64);
	const Room room{open};
	int32_t count;
	read(&count, 4);
	for (int i = 0; i < count; i++)
	{
		int16_t values[21];
		read(values, sizeof(values));
		float x = MIDDLE, y = MIDDLE;
		for (int k = 0; k < 4; k++)
		{
			x += values[1 + 3 * k] / 16.f;
			y += values[2 + 3 * k] / 16.f;
		}
		if (room(x, y) < 10)
			continue;
		// The fine cells reach 3072 units from the middle.
		auto &to = place(std::max(std::abs(x - MIDDLE), std::abs(y - MIDDLE)) < 3072 ? 0 : 1,
		                 int(x), int(y));
		for (int k = 0; k < 4; k++)
			to.push_back({values[1 + 3 * k], values[2 + 3 * k], values[3 + 3 * k], 255,
			              uint8_t(values[0]), values[13 + 2 * k], values[14 + 2 * k]});
	}

	// Break them before they are built. The lines alone say where those of a block are.
	for (int l = 0; l < 2; l++)
	{
		const auto &level = levels[l];
		const int count = level.count / GROUP;
		where[l].resize(count * count);
		for (int j = 0; j < count; j++)
			for (int i = 0; i < count; i++)
			{
				Piece piece;
				piece.level = l;
				piece.left = level.first + i * GROUP;
				piece.top = level.first + j * GROUP;
				piece.lines = lines[l * 4096 + j * count + i];
				auto block = build(std::move(piece));
				block.lines = std::move(lines[l * 4096 + j * count + i]);
				where[l][j * count + i] = int(blocks.size());
				blocks.push_back(std::move(block));
			}
	}
	standing = int(blocks.size());
	for (const auto &hit : hits)
		strike(hit);
	dirty.clear();
	loose.clear();
	for (auto &block : blocks)
	{
		auto piece = gather(block.level, block.left, block.top);
		piece.lines = block.lines;
		auto built = build(std::move(piece));
		built.lines = std::move(block.lines);
		built.version = ++versions;
		block = std::move(built);
	}
}
} // namespace OpenApoc
