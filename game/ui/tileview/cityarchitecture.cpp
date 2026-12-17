#include "game/ui/tileview/citymesh.h"
#include <algorithm>

namespace OpenApoc::City3D
{
UV paint(int t, double x, double y, double z)
{
	return tileUV(t, 32 + x - y, 32 + (x + y) * .5 - z);
}
// Flatten the projection onto the two intact elevations, behind the piers.
Paint elevation(int t, int k)
{
	return [=](double x, double y, double z)
	{
		double u = clamp(turn(x, y, -k).x, -15.5, 15.5), h = clamp(z, 1., 15.5);
		return k % 2 ? paint(t, 16, u, h) : paint(t, -u, 16, h);
	};
}
namespace
{
Sides walls(int t) { return {elevation(t, 0), elevation(t, 1), elevation(t, 2), elevation(t, 3)}; }

void fortress(Model &m, int t)
{
	auto sides = walls(t);
	if (t == 203 || t == 208)
	{
		bool gate = t == 208;
		int beam = gate ? 11 : 12, base = gate ? 10 : 9;
		m.frustum(0, 0, base, 0, 0, 0, base, beam, gate ? 244 : 147);
		for (int k = 0; k < 4; k++)
		{
			auto pier = [&](double u, double w)
			{
				auto p = turn(u, -16 + w, k);
				m.frustum(p.x, p.y, w, 0, p.x, p.y, w, beam, sides);
			};
			pier(12.5, 3.5);
			if (!gate)
				pier(0, 3);
			auto p = [&](double u, double r, double z) { return rotate(u, -r, z, k); };
			if (gate)
				m.quad(p(-9, 10, 3), p(9, 10, 3), p(9, 16, 3), p(-9, 16, 3), 86);
			m.quad(p(-16, 16, beam), p(16, 16, beam), p(16, 16, 16), p(-16, 16, 16), sides[k]);
			m.quad(p(-16, 16, beam), p(16, 16, beam), p(9, 9, beam), p(-9, 9, beam), 87);
		}
	}
	else if (t == 204)
	{
		for (int z : {0, 8})
		{
			m.frustum(0, 0, 16, z, 0, 0, 16, z + 1, 87);
			m.frustum(0, 0, 16, z + 1, 0, 0, 16, z + 3, sides);
			m.frustum(0, 0, 16, z + 3, 0, 0, 15, z + 4, {147, 146, 85, 147}, 86);
			m.frustum(0, 0, 14, z + 4, 0, 0, 14, z + 8, 111);
			for (int k = 0; k < 4; k++)
			{
				auto p = [&](int u, int r, int h) { return rotate(u, -r, z + h, k); };
				if (!z)
					m.quad(p(-16, 16, 8), p(16, 16, 8), p(14, 14, 8), p(-14, 14, 8), 87);
				for (int i = -12; i <= 12; i += 4)
				{
					int a = i == -12 ? -15 : i - 1, b = i == 12 ? 15 : i + 1;
					m.quad(p(a, 15, 4), p(b, 15, 4), p(b, 15, 8), p(a, 15, 8), k % 2 ? 147 : 27);
					for (int u : {a, b})
						if (abs(u) < 15)
							m.quad(p(u, 14, 4), p(u, 15, 4), p(u, 15, 8), p(u, 14, 8), 87);
				}
			}
		}
	}
	else
		for (int z : {0, 8})
		{
			m.frustum(0, 0, 16, z, 0, 0, 15.35, z + .8, sides);
			m.frustum(0, 0, 15.35, z + .8, 0, 0, 15.35, z + 7.4, sides);
			m.frustum(0, 0, 15.35, z + 7.4, 0, 0, 16, z + 8, sides);
		}
	m.quad({-16, -16, 16}, {16, -16, 16}, {16, 16, 16}, {-16, 16, 16}, 86);
}

void serviceRoof(Model &m, int t)
{
	Paint front = [=](double x, double y, double z) { return paint(t, x, y, z); };
	Paint back = [=](double x, double y, double z) { return paint(t, -x, -y, z); };
	m.frustum(0, 0, 16, 0, 0, 0, 16, 3, 85, front);
	if (t == 205)
	{
		m.frustum(0, 0, 9, 3, 0, 0, 9, 13, {147, 87, 27, 146});
		m.frustum(0, 0, 9, 13, 0, 0, 12, 15, 26, front);
		for (double y : {-9.1, 9.1})
			m.quad({-4, y, 6}, {4, y, 6}, {4, y, 10}, {-4, y, 10}, 107);
	}
	else if (t == 207)
	{
		m.frustum(0, 0, 9, 3, 0, 0, 9, 9, {147, 87, 27, 146});
		for (int s : {-1, 1})
		{
			m.quad({0, -12, 16}, {0, 12, 16}, {s * 12, 12, 8}, {s * 12, -12, 8},
			       s > 0 ? front : back);
			for (int y : {-9, 9})
				m.quad({0, y, 9}, {s * 9, y, 9}, {s * 9, y, 10}, {0, y, 16}, 146);
		}
	}
	else
	{
		auto p = [&](int s, int j)
		{ return rotate(s, 6 * cos(j * pi / 10), 3 + 5 * sin(j * pi / 10), 202 - t); };
		for (int j = 0; j < 10; j++)
		{
			m.quad(p(-10, j), p(10, j), p(10, j + 1), p(-10, j + 1),
			       (j < 5) == (t == 202) ? front : back);
			for (int s : {-10, 10})
			{
				auto center = rotate(s, 0, 3, 202 - t);
				m.quad(center, p(s, j), p(s, j + 1), center, 86);
			}
		}
	}
}

void storey(Model &m, int t)
{
	bool roof = t == 141 || t == 151 || t == 153 || t == 158 || t == 164 || t == 167 ||
	            (t >= 890 && t <= 892) || t == 898 || (t >= 901 && t <= 903) || t == 907;
	using Span = std::array<int, 3>;
	auto [low, high, width] = t == 140   ? Span{0, 16, 6}
	                          : t == 158 ? Span{4, 14, 15}
	                          : t == 901 ? Span{4, 14, 13}
	                          : t == 141 ? Span{0, 15, 2}
	                          : t == 907 ? Span{0, 10, 15}
	                          : t == 908 ? Span{6, 16, 15}
	                                     : Span{2, 14, 14};
	for (int k = 0; k < 4; k++)
	{
		auto p = [&](double u, double r, double h) { return rotate(u, -r, h, k); };
		auto side = elevation(t, k);
		auto face = [&](int a, int b, int z, int Z, double r)
		{ m.quad(p(a, r, z), p(b, r, z), p(b, r, Z), p(a, r, Z), side); };
		if (low)
			face(-16, 16, 0, low, 16);
		if (high < 16)
			face(-16, 16, high, 16, 16);
		face(-width, width, low, high, 14.8);
		for (int s : {-1, 1})
		{
			int u = s * width;
			face(u, 16 * s, low, high, 16);
			m.quad(p(u, 16, low), p(u, 14.8, low), p(u, 14.8, high), p(u, 16, high),
			       t >= 898 ? 159 : 75);
		}
		for (int z : {low, high})
			if (z > 0 && z < 16)
				m.quad(p(-width, 16, z), p(width, 16, z), p(width, 14.8, z), p(-width, 14.8, z),
				       z == high ? 87 : side);
	}
	if (roof)
		m.quad({-16, -16, 16}, {16, -16, 16}, {16, 16, 16}, {-16, 16, 16},
		       [=](double x, double y, double z) { return paint(t, x, y, z); });
}

void officeBase(Model &m, int t)
{
	int top = t == 162 ? 9 : 16;
	m.frustum(0, 0, 11, 0, 0, 0, 11, top, {229, 229, 225, 225}, 75);
	for (int k = 0; k < 4; k++)
	{
		auto p = turn(12, 12, k);
		m.frustum(p.x, p.y, 4, 0, p.x, p.y, 4, top, {74, 75, 178, 179}, 72);
	}
	if (t == 162)
		m.frustum(0, 0, 16, 9, 0, 0, 16, 16, walls(t), 71);
}

void cornerOffice(Model &m, int t)
{
	bool rounded = t == 161;
	int half = rounded ? 8 : 10, steps = rounded ? 6 : 1;
	constexpr int colors[] = {107, 109, 122};
	for (int k = 0; k < 4; k++)
	{
		auto p = [&](UV v, int z) { return rotate(v.x, v.y, z, k); };
		UV a{-half, -16};
		for (int j = 0; j <= steps; j++)
		{
			double angle = j * pi / (2 * steps);
			UV b{half + (16 - half) * sin(angle), -half - (16 - half) * cos(angle)};
			m.quad(p(a, 0), p(b, 0), p(b, 16), p(a, 16),
			       j == 0    ? elevation(t, k)
			       : rounded ? colors[(j - 1) % 3]
			                 : 73);
			m.quad({0, 0, 16}, p(a, 16), p(b, 16), {0, 0, 16}, rounded ? 106 : 71);
			a = b;
		}
	}
}

void trestle(Model &m, int t)
{
	for (int x : {-9, 9})
		for (int y : {-9, 9})
		{
			if (t == 904)
				m.frustum(x, y, 4, 0, x, y, 5, 15, {123, 123, 176, 119});
			else
			{
				Sides foot{159, 123, 93, 94};
				for (int d : {-1, 1})
				{
					m.frustum(x + d * 4, y, 2.6, 0, x + d, y, 2, 15, foot);
					m.frustum(x, y + d * 4, 2.6, 0, x, y + d, 2, 15, foot);
				}
				m.frustum(x, y, 3.5, 14, x, y, 4, 16, foot, 119);
			}
		}
	if (t == 904)
		m.frustum(0, 0, 16, 15, 0, 0, 16, 16, 159, 95);
	else if (t == 906)
		m.frustum(0, 0, 3, 0, 0, 0, 3, 16, {147, 229, 225, 159}, 147);
}

} // namespace

// Sweep a roof profile in the YZ plane and close off both ends.
void extrusion(Model &m, double x, double X, const std::vector<UV> &profile,
               const std::vector<Paint> &skin, Paint end)
{
	double base = profile.front().y;
	for (size_t i = 1; i < profile.size(); i++)
	{
		double y = profile[i - 1].x, z = profile[i - 1].y, Y = profile[i].x, Z = profile[i].y;
		m.quad({x, y, z}, {X, y, z}, {X, Y, Z}, {x, Y, Z},
		       skin.size() == 1 ? skin[0] : skin[i - 1]);
		if (y != Y)
			for (double a : {x, X})
				m.quad({a, y, base}, {a, Y, base}, {a, Y, Z}, {a, y, z}, end);
	}
}

void capsule(Model &m, double l, double r, double radius, const std::vector<double> &profile,
             const std::vector<int> &colors, int top)
{
	std::vector<UV> ring;
	for (int s : {-1, 1})
		for (int i = 0; i <= 12; i++)
		{
			double a = pi * i / 12;
			ring.push_back({(s > 0 ? r : l) + s * radius * sin(a), -s * radius * cos(a)});
		}
	for (size_t i = 0; i < ring.size(); i++)
	{
		auto a = ring[i], b = ring[(i + 1) % ring.size()];
		double z = profile.back();
		for (size_t j = 1; j < profile.size(); j++)
			m.quad({a, profile[j - 1]}, {b, profile[j - 1]}, {b, profile[j]}, {a, profile[j]},
			       colors[j - 1]);
		m.quad({(l + r) / 2, 0, z}, {a, z}, {b, z}, {(l + r) / 2, 0, z}, top);
	}
}

namespace
{
void dish(Model &m, int t)
{
	m.frustum(0, 0, 16, 0, 0, 0, 16, 2, 147, 241);
	m.frustum(0, 0, 7, 2, 0, 0, 4, 7, {147, 27, 25, 146}, 26);
	auto p = [&](int i, double r)
	{
		double a = i * pi / 10, u = r * cos(a), h = r * r / 18;
		return rotate(u * .8 + h * .6, r * sin(a), 9 + h * .8 - u * .6, t == 497 ? 0 : 2);
	};
	for (int i = 0; i < 20; i++)
		for (int r : {0, 4})
			m.quad(p(i, r), p(i + 1, r), p(i + 1, r + 4), p(i, r + 4), i < 10 ? 19 : 26);
	m.frustum(0, 0, 1, 9, t == 497 ? 3 : -3, 0, .7, 14, 87, 19);
}

void apronWall(Model &m, int t)
{
	bool corner = t == 487 || t == 495, across = t == 488 || t == 496, east = t >= 492;
	auto path = [&](double s, double u, double z) -> Point
	{
		if (across)
			return {s, u, z};
		if (!corner)
			return {u - (t == 484 ? 16 : 0), s, z};
		double sign = t == 487 ? 1 : -1, a = (s + 16) * pi / 64;
		return {sign * (16 - (16 - u) * sin(a)), 16 - (16 - u) * cos(a), z};
	};
	auto panel = [&](double a, double b, double u, double z, double U, double Z, int c)
	{ m.quad(path(a, u, z), path(b, u, z), path(b, U, Z), path(a, U, Z), c); };
	auto arc = [&](double a, double b, double r, double h, const std::vector<int> &colors)
	{
		for (size_t j = 0; j < colors.size(); j++)
		{
			double u = j * pi / colors.size(), v = (j + 1) * pi / colors.size();
			panel(a, b, -r * cos(u), 21 + h * sin(u), -r * cos(v), 21 + h * sin(v), colors[j]);
		}
	};
	int steps = corner ? 12 : 1;
	for (int i = 0; i < steps; i++)
	{
		double a = i * 32. / steps - 16, b = (i + 1) * 32. / steps - 16;
		for (int s : {-7, 7})
			panel(a, b, s, 0, s, 21, across ? 23 : 87);
		arc(a, b, 8, 9, {11, 10, 9, 8, 7, 6, 7, 8, 9, 11});
	}
	if (east && !across && !corner)
		for (int a : {-16, 0})
		{
			panel(a, a + 2, 7.2, 0, 7.2, 21, 74);
			arc(a, a + 2, 8.4, 9.5, {74, 71, 68, 66, 67, 70, 72, 74});
		}
	if (t == 484 || t == 492)
	{
		constexpr int colors[] = {72, 71, 70, 69, 68, 67, 66, 66, 67, 68, 69, 70};
		for (int l : {7, 19})
		{
			int r = l == 7 ? 19 : 27, radius = l == 7 ? 16 : 12;
			auto p = [&](int x, int j) {
				return Point{east ? -x : x - 16, radius * cos(j * pi / 12),
				             radius * sin(j * pi / 12)};
			};
			for (int j = 0; j < 12; j++)
			{
				m.quad(p(l, j), p(r, j), p(r, j + 1), p(l, j + 1), colors[j]);
				m.quad(p(r, j), p(r, j + 1), p(r, 0), p(r, 0), l == 7 ? 74 : 87);
			}
		}
	}
}

void storefront(Model &m, int t)
{
	int h = t < 137 ? 8 : 16;
	m.frustum(0, 0, 13, 0, 0, 0, 13, h, {11, 11, 7, 7});
	if (t < 137)
	{
		m.frustum(0, 0, 14, 8, 0, 0, 16, 10, {122, 122, 119, 119});
		m.frustum(0, 0, 16, 10, 0, 0, 16, 16, {146, 75, 72, 146}, 86);
	}
	else
		m.frustum(0, 0, 14, 0, 0, 0, 14, 2, {27, 27, 24, 24}, 23);
	for (int k = 0; k < 4; k++)
	{
		auto a = turn(14, 14, k);
		m.frustum(a.x, a.y, 2, 0, a.x, a.y, 2, h, {27, 27, 25, 25});
		auto p = [&](double u, int z) { return rotate(u, -13.1, z, k); };
		for (int u : {-9, -3, 3, 9})
			m.quad(p(u - .6, 0), p(u + .6, 0), p(u + .6, h), p(u - .6, h), k == 2 ? 173 : 122);
	}
}

void sunBeds(Model &m, const Rows &rows)
{
	const auto &base = rows.front();
	int n = std::find(base.begin(), base.end(), 248) - std::find(base.begin(), base.end(), 246) + 1;
	int w = 16 * n, d = 16 * (int(base.size()) / n);
	bool posts = base.front() == 364;
	extrusion(m, -w, w,
	          {{-d, 0},
	           {-d, 16},
	           {d - (posts ? 70 : 55), 16},
	           {d - (posts ? 68 : 54), 15},
	           {d - (posts ? 56 : 53), 15},
	           {d - (posts ? 53 : 51), 8},
	           {d, 8},
	           {d, 0}},
	          {75, 140, 140, 140, 73, 140, 141}, 140);
	for (int x = 32 - w; x < w; x += 32)
		m.quad({x - 1, d - 53, 8.1}, {x + 1, d - 53, 8.1}, {x + 1, d - 7, 8.1}, {x - 1, d - 7, 8.1},
		       74);
	for (int y : {d - 52, d - 28, d - 7})
		m.quad({1 - w, y, 8.1}, {w - 1, y, 8.1}, {w - 1, y + 1, 8.1}, {1 - w, y + 1, 8.1}, 73);
	for (int x = 16 - w; x < w; x += 32)
		for (int y : {d - 40, d - 16})
		{
			auto p = [&](int i, int j)
			{
				double a = i * pi / 8, b = j * pi / 10, r = 9 * cos(b);
				return Point{x + r * cos(a), y + r * sin(a), 8 + 7 * sin(b)};
			};
			auto copper = [&](double u, double v, double z)
			{ return paint(247, (u - x) * .61 - 1, (v - y) * .61 + 2, 6 + (z - 8) * .82); };
			for (int i = 0; i < 16; i++)
				for (int j = 0; j < 5; j++)
					m.quad(p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1), copper);
		}
	for (int y = -d + (posts ? 24 : 8); y <= d - 56; y += 32)
	{
		std::vector<UV> roof{{y - 8, 15}, {y - 8, 21}, {y - 6, 25}, {y - 2, 28},
		                     {y + 2, 28}, {y + 6, 25}, {y + 8, 21}, {y + 8, 15}};
		extrusion(m, 10 - w, w - 10, roof, {228, 226, 225, 224, 225, 226, 68}, 68);
		for (auto &p : roof)
			p.y += .35;
		for (double x = 10 - w; x <= w - 11; x += 7.5)
			extrusion(m, x, x + 1, roof, {68}, 69);
	}
	if (posts)
		for (int x : {7 - w, w - 7})
			m.frustum(x, 18 - d, 5, 16, x, 18 - d, 3, 26, {74, 73, 68, 69}, 67);
}

void works(Model &m, int extra)
{
	capsule(m, -32, 8, 15, {80, 86, 91, 95, 98}, {27, 11, 10, 25}, 23);
	for (double z = 98; z < 98 + extra; z += 16)
		capsule(m, -32, 8, 15, {z, z + 12, z + 16}, {27, 25}, 23);
	extrusion(m, -47, 46, {{-14, 69}, {-14, 78}, {-8, 80}, {8, 80}, {14, 78}, {14, 69}},
	          {27, 25, 23, 25, 27}, 26);
	m.frustum(-32, 0, 14, 0, -32, 0, 12, 69, {147, 26, 27, 146}, 23);
	m.frustum(3, 0, 12, 0, 3, 0, 10, 30, {146, 26, 27, 146}, 23);
	m.frustum(0, 0, 6, 30, 0, 0, 6, 69, {27, 228, 225, 26});
	for (int y : {-8, 8})
	{
		m.frustum(10, y, 3, 24, 19, y, 3, 38, {75, 73, 68, 69});
		m.frustum(19, y, 3, 38, 39, y, 3, 69, {229, 228, 225, 226});
	}
	for (int z : {42, 52, 62})
		m.frustum(-32, 0, 13, z, -32, 0, 14, z + 4, {108, 106, 104, 107}, 105);
	const Point path[] = {{-43, 18, 0},     {-43, 26, 0},  {-41, 30, .75}, {-37, 32, pi / 2},
	                      {-1, 32, pi / 2}, {3, 30, 2.39}, {5, 26, pi},    {5, 18, pi}};
	auto pipe = [&](int i, int j)
	{
		Point a = path[i];
		double b = j * pi / 6;
		return Point{a.x - 3 * cos(a.z) * cos(b), -5 + 3 * sin(b),
		             80 + extra + a.y + 3 * sin(a.z) * cos(b)};
	};
	constexpr int colors[] = {55, 105, 106, 107, 108, 109, 110, 109, 108, 107, 106, 104};
	for (int i = 1; i < 8; i++)
		for (int j = 0; j < 12; j++)
			m.quad(pipe(i - 1, j), pipe(i, j), pipe(i, j + 1), pipe(i - 1, j + 1), colors[j]);
	for (int x : {-43, 5})
		m.frustum(x, -5, 4, 98 + extra, x, -5, 4, 100 + extra, 146, 27);
}

void redBays(Model &m)
{
	extrusion(m, -48, 1, {{-32, 0}, {-32, 32}, {32, 32}, {32, 0}}, {26}, 27);
	for (int y : {-16, 16})
		m.quad({1.1, y - 12, 4}, {1.1, y + 12, 4}, {1.1, y + 12, 30}, {1.1, y - 12, 30}, 147);
	for (int y : {-32, 0, 32})
	{
		extrusion(m, 0, 40, {{y - 2, 0}, {y - 2, 32}, {y + 2, 32}, {y + 2, 0}}, {25, 24, 23}, 26);
		extrusion(m, -14, 48, {{y - 6, 32}, {y - 6, 39}, {y + 6, 39}, {y + 6, 32}}, {183, 36, 181},
		          183);
		for (int d : {-4, 0, 4})
			m.quad({48.1, y + d - 1, 32}, {48.1, y + d + 1, 32}, {48.1, y + d + 1, 38},
			       {48.1, y + d - 1, 38}, 244);
	}
	extrusion(m, -17, -3, {{-38, 32}, {-38, 40}, {38, 40}, {38, 32}}, {183, 35, 181}, 183);
	extrusion(m, -48, -17, {{-32, 32}, {-32, 40}, {32, 40}, {32, 32}}, {182, 36, 181}, 183);
	extrusion(m, -39, -29, {{-19, 40}, {-13, 44}, {-6, 46}, {6, 46}, {13, 44}, {19, 40}}, {16}, 86);
}

void terraces(Model &m)
{
	std::vector<UV> profile{{-46, 0}}, ribs{{-48, 0}};
	std::vector<Paint> paints;
	for (int i = 0; i < 4; i++)
	{
		int y = -46 + 10 * i, z = 34 + 16 * i;
		profile.insert(profile.end(), {{y, z},
		                               {y, z + 6},
		                               {y + 1, z + 9},
		                               {y + 3, z + 11},
		                               {y + 5, z + 12},
		                               {y + 10, z + 12}});
		paints.insert(paints.end(), {i ? 79 : 81, 9, 8, 7, 6, 64});
		ribs.insert(ribs.end(), {{y - 2, z + 14}, {y + 8, z + 14}});
	}
	for (auto p : {&profile, &ribs})
		for (int i = int(p->size()) - 1; i >= 0; i--)
			p->push_back({-(*p)[i].x, (*p)[i].y});
	paints.push_back(64);
	for (int i = int(paints.size()) - 2; i >= 0; i--)
		paints.push_back(paints[i]);
	extrusion(m, -47, 31, profile, paints, 85);
	for (int x = -48; x <= 28; x += 19)
		extrusion(m, x, x + 4, ribs, {64}, 83);
}

void arboretum(Model &m, Sheet view)
{
	auto end = [=](double x) {
		return [=](double, double y, double z)
		{ return view(112 + x - y, 120 + (x + y) * .5 - z); };
	};
	for (int y : {-36, -12, 12, 36})
	{
		extrusion(m, -48, 48,
		          {{y - 12, 0},
		           {y - 12, 20},
		           {y - 8, 23},
		           {y, 24},
		           {y + 8, 23},
		           {y + 12, 20},
		           {y + 12, 0}},
		          {108, 106, 106, 106, 106, 108}, end(48));
		m.quad({-48, y - 12, 20}, {-48, y - 11, 21}, {48, y - 11, 21}, {48, y - 12, 20}, 97);
	}
	extrusion(m, -10, 10, {{-64, 0}, {-32, 35}, {-12, 36}, {12, 36}, {32, 35}, {64, 0}}, {151},
	          156);
	extrusion(
	    m, -11, 11,
	    {{-12, 35}, {-12, 54}, {-10, 59}, {-6, 62}, {0, 63}, {6, 62}, {10, 59}, {12, 54}, {12, 35}},
	    {156, 151, 151, 149, 150, 151, 151, 155}, end(11));
}
} // namespace

