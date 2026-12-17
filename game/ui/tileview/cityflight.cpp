#include "game/ui/tileview/cityflight.h"
#include <algorithm>
#include <glm/geometric.hpp>
#include <unordered_map>

namespace OpenApoc
{
namespace
{
using namespace City3D;
int sign(double v) { return (v > 0) - (v < 0); }
int level(Point p) { return 1 + int(floor(p.z / 16)); }
int tile(Point p) { return (int(p.x) >> 5) + 100 * (int(p.y) >> 5) + 10000 * level(p); }
Point neighbor(Point p, int x, int y, int z)
{
	return {((int(p.x) >> 5) + x) * 32 + 16, ((int(p.y) >> 5) + y) * 32 + 16,
	        16 * (level(p) + z) - 8};
}
double heading(Point a, Point b) { return atan2(a.y - b.y, a.x - b.x); }
double delta(double a) { return atan2(sin(a), cos(a)); }
// Match Math.hypot's scaling and compensated sum. Rounding here affects the
// order of equally good waypoints and can change the whole formation.
double length3(Point v)
{
	double m = std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)});
	if (!m)
		return 0;
	double sum = 0, error = 0;
	for (double n : {v.x, v.y, v.z})
	{
		n /= m;
		double term = n * n - error, next = sum + term;
		error = (next - sum) - term;
		sum = next;
	}
	return sqrt(sum) * m;
}
} // namespace
using City3D::pi;

CityFlight::CityFlight(const std::vector<uint8_t> &height, Vec2<int> downtown, uint32_t seed)
    : roofs(800 * 800), downtown(downtown), seed(seed)
{
	for (int y = 0; y < 3200; y++)
		for (int x = 0; x < 3200; x++)
		{
			auto &roof = roofs[(y / 4) * 800 + x / 4];
			roof = std::max(roof, height[y * 3200 + x]);
		}
	auto spawn = [&](int i, int x, int y, int speed, int range, int radius)
	{
		auto &v = actors[i];
		v.position = {32 * (downtown.x + x) + 16, 32 * (downtown.y + y) + 16, 88};
		v.speed = speed;
		v.range = range;
		v.radius = radius;
		v.turn = speed * pi / (36 * 32 * 1.5);
		v.angle = i == 3 ? -pi / 2 : pi / 2;
		while (v.position.z < 184 && !clear(v.position, radius))
			v.position.z += 16;
	};
	spawn(0, 0, 5, 14, 350, 5);
	spawn(1, 1, 3, 13, 600, 17);
	spawn(2, -1, 2, 14, 700, 17);
	spawn(3, 0, -5, 12, 300, 21);
}

double CityFlight::random()
{
	seed = 1664525u * seed + 1013904223u;
	return seed / 4294967296.;
}

bool CityFlight::clear(Point p, double r) const
{
	if (p.x - r < 0 || p.y - r < 0 || p.x + r >= 3200 || p.y + r >= 3200 || p.z >= 192 || p.z < 0)
		return false;
	for (int y = int(p.y - r) / 4; y <= int(p.y + r) / 4; y++)
		for (int x = int(p.x - r) / 4; x <= int(p.x + r) / 4; x++)
			if (roofs[y * 800 + x] > p.z - std::min(r, 8.))
				return false;
	return true;
}
bool CityFlight::corridor(Point a, Point b, double r) const
{
	int steps = ceil(length3(b - a) / 3);
	for (int i = 1; i <= steps; i++)
		if (!clear(a + (b - a) * (double(i) / steps), r))
			return false;
	return true;
}
bool CityFlight::visible(const Actor &v) const
{
	auto &target = actors[v.target];
	if (!corridor(v.position, target.position, 0))
		return false;
	Point d = target.position - v.position;
	for (auto &a : actors)
	{
		if (&a == &v || &a == &target)
			continue;
		auto offset = a.position - v.position;
		double t = glm::dot(offset, d) / glm::dot(d, d);
		offset -= d * t;
		if (t > 0 && t < 1 && std::abs(offset.z) < 8 && hypot(offset.x, offset.y) < a.radius)
			return false;
	}
	return true;
}
bool CityFlight::available(const Actor &v, Point p) const
{
	for (auto &other : actors)
	{
		if (&other == &v)
			continue;
		auto q = other.goal ? other.goal->end : other.position;
		if (tile(p) == tile(other.position) || tile(p) == tile(q))
			return false;
		double gap = v.radius + other.radius;
		// Reserve the swept segment, not only its endpoint.
		for (int i = 0; i <= 4; i++)
			for (int j = 0; j <= 4; j++)
			{
				auto d = v.position + (p - v.position) * (i * .25) - other.position -
				         (q - other.position) * (j * .25);
				if (d.x * d.x + d.y * d.y < gap * gap && std::abs(d.z) < 16)
					return false;
			}
	}
	return corridor(v.position, p, v.radius);
}

