#include "groundfx.h"
#include "burning.h"
#include "groundgl.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace OpenApoc
{
namespace
{
using V = Vec3<double>;
using V2 = Vec2<double>;
using Cell = Vec3<int>;
constexpr double pi = 3.141592653589793;
enum class Kind
{
	bullet,
	laser,
	shell,
	plasma,
	missile,
	toxin,
	disruptor,
	devastator,
	grenade,
	dimension
};
enum class Shape
{
	Glow,
	Fire,
	Smoke,
	Star,
	Orb,
	Ring,
	Spot,
	Flame = 13, // the shader's own numbers
	Spark
};
struct Block
{
	V center, half, color;
	double glow;
};
struct Cue
{
	int actor;
	Kind kind;
	V color;
	int count;
	double gap, speed, power, radius;
	std::vector<Block> prop;
	double tracer, width, casing, size, flame, charge;
	V tip, exhaust, core, burn;
	double brisk, fume; // how long the fire lasts, and how much smoke it makes
	double fire;        // how far an incendiary round spreads
};
#include "groundart.h"

// Match the unsigned 32-bit operations of the viewer's Mulberry32 stream.
struct Random
{
	uint32_t seed;
	double operator()()
	{
		uint32_t t = seed += 0x6d2b79f5u;
		t = (t ^ (t >> 15)) * (t | 1u);
		t ^= t + (t ^ (t >> 7)) * (t | 61u);
		return (t ^ (t >> 14)) / 4294967296.;
	}
	V jitter(double width)
	{
		return {((*this)() - .5) * width, ((*this)() - .5) * width, ((*this)() - .5) * width};
	}
};
double hash(uint32_t a, uint32_t b) { return Random{a * 2654435761u ^ (b + 1) * 40503u}(); }
double distance3(V d) { return std::hypot(d.x, d.y, d.z * rise); }
Cell cell(V p) { return Cell(glm::floor(p / V{24, 24, 20})); }

struct Part
{
	int kind, sprite, floor, id;
	V center;
	double until = std::numeric_limits<double>::infinity();
	bool removed() const { return std::isfinite(until); }
};
struct Hit
{
	V point, normal;
	int part;
};
struct Grid
{
	Cell size;
	std::vector<Part> parts;
	std::vector<std::vector<int>> cells;
	std::vector<int> order, baseline;
	int key(Cell c) const { return (c.z * size.y + c.y) * size.x + c.x; }
	bool inside(Cell c) const
	{
		return glm::all(glm::greaterThanEqual(c, Cell{0})) && glm::all(glm::lessThan(c, size));
	}
	explicit Grid(const GroundMesh &map) : size(map.size)
	{
		if (size.x <= 0 || size.y <= 0 || size.z <= 0 || double(size.x) * size.y * size.z > 4000000)
			throw std::runtime_error("Invalid Ground FX grid");
		cells.resize(size.x * size.y * size.z);
		for (auto [x, y, z, w] : map.instances)
		{
			if (!inside({x, y, z}))
				throw std::runtime_error("Ground FX placement outside map");
			int k = key({x, y, z}), kind = w & 3;
			// A mesh rebake can reorder draw slots. Damage uses cell and kind instead.
			if (cells[k].empty())
				order.push_back(k);
			cells[k].push_back(parts.size());
			parts.push_back({kind,
			                 w >> 3,
			                 z,
			                 k * 4 + kind,
			                 {x * 24 + (kind == 1 ? 0 : 12), y * 24 + (kind == 2 ? 0 : 12),
			                  z * 20 + (kind == 0   ? 1
			                            : kind == 3 ? 9
			                                        : 10)}});
		}
		std::sort(order.begin(), order.end());
		for (int k : order)
			std::stable_sort(cells[k].begin(), cells[k].end(),
			                 [&](int a, int b) { return parts[a].kind < parts[b].kind; });
		baseline = spans();
	}
	int find(Cell c, int kind) const
	{
		if (inside(c))
			for (int i : cells[key(c)])
				if (!parts[i].removed() && parts[i].kind == kind)
					return i;
		return -1;
	}
	Hit trace(V from, V to) const
	{
		int steps = std::ceil(distance3(to - from) / 2);
		V prev = from;
		for (int s = 1; s <= steps; s++)
		{
			V p = from + (to - from) * (double(s) / steps);
			auto a = cell(prev), b = cell(p), edge = glm::max(a, b);
			std::array<std::pair<double, int>, 3> crossings;
			int count = 0;
			for (int axis = 0; axis < 3; axis++)
				if (a[axis] != b[axis])
					crossings[count++] = {(edge[axis] * (axis == 2 ? 20 : 24) - prev[axis]) /
					                          (p[axis] - prev[axis]),
					                      axis};
			std::sort(crossings.begin(), crossings.begin() + count);
			for (int j = 0; j < count; j++)
			{
				auto [f, axis] = crossings[j];
				V q = prev + (p - prev) * f;
				auto c = cell(q);
				c[axis] = edge[axis];
				int i = find(c, (axis + 1) % 3);
				if (i >= 0)
				{
					V n{0};
					n[axis] = prev[axis] > p[axis] ? 1 : -1;
					return {q, n, i};
				}
			}
			int i = find(b, 3);
			if (i >= 0 && p.z - b.z * 20 < 15)
				return {p, (prev - p) / distance3(prev - p), i};
			prev = p;
		}
		return {to, {0, 0, 1}, -1};
	}
	// Compare support distances with the intact map so pre-existing overhangs stay up.
	std::vector<int> spans() const
	{
		std::vector<int> dist(cells.size(), INT32_MAX), queue;
		std::vector<int> type(cells.size());
		for (int k : order)
		{
			for (int i : cells[k])
				if (!parts[i].removed())
					type[k] |= parts[i].kind ? 2 : 1;
			if (type[k] && k < size.x * size.y)
			{
				dist[k] = 0;
				queue.push_back(k);
			}
		}
		constexpr Cell steps[] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0},
		                          {0, 1, 0},  {0, 0, 1}, {0, 0, -1}};
		for (size_t head = 0; head < queue.size(); head++)
		{
			int k = queue[head];
			Cell c{k % size.x, k / size.x % size.y, k / (size.x * size.y)};
			for (auto step : steps)
			{
				if (!inside(c + step))
					continue;
				int next = key(c + step), cost = dist[k] + !(step.z == 1 && (type[k] & 2));
				if (type[next] && cost < dist[next])
				{
					dist[next] = cost;
					queue.push_back(next);
				}
			}
		}
		return dist;
	}
};
struct Pose
{
	double start, end;
	V target;
	const Cue *cue;
};
struct Actor
{
	struct Fall
	{
		double start, from, to;
	};
	V at;
	std::vector<Pose> poses;
	std::vector<Fall> falls;

	V eye(double time) const
	{
		for (auto f = falls.rbegin(); f != falls.rend(); ++f)
			if (time >= f->start)
			{
				double elapsed = time - f->start;
				return {at.x, at.y, 9 + std::max(f->to, f->from - 210 * (elapsed * elapsed))};
			}
		return at;
	}
};