// Duplicate each texel and extend the edges so the 2:1 bake preserves lettering.
Sheet Builder::detail(int w, int h, const std::function<int(int, int)> &sample)
{
	auto view = sheet(2 * w + 4, 2 * h + 4, 8);
	for (int y = 0; y < h + 2; y++)
		for (int x = 0; x < w + 2; x++)
		{
			int c = sample(clamp(x - 1, 0, w - 1), clamp(y - 1, 0, h - 1));
			for (int i = 0; i < 2; i++)
				for (int j = 0; j < 2; j++)
					pixel(view.x + 2 * x + i, view.y + 2 * y + j) = c;
		}
	return view;
}

void Builder::starport(Model &m, const Rows &rows)
{
	// Read the sign separately: its sprite overlaps the front lintel.
	auto front = [&](int u, int h, bool sign)
	{
		int c = 0;
		for (int k = sign ? 6 : 0; k <= (sign ? 6 : 5); k++)
			for (int y = sign ? 0 : 1; y <= 1; y++)
				for (int x = 1; x <= 6; x++)
				{
					int a = 128 + u - 32 * (1 + x - y),
					    b = 112 + int(floor(u * .5)) - h + 16 * (k - x - y);
					if (int color = sprite(rows[k][8 * y + x], a, b))
						c = color;
				}
		return c;
	};
	auto crown = detail(160, 42,
	                    [&](int x, int y)
	                    {
		                    int c = front(x - 77, 98 - y, false);
		                    return y < 6 && (c < 66 || c > 75) ? front(-39, 83 - y, false) : c;
	                    });
	auto doors = detail(160, 50, [&](int x, int y) { return front(x - 77, 56 - y, false); });
	auto letters = detail(42, 14, [&](int x, int y)
	                      { return front(-12 + 38 * (x / 14) + x % 14, 149 - y, true); });
	auto panel = [&](Sheet wall, int l, int r, double y, int z, int Z, int v, int V)
	{
		m.quad({l, y, z}, {r, y, z}, {r, y, Z}, {l, y, Z}, [&](double x, double, double h)
		       { return wall(2 + 2 * (x + 80), 2 + 2 * (h == z ? v : V)); });
	};
	extrusion(m, -94, 94, {{-31, 0}, {-31, 64}, {31, 64}, {31, 0}}, {27, 25, 147}, 27);
	panel(doors, -13, 13, 31.2, 0, 20, 50, 29);
	m.frustum(0, 20, 13, 20, 0, 20, 13, 84, 27, 23);
	panel(doors, -13, 13, 33.1, 20, 48, 29, 0);
	panel(crown, -13, 13, 33.1, 48, 84, 42, 1);
	for (int s : {-1, 1})
	{
		for (int x : {13, 52})
		{
			int a = s * x, b = s * (x == 13 ? 52 : 76);
			panel(doors, a, b, 32.1, 0, 48, 50, 0);
			panel(crown, a, b, 32.1, 48, 79, 42, 9);
		}
		m.frustum(s * 85, 23, 9.2, 0, s * 85, 23, 9.2, 63, 27, 26);
		for (int z : {5, 9, 13, 33, 37, 41, 53, 57, 61})
			m.frustum(s * 90, 28, 5, z, s * 90, 28, 5, z + 1, 23);
		int x = s * 112, top = rows[6][s < 0 ? 0 : 7] == 507 ? 112 : 80;
		m.frustum(x, -16, 13, 0, x, -16, 13, 64, {147, 27, 26, 147});
		m.frustum(x, -16, 13, 64, x, -16, 13, top, {147, 27, 26, 147}, 24);
		for (int k = 0; k < 4; k++)
		{
			auto p = [&](int u, int z) { return rotate(u, -13.2, z, k) + Point{x, -16, 0}; };
			m.quad(p(-5, top - 26), p(5, top - 26), p(11, top - 2), p(-11, top - 2),
			       k % 2 ? 11 : 8);
		}
		m.frustum(x, -16, 15, top - 2, x, -16, 16, top, 147, 25);
		for (int y : {-16, 16})
			m.quad({s * 94, y, 66}, {s * 94, y, 91}, {s * 120, y, 71}, {s * 120, y, 66}, 26);
	}
	extrusion(m, -96, 96, {{-32, 63}, {-32, 79}, {-28, 81}, {28, 81}, {32, 79}, {32, 63}},
	          {27, 24, 23, 24, 27}, 26);
	for (int s : {-1, 1})
		m.frustum(65 * s, 0, 14, 81, 75 * s, 0, 3, 95, 25, 23);
	capsule(m, -42, 42, 15, {81, 91, 94}, {27, 24}, 23);
	capsule(m, -51, 51, 19, {94, 97}, {27}, 23);
	for (int i = 0; i < 3; i++)
	{
		int x = (i - 1) * 38;
		auto p = [&](int u, double y, int z) { return Point{x + u, y, 97 + z}; };
		for (int y : {-2, 2})
			m.quad(p(-10, y, 0), p(2, y, 0), p(10, y, 22), p(-10, y, 22), 71);
		m.quad(p(-10, 2.1, 4), p(4, 2.1, 4), p(4, 2.1, 18), p(-10, 2.1, 18),
		       [&](double a, double, double h)
		       { return letters(2 + 2 * (14 * i + a - x + 10), 2 + 2 * (115 - h)); });
		m.quad(p(-10, -2, 22), p(10, -2, 22), p(10, 2, 22), p(-10, 2, 22), 68);
		for (int u : {-10, 10})
			m.quad(p(u < 0 ? u : 2, -2, 0), p(u < 0 ? u : 2, 2, 0), p(u, 2, 22), p(u, -2, 22), 74);
	}
}