std::optional<CityFlight::Point> CityFlight::route(const Actor &v, Point target) const
{
	auto remaining = [&](Point p)
	{
		return length3({(int(p.x) >> 5) - (int(target.x) >> 5),
		                (int(p.y) >> 5) - (int(target.y) >> 5), level(p) - v.altitude});
	};
	struct Node
	{
		Point point;
		double cost, score;
		std::optional<Point> first;
	};
	std::vector<Node> open{{v.position, 0, 0, {}}};
	std::unordered_map<int, double> costs{{tile(v.position), 0}};
	double closest = INFINITY;
	std::optional<Point> step;
	// The viewer retains just the first hop of a bounded A* search. Preserve
	// its swap-removal tie order when several paths have identical costs.
	for (int n = 0; n < 80 && !open.empty(); n++)
	{
		auto it = std::min_element(open.begin(), open.end(),
		                           [](auto &a, auto &b) { return a.score < b.score; });
		auto node = *it;
		*it = open.back();
		open.pop_back();
		auto p = node.point;
		if (node.cost > costs.at(tile(p)))
			continue;
		double left = remaining(p);
		if (node.first && left < closest)
		{
			closest = left;
			step = node.first;
		}
		if (node.first && (left == 0 || (v.target >= 0 && left <= 1 && level(p) == v.altitude)))
			break;
		for (int k = -1; k <= 1; k++)
			for (int j = -1; j <= 1; j++)
				for (int i = -1; i <= 1; i++)
				{
					if (!i && !j && !k)
						continue;
					auto q = neighbor(p, i, j, k);
					int id = tile(q), h = level(q);
					double bias = h == v.altitude || sign(v.altitude - h) == k ? .5 : 0;
					double g = node.cost + sqrt(i * i + j * j + k * k) - bias;
					auto prev = costs.find(id);
					if ((prev != costs.end() && prev->second <= g) || !clear(q, v.radius))
						continue;
					if (node.first ? !corridor(p, q, v.radius) : !available(v, q))
						continue;
					costs[id] = g;
					open.push_back({q, g, g + remaining(q), node.first.value_or(q)});
				}
	}
	return step;
}

std::optional<CityFlight::Point> CityFlight::decide(Actor &v)
{
	auto p = v.position;
	if (v.target < 0)
	{
		v.action = "Patrol";
		if (!v.waypoint || tile(*v.waypoint) == tile(p))
			v.waypoint = Point{32 * (downtown.x + random() * 24 - 12),
			                   32 * (downtown.y + random() * 24 - 12), 16 * v.altitude - 8};
		return route(v, *v.waypoint);
	}
	if (ticks >= v.nextAction)
	{
		v.nextAction = ticks + 36;
		constexpr double chance[] = {.1, .5, .8, 1};
		if (random() < chance[v.mode])
			for (auto &pulse : pulses)
			{
				if (&actors[pulse.target] != &v || length3(p - pulse.to) >= v.radius)
					continue;
				std::vector<Point> choices;
				for (int i = -1; i <= 1; i++)
					for (int j = -1; j <= 1; j++)
					{
						// Keep exact diagonal directions on the inclusive 135-degree boundary.
						double a =
						    std::abs(std::remainder(atan2(j, i) - heading(pulse.from, p), 2 * pi));
						if ((i || j) && (a < pi / 2 || a > pi * .75))
							continue;
						for (int k = -1; k <= 1; k++)
						{
							auto q = neighbor(p, i, j, k);
							if ((i || j || k) && available(v, q))
								choices.push_back(q);
						}
					}
				size_t index = random() * choices.size();
				if (!choices.empty())
				{
					v.action = "Dodging";
					return choices[index];
				}
				break;
			}
	}
	auto target = actors[v.target].position;
	constexpr double divisor[] = {4, 3, 2, 1.5};
	double preferred = v.range / divisor[v.mode];
	if (length3(p - target) < preferred && visible(v))
	{
		v.action = "Sidestep";
		double best = INFINITY;
		std::optional<Point> step;
		for (int i = 0; i < 6; i++)
		{
			Point q{p.x + 64 * random() - 32, p.y + 64 * random() - 32,
			        p.z + 16 * sign(v.altitude - level(p))};
			double error = std::abs(length3(q - target) - preferred);
			if (error < best && tile(q) != tile(p) && available(v, q))
			{
				best = error;
				step = q;
			}
		}
		return step;
	}
	v.action = "Pursuit";
	return route(v, target);
}