// As in ground/battle.js, sweep the boots down the mesh. Actors here stand at tile centres.
double featureTop(const GroundMesh &map, int slot)
{
	constexpr double radius = 1.9 + 1.3; // boot offset and half-width
	auto batch = std::find_if(map.batches.begin(), map.batches.end(), [&](const auto &b)
	                          { return b.offset / 8 + b.copies > size_t(slot); });
	double top = -std::numeric_limits<double>::infinity();
	if (batch == map.batches.end() || batch->effect == "joined" || batch->effect == "shaft")
		return top;
	for (int i = batch->start; i < batch->start + batch->count; i += 3)
	{
		const float *p = map.vertices.data() + i * 8;
		double x = p[0], y = p[1], bx = p[8] - x, by = p[9] - y, cx = p[16] - x, cy = p[17] - y;
		double det = bx * cy - by * cx;
		if (!det)
			continue;
		// The highest point is uphill on the circle or on a clipped triangle edge.
		double bz = double(p[10]) - p[2], cz = double(p[18]) - p[2];
		double gx = (bz * cy - cz * by) / det, gy = (cz * bx - bz * cx) / det;
		double slope = std::hypot(gx, gy), reach = slope ? radius / slope : 0;
		double dx = 12 - x + reach * gx, dy = 12 - y + reach * gy;
		double u = (dx * cy - dy * cx) / det, v = (dy * bx - dx * by) / det;
		if (u >= -1e-6 && v >= -1e-6 && u + v <= 1.000001)
			top = std::max(top, p[2] + bz * u + cz * v);
		for (int a = 0; a < 24; a += 8)
		{
			int b = (a + 8) % 24;
			V2 edge{double(p[b]) - p[a], double(p[b + 1]) - p[a + 1]};
			V2 offset{12.0 - p[a], 12.0 - p[a + 1]};
			double len2 = glm::dot(edge, edge), cross = offset.x * edge.y - offset.y * edge.x;
			double disc = radius * radius * len2 - cross * cross;
			if (disc < 0)
				continue;
			double mid = glm::dot(offset, edge), half = std::sqrt(disc);
			double lo = std::max(0., (mid - half) / len2), hi = std::min(1., (mid + half) / len2);
			double dz = double(p[b + 2]) - p[a + 2];
			if (lo <= hi)
				top = std::max(top, p[a + 2] + dz * (dz > 0 ? hi : lo));
		}
	}
	return top;
}
struct Flash
{
	double start, life;
	V at, color;
	double power;
	V tail{0};
	double radius = 112;
};
struct Mark
{
	double start;
	V at;
	double radius, power;
};
struct Particle
{
	double start, life;
	V at, velocity;
	double gravity, drag, size, endSize;
	V color;
	double alpha;
	Shape shape;
	int room = -1;
	double thin = 2; // how fast smoke clears
	V hot{-1};       // the fire inside new smoke
};
// The solid sides round a blast, infinite where open, and how far each one
// runs along the next two axes.
constexpr double unbounded = std::numeric_limits<double>::infinity();
struct Room
{
	using Runs = std::array<V2, 2>;
	V from;
	std::array<V, 2> stop{V{-unbounded}, V{unbounded}};
	std::array<std::array<Runs, 3>, 2> runs;
	Room()
	{
		for (auto &side : runs)
			side.fill({V2{-unbounded, unbounded}, V2{-unbounded, unbounded}});
	}
	// Where something that left the middle of the room for `to` comes to rest.
	V hold(V to) const
	{
		V at = to;
		for (int axis = 0; axis < 3; axis++)
		{
			bool high = to[axis] > from[axis];
			double limit = stop[high][axis];
			if (!((high ? to[axis] - limit : limit - to[axis]) > 0))
				continue;
			double k = (limit - from[axis]) / (to[axis] - from[axis]);
			bool met = true;
			for (int j = 0; j < 2; j++)
			{
				int next = (axis + 1 + j) % 3;
				double p = from[next] + (to[next] - from[next]) * k;
				met = met && p >= runs[high][axis][j].x && p <= runs[high][axis][j].y;
			}
			if (met)
				at[axis] = limit;
		}
		return at;
	}
};
struct Fragment
{
	double start, land, rest;
	V at, velocity, size, spin, color;
	double gravity = 420;
};
struct Puff
{
	V to;
	double wait, size, seed, shade;
};
// One spot of a sustained fire, and one puff of the smoke above it.
struct Flame
{
	V at;
	double size, seed, pace, wait, quit;
	Room room;
};
struct Plume
{
	V from, to;
};
constexpr double puffLife = 3.2;
constexpr int puffCount = 16;
struct FxEvent
{
	double start, end;
	V from, to;
	const Cue *cue;
	int actor;
	size_t light;
	V normal, step;
	std::vector<Puff> cloud;
	std::vector<Flame> flames;
	std::vector<Plume> plumes;
	Room room;
	double floor = 0;
	double burning() const { return 4 + cue->fire * .22; }
};
} // namespace

struct GroundFx::Timeline
{
	double duration = 0;
	size_t suitCount = 0;
	std::vector<Actor> actors;
	std::vector<FxEvent> events;
	std::vector<Particle> particles;
	std::vector<Room> rooms;
	std::vector<Flash> lights;
	std::vector<Mark> marks;
	std::vector<Fragment> fragments;
	std::vector<std::pair<double, uint32_t>> removals;
};