void Builder::senate(Model &m)
{
	auto arcade = detail(8, 16, [&](int x, int y) { return sprite(780, 16 + x, 10 + y); });
	auto ribbon = detail(7, 14, [&](int x, int y) { return sprite(775, 34 + x, 18 + y); });
	auto glazing = detail(7, 10, [&](int x, int y) { return sprite(753, 38 + x, 21 + y); });
	auto bay = [&](Point a, Point b, int top, Sheet sample)
	{
		m.quad(a, b, {b.x, b.y, top}, {a.x, a.y, top},
		       [&](double x, double y, double z) {
			       return sample(x == a.x && y == a.y ? 2 : sample.w - 2,
			                     z == top ? 2 : sample.h - 2);
		       });
	};
	auto drum = [&](int x, int rx, int ry, int z, int Z, auto color, bool cap = false)
	{
		auto p = [&](int i, int h)
		{ return Point{x + rx * cos(i * pi / 24), ry * sin(i * pi / 24), h}; };
		for (int i = 0; i < 48; i++)
		{
			m.quad(p(i, z), p(i + 1, z), p(i + 1, Z), p(i, Z), color(i));
			if (cap)
				m.quad({x, 0, Z}, p(i, Z), p(i + 1, Z), {x, 0, Z}, 64);
		}
	};
	drum(-23, 68, 74, 0, 14, [](int i) { return i % 2 ? 85 : 84; });
	drum(-23, 70, 76, 14, 16, [](int) { return 80; }, true);
	for (int s : {-1, 1})
	{
		auto p = [&](int i, double r, int z)
		{ return Point{80 - r * cos(i * pi / 32), s * (28 + r * sin(i * pi / 32)), z}; };
		for (int i = 0; i < 16; i++)
		{
			bay(p(i, 52, 0), p(i + 1, 52, 0), 20, arcade);
			auto v = p(i, 51.9, 0);
			m.frustum(v.x, v.y, .55, 0, v.x, v.y, .55, 20, {84, 84, 82, 83}, 80);
			bay(p(i, 82, 0), p(i + 1, 82, 0), 20, ribbon);
			for (int r : {52, 82})
				m.quad(p(i, r, 20), p(i + 1, r, 20), p(i + 1, r, 21), p(i, r, 21), 80);
			m.quad(p(i, 52, 21), p(i, 82, 21), p(i + 1, 82, 21), p(i + 1, 52, 21), 64);
		}
		m.quad(p(0, 52, 0), p(0, 82, 0), p(0, 82, 21), p(0, 52, 21), 85);
		for (int y = 80; y < 110; y += 5)
		{
			bay({80, s * y, 0}, {80, s * (y + 5), 0}, 20, ribbon);
			m.frustum(80, s * y, .55, 0, 80, s * y, .55, 20, 83, 80);
		}
		m.quad(p(16, 52, 20), p(16, 82, 20), p(16, 82, 21), p(16, 52, 21), 80);
		auto gate = [&](int v) { return Point{56 - (v - 16) * .8, s * v, 0}; };
		for (int y = 16; y < 52; y += 6)
		{
			auto a = gate(y), b = gate(y + 6);
			bay(a, b, 17, arcade);
			m.quad({a.x, a.y, 17}, {b.x, b.y, 17}, {20, b.y, 16.2}, {20, a.y, 16.2}, 64);
		}
	}
	for (int s : {-1, 1})
		for (int i = 0; i < 4; i++)
		{
			int y = s * (29 - 4 * i), z = 26 + 10 * i;
			m.frustum(5, y, 5, 16, 5, y, 5, z, {147, 27, 146, 147}, 23);
		}
	drum(22, 23, 21, 16, 56, [](int i) { return i < 6 || i >= 42 ? 86 : 81; });
	auto pane = [](int i)
	{ return Point{22 + 23.2 * cos(i * pi / 24), 21.2 * sin(i * pi / 24), 16}; };
	for (int i = -6; i < 6; i += 2)
		bay(pane(i), pane(i + 2), 56, glazing);
	drum(22, 24, 22, 56, 58, [](int) { return 78; }, true);
	drum(22, 16, 15, 58, 62, [](int) { return 133; });
	drum(22, 17, 16, 62, 64, [](int) { return 81; }, true);
	auto dome = [](int i, int j)
	{
		double a = i * pi / 12, b = j * pi / 10, r = 9 * cos(b);
		return Point{22 + r * cos(a), r * sin(a), 64 + 8 * sin(b)};
	};
	constexpr int colors[] = {27, 25, 22, 19, 17};
	for (int i = 0; i < 24; i++)
		for (int j = 0; j < 5; j++)
			m.quad(dome(i, j), dome(i + 1, j), dome(i + 1, j + 1), dome(i, j + 1), colors[j]);
	for (int s : {-1, 1})
	{
		int y = 15 * s;
		m.frustum(56, y, 4.5, 0, 56, y, 3.5, 14, {83, 84, 81, 84}, 64);
		extrusion(m, 48, 61, {{10 * s, 13}, {10 * s, 18}, {22 * s, 22}, {25 * s, 22}, {25 * s, 13}},
		          {82, 64, 64, 82}, 81);
	}
	extrusion(m, 40, 60, {{-12, 11}, {-12, 18}, {12, 18}, {12, 11}}, {83, 64, 83}, 84);
	for (int y : {-9, 9})
		m.frustum(22, y, 1.4, 64, 22, y, .65, 80, {26, 27, 24, 25}, 21);
}