void CityFlight::move(Actor &v)
{
	auto &p = v.position;
	if (!v.goal)
	{
		if (ticks < v.retry)
			return;
		auto step = decide(v);
		if (!step)
		{
			v.retry = ticks + 36;
			return;
		}
		double d = length3(p - *step),
		       yaw = step->x == p.x && step->y == p.y ? v.angle : heading(p, *step);
		double a = delta(yaw - v.angle), omega = std::clamp(a, -v.turn, v.turn);
		int turns = omega ? int(floor(a / omega)) : 0;
		double speed = v.speed / 36;
		if (std::max(floor(d / speed) - 5, 2.) < turns)
			speed *= std::abs(omega) * 38.893;
		v.goal = Leg{*step, yaw, omega, speed, turns, int(floor(d / speed))};
	}
	auto &g = *v.goal;
	v.bank += ((g.turns ? -sign(g.omega) * .35 : 0) - v.bank) * .1;
	v.pitch += ((!g.turns && g.move ? sign(g.end.z - p.z) * .24 : 0) - v.pitch) * .1;
	if (g.turns)
	{
		if (--g.turns)
			v.angle += g.omega;
		else
		{
			v.angle = g.yaw;
			v.nextAction = ticks;
		}
	}
	if (g.move > 1)
	{
		p += (g.end - p) * (g.speed / length3(g.end - p));
		g.move--;
	}
	else
	{
		p = g.end;
		g.move = 0;
	}
	if (!g.turns && !g.move)
	{
		v.goal.reset();
		v.bank = v.pitch = 0;
	}
}

void CityFlight::advance(double seconds, int forward, int turn, int up)
{
	remainder += seconds * 144;
	int count = floor(remainder + 1e-9);
	remainder -= count;
	auto &pilot = actors[rider];
	for (int i = 0; i < count; i++)
	{
		if (!following)
		{
			pilot.goal.reset();
			pilot.bank = pilot.pitch = 0;
			pilot.action = "Manual";
			angle += turn * pilot.turn;
			pilot.angle += std::clamp(delta(angle - pilot.angle), -pilot.turn, pilot.turn);
			double d = pilot.speed / 36 / std::max(1., hypot(forward, up));
			auto q = pilot.position + Point{-cos(pilot.angle) * forward * d,
			                                -sin(pilot.angle) * forward * d, up * d};
			if (available(pilot, q))
				pilot.position = q;
		}
		if (paused)
			continue;
		ticks++;
		while (!pulses.empty() && pulses.front().end <= ticks)
			pulses.erase(pulses.begin());
		for (int j = 0; j < 4; j++)
		{
			auto &v = actors[j];
			if (v.target < 0)
			{
				double best = v.range;
				for (int k = 0; k < 4; k++)
					if ((j == 3) != (k == 3))
					{
						double distance = length3(v.position - actors[k].position);
						if (distance < best)
						{
							best = distance;
							v.target = k;
						}
					}
			}
			if (following || j != rider)
				move(v);
			if (ticks >= v.nextPulse && v.target >= 0 && v.mode != 3)
			{
				v.nextPulse = ticks + 144;
				auto to = actors[v.target].position;
				if (length3(v.position - to) < v.range && visible(v))
					pulses.push_back({v.position, to, v.target, j, ticks + 72});
			}
		}
	}
	if (following)
	{
		angle = pilot.angle;
		tilt = .105;
		if (pilot.target >= 0)
		{
			auto target = actors[pilot.target].position, d = pilot.position - target;
			angle = heading(pilot.position, target);
			tilt = std::clamp(.105 + atan2(d.z * sqrt(2. / 3), hypot(d.x, d.y)), -1.2, 1.4);
		}
	}
}

FlightView CityFlight::view(Vec2<int> window) const
{
	FlightView frame;
	frame.window = window;
	frame.ticks = ticks;
	frame.rider = rider;
	frame.pulses = pulses;
	std::copy(actors.begin(), actors.end(), frame.actors.begin());
	double focal = std::min(.82 * window.x,
	                        std::max(std::min(.58 * window.x, 1.04 * window.y), .86 * window.y));
	frame.camera = {angle * 180 / pi, tilt * 180 / pi, actors[rider].position, focal};
	return frame;
}

void FlightView::hangar(int index, double yaw, double pitch, double radius, double zoom, double top,
                        double bottom, double density)
{
	model = index;
	moving = compact = false;
	offset = floor((window.y - top - bottom) * density / 2 + .5);
	double a = yaw * (pi / 180), t = pitch * (pi / 180), d = 3 * radius;
	double extent =
	    std::min(window.x * .92, (bottom - top) * (model == 3 ? .96 : .91 + .34 * cos(t) * cos(t)));
	camera = {yaw,
	          pitch,
	          {d * cos(a) * cos(t), d * sin(a) * cos(t), d * sin(t) * sqrt(1.5)},
	          d * extent * zoom / radius};
}
} // namespace OpenApoc