namespace
{
struct FxStage
{
	const GroundMesh &map;
	Grid grid;
	Random rng, looks;
	GroundFx::Timeline &scene;
	struct Target
	{
		V at;
		double score;
		bool blocked;
	};
	std::vector<Target> targets;
	void deploy(int floor)
	{
		std::vector<Vec2<double>> open;
		for (int y = 0; y < grid.size.y; y++)
			for (int x = 0; x < grid.size.x; x++)
				if (grid.find({x, y, floor}, 0) >= 0 && grid.find({x, y, floor}, 3) < 0 &&
				    grid.find({x, y, floor + 1}, 3) < 0)
					open.push_back({x, y});
		if (open.size() < 8)
			return;
		auto pick = [&] { return open[size_t(rng() * open.size())]; };
		Vec2<double> anchor{};
		double best = -4;
		for (int i = 0; i < 60; i++)
		{
			auto c = pick();
			double score = std::hypot(c.x - grid.size.x * .5, c.y - grid.size.y * .5) - 3 * rng();
			if (score > best)
			{
				best = score;
				anchor = c;
			}
		}
		auto distance = [&](auto c) { return std::hypot(c.x - anchor.x, c.y - anchor.y); };
		auto point = [&](auto c) { return V{c.x * 24 + 12, c.y * 24 + 12, floor * 20 + 11}; };
		std::vector<Vec2<double>> nearby;
		for (auto c : open)
			if (distance(c) < 4.5)
				nearby.push_back(c);
		std::stable_sort(nearby.begin(), nearby.end(), [](auto a, auto b)
		                 { return hash(a.x * 97 + a.y, 1) < hash(b.x * 97 + b.y, 1); });
		for (size_t i = 0; i < std::min<size_t>(4, nearby.size()); i++)
			scene.actors.push_back({point(nearby[i]), {}, {}});
		for (int i = 0; i < 400 && targets.size() < 40; i++)
		{
			auto c = pick();
			double d = distance(c);
			if (d < 6 || d > 20)
				continue;
			auto hit = grid.trace(scene.actors.front().at, point(c));
			bool blocked = hit.part >= 0 && grid.parts[hit.part].kind;
			targets.push_back({point(c), d * .15 + (blocked ? 4 : 0) + rng(), blocked});
		}
		std::stable_sort(targets.begin(), targets.end(),
		                 [](auto &a, auto &b) { return a.score > b.score; });
	}
	V paint(int id)
	{
		double scale = map.atlasSize.x / 2048.;
		int x = (id % 32 * 64 + 18 + int(rng() * 28)) * scale;
		double y = (id / 32 * 80 + 28 + int(rng() * 40)) * scale;
		for (int i = 0; i < 6; i++)
		{
			const size_t n = int(y + i * 3 * scale) * map.atlasSize.x + x;
			if (n < map.atlas.size() && map.atlas[n].a > 128)
			{
				auto p = map.atlas[n];
				return V{p.r, p.g, p.b} / 255.;
			}
		}
		return {.45, .42, .38};
	}
	void remove(int i, double time, bool collapse)
	{
		auto &part = grid.parts[i];
		if (collapse)
			time += .25 + .05 * part.floor + rng() * .25;
		part.until = time;
		scene.removals.push_back({time, i});
		int count = collapse ? 3 + int(rng() * 3) : 4 + int(rng() * 4);
		for (int j = 0; j < count; j++)
		{
			V p = part.center +
			      rng.jitter(1) * V{part.kind == 1 ? 3 : 20, part.kind == 2 ? 3 : 20, 14};
			V v{(rng() - .5) * 140, (rng() - .5) * 140, 20 + rng() * 120};
			double rest = 0;
			auto c = cell(p);
			for (c.z = std::min(c.z, grid.size.z - 1); c.z >= 0; c.z--)
				if (c.z * 20 + 2 <= p.z && grid.find(c, 0) >= 0)
				{
					rest = c.z * 20 + 2;
					break;
				}
			double land = (v.z + sqrt(v.z * v.z + 840 * std::max(0., p.z - rest))) / 420;
			V size{1.2 + rng() * 2.6, 1 + rng() * 2.2, .8 + rng() * 1.8};
			V spin = rng.jitter(14), color = paint(part.sprite);
			color *= V{.75 + .35 * rng(), .75 + .35 * rng(), .75 + .35 * rng()};
			scene.fragments.push_back(
			    {time, land, rest, p, v, size * (collapse ? 1.6 : 1.), spin, color});
		}
		if (collapse)
			scene.particles.push_back({time + .4,
			                           3 + rng() * 2,
			                           {part.center.x, part.center.y, part.floor * 20},
			                           {(rng() - .5) * 20, (rng() - .5) * 20, 10},
			                           -5,
			                           1,
			                           10,
			                           30,
			                           {.42, .39, .35},
			                           .5,
			                           Shape::Smoke});
	}
	void damage(int i, double t, double power)
	{
		auto &part = grid.parts[i];
		if (!part.kind && !part.floor)
			return;
		if (power >= (part.kind == 0   ? 58
		              : part.kind == 3 ? 30
		                               : 46) *
		                 (.7 + .6 * hash(part.id, 3)))
			remove(i, t, false);
	}
	// Decorative draws must never advance the stream that selects targets and damage.
	void firing(FxEvent &s, double feet)
	{
		const Cue &w = *s.cue;
		V step = s.step;
		if (w.casing)
		{
			V at = s.from - step * 6.;
			double flat = std::hypot(step.x, step.y);
			V v = V{step.y, -step.x, 0} * ((26 + looks() * 16) / (flat ? flat : 1));
			v += V{looks() * 8 - 4, looks() * 8 - 4, 34 + looks() * 14};
			double land = (v.z + sqrt(v.z * v.z + 520 * std::max(0., at.z - feet))) / 260;
			scene.fragments.push_back({s.start + .02,
			                           land,
			                           feet,
			                           at,
			                           v,
			                           V{.85, .28, .28} * w.casing,
			                           {0, looks() * 20, 12 + looks() * 16},
			                           {.8, .58, .24},
			                           260});
			for (int i = 0; i < 1 + round(w.casing); i++)
			{
				double start = s.start + looks() * .04, life = .5 * (.7 + looks() * .6),
				       size = 3 + 3 * w.casing;
				V velocity;
				for (int k = 0; k < 3; k++)
				{
					double speed = 30 * (.4 + looks());
					velocity[k] = step[k] * speed + (looks() - .5) * 14 + (k == 2 ? 5 : 0);
				}
				scene.particles.push_back({start,
				                           life,
				                           s.from,
				                           velocity,
				                           -6,
				                           3,
				                           size * .4,
				                           size,
				                           {.62, .6, .57},
				                           .28,
				                           Shape::Smoke});
			}
		}
		if (w.flame)
			for (int i = 0; i < 16 * w.size; i++)
			{
				double start = s.start + looks() * .05, life = .8 + looks() * .9;
				V velocity;
				for (int k = 0; k < 3; k++)
				{
					double speed = 60 + looks() * 90;
					velocity[k] = -step[k] * speed + (looks() - .5) * 34 + (k == 2 ? 6 : 0);
				}
				scene.particles.push_back({start,
				                           life,
				                           s.from - step * 16.,
				                           velocity,
				                           -8,
				                           3.4,
				                           3 * w.size,
				                           13 * w.size,
				                           {.66, .65, .62},
				                           .5,
				                           Shape::Smoke});
			}
	}
	// The top of the first floor below a point.
	double floorUnder(V p) const
	{
		Cell c = cell(p);
		for (c.z = std::min(c.z, grid.size.z - 1); c.z > 0; c.z--)
			if (grid.find(c, 0) >= 0)
				break;
		return std::max(c.z, 0) * 20 + 2;
	}
	// A fire catches, stands burning, then sinks to embers under thicker smoke.
	void ignite(FxEvent &s, Random &rand)
	{
		for (int i = 0; i < 24; i++)
		{
			double life = .9 * (.6 + rand() * .8);
			V v = s.normal * (170 * .5) + rand.jitter(170) + V{0, 0, 170 * .35};
			scene.particles.push_back({s.end,
			                           life,
			                           s.to,
			                           v,
			                           300,
			                           0,
			                           1.3,
			                           .4,
			                           {1, .6, .18},
			                           1,
			                           Shape::Spark,
			                           int(scene.rooms.size()) - 1});
		}
		const V p = s.to;
		const double radius = s.cue->fire, life = s.burning(), floor = s.floor = floorUnder(p);
		const int count = round(10 + radius * .9);
		for (int i = 0; i < count; i++)
		{
			// Turning by the golden angle covers the floor without gaps or rows.
			double a = i * 2.39996 + rand() * .5, d = sqrt((i + rand()) / count) * radius;
			double size = (11 - 5.5 * d / radius) * (.75 + rand() * .5), pace = .8 + rand() * .5;
			// The edge burns out first.
			double quit = life * (.7 - .15 * d / radius + rand() * .08);
			V from = p + s.normal * 2., to{p.x + cos(a) * d, p.y + sin(a) * d, floor + .5};
			auto stop = grid.trace(from, to);
			if (stop.part >= 0)
			{
				double far = distance3(stop.point - from);
				to = from + (stop.point - from) * std::max(0., 1 - 2 / (far ? far : 1));
			}
			to.z = floor + .5;
			// Nothing burns over a hole.
			if (floorUnder(to) == floor)
				s.flames.push_back({to, size, 1. + i, pace, d / radius * .3, quit, roomAt(to, 48)});
		}
		s.room = scene.rooms.back();
		auto hold = [&](V at) { return s.room.hold(at); };
		for (int i = 0; i < puffCount; i++)
		{
			double a = i * 2.39996 + rand() * .5, d = radius * .35 * rand(),
			       far = radius * (.5 + rand() * .6);
			V way{cos(a), sin(a), 0};
			s.plumes.push_back(
			    {hold(V{p.x, p.y, floor + 8} + way * d),
			     hold(V{p.x, p.y, std::min(s.room.stop[1].z - 4, floor + 46)} + way * far)});
		}
		scene.marks.push_back(
		    {s.end, {p.x + s.normal.x * 2, p.y + s.normal.y * 2, floor + 1}, radius * 1.4, .9});
	}
	void landing(FxEvent &s)
	{
		Random rand{uint32_t(s.end * 1000)};
		bool toxin = s.cue->kind == Kind::toxin;
		scene.rooms.push_back(roomAt(s.to + s.normal * 2., 48));
		if (s.cue->fire)
			return ignite(s, rand);
		if (toxin || s.cue->kind == Kind::laser)
			for (int i = 0; i < (toxin ? 8 : 14); i++)
			{
				double life = (toxin ? .6 : .5) * (.6 + rand() * .8), speed = toxin ? 90 : 150;
				V v = s.normal * (speed * .5) + rand.jitter(speed) + V{0, 0, speed * .35};
				scene.particles.push_back({s.end, life, s.to, v, 300, 0, 1.3, .4,
				                           toxin ? s.cue->color : V{1, .62, .2}, 1, Shape::Spark,
				                           int(scene.rooms.size()) - 1});
			}
		if (!toxin && s.cue->kind != Kind::disruptor)
			return;
		V p = s.to;
		for (int i = 0; i < (toxin ? 7 : 9); i++)
		{
			double radius = toxin ? 11 : 14, angle = rand() * 2 * pi, d = sqrt(rand()) * radius;
			double size = radius * (.2 + rand() * .26), room = size * .6;
			V to = p + V{cos(angle) * (d + room), sin(angle) * (d + room), 2 + rand() * 9};
			V far = grid.trace(p + s.normal * 2., to).point;
			double flat = std::hypot(far.x - p.x, far.y - p.y);
			V end = p + (far - p) * std::max(0., 1 - room / (flat ? flat : 1));
			end.z = far.z;
			s.cloud.push_back({end, rand() * .1, size, rand() * 90, .45 + rand() * .95});
		}
	}
	Room roomAt(V from, double reach) const
	{
		Room room;
		room.from = from;
		const Cell home = cell(from);
		for (int axis = 0; axis < 3; axis++)
			for (int side : {-1, 1})
			{
				double unit = axis == 2 ? 20 : 24;
				int last = std::floor((from[axis] + side * reach) / unit);
				// A tile holds the wall or floor on its low side.
				for (int c = home[axis]; c != last; c += side)
				{
					Cell at = home;
					at[axis] = side > 0 ? c + 1 : c;
					if (grid.find(at, (axis + 1) % 3) < 0)
						continue;
					room.stop[side > 0][axis] = at[axis] * unit - side * 2;
					room.runs[side > 0][axis] = runs(at, axis, std::ceil(reach / 24) + 4);
					break;
				}
			}
		return room;
	}
	// Gaps such as doors count as wall when it goes on beyond them.
	Room::Runs runs(Cell at, int axis, int far) const
	{
		const int next[] = {(axis + 1) % 3, (axis + 2) % 3};
		const int reach[] = {next[0] == 2 ? 0 : far, next[1] == 2 ? 0 : far};
		int low[] = {far, far}, high[] = {-far, -far};
		for (int u = -reach[0]; u <= reach[0]; u++)
			for (int v = -reach[1]; v <= reach[1]; v++)
			{
				Cell c = at;
				c[next[0]] += u;
				c[next[1]] += v;
				if (grid.find(c, (axis + 1) % 3) < 0)
					continue;
				low[0] = std::min(low[0], u), high[0] = std::max(high[0], u);
				low[1] = std::min(low[1], v), high[1] = std::max(high[1], v);
			}
		Room::Runs out;
		for (int j = 0; j < 2; j++)
		{
			bool level = next[j] != 2;
			out[j] = {level && low[j] > -far ? (at[next[j]] + low[j]) * 24. : -unbounded,
			          level && high[j] < far ? (at[next[j]] + high[j] + 1) * 24. : unbounded};
		}
		return out;
	}
	void impact(const Cue &cue, Hit hit, double t)
	{
		if (cue.fire)
			return;
		V p = hit.point, n = hit.normal, c = cue.color;
		V glow = p + n * 5.;
		auto &particles = scene.particles;
		auto kind = cue.kind;
		double r = cue.radius;
		if (!r)
		{
			auto away = [&](double s)
			{
				return V{n.x * s + (rng() - .5) * s * 1.6, n.y * s + (rng() - .5) * s * 1.6,
				         std::abs(n.z) * s + rng() * s * .8};
			};
			bool green = kind == Kind::toxin, laser = kind == Kind::laser;
			scene.lights.push_back({t, .12, glow, c, 1.2});
			if (laser)
				scene.lights.push_back({t, .2, glow, c, 2, scene.events.back().from - glow});
			for (int i = 0; i < (green ? 10 : 7); i++)
				particles.push_back({t, .35 + rng() * .3, p, away(160), 380, 0, 1.6, .6,
				                     green ? V{.5, 1, .2} : V{1, .85, .5}, 1, Shape::Spark});
			for (int i = 0; i < 2; i++)
				particles.push_back({t, .9 + rng() * .6, p, away(16), -6, 0, 4, 11,
				                     green ? V{.35, .6, .15} : V{.5, .47, .42}, .55, Shape::Smoke});
			if (laser)
				for (int i = 0; i < 4; i++)
					particles.push_back(
					    {t, .6, p, away(10), -8, 0, 5, 12, {.42, .34, .27}, .5, Shape::Smoke});
			scene.marks.push_back({t, p + n * 2., 7, laser ? .8 : .45});
			if (hit.part >= 0)
				damage(hit.part, t, cue.power * (1 + rng()));
			return;
		}
		size_t first = particles.size();
		bool big = r > 40, dim = kind == Kind::dimension;
		scene.lights.push_back({t, big ? 1.4 : .7, glow + V{0, 0, 6}, c, big ? 6. : 3.2});
		auto origin = [&](double scale)
		{
			V at = p + rng.jitter(r) * scale;
			at.z = std::max(at.z, floor(p.z / 20) * 20 + 2);
			return at;
		};
		particles.push_back(
		    {t, big ? .14 : .1, p, V{0}, 0, 0, r * .5, r, cue.core, .7, Shape::Glow});
		particles.push_back({t,
		                     big ? .5 : .32,
		                     {p.x, p.y, floor(p.z / 20) * 20 + 3.2},
		                     V{0},
		                     0,
		                     0,
		                     r * .2,
		                     r * 2.1,
		                     c,
		                     .9,
		                     Shape::Ring});
		for (int i = 0; i < (big ? 26 : 12); i++)
			particles.push_back({t + rng() * .06,
			                     (.5 + rng() * .5) * cue.brisk,
			                     origin(.35),
			                     {(rng() - .5) * r * 4, (rng() - .5) * r * 4, rng() * r * 2.2},
			                     -40,
			                     3.2,
			                     r * .25,
			                     r * .75,
			                     cue.burn,
			                     .8,
			                     Shape::Fire});
		for (int i = 0, count = big ? 22 : 9; i < count; i++)
		{
			// Draw every puff from the numbers that decide damage, even if it is not kept.
			Particle puff{t + .12 + rng() * .25,
			              2.4 + rng() * 2.6,
			              origin(.5),
			              {(rng() - .5) * r * 1.2, (rng() - .5) * r * 1.2, 8 + rng() * r * .5},
			              -10,
			              1.4,
			              r * .25,
			              r * .9,
			              (dim ? V{.3, .2, .4} : V{.31, .29, .28}) * (.5 + hash(i, 7)),
			              .8,
			              Shape::Smoke,
			              -1,
			              1.6,
			              cue.burn};
			if (i < count * cue.fume)
				particles.push_back(puff);
		}
		for (int i = 0; i < (big ? 46 : 20); i++)
			particles.push_back({t,
			                     .5 + rng() * .8,
			                     p,
			                     {(rng() - .5) * 520, (rng() - .5) * 520, rng() * 360},
			                     420,
			                     0,
			                     2,
			                     .8,
			                     {1, .8, .45},
			                     1,
			                     Shape::Spark});
		if (dim)
			for (int i = 0; i < 30; i++)
			{
				double a = i / 30. * pi * 2, d = r * 1.4;
				particles.push_back({t - .5,
				                     .5,
				                     p + V{cos(a) * d, sin(a) * d, (rng() - .5) * 20},
				                     {-cos(a) * d * 2, -sin(a) * d * 2, 0},
				                     0,
				                     0,
				                     3,
				                     6,
				                     {.8, .5, 1},
				                     1,
				                     Shape::Glow});
			}
		size_t last = particles.size();
		scene.marks.push_back({t, p + n * 2., r * 1.3, 1});
		for (int key : grid.order)
			for (int i : grid.cells[key])
			{
				auto &part = grid.parts[i];
				if (part.removed())
					continue;
				double d = distance3(part.center - p);
				if (d < r)
					damage(i, t, cue.power * (1 - pow(d / r, 1.5)));
			}
		auto now = grid.spans();
		for (int key : grid.order)
			if (now[key] > std::max(5, grid.baseline[key]))
				for (int i : grid.cells[key])
					if (!grid.parts[i].removed())
						remove(i, t, true);
		// Collapse dust joins the same list, so mark only the blast's own particles.
		scene.rooms.push_back(roomAt(p + n * 2., r * 1.5));
		for (size_t i = first; i < last; i++)
			particles[i].room = scene.rooms.size() - 1;
	}
	void stageFalls(Actor &actor)
	{
		auto c = cell(actor.at);
		const auto &tile = grid.cells[grid.key(c)];
		auto floor =
		    std::find_if(tile.begin(), tile.end(), [&](int i) { return grid.parts[i].kind == 0; });
		if (floor == tile.end() || !grid.parts[*floor].removed())
			return;
		double start = grid.parts[*floor].until, feet = actor.at.z - 9;
		std::vector<std::pair<double, double>> supports{
		    {0, std::numeric_limits<double>::infinity()}};
		for (--c.z; c.z >= 0; --c.z)
			for (int i : grid.cells[grid.key(c)])
			{
				auto &part = grid.parts[i];
				if (part.kind != 0 && part.kind != 3)
					continue;
				double z = 20 * c.z + (part.kind == 0 ? 2 : featureTop(map, i));
				if (z > 0)
					supports.emplace_back(z >= feet - 3 ? feet : z, part.until);
			}
		std::sort(supports.rbegin(), supports.rend());
		for (auto [height, until] : supports)
		{
			// A surface that disappears before contact cannot stop or restart the fall.
			if (until <= start + sqrt((feet - height) / 210))
				continue;
			if (height < feet)
				actor.falls.push_back({start, feet, height});
			if (!std::isfinite(until))
				break;
			feet = height;
			start = until;
		}
	}
	void run(int level)
	{
		int z = std::clamp(level - 1, 0, grid.size.z - 1);
		deploy(z);
		if (scene.actors.empty())
			return;
		double time = .6;
		size_t index = 0;
		for (auto &cue : cues)
		{
			if (targets.empty())
				break;
			int who = cue.actor % scene.actors.size();
			auto &actor = scene.actors[who];
			std::vector<Target> clear, preferred;
			for (auto &candidate : targets)
				if (distance3(grid.trace(actor.at, candidate.at).point - actor.at) > 60)
				{
					clear.push_back(candidate);
					if (cue.radius <= 40 || candidate.blocked)
						preferred.push_back(candidate);
				}
			const auto &choices = !preferred.empty() ? preferred : !clear.empty() ? clear : targets;
			V to = choices[index++ % choices.size()].at;
			actor.poses.push_back({time - .35, time + cue.count * cue.gap + .6, to, &cue});
			for (int j = 0; j < cue.count; j++)
			{
				double start = time + j * cue.gap;
				double spread = cue.kind == Kind::laser                               ? 0
				                : cue.kind == Kind::bullet || cue.kind == Kind::toxin ? 7
				                                                                      : 3;
				V aim = to + rng.jitter(spread) * V{2, 2, 1}, dir = aim - actor.at;
				V from = actor.at + glm::normalize(dir) * V{9, 9, 0};
				bool lob = cue.kind == Kind::grenade;
				V end = lob ? V{aim.x, aim.y, z * 20 + 3} : from + (aim - from) * 2.2;
				double reach = 1;
				for (int axis = 0; axis < 2; axis++)
				{
					double limit = std::clamp(end[axis], 0., grid.size[axis] * 24. - 1);
					if (limit != end[axis])
						reach = std::min(reach, (limit - from[axis]) / (end[axis] - from[axis]));
				}
				end = from + (end - from) * std::max(0., reach);
				auto hit =
				    lob ? Hit{end, {0, 0, 1}, grid.find(cell(to), 0)} : grid.trace(from, end);
				double finish = start + (lob         ? 1.1
				                         : cue.speed ? distance3(hit.point - from) / cue.speed
				                                     : .02);
				double distance = distance3(hit.point - from);
				scene.events.push_back({start,
				                        finish,
				                        from,
				                        hit.point,
				                        &cue,
				                        who,
				                        scene.lights.size(),
				                        hit.normal,
				                        (hit.point - from) / (distance ? distance : 1),
				                        {},
				                        {},
				                        {},
				                        {}});
				firing(scene.events.back(), z * 20 + 2);
				landing(scene.events.back());
				scene.lights.push_back(
				    {start, .09, from, cue.color, cue.kind == Kind::bullet ? 1.4 : 2.});
				impact(cue, hit, finish);
			}
			time += cue.count * cue.gap + (cue.radius > 40 ? 2.2 : 1.1);
		}
		scene.duration = time + 4;
		// Let the last fire burn out.
		for (auto &event : scene.events)
			if (event.cue->fire)
				scene.duration = std::max(scene.duration, event.end + event.burning());
		// Stage once after all removals. Seeking must not change the scripted impacts.
		for (auto &actor : scene.actors)
			stageFalls(actor);
		for (auto &event : scene.events)
		{
			event.from.z = scene.actors[event.actor].eye(event.start).z;
			scene.lights[event.light].at = event.from;
		}
		std::stable_sort(scene.removals.begin(), scene.removals.end(),
		                 [](auto &a, auto &b) { return a.first < b.first; });
		std::stable_sort(scene.particles.begin(), scene.particles.end(),
		                 [](auto &a, auto &b) { return a.start < b.start; });
	}
};
} // namespace

