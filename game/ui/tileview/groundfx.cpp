#include "game/ui/tileview/groundfx.h"
#include "game/ui/tileview/groundgl.h"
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
	int kind, sprite, floor;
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
			// Collapse order follows JS Map insertion order, not linear tile order.
			if (cells[k].empty())
				order.push_back(k);
			cells[k].push_back(parts.size());
			parts.push_back({kind,
			                 w >> 3,
			                 z,
			                 {x * 24 + (kind == 1 ? 0 : 12), y * 24 + (kind == 2 ? 0 : 12),
			                  z * 20 + (kind == 0   ? 1
			                            : kind == 3 ? 9
			                                        : 10)}});
		}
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

// A tall corner or side post need not intersect the centre of the actor's tile.
double featureTop(const GroundMesh &map, int slot)
{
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
		double u = ((12 - x) * cy - (12 - y) * cx) / det;
		double v = ((12 - y) * bx - (12 - x) * by) / det;
		if (u >= -1e-6 && v >= -1e-6 && u + v <= 1.000001)
			top = std::max(top, p[2] * (1 - u - v) + p[10] * u + p[18] * v);
	}
	return top;
}
struct Flash
{
	double start, life;
	V at, color;
	double power;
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
};
struct Fragment
{
	double start, land, rest;
	V at, velocity, size, spin, color;
};
struct FxEvent
{
	double start, end;
	V from, to;
	const Cue *cue;
	int actor;
	size_t light;
};
} // namespace

