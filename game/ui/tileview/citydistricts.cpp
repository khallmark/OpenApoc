#include "game/ui/tileview/citymodel.h"
#include <algorithm>

namespace OpenApoc::City3D
{
namespace
{
struct Course
{
	double radius, height;
	Paint finish = -1;
};

void rings(Model &m, double x, double y, const std::vector<Course> &profile, int steps = 48)
{
	auto point = [&](int i, const Course &c)
	{
		double a = i * 2 * pi / steps;
		return Point{x + c.radius * cos(a), y + c.radius * sin(a), c.height};
	};
	for (int i = 0; i < steps; i++)
	{
		double light = .9 + .1 * sin(2 * pi * (i + .5) / steps);
		for (size_t j = 1; j < profile.size(); j++)
		{
			const auto &a = profile[j - 1], &b = profile[j];
			m.quad(point(i, a), point(i + 1, a), point(i + 1, b), point(i, b), b.finish,
			       b.finish.project ? 1 : light);
		}
	}
}

void podium(Model &m, const Rows &rows)
{
	rings(m, 0, 0, {{39, 0}, {39, 3, 74}, {38, 3, 70}, {38, 14, 72}, {36, 16, 68}, {0, 16, 69}});
	constexpr int wings[] = {14, 4, 1, 11}, corners[] = {15, 12, 0, 3};
	for (int k = 0; k < 4; k++)
	{
		auto point = [&](int i, int j)
		{
			double a = i * pi / 20, b = j * pi / 24;
			return rotate(27 * cos(a), 34 + 13 * sin(a) * cos(b), 21 * sin(a) * sin(b), k);
		};
		if (rows[0][wings[k]])
			for (int i = 0; i < 20; i++)
				for (int j = 0; j < 24; j++)
				{
					double shine = std::hypot((i - 9) / 10., (j - 7) / 9.);
					int c = k == 0 || k == 3 ? 224 + int(round(shine * 4)) : 227 + int(shine * 2);
					m.quad(point(i, j), point(i + 1, j), point(i + 1, j + 1), point(i, j + 1),
					       std::min(229, c));
				}
		int corner = corners[k], rise = rows[2][corner] ? 42 : rows[1][corner] ? 30 : 0;
		if (!rise)
			continue;
		auto edge = [&](int i, int side)
		{
			double a = i * pi / 24, u = 41 + 14 * cos(a), v = side * 2;
			return rotate(u + v, u - v, rise * sin(a), k);
		};
		for (int i = 0; i < 24; i++)
		{
			for (int s : {-1, 1})
			{
				auto a = edge(i, s), b = edge(i + 1, s);
				m.quad({a.x, a.y, 0}, {b.x, b.y, 0}, b, a, 107);
			}
			m.quad(edge(i, -1), edge(i + 1, -1), edge(i + 1, 1), edge(i, 1), 105);
		}
	}
}

void bandedTower(Model &m, int t)
{
	int h = t == 195 ? 8 : 16;
	Paint top = 84;
	if (t == 195)
		top = [=](double x, double y, double z) { return paint(t, x, y, z); };
	for (int k = 0; k < 4; k++)
	{
		auto point = [&](int i, double r, double z)
		{
			double a = i * pi / 12;
			return rotate(i < 0 ? -9 : 9 + (r - 9) * sin(a), i < 0 ? -r : -9 - (r - 9) * cos(a), z,
			              k);
		};
		Course levels[] = {{15, 0},     {15, 1, 87}, {16, 2, 84}, {16, 6, elevation(t, k)},
		                   {15, 7, 83}, {15, 8, 85}};
		for (int i = -1; i < 6; i++)
		{
			for (int z = 0; z < h; z += 8)
				for (int j = 1; j < 6; j++)
				{
					const auto &a = levels[j - 1], &b = levels[j];
					m.quad(point(i, a.radius, z + a.height), point(i + 1, a.radius, z + a.height),
					       point(i + 1, b.radius, z + b.height), point(i, b.radius, z + b.height),
					       b.finish);
				}
			m.quad({0, 0, h}, point(i, 15, h), point(i + 1, 15, h), {0, 0, h}, top);
		}
	}
}

void piers(Model &m, int t)
{
	if (t == 156 || t == 157)
	{
		extrusion(m, -16, 16, {{-16, 0}, {-16, 16}, {-9, 16}, {-9, 0}}, {75, 74, 73}, 74);
		extrusion(m, -16, -9, {{-9, 0}, {-9, 16}, {16, 16}, {16, 0}}, {75, 74, 73}, 74);
	}
	else
	{
		if (t == 147)
			m.frustum(0, 0, 16, 0, 0, 0, 12, 4, 73, 69);
		m.frustum(0, 0, 9, t == 147 ? 4 : 0, 0, 0, 8, 16, {228, 228, 224, 225}, 82);
	}
	for (int k = 0; k < 4; k++)
	{
		auto p = turn(12, 12, k);
		m.frustum(p.x, p.y, 3.6, 0, p.x, p.y, 3.6, 13, {75, 74, 72, 73});
		m.frustum(p.x, p.y, 3.6, 13, p.x, p.y, 4, 16, 72, 69);
	}
	if (t == 146 || t == 156)
		m.frustum(0, 0, 16, 15, 0, 0, 16, 16, 83, 84);
}

void blueVault(Model &m, int t)
{
	auto pt = [&](double u, double v, double z)
	{ return t == 481 || t == 489 ? Point{v, u, z} : Point{u, v, z}; };
	auto curve = [&](double u, int i, double r)
	{ return pt(u, r * cos(i * pi / 16), 6 + r * sin(i * pi / 16)); };
	constexpr int colors[] = {134, 133, 132, 131, 130, 10, 9, 8, 7, 8, 9, 10, 131, 132, 133, 134};
	for (int i = 0; i < 16; i++)
	{
		m.quad(curve(-16, i, 10), curve(16, i, 10), curve(16, i + 1, 10), curve(-16, i + 1, 10),
		       colors[i]);
		if (t == 489)
			for (int x : {-9, 7})
				m.quad(curve(x, i, 10.5), curve(x + 2, i, 10.5), curve(x + 2, i + 1, 10.5),
				       curve(x, i + 1, 10.5), i < 8 ? 70 : 68);
		for (int x : {-16, 16})
			m.quad(curve(x, i, 10), curve(x, i + 1, 10), curve(x, i + 1, 7), curve(x, i, 7), 26);
	}
	for (int s : {-1, 1})
	{
		for (int r : {7 * s, 10 * s})
			m.quad(pt(-16, r, 0), pt(16, r, 0), pt(16, r, 6), pt(-16, r, 6), 25);
		m.quad(pt(-16, 0, 0), pt(16, 0, 0), pt(16, s * 10, 0), pt(-16, s * 10, 0), 26);
	}
}

void landing(Model &m, int t)
{
	if (t == 142)
	{
		extrusion(m, -16, 16, {{-16, 0}, {-16, 13}, {16, 13}, {16, 0}}, {74, 140, 73}, 75);
		extrusion(m, -7, 7, {{-16, 0}, {-16, 15}, {16, 15}, {16, 0}}, {10, 8, 10}, 10);
	}
	else if (t == 159)
	{
		for (int z : {0, 8})
		{
			m.frustum(0, 0, 14, z, 0, 0, 16, z + 5, {27, 229, 105, 108});
			m.frustum(0, 0, 16, z + 5, 0, 0, 16, z + 8, {147, 26, 27, 87}, 241);
		}
	}
	else if (t == 226)
	{
		m.frustum(0, 0, 16, 0, 0, 0, 16, 4, 24, 16);
		capsule(m, -9, 9, 6, {4, 12, 14}, {11, 22}, 16);
	}
	else if (t == 717 || t == 718)
	{
		int s = t == 717 ? -1 : 1;
		for (int x : {-14, 13})
			m.frustum(x, 14 * s, 1, 0, x, 14 * s, 1, 6, 27);
		extrusion(m, -16, 16, {{9 * s, 3}, {9 * s, 7}, {16 * s, 10}, {16 * s, 3}}, {24, 16, 26},
		          26);
	}
	else if (t == 469 || t == 413)
	{
		extrusion(m, -16, 16,
		          {{-16, 0}, {-16, 16}, {t == 413 ? -12 : -9, 16}, {t == 413 ? 8 : -9, 0}}, {26},
		          24);
	}
	else if (t == 751)
	{
		rings(m, 0, 0, {{15, 0}, {15, 3, 84}, {9, 3, 67}, {8, 7, 24}, {5, 10, 20}, {0, 11, 18}},
		      24);
		for (int x : {-10, 0, 10})
			m.frustum(x, 0, 1.5, 3, x, 0, .4, 16, 84);
	}
	else
	{
		m.frustum(0, 0, 16, 0, 0, 0, 16, 16, {87, 86, 84, 85}, 23);
		for (int s : {-1, 1})
			for (int z : {1, 13})
				m.quad({-16, 16.1 * s, z}, {16, 16.1 * s, z}, {16, 16.1 * s, z + 2},
				       {-16, 16.1 * s, z + 2}, 26);
	}
}

void lantern(Model &m, const Rows &rows)
{
	int h = 16 * rows.size(), shoulder = h - (rows.back()[0] == 884 ? 18 : 8);
	std::vector<Course> profile{{10, 0}};
	for (double z = shoulder % 32; z < shoulder; z += 32)
	{
		if (z > 0)
			profile.push_back({10, z, 22});
		profile.insert(profile.end(), {{12, z, 109}, {12, z + 2, 33}, {10, z + 5, 106}});
	}
	double a = shoulder, b = h;
	profile.insert(
	    profile.end(),
	    {{10, a, 21}, {9, a + 3, 109}, {8, a + 4, 33}, {7, b - 3, 18}, {4, b - 1, 17}, {0, b, 16}});
	rings(m, 0, 0, profile, 24);
	for (int k = 0; k < 4; k++)
		for (int i = 0; i < 8; i++)
			for (int s : {-1, 1})
			{
				auto p = [&](int j, int u)
				{
					double angle = j * pi / 16;
					return rotate(u == 0 ? 5 : 10 + u * cos(angle), s * (u == 6 ? 0 : 3),
					              pow(sin(angle), 3) * (h - 4), k);
				};
				m.quad(p(i, 0), p(i, 5), p(i + 1, 5), p(i + 1, 0), 109);
				m.quad(p(i, 5), p(i, 6), p(i + 1, 6), p(i + 1, 5), s > 0 ? 106 : 108);
			}
}

void gardenStrip(Model &m, bool arch)
{
	auto greenhouse = [&](int y, int h, int r, int color)
	{
		extrusion(m, -16, 16,
		          {{y - r, 0},
		           {y - r, h - 5},
		           {y - r * .75, h - 2},
		           {y, h},
		           {y + r * .75, h - 2},
		           {y + r, h - 5},
		           {y + r, 0}},
		          {108, color, color, color, color, 108}, 26);
		for (double x : {-16.08, 16.08})
			for (int u = y - r + 2; u < y + r - 2; u += 6)
			{
				int right = std::min(u + 5, y + r - 1);
				for (int z = 2; z < h - 6; z += 10)
				{
					int high = std::min(z + 9, h - 6);
					m.quad({x, u, z}, {x, right, z}, {x, right, high}, {x, u, high},
					       x > 0 ? 228 : 229);
				}
			}
	};
	for (int y : {-36, -12, 12, 36})
		greenhouse(y, 24, 12, 106);
	if (arch)
		extrusion(m, -11, 11, {{-64, 0}, {-42, 34}, {-12, 36}, {12, 36}, {42, 34}, {64, 0}}, {151},
		          156);
	greenhouse(0, arch ? 63 : 42, 11, arch ? 151 : 106);
}

void furnaceBank(Model &m, const Rows &rows)
{
	int depth = rows[0].size() / 3, end = 16 * depth;
	extrusion(m, -12, 12, {{12 - end, 0}, {12 - end, 44}, {end - 12, 44}, {end - 12, 0}},
	          {26, 23, 26}, 26);
	for (int j = 0; j < depth; j++)
	{
		if (rows[2][3 * j + 1] != 698 && rows[2][3 * j + 1] != 673)
			continue;
		int y = 16 + 32 * j - end;
		Paint red = [=](double u, double v, double)
		{ return paint(672, u * .10 - 4, (v - y) * .16 + 5, 11); };
		extrusion(m, -25, 25, {{y - 24, 0}, {y - 24, 43}, {y, 43}, {y + 24, 43}, {y + 24, 0}},
		          {87, red, 23, 87}, 27);
		for (int s : {-1, 1})
		{
			auto point = [&](int a, double z)
			{ return Point{s * (25 + 22 * sin(a * pi / 12)), y + 24 * cos(a * pi / 12), z}; };
			auto top = [](int a) { return 21 + 10 * sin(a * pi / 12); };
			for (int i = 0; i < 12; i++)
			{
				m.quad(point(i, 0), point(i + 1, 0), point(i + 1, top(i + 1)), point(i, top(i)),
				       i == 0 || i == 11 ? 27 : 224 + i / 2);
				m.quad(point(i, top(i)), point(i + 1, top(i + 1)), point(i + 1, 43), point(i, 43),
				       87);
				m.quad({s * 25, y, 43.1}, point(i, 43), point(i + 1, 43), {s * 25, y, 43.1}, red);
			}
			m.frustum(34 * s, y - 17, 6, 35, 34 * s, y - 17, 6, 44, 182, 36);
		}
		double rim = rows[3][3 * j + 1] == 675 ? 70 : 64;
		rings(m, 0, y - 8,
		      {{14, 44},
		       {12, 52, 147},
		       {12, rim - 5, 244},
		       {14, rim, 87},
		       {12, rim, 85},
		       {10, 46, 244},
		       {0, 46, 244}},
		      32);
		m.frustum(0, y + 19, 12, 43, 0, y + 19, 12, 51, 87);
		m.frustum(0, y + 19, 14, 51, 0, y + 19, 1, 59, {21, 22, 18, 19}, 17);
		if (j + 3 == depth)
		{
			auto pt = [&](int a, int z)
			{ return Point{6 + 23 * cos(a * pi / 24), y + 22 + 35 * sin(a * pi / 24), z}; };
			for (int i = 0; i < 24; i++)
			{
				m.quad(pt(i, 0), pt(i + 1, 0), pt(i + 1, 23), pt(i, 23), 224 + i / 4);
				m.quad(pt(i, 23), pt(i + 1, 23), pt(i + 1, 42), pt(i, 42), 87);
				m.quad({6, y + 22, 42}, pt(i, 42), pt(i + 1, 42), {6, y + 22, 42}, 23);
			}
		}
		if (j + 3 < depth)
			for (int i = 0; i < 16; i++)
			{
				auto p = [](int a, int v)
				{ return Point{5 * cos(a * pi / 8), v, 48 + 5 * sin(a * pi / 8)}; };
				constexpr int colors[] = {87, 86, 85, 145, 85, 86, 87, 244};
				m.quad(p(i, y + 23), p(i + 1, y + 23), p(i + 1, y + 81), p(i, y + 81),
				       colors[i % 8]);
			}
	}
}

void terminalWing(Model &m, int half)
{
	extrusion(m, -half, half, {{-15, 0}, {-15, 77}, {-13, 80}, {13, 80}, {15, 77}, {15, 0}},
	          {27, 24, 23, 24, 27}, 26);
	for (int x = 96 - half; x < half - 32; x += 128)
	{
		capsule(m, x - 48, x + 48, 12, {80, 88, 93}, {26, 24}, 23);
		for (int a : {x - 38, x, x + 38})
			m.frustum(a, 0, 5, 93, a, 0, 8, 102, 73, 69);
		for (int s : {-1, 1})
		{
			for (int d : {14, 24, 34, 44})
			{
				int u = x + d * s;
				m.quad({u - 3, 15.2, 0}, {u + 3, 15.2, 0}, {u + 3, 15.2, 17 + d * .55},
				       {u - 3, 15.2, 17 + d * .55}, 225);
			}
			for (int z : {54, 57})
				m.quad({x, 15.2, z}, {x + s * 64, 15.2, z}, {x + s * 64, 15.2, z + 3},
				       {x, 15.2, z + 3}, z == 54 ? 73 : 69);
			auto arch = [&](int j, int r)
			{ return Point{x + s * r * cos(j * pi / 16), 16.2, 69 + r * sin(j * pi / 16)}; };
			for (int j = 0; j < 8; j++)
				m.quad(arch(j, 3), arch(j, 10), arch(j + 1, 10), arch(j + 1, 3), 71);
			m.quad({x + s * 3, 16.2, 63}, {x + s * 10, 16.2, 63}, {x + s * 10, 16.2, 69},
			       {x + s * 3, 16.2, 69}, 71);
		}
		m.quad({x - 9, 15.3, 0}, {x + 9, 15.3, 0}, {x + 9, 15.3, 20}, {x - 9, 15.3, 20}, 224);
	}
}
} // namespace

void Builder::rotunda(Model &m, const Rows &rows)
{
	// Only the top four courses of the dome contribute to the sprite projection.
	int slot = domeCount++ * 256;
	std::vector<uint8_t> image(256 * 256);
	for (int z = 0; z < 4; z++)
		for (int i = 0; i < 16; i++)
		{
			int t = rows[rows.size() - 4 + z][i];
			if (!t)
				continue;
			int left = 96 + 32 * (i % 4 - i / 4), top = 16 * (3 - z + i % 4 + i / 4);
			for (int v = 0; v < 49; v++)
				for (int u = 0; u < 65 && left + u < 256; u++)
					if (int c = sprite(t, u, v))
						image[(top + v) * 256 + left + u] = c;
		}
	for (int x = 0; x < 256; x++)
	{
		int last = 0;
		for (int y = 0; y < 256 && !last; y++)
			last = image[y * 256 + x];
		for (int y = 0; y < 256; y++)
		{
			if (image[y * 256 + x])
				last = image[y * 256 + x];
			pixel(slot + x, 1920 + y) = last;
		}
	}
	// The painted cap is offset by 26 pixels from the 4×4 tile square's center.
	constexpr double x = -15, y = 11;
	double extra = (int(rows.size()) - 6) * 16;
	Paint skin = [=](double u, double v, double h)
	{
		return UV{slot + 102 + .94 * (u - x - v + y),
		          1920 + 160 + extra - h + std::abs(u - x + v - y) * .43};
	};
	std::vector<Course> profile{{0, 0},
	                            {49, 0, 87},
	                            {49, 3, 86},
	                            {48, 3, 83},
	                            {48, 18 + extra, 228},
	                            {54, 18 + extra, 158},
	                            {55, 20 + extra, 157},
	                            {55, 38 + extra, 159},
	                            {56, 40 + extra, 156},
	                            {56, 43 + extra, 154},
	                            {52, 43 + extra, 152}};
	for (int i = 1; i <= 24; i++)
		profile.push_back({52 * cos(i * pi / 48), 43 + extra + 37 * sin(i * pi / 48), skin});
	rings(m, x, y, profile, 96);
	auto point = [](double j, double z)
	{ return Point{x + 48.1 * cos(j * pi / 24), y + 48.1 * sin(j * pi / 24), z}; };
	for (int i = 0; i < 48; i++)
		m.quad(point(i, 3), point(i + .44, 3), point(i + .44, 18 + extra), point(i, 18 + extra),
		       i % 2 ? 84 : 86);
	for (double z = 18; z <= 18 + extra; z += 16)
	{
		rings(m, x, y, {{0, z}, {48, z, 86}});
		if (z < 18 + extra)
			rings(m, x, y, {{48, z - 2}, {50, z, 157}, {50, z + 1, 154}, {48, z + 1, 157}});
	}
	for (int k = 0; k < 4; k++)
	{
		auto pt = [&](double u, double v, double h) { return Point{x, y, 0} + rotate(u, v, h, k); };
		if (k)
		{
			for (int s : {-1, 1})
			{
				auto p = [&](double u, double z) { return pt(s * u, 58 - u / 8, z + extra); };
				m.quad(p(0, 8), p(8, 17), p(8, 40), p(0, 47), s > 0 ? 72 : 70);
				m.quad(p(8, 17), pt(s * 8, 46, 17 + extra), pt(s * 8, 46, 40 + extra), p(8, 40),
				       75);
				m.quad(p(0, 8), pt(0, 46, 8 + extra), pt(s * 8, 46, 17 + extra), p(8, 17), 74);
				m.quad(p(0, 47), p(8, 40), pt(s * 8, 50, 40 + extra), pt(0, 50, 47 + extra), 68);
			}
			continue;
		}
		for (int s : {-1, 1})
		{
			double a = s * 6, b = s * 27, h = extra + 41;
			m.quad(pt(a, 56, 0), pt(b * .83, 56, 0), pt(b, 61, h), pt(a, 61, h), 140, .54);
			m.quad(pt(a, 61, h), pt(b, 61, h), pt(b, 46, h), pt(a, 46, h), 68);
			m.quad(pt(a, 38, 0), pt(a, 56, 0), pt(a, 61, h), pt(a, 46, h), 75);
			m.quad(pt(b * .83, 38, 0), pt(b * .83, 56, 0), pt(b, 61, h), pt(b, 46, h), 75);
		}
		auto door = pt(0, 57, 0);
		rings(m, door.x, door.y,
		      {{6, 0},
		       {6, 3, 32},
		       {5, 3, 35},
		       {5, 37 + extra, 9},
		       {6, 37 + extra, 34},
		       {6, 41 + extra, 32},
		       {4, 43 + extra, 33},
		       {0, 43 + extra, 31}},
		      16);
	}
}

void Builder::district(Model &m, const Rows &rows, int t)
{
	switch (t)
	{
		case 824:
			rotunda(m, rows);
			break;
		case 466:
			podium(m, rows);
			break;
		case 195:
		case 196:
			bandedTower(m, t);
			break;
		case 146:
		case 147:
		case 156:
		case 157:
			piers(m, t);
			break;
		case 481:
		case 483:
		case 489:
		case 491:
			blueVault(m, t);
			break;
		case 889:
		case 887:
		case 885:
			lantern(m, rows);
			break;
		case 393:
		case 397:
			gardenStrip(m, t == 393);
			break;
		case 688:
			furnaceBank(m, rows);
			break;
		case 552:
			terminalWing(m, 16 * rows[0].size());
			break;
		case 516:
		{
			m.frustum(0, -16, 13, 0, 0, -16, 13, 110, {147, 27, 26, 147});
			for (int k = 0; k < 4; k++)
			{
				auto p = [&](int u, int z) { return rotate(u, -13.2, z, k) - Point{0, 16, 0}; };
				m.quad(p(-5, 86), p(5, 86), p(11, 110), p(-11, 110), k % 2 ? 11 : 8);
			}
			m.frustum(0, -16, 15, 110, 0, -16, 16, 112, 147, 23);
			extrusion(m, -10, 10, {{-5, 64}, {-5, 70}, {28, 67}, {28, 65}, {0, 64}},
			          {26, 23, 26, 27}, 26);
			break;
		}
		case 354:
		{
			int offset = rows.size() == 2 ? 16 : 0;
			if (offset)
			{
				extrusion(m, -30, 30, {{-32, 0}, {-32, 10}, {-8, 10}, {0, 5}, {0, 0}},
				          {26, 23, 20, 24}, 26);
				for (int x : {-14, 0, 14})
					m.frustum(x, -10, 2, 10, x, -31, 1, 25, {74, 72, 68, 66}, 68);
			}
			for (int s : {-1, 1})
			{
				Paint ramp = [=](double x, double y, double z)
				{ return paint(s < 0 ? 354 : 355, x - 16 * s, y - offset, z); };
				extrusion(m, 16 * s - 16, 16 * s + 16,
				          {{offset - 16, 0}, {offset - 16, 5}, {offset + 16, 1}, {offset + 16, 0}},
				          {24, ramp, 24}, 26);
			}
			break;
		}
		case 400:
		case 409:
		{
			int h = t == 400 ? 2 : 0;
			extrusion(m, -6, 6, {{-16, h}, {-16, h + 5}, {16, h + 5}, {16, h}}, {26, 23, 26}, 26);
			m.quad({-6, -16, h}, {6, -16, h}, {6, 16, h}, {-6, 16, h}, 27);
			break;
		}
		case 590:
		case 356:
		case 357:
		case 363:
		{
			int h = 16 * rows.size();
			m.frustum(0, 0, 16, 0, 0, 0, 16, h - 2, {87, 86, 84, 85});
			m.frustum(0, 0, 16, h - 2, 0, 0, 16, h, 26, 81);
			if (t == 590)
				for (int z : {0, 16})
					extrusion(m, -16, 16, {{13, z}, {13, z + 12}, {16.2, z + 12}, {16.2, z}},
					          {27, 25, 225}, 26);
			break;
		}
		default:
			landing(m, t);
	}
}
} // namespace OpenApoc::City3D