sp<const GroundFx::Timeline> GroundFx::stage(const GroundMesh &map, int level, uint32_t seed)
{
	auto scene = mksp<Timeline>();
	scene->suitCount = map.suits.size();
	FxStage{map, Grid(map), Random{seed}, Random{seed + 1}, *scene, {}}.run(level);
	return scene;
}
double GroundFx::duration(const Timeline &scene) { return scene.duration; }

namespace
{
void append(std::vector<float> &dst, V p)
{
	dst.insert(dst.end(), {float(p.x), float(p.y), float(p.z)});
}

// Axes are in physical units. Only convert their vertical components at upload.
using Axes = std::array<V, 3>;
Axes rotation(V spin)
{
	auto [a, b, c] = std::make_tuple(spin.x, spin.y, spin.z);
	double ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b), cc = cos(c), sc = sin(c);
	return {{{cb * cc, cb * sc, -sb},
	         {sa * sb * cc - ca * sc, sa * sb * sc + ca * cc, sa * cb},
	         {ca * sb * cc + sa * sc, ca * sb * sc - sa * cc, ca * cb}}};
}
void box(GroundFx &fx, V at, Axes axes, V half, V color, double glow)
{
	append(fx.boxes, at);
	for (int i = 0; i < 3; i++)
		append(fx.boxes, axes[i] * half[i] / V{1, 1, rise});
	append(fx.boxes, color);
	fx.boxes.push_back(glow);
}
void actorBoxes(GroundFx &fx, const Actor &actor, V eye, size_t index, double t, double recoil)
{
	const Pose *pose = actor.poses.empty() ? nullptr : &actor.poses.front();
	for (auto &p : actor.poses)
	{
		if (t < p.start)
			break;
		pose = &p;
		if (t <= p.end)
			break;
	}
	V dir = pose ? pose->target - eye : V{24, 0, 0};
	double yaw = atan2(dir.y, dir.x);
	V x{cos(yaw), sin(yaw), 0}, y{-sin(yaw), cos(yaw), 0};
	V feet{eye.x, eye.y, (eye.z - 9) * rise};
	auto place = [&](const std::vector<Block> &parts, V origin, double pitch)
	{
		V z{0, 0, 1};
		Axes axes{x * cos(pitch) + z * sin(pitch), y, z * cos(pitch) - x * sin(pitch)};
		for (auto &b : parts)
		{
			V center = origin;
			for (int i = 0; i < 3; i++)
				center += axes[i] * b.center[i];
			box(fx, center / V{1, 1, rise}, axes, b.half, b.color, b.glow);
		}
	};
	if (fx.suits.empty())
		place(figures[(index + 1) % std::size(figures)], feet, 0);
	else
	{
		auto &instances = fx.suits[index % fx.suits.size()];
		append(instances, feet / V{1, 1, rise});
		append(instances, x);
		append(instances, y);
		append(instances, {0, 0, 1});
	}
	place((pose ? *pose->cue : cues[0]).prop,
	      feet + x * (3.5 - 1.6 * recoil) + y * 1.2 + V{0, 0, 14.5},
	      atan2(dir.z * rise, std::hypot(dir.x, dir.y)));
}
} // namespace