struct GroundFx::Timeline
{
	double duration = 0;
	size_t suitCount = 0;
	std::vector<Actor> actors;
	std::vector<FxEvent> events;
	std::vector<Particle> particles;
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
	Random rng;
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
		if (power >= (part.kind == 0 ? 58 : part.kind == 3 ? 30 : 46) * (.7 + .6 * hash(i, 3)))
			remove(i, t, false);
	}
	void impact(const Cue &cue, Hit hit, double t)
	{
		V p = hit.point, n = hit.normal, c = cue.color;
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
			scene.lights.push_back({t, .12, p, c, 1.2});
			for (int i = 0; i < (green ? 10 : 7); i++)
				particles.push_back({t, .35 + rng() * .3, p, away(160), 380, 0, 1.6, .6,
				                     green ? V{.5, 1, .2} : V{1, .85, .5}, 1, Shape::Spark});
			for (int i = 0; i < 2; i++)
				particles.push_back({t, .9 + rng() * .6, p, away(16), -6, 0, 4, 11,
				                     green ? V{.35, .6, .15} : V{.5, .47, .42}, .55, Shape::Smoke});
			if (laser)
				for (int i = 0; i < 4; i++)
					particles.push_back(
					    {t, .6, p, away(10), -8, 0, 5, 12, {.9, .2, .1}, .5, Shape::Smoke});
			scene.marks.push_back({t, p, 7, laser ? .8 : .45});
			if (hit.part >= 0)
				damage(hit.part, t, cue.power * (1 + rng()));
			return;
		}
		bool big = r > 40, dim = kind == Kind::dimension, blue = kind == Kind::disruptor,
		     green = kind == Kind::plasma;
		scene.lights.push_back({t, big ? 1.4 : .7, p + V{0, 0, 6}, c, big ? 6. : 3.2});
		V core = dim ? V{.85, .6, 1} : blue ? V{.7, .75, 1} : green ? V{.7, 1, .6} : V{1, .95, .8};
		V flame = dim ? V{.7, .3, 1} : blue ? V{.4, .45, 1} : green ? V{.4, 1, .3} : V{1, .55, .18};
		particles.push_back(
		    {t, big ? .45 : .25, p, V{0}, 0, 0, r * .4, r * 1.7, core, 1, Shape::Glow});
		particles.push_back({t,
		                     big ? .5 : .32,
		                     {p.x, p.y, floor(p.z / 20) * 20 + 1.5},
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
			                     .55 + rng() * .6,
			                     p + rng.jitter(r) * .35,
			                     {(rng() - .5) * r * 4, (rng() - .5) * r * 4, rng() * r * 2.2},
			                     -40,
			                     3.2,
			                     r * .25,
			                     r * .75,
			                     flame,
			                     1,
			                     Shape::Fire});
		for (int i = 0; i < (big ? 22 : 9); i++)
			particles.push_back(
			    {t + .12 + rng() * .25,
			     2.4 + rng() * 2.6,
			     p + rng.jitter(r) * .5,
			     {(rng() - .5) * r * 1.2, (rng() - .5) * r * 1.2, 8 + rng() * r * .5},
			     -10,
			     1.4,
			     r * .25,
			     r * .9,
			     dim ? V{.3, .2, .4} : V{.24, .22, .21},
			     .75,
			     Shape::Smoke});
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
		scene.marks.push_back({t, p, r * 1.3, 1});
		for (size_t i = 0; i < grid.parts.size(); i++)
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
				scene.events.push_back(
				    {start, finish, from, hit.point, &cue, who, scene.lights.size()});
				scene.lights.push_back(
				    {start, .09, from, cue.color, cue.kind == Kind::bullet ? 1.4 : 2.});
				impact(cue, hit, finish);
			}
			time += cue.count * cue.gap + (cue.radius > 40 ? 2.2 : 1.1);
		}
		scene.duration = time + 4;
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
	FxStage{map, Grid(map), Random{seed}, *scene, {}}.run(level);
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
	auto sprite = [&](V at, double size, V color, double alpha, Shape shape, double seed)
	{
		bool add = shape != Shape::Smoke;
		auto &buffer = add ? additive : out.sprites;
		append(buffer, at);
		buffer.push_back(size);
		append(buffer, color);
		buffer.insert(buffer.end(),
		              {float(alpha), float(shape), float(fmod(seed, 97.)), float(add)});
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
		if (!visible(at))
			continue;
		double fade = p.shape == Shape::Smoke ? std::min(1., age * 4) * (1 - k) * (1 - k) : 1 - k;
		if (p.shape == Shape::Spark)
		{
			V velocity = p.velocity * exp(-p.drag * age);
			velocity.z -= p.gravity * age;
			beam(at, at - velocity * .02, p.size, p.color, fade, 0);
		}
		else
		{
			V color = p.color;
			if (p.shape == Shape::Fire)
			{
				V hot{1, .95, .7};
				color = (hot + (color - hot) * std::min(1., k * 2.5)) * (1 - k * .6);
			}
			sprite(at, p.size + (p.endSize - p.size) * sqrt(k), color, p.alpha * fade, p.shape,
			       p.start * 13.7 + p.at.x);
		}
	}
	std::vector<Flash> lights;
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
		if (age < .07 && visible(s.from))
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
		auto tail = [head, dir](double length) { return head - glm::normalize(dir) * length; };
		switch (kind)
		{
			case Kind::bullet:
				beam(head, tail(26), 1.3, c, 1, 0);
				break;
			case Kind::laser:
				beam(s.from, s.to, 2.5, c, 1, 1);
				break;
			case Kind::toxin:
				for (int j = 0; j < 3; j++)
					sprite(tail(j * 7), 5 + j * 2, c, .8 - .2 * j, Shape::Glow, j);
				break;
			case Kind::disruptor:
				sprite(head, 14, c, 1, Shape::Orb, s.start);
				beam(s.from, head, 1.2, c, .7, 2);
				break;
			case Kind::grenade:
			case Kind::missile:
			case Kind::dimension:
			{
				bool lob = kind == Kind::grenade;
				if (lob)
					dir = {cos(t * 14), sin(t * 14), .3};
				dir.z *= rise;
				V x = glm::normalize(dir),
				  y = std::abs(x.z) > .95 ? V{0, 1, 0} : glm::normalize(V{-x.y, x.x, 0});
				box(out, head, {x, y, glm::cross(x, y)}, lob ? V{2.2} : V{5, 1.4, 1.4},
				    lob                       ? V{.55, .5, .3}
				    : kind == Kind::dimension ? V{.4, .25, .55}
				                              : V{.45, .48, .42},
				    0);
				if (!lob)
				{
					sprite(tail(6), 10, c, 1, Shape::Glow, 1);
					lights.push_back({0, 0, head, c, 1.2});
				}
				break;
			}
			default:
				sprite(head, kind == Kind::devastator ? 20 : 13, c, 1, Shape::Orb, s.start);
				break;
		}
	}
	out.shake = {shake * 6 * sin(t * 90 * 1.7), shake * 5 * cos(t * 90 * 2.3)};
	for (auto &s : scene.events)
		if (s.cue->kind == Kind::missile || s.cue->kind == Kind::dimension)
		{
			for (int j = 0; j < 24; j++)
			{
				double age = t - (s.start + (s.end - s.start) * j / 24);
				if (age < 0 || age > 2.2)
					continue;
				V at = s.from + (s.to - s.from) * (j / 24.);
				at.z += age * 7;
				if (visible(at))
					sprite(at, 5 + age * 9, {.55, .53, .5}, .45 * (1 - age / 2.2), Shape::Smoke,
					       j + s.start);
			}
		}
	out.sprites.insert(out.sprites.end(), additive.begin(), additive.end());
	for (auto &b : scene.fragments)
	{
		double age = t - b.start;
		if (age < 0)
			continue;
		double a = std::min(age, b.land);
		V at = b.at + b.velocity * a;
		at.z = age > b.land ? b.rest + b.size.z * .5 : std::max(b.rest, at.z - 210 * a * a);
		if (visible(at))
			box(out, at, rotation(b.spin * a), b.size, b.color, std::max(0., 1 - age * 1.2) * .5);
	}
	out.debrisCount = out.boxes.size() / 16;
	out.suits.resize(scene.suitCount);
	for (size_t i = 0; i < scene.actors.size(); i++)
		if (auto eye = scene.actors[i].eye(t); visible(eye))
			actorBoxes(out, scene.actors[i], eye, i, t, recoil[i]);
	for (auto l : scene.lights)
	{
		double age = t - l.start;
		if (age < 0 || age > l.life || !visible(l.at))
			continue;
		double k = age / l.life;
		l.power *= k < .1 ? k * 10 : (1 - k) * (1 - k) * 1.1;
		lights.push_back(l);
	}
	std::stable_sort(lights.begin(), lights.end(),
	                 [](auto &a, auto &b) { return a.power > b.power; });
	for (auto &l : lights)
	{
		if (out.lights.size() >= 8 * 4)
			break;
		append(out.lights, l.at);
		out.lights.push_back(l.power);
		append(out.tints, l.color);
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