void Builder::architecture(Model &m, const Rows &rows, int t)
{
	if (t == 201 || t == 202 || t == 205 || t == 207)
		serviceRoof(m, t);
	else if (t >= 197 && t <= 208)
		fortress(m, t);
	else if (t == 143 || t == 161)
		cornerOffice(m, t);
	else if (t == 155 || t == 162 || t == 163 || t == 168)
		officeBase(m, t);
	else if (t >= 904 && t <= 906)
		trestle(m, t);
	else if (t >= 134 && t <= 139)
		storefront(m, t);
	else if (t == 357)
		m.frustum(0, 0, 16, 0, 0, 0, 16, 32, {27, 27, 25, 25}, 87);
	else if (t == 484)
		apronWall(m, rows.front().front());
	else if (t == 478)
	{
		m.frustum(0, -16, 16, 0, 0, -16, 16, 30, {87, 87, 146, 87}, 241);
		m.frustum(0, -16, 10, 30, 0, -16, 9, 32, 147, 23);
		extrusion(m, -2, 2, {{-31, 0}, {-31, 35}, {-20, 42}, {-10, 46}, {-3, 46}, {3, 40}, {32, 0}},
		          {26, 22, 21, 21, 22, 23}, 241);
	}
	else if (t == 497 || t == 506)
		dish(m, t);
	else if (t == 498 || t == 509)
	{
		int s = t == 498 ? 1 : -1;
		m.frustum(s * 14, 0, 14, 0, -s * 8, 0, 5, 12, 27, 23);
	}
	else if (t == 244)
		sunBeds(m, rows);
	else if (t == 232)
	{
		for (int x : {-32, 32})
			capsule(m, x, x, 15.9, {0, 12, 14, 16}, {188, 226, 20}, 20);
		capsule(m, -32, 32, 15.9, {16, 22, 24, 28}, {188, 226, 19}, 17);
		capsule(m, -32, 32, 16, {28, 29.5}, {187}, 16);
	}
	else if (t == 401)
		works(m, 16 * (int(rows.size()) - 7));
	else if (t == 319)
		redBays(m);
	else if (t == 719)
		terraces(m);
	else if (t == 504)
		starport(m, rows);
	else if (t == 781)
		senate(m);
	else if (t == 362)
	{
		Rows padded;
		for (const auto &row : rows)
		{
			auto &r = padded.emplace_back();
			for (size_t i = 0; i < row.size(); i++)
			{
				r.push_back(row[i]);
				if (i % 3 == 2)
					r.push_back(0);
			}
		}
		arboretum(m, composite(padded, 4));
	}
	else
		storey(m, t);
}
} // namespace OpenApoc::City3D