GroundFx GroundFx::sample(const Timeline &scene, double t, const GroundCamera &camera)
{
	GroundFx out;
	for (auto [time, id] : scene.removals)
	{
		if (time > t)
			break;
		out.removed.push_back(id);
	}
	auto visible = [&](V p)
	{ return p.z < camera.level * 20 && (!camera.solo || p.z >= (camera.level - 1) * 20); };
	std::vector<float> additive;
	auto sprite = [&](V at, double size, V color, double alpha, Shape shape, double seed = 0,
	                  bool inside = false, const Room *room = nullptr)
	{
		bool add = shape != Shape::Smoke;
		auto &buffer = add ? additive : out.sprites;
		append(buffer, at);
		buffer.push_back(size);
		append(buffer, color);
		buffer.insert(buffer.end(), {float(alpha), float(shape), float(fmod(seed, 97.)),
		                             inside ? -1.f : float(add)});
		// The sides that face the camera. Open sides hide nothing.
		const bool facing[] = {cos(camera.yaw) > 0, sin(camera.yaw) > 0, true};
		static const Room open;
		const Room &walls = room ? *room : open;
		auto limit = [&](double v, bool high)
		{
			buffer.push_back(std::isfinite(v) ? v : high ? 1e6 : -1e6);
		};
		for (int axis = 0; axis < 3; axis++)
		{
			// A wall that the effect has gone round hides nothing either.
			bool high = facing[axis];
			double stop = walls.stop[high][axis];
			limit((at[axis] - stop) * (high ? 1 : -1) > 2 ? unbounded : stop, high);
		}
		// Walls run along one level axis, a ceiling along both.
		for (auto [axis, j] : {std::pair{0, 0}, {1, 1}, {2, 0}, {2, 1}})
		{
			V2 run = walls.runs[facing[axis]][axis][j];
			limit(run.x, false);
			limit(run.y, true);
		}
	};
	auto beam = [&](V from, V to, double width, V color, double alpha, int style)
	{
		append(out.beams, from);
		out.beams.push_back(width);
		append(out.beams, to);
		out.beams.push_back(style);
		append(out.beams, color);
		out.beams.push_back(alpha);
	};
	for (auto &p : scene.particles)
	{
		double age = t - p.start;
		if (age < 0)
			break;
		if (age > p.life)
			continue;
		double k = age / p.life, travel = p.drag ? (1 - exp(-p.drag * age)) / p.drag : age;
		V at = p.at + p.velocity * travel;
		at.z -= .5 * p.gravity * age * age;
		const Room *room = p.room < 0 ? nullptr : &scene.rooms[p.room];
		if (room)
			at = room->hold(at);
		// Smoke that began on a floor in view may rise above the cut.
		if (!visible(p.shape == Shape::Smoke ? p.at : at))
			continue;
		double fade = p.shape == Shape::Smoke ? std::min(1., age * 4) * pow(1 - k, p.thin) : 1 - k;
		if (p.shape == Shape::Spark)
		{
			V velocity = p.velocity * exp(-p.drag * age);
			velocity.z -= p.gravity * age;
			beam(at, at - velocity * .02, p.size * (.55 - .35 * k), p.color, fade, 0);
		}
		else
		{
			V color = p.color;
			if (p.shape == Shape::Fire)
			{
				V hot{1, .95, .7};
				color = (hot + (color - hot) * std::min(1., k * 8)) * (1 - k * .6);
			}
			else if (p.hot.x >= 0)
				color = p.hot * .6 + (color - p.hot * .6) * std::min(1., age * 1.4);
			sprite(at, p.size + (p.endSize - p.size) * sqrt(k), color, p.alpha * fade, p.shape,
			       p.start * 13.7 + p.at.x, false, room);
		}
	}
	std::vector<Flash> lights;
	auto noise = [](double a, double b = 0.)
	{
		double n = sin(a * 127.1 + b * 311.7) * 43758.5453;
		return n - floor(n);
	};
	auto smooth = [](double x)
	{
		x = std::clamp(x, 0., 1.);
		return x * x * (3 - 2 * x);
	};
	const V white{1, .98, .94}, fire{1, .42, .1};
	std::vector<float> items;
	double shake = 0;
	std::vector<double> recoil(scene.actors.size());
	for (auto &s : scene.events)
	{
		double age = t - s.start, after = t - s.end;
		if (age >= 0 && age < .12)
			recoil[s.actor] = 1 - age / .12;
		if (after >= 0 && after < .6 && visible(s.to))
			shake = std::max(shake, s.cue->radius / 80 * (1 - after / .6));
		if (age < -.001 || t > s.end + .25)
			continue;
		auto kind = s.cue->kind;
		V c = s.cue->color;
		if (age < .07 && visible(s.from) && kind != Kind::grenade)
			sprite(s.from, kind == Kind::bullet ? 10 : 16, c, 1 - age / .07, Shape::Star,
			       s.start * 31);
		if (after > 0)
		{
			if (kind == Kind::laser && after < .18 && visible(s.from))
				beam(s.from, s.to, 2.5 * (1 - after / .18), c, 1, 1);
			continue;
		}
		double k = age / std::max(.001, s.end - s.start);
		V dir = s.to - s.from, head = s.from + dir * k;
		if (kind == Kind::grenade)
			head.z += sin(k * pi) * 46;
		if (!visible(head))
			continue;
		double dl = glm::length(dir);
		if (!dl)
			dl = 1;
		auto tail = [&](double length) { return head - dir / dl * std::min(length, k * dl); };
		const auto &w = *s.cue;
		if (w.speed)
			lights.push_back({0, 0, head, c, 1.2, tail(44) - head});
		switch (kind)
		{
			case Kind::bullet:
				beam(head, tail(w.tracer), w.width, c, 1, 0);
				if (w.tip != V{0})
					beam(head, tail(w.tracer * .3), w.width * 1.25, w.tip, 1, 0);
				break;
			case Kind::shell:
				beam(head, tail(w.tracer), w.width, c, 1, 3);
				beam(head, tail(9), w.width * .8, w.tip, 1, 0);
				break;
			case Kind::laser:
				beam(s.from, s.to, 2.2, c, 1, 1);
				break;
			case Kind::toxin:
				beam(head, tail(14), 1, c, 1, 0);
				for (int j = 0; j < 4; j++)
					sprite(tail(j * 6), 3.4 + j * 1.5, c, .8 - .18 * j, Shape::Glow);
				break;
			case Kind::disruptor:
			{
				beam(head, tail(60), 2.6, {1, .3, .85}, 1, 4);
				beam(head, tail(60), .8, white, .9, 0);
				sprite(head, 9, c, 1, Shape::Orb, s.start);
				V way = tail(26) - head, from = head;
				double flat = std::hypot(way.x, way.y), far = distance3(way),
				       seed = floor(t * 30) + s.start;
				V side = V{-way.y, way.x, 0} / (flat ? flat : 1);
				int steps = std::clamp(int(ceil(far / 3)), 2, 7);
				for (int i = 1; i <= steps; i++)
				{
					double f = double(i) / steps,
					       wild = i == steps ? 0 : 3.5 * std::min(1., far / 18) * sqrt(sin(f * pi));
					V to = head + way * f + side * ((noise(seed, i) - .5) * 2 * wild);
					to.z += (noise(seed, i + 40) - .5) * 2 * wild / rise;
					beam(from, to, .5, c, .8, 1);
					from = to;
				}
				break;
			}
			case Kind::plasma:
			case Kind::devastator:
			{
				bool heavy = kind == Kind::devastator;
				beam(head, tail(heavy ? 52 : 44), heavy ? 3.4 : 2.2, c, 1, heavy ? 4 : 3);
				sprite(head, heavy ? 9 : 6, c, .9, Shape::Orb, s.start);
				break;
			}
			case Kind::grenade:
			case Kind::missile:
			case Kind::dimension:
			{
				// Orient the model in physical units, but keep the exhaust in map units.
				V x = dir == V{0} ? dir : glm::normalize(dir * V{1, 1, rise}), y{-x.y, x.x, 0};
				if (y != V{0})
					y = glm::normalize(y);
				box(out, head, {x, y, glm::cross(x, y)},
				    {kind == Kind::grenade && age ? 1.8 : 4., 1.4, 1.4}, {.5, .5, .42}, 0);
				if (w.flame)
				{
					double flare = .85 + .15 * sin(t * 90);
					beam(tail(4), tail(4 + w.flame * flare), 2.6, w.exhaust, 1, 3);
					sprite(tail(5), 8 * flare, w.exhaust, .8, Shape::Glow);
					sprite(tail(8), 5, c, .9, Shape::Glow);
				}
				break;
			}
		}
	}
	items.swap(out.boxes);
	out.shake = {shake * 6 * sin(t * 90 * 1.7), shake * 5 * cos(t * 90 * 2.3)};
	for (auto &s : scene.events)
		if (s.cue->kind == Kind::missile || s.cue->kind == Kind::dimension)
		{
			int count = std::clamp(int(round(distance3(s.to - s.from) / 9)), 4, 24);
			for (int j = 0; j < count; j++)
			{
				double age = t - (s.start + (s.end - s.start) * j / count);
				if (age < 0 || age > 2.2)
					continue;
				V at = s.from + (s.to - s.from) * (double(j) / count);
				bool seen = visible(at);
				at.z += age * 7;
				if (seen)
					sprite(at, (5 + age * 9) * s.cue->size, {.66, .65, .63},
					       .36 * (1 - age / 2.2) * std::min(1., age * 12), Shape::Smoke,
					       j + s.start);
			}
		}
	for (auto &b : scene.fragments)
	{
		double age = t - b.start;
		if (age < 0)
			continue;
		double a = std::min(age, b.land);
		V at = b.at + b.velocity * a;
		at.z =
		    age > b.land ? b.rest + b.size.z * .5 : std::max(b.rest, at.z - .5 * b.gravity * a * a);
		if (visible(at))
			box(out, at, rotation(b.spin * a), b.size, b.color, std::max(0., 1 - age * 1.2) * .5);
	}
	out.debrisCount = out.boxes.size() / 16;
	out.boxes.insert(out.boxes.end(), items.begin(), items.end());
	out.suits.resize(scene.suitCount);
	for (size_t i = 0; i < scene.actors.size(); i++)
		if (auto eye = scene.actors[i].eye(t); visible(eye))
			actorBoxes(out, scene.actors[i], eye, i, t, recoil[i]);
	for (auto l : scene.lights)
	{
		double age = t - l.start;
		if (age < 0 || age > l.life || !visible(l.at))
			continue;
		double k = age / l.life, rise = std::min(.1, .04 / l.life);
		l.power *= k < rise ? k / rise : (1 - k) * (1 - k) * 1.1;
		lights.push_back(l);
	}
	// The viewer appends these time-dependent effects after the staged particles.
	for (const auto &s : scene.events)
	{
		const auto &w = *s.cue;
		auto dot = [&](V at, double size, V color, double alpha, Shape shape, double seed = 0,
		               const Room *room = nullptr)
		{
			if (alpha > .004)
				sprite(room ? room->hold(at) : at, size, color, alpha, shape, seed,
				       shape == Shape::Smoke, room);
		};
		auto light = [&](V at, V color, double power, double radius)
		{
			if (power > .01)
				lights.push_back({0, 0, at, color, power, V{0}, radius});
		};
		double age = t - s.start, after = t - s.end;
		if (visible(s.from))
		{
			double before = w.kind == Kind::laser ? .22 : w.charge,
			       elapsed = t - (s.start - before);
			if (before && elapsed >= 0 && elapsed <= before + .05)
			{
				double k = std::min(1., elapsed / before), size = w.radius ? 7 : 5;
				dot(s.from, size * (1.5 - k), w.color, k * k, Shape::Orb);
				for (int j = 0; j < 6; j++)
				{
					double a = j / 6. * 2 * pi + elapsed * 9, r = size * 1.3 * (1 - k);
					dot(s.from + V{cos(a) * r, sin(a) * r, sin(a * 2) * r * .4}, 1.6, w.color, k,
					    Shape::Glow);
				}
				light(s.from, w.color, k * .8, 40);
			}
			if (w.kind == Kind::laser && after >= 0 && after <= .55)
			{
				double k = 1 - after / .55;
				if (k * k * .8 > .004)
					beam(s.from, s.to, .5 + 1.7 * pow(k, 4),
					     k > .7 ? w.color : fire + (w.color - fire) * k, k * k * .8, 1);
			}
			if (w.flame && age >= 0 && age <= .16)
			{
				double k = 1 - age / .16;
				if (k > .004)
					beam(s.from - s.step * 14., s.from - s.step * (14 + 20 * w.size), 4 * w.size,
					     fire, k, 3);
				dot(s.from - s.step * 15., 12 * w.size, {1, .7, .35}, k, Shape::Glow);
			}
		}
		if (after < 0 || !visible(s.to))
			continue;
		V p = s.to, glow = p + s.normal * 5.;
		if (w.fire && after <= .18)
		{
			double k = 1 - after / .18;
			dot(p, 20 * (1.25 - .5 * k), {1, .6, .2}, k, Shape::Glow, 0, &s.room);
			light(glow, {1, .6, .2}, 3 * k, 100);
		}
		if (double life = s.burning(); w.fire && after <= life)
		{
			double last = smooth((life - after) / (life * .15)), fade = life * .12;
			const double source = noise(p.x + p.z * .73, p.y + s.end);
			const double surge = Burning::draft(after, source);
			for (auto &f : s.flames)
			{
				if (after < f.wait)
					continue;
				double left = smooth((f.quit + fade - after) / fade),
				       born = std::clamp((after - f.wait) * 5, 0., 1.);
				const double seed = noise(f.seed, source), clock = (after - f.wait) * f.pace;
				const double heat = .4 * surge + .6 * Burning::draft(clock, seed);
				dot(f.at + V{0, 0, 1.5}, f.size * .75 * left, {1, .35, .06},
				    .44 * born * left * heat, Shape::Fire, f.seed, &f.room);
				dot(f.at, f.size * born * left * heat, {1, .5, .1}, .96 * std::min(1., left * 3),
				    Shape::Flame, Burning::field(clock, seed), &f.room);
				double k = fmod(clock * .8 + seed, 1);
				dot(f.at + V{sin(after * 3 + f.seed) * 3 * k, 0, f.size * .8 + k * 16},
				    .9 * (1 - k) * left + .2, {1, .55, .15}, 4 * k * (1 - k) * left * born,
				    Shape::Orb, 0, &f.room);
				// Embers lie flat on the floor.
				dot(f.at, f.size * (.5 + .4 * noise(f.seed, 2)), {1, .3, .06},
				    (1 - left) * last * (.55 + .3 * sin(after * 4 * f.pace + f.seed * 5)),
				    Shape::Spot, 0, &f.room);
			}
			for (int j = 0; j < puffCount; j++)
			{
				double turn = after / puffLife - double(j) / puffCount, k = turn - floor(turn),
				       start = after - k * puffLife;
				// Each puff finishes before the fire does.
				if (turn < 0 || start > life - puffLife)
					continue;
				double late = smooth((start - life * .4) / (life * .2)),
				       side = smooth((k - .15) / .85);
				auto &q = s.plumes[j];
				V at = q.from + (q.to - q.from) * V{side, side, smooth(k / .5)};
				V hot{.5, .2, .06}, soot = V{.15, .14, .135} + V{.19, .19, .185} * late;
				dot(at, 5 + w.fire * .7 * sqrt(k), hot + (soot - hot) * std::min(1., k * 4),
				    (.6 + .25 * late) * std::min(1., k * 6) * pow(1 - k, .8), Shape::Smoke,
				    j * 7 + floor(turn) * 3, &s.room);
			}
			double burn = smooth(after / .5) * smooth((life * .88 - after) / (life * .35));
			const double pulse = (.3 + burn * 2 * surge) / (.3 + burn * 2);
			light({p.x + s.normal.x * 5, p.y + s.normal.y * 5, s.floor + 9},
			      (V{1, .26, .06} + V{0, .24, .1} * burn) * pulse,
			      smooth(after / .3) * last * (.3 + burn * 2), 60 + w.fire * 1.6);
		}
		if (w.kind == Kind::laser && after <= 1.6)
		{
			double k = 1 - after / 1.6;
			V at = p + s.normal * .6;
			dot(at, 3 + 3 * k, V{.9, .12, .02} + V{.1, .73, .38} * (k * k), k, Shape::Glow);
			dot(at, 1.8, white, pow(k, 4), Shape::Orb);
			light(glow, {1, .45, .12}, k * k * .9, 36);
		}
		if (w.kind == Kind::devastator && after <= .8)
		{
			double k = after / .8;
			for (int j = 0; j < 9; j++)
				dot(p + V{(noise(j) - .5) * 9, (noise(j, 1) - .5) * 9, j * 2.6 * sqrt(k)},
				    (9 - j * .5) * (1 - k * .6),
				    V{1, .95, .6} + V{0, -.6, .15} * std::min(1., k * 2 + j * .06), 1 - k,
				    Shape::Fire, j * 5);
		}
		bool rift = w.kind == Kind::disruptor;
		if (rift && after <= .18)
		{
			double k = 1 - after / .18;
			dot(p, 18 * (1.25 - .5 * k), white, k, Shape::Orb);
			light(glow, white, 3 * k, 96);
		}
		double life = rift ? 1.5 : 1.6;
		if (after <= life)
			for (auto &q : s.cloud)
			{
				double a = after - q.wait;
				if (a < 0)
					continue;
				double g = 1 - exp(-a * 2.6), fade = std::min(1., (life - after) / (life * .4));
				V at = p + (q.to - p) * g +
				       V{sin(after * .5 + q.seed) * 2.5, cos(after * .4 + q.seed * 2) * 2.5, 0};
				dot(at, q.size * (.35 + .65 * g), (rift ? V{.3, .1, .27} : w.color * .6) * q.shade,
				    (rift ? .6 : .4) * std::min(1., a * 3) * fade * fade * (3 - 2 * fade),
				    Shape::Smoke, q.seed);
			}
		double delay = t - (s.end + .05);
		if (rift && delay >= 0 && delay <= .7)
			for (int j = 0; j < 6; j++)
				dot(p + V{(noise(j) - .5) * 22, (noise(j, 1) - .5) * 22, noise(j, 2) * 10},
				    8 * (1 - delay / .7), {1, .4, .85}, 1 - delay / .7, Shape::Fire, j * 9);
	}
	out.sprites.insert(out.sprites.end(), additive.begin(), additive.end());
	std::stable_sort(lights.begin(), lights.end(),
	                 [](auto &a, auto &b) { return a.power > b.power; });
	for (auto &l : lights)
	{
		if (out.lights.size() >= 8 * 4)
			break;
		append(out.lights, l.at);
		out.lights.push_back(l.radius);
		append(out.tints, l.color);
		out.tints.push_back(l.power);
		append(out.tails, l.tail);
	}
	for (auto &m : scene.marks)
		if (t >= m.start && visible(m.at))
		{
			append(out.scorch, m.at);
			out.scorch.push_back(m.radius);
			out.burn.push_back(m.power);
			out.burn.push_back(std::max(0., 1 - (t - m.start) / 3.5));
		}
	return out;
}
} // namespace OpenApoc
