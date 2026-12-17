#include "game/ui/tileview/citymesh.h"
#include <algorithm>

namespace OpenApoc::City3D
{
namespace
{
sp<Model> wall(bool bend, bool inside, bool top)
{
	auto shape = mksp<Model>();
	double stripe = inside ? 6 : 26;
	UV profile[] = {{2, -2},
	                {0, 3},
	                {0, 11},
	                {2, 14},
	                {stripe - 1.5, 14},
	                {stripe - 1.5, 13.5},
	                {stripe, 13.5},
	                {stripe + 1, 13.5},
	                {stripe + 1, 14},
	                {30, 14},
	                {31, 13},
	                {32, 11},
	                {32, 3},
	                {30, -2}};
	int shades[] = {26, 24, 20, 22, 27, 182, 35, 26, 22, 21, 22, 25, 27};
	int steps = bend ? 12 : 1;
	auto point = [&](int i, UV p)
	{
		double a = i * pi / (2 * steps);
		return bend ? Point{-16 + p.x * cos(a), -16 + p.x * sin(a), p.y}
		            : Point{p.x - 16, 32 * i - 16, p.y};
	};
	for (int i = 0; i < steps; i++)
		for (int j = 0; j < 13; j++)
		{
			if (!top && j > 3 && j < 9)
				continue;
			auto a = profile[j], b = profile[!top && j == 3 ? 9 : j + 1];
			shape->quad(point(i, a), point(i + 1, a), point(i + 1, b), point(i, b), shades[j],
			            j >= 10 ? .82 + .12 * sin(i * pi / steps) : 1);
		}
	for (int i : {0, steps})
		shape->quad(point(i, {2, -2}), point(i, {30, -2}), point(i, {30, 13.5}),
		            point(i, {2, 13.5}), 26);
	return shape;
}

void crossTower(Model &m, Sheet view)
{
	auto front = [&](double x, double, double z) { return view(58 + x * .92, 210 + .46 * x - z); };
	auto right = [&](double, double y, double z) { return view(134 - y * .92, 210 + .46 * y - z); };
	Sides panels{[&](double x, double y, double z) { return front(-x, -y, z); }, right, front,
	             [&](double x, double y, double z) { return right(-x, -y, z); }};
	for (int k = 0; k < 4; k++)
	{
		auto edge = [&](double u, double v, double z) { return rotate(u, -v, z, k); };
		double profile[][2] = {{16, 37}, {43, 37}, {46, 38}, {58, 38},  {61, 36},  {87, 36},
		                       {89, 38}, {94, 38}, {96, 36}, {125, 36}, {127, 38}, {128, 38}};
		for (size_t j = 1; j < std::size(profile); j++)
		{
			auto [z, w] = profile[j - 1];
			auto [Z, W] = profile[j];
			m.quad(edge(-23, w, z), edge(23, w, z), edge(23, W, Z), edge(-23, W, Z), panels[k]);
		}
		m.quad(edge(-3, 0, 140), edge(3, 0, 140), edge(3, 38, 128.2), edge(-3, 38, 128.2), 33);
		for (int s : {-3, 3})
			m.quad(edge(s, 0, 128), edge(s, 0, 140), edge(s, 38, 128.2), edge(s, 38, 128), 39);
		auto beam = [&](double u, double v, double z)
		{ return edge((v + u) * sqrt(.5), (v - u) * sqrt(.5), z); };
		m.quad(beam(-3, 0, 140.3), beam(3, 0, 140.3), beam(3, 44, 140.3), beam(-3, 44, 140.3), 16);
		for (int s : {-3, 3})
			m.quad(beam(s, 0, 128), beam(s, 0, 140.3), beam(s, 44, 140.3), beam(s, 44, 128),
			       s > 0 ? 85 : 26);
	}
	m.frustum(0, 0, 34, 16, 0, 0, 34, 127, 110, 16);
	m.quad({-38, -38, 128}, {38, -38, 128}, {38, 38, 128}, {-38, 38, 128}, 17);
	UV outline[] = {{21, 21}, {39, 21}, {41, 24}, {41, 34}, {34, 41}, {24, 41}, {21, 39}};
	for (int k = 0; k < 4; k++)
	{
		auto point = [&](int j, double z)
		{
			auto p = outline[j % 7];
			return rotate(p.x, p.y, z, k);
		};
		Paint shaft = [&](double x, double y, double z)
		{
			auto p = turn(x, y, -k);
			return view(96 + (p.x - p.y) * .94, 226 - z - .22 * std::abs(p.x - p.y));
		};
		for (int i = 0; i < 7; i++)
		{
			m.quad(point(i, 0), point(i + 1, 0), point(i + 1, 126), point(i, 126),
			       i == 0 || i == 6 ? 110 : shaft);
			m.quad(point(i, 126), point(i + 1, 126), point(i + 1, 138), point(i, 138),
			       i < 3 ? 85 : 26);
		}
		auto p = turn(32, 32, k);
		m.frustum(p.x, p.y, 8, 128, p.x, p.y, 9, 142, {26, 85, 24, 146}, 17);
		m.frustum(p.x, p.y, 9, 142, p.x, p.y, 10, 144, 19,
		          [&](double u, double v, double) {
			          return view(96 + .82 * ((u - p.x) - (v - p.y)),
			                      16 + .41 * ((u - p.x) + (v - p.y)));
		          });
	}
}
} // namespace

void Builder::modules()
{
	auto vent = wall(false, false, true);
	Sheet views[] = {stack({132, 126, 122}), stack({133, 127, 123}), stack({131, 128, 124}),
	                 stack({130, 129, 125})};
	auto sample = [&](int k, int u, int v)
	{
		auto xy = views[k](u, v);
		return pixel(xy.x, xy.y);
	};
	// Roll the shell around the blades. Keep each course level across the seam.
	double levels[][2] = {{10, 16},   {21, 15.7}, {21.6, 15}, {22, 15.8}, {27, 15.2},
	                      {33.5, 14}, {34, 13.3}, {34.5, 14}, {38, 12.9}, {42, 11},
	                      {45, 8},    {47, 5},    {48, 0}};
	for (int j = 1; j < 13; j++)
	{
		auto [z, r] = levels[j - 1];
		auto [Z, R] = levels[j];
		auto shell = [](double a, double radius, double h)
		{ return Point{radius * cos(a), radius * sin(a), h}; };
		for (int i = -12; i < 12; i++)
		{
			double a = i * pi / 24, b = (i + 1) * pi / 24;
			Paint skin = [&](double, double y, double h)
			{
				double v = j < 3   ? 55
				           : j < 7 ? 43
				                   : clamp(69 - h, 21., 31.),
				       u = (j < 7 ? 32 : 35) - y * (j < 7 ? .73 : .54);
				return i < 0 ? views[1](std::min(u - 1, j < 3 ? 34. : 37.), v)
				             : views[0](std::max(u, j < 7 ? 21. : 24.), v);
			};
			vent->quad(shell(a, r, z), shell(b, r, z), shell(b, R, Z), shell(a, R, Z),
			           j == 2 || j == 6 ? 147 : skin);
		}
		for (int s : {-1, 1})
		{
			auto band = [&](double x, double w, double h) { return Point{x, s * w, h}; };
			int red[] = {39, 38, 36, 34};
			vent->quad(band(-8, r, z), band(0, r, z), band(0, R, Z), band(-8, R, Z),
			           s > 0   ? sample(0, 15, 42)
			           : j < 9 ? sample(1, 47, 42)
			                   : red[j - 9],
			           .87 + .16 * j / 13);
			vent->quad(band(-8, r, z), band(-8, r * .86, z), band(-8, R * .86, Z), band(-8, R, Z),
			           39);
			vent->quad(band(-8, r * .86, z), band(-5, r * .86, z), band(-5, R * .86, Z),
			           band(-8, R * .86, Z), 182);
		}
		vent->quad({-5, -r, z}, {-5, r, z}, {-5, R, Z}, {-5, -R, Z}, 87);
	}
	double widths[] = {13.6, 13.3, 12.8, 11.7, 10, 6.4};
	for (int i = 0; i < 5; i++)
	{
		double z = 16 + 5.9 * i, w = widths[i], W = widths[i + 1];
		vent->quad({-8, -w, z + 1}, {-8, w, z + 1}, {-5, W, z + 4.4}, {-5, -W, z + 4.4},
		           sample(3, 25, 34));
		vent->quad({-8, -w, z}, {-8, w, z}, {-8, w, z + 1}, {-8, -w, z + 1}, sample(2, 39, 36));
		vent->quad({-8, -w, z + 1}, {-8, w, z + 1}, {-7.5, w, z + 2}, {-7.5, -w, z + 2},
		           sample(3, 25, 37));
	}
	vent->quad({-16, -15, 13}, {-16, 15, 13}, {-8, 15, 16}, {-8, -15, 16}, 23);
	clad(*vent);
	std::map<int, sp<Model>> walls;
	int bases[] = {132, 133, 131, 130}, rotation[] = {2, 3, 1, 0};
	for (int p = 10000; p < 100000; p++)
	{
		int t = tile(p);
		if (t >= 122 && t <= 125 && tile(p - 10000) == 126 + t - 122 &&
		    tile(p - 20000) == bases[t - 122])
			place(vent, p - 20000, t - 122, 3);
		if (t < 110 || t > 121)
			continue;
		bool bend = t < 118, inside = t < 114, top = tile(p + 10000) < 110 || tile(p + 10000) > 133;
		auto &m = walls[4 * bend + 2 * inside + top];
		if (!m)
		{
			m = wall(bend, inside, top);
			clad(*m);
		}
		place(m, p, rotation[(t - 110) % 4]);
	}
	for (int p = 80000; p < 100000; p++)
		if (tile(p) == 573 && p % 100 > 0 && p % 100 < 99 && p / 100 % 100 > 0 &&
		    p / 100 % 100 < 99)
		{
			int base = p - 80000;
			Rows rows(9);
			for (int z = 0; z < 9; z++)
				for (int d : {-101, -100, -99, -1, 0, 1, 99, 100, 101})
					rows[z].push_back(tile(base + z * 10000 + d));
			if (std::any_of(rows[8].begin(), rows[8].end(),
			                [](int t) { return t < 565 || t > 573; }))
				continue;
			auto m = mksp<Model>();
			crossTower(*m, composite(rows, 3));
			clad(*m);
			place(m, base, 0, 0, 62);
			for (int z = 0; z < 9; z++)
				for (int j = -1; j <= 1; j++)
					for (int i = -1; i <= 1; i++)
					{
						int q = base + z * 10000 + 100 * j + i;
						if (z || tile(q) >= 359)
							scene.parts[q] = Part::Module;
					}
		}
	std::array<sp<Model>, 2> homes;
	for (int tall : {0, 1})
	{
		auto &m = homes[tall];
		m = mksp<Model>();
		auto lower = stack({908, 907}), cap = stack({896});
		auto floor = [&](int z)
		{
			auto side = [&](double x, double y, double h)
			{ return lower(32 + x - y, 48 + (x + y) * .5 - (h - z)); };
			auto rear = [&](double x, double y, double h) { return side(-x, -y, h); };
			m->frustum(0, 0, 16, z, 0, 0, 16, z + 32, {rear, side, side, rear}, side);
		};
		floor(0);
		for (int i : {-1, 1})
			for (int j : {-1, 1})
			{
				int x = 9 * i, y = 9 * j;
				if (tall)
				{
					Sides metal{84, 85, 79, 80};
					m->frustum(i * 12, j * 12, 2.7, 32, x, y, 1.9, 47, metal);
					m->frustum(x, y, 1.9, 47, x, y, 1.9, 82, metal);
					m->frustum(x, y, 1.9, 82, x, y, 6, 94, metal);
				}
				else
				{
					for (int d : {-1, 1})
					{
						Sides foot{159, 123, 93, 94};
						m->frustum(x + d * 4, y, 2.8, 32, x + d, y, 2, 47, foot);
						m->frustum(x, y + d * 4, 2.8, 32, x, y + d, 2, 47, foot);
					}
					m->frustum(x, y, 4, 46, x, y, 5, 64, {123, 123, 176, 119}, 119);
				}
			}
		if (tall)
			m->frustum(0, 0, 15, 93, 0, 0, 16, 96, 80, 77);
		else
			floor(64);
		m->frustum(0, 0, 15, 96, 0, 0, 16, 104, 159, [&](double x, double y, double h)
		           { return cap(32 + x - y, 128 - h + (x + y) * .5); });
		clad(*m);
	}
	int recipes[][7] = {{908, 907, 906, 904, 908, 907, 896}, {908, 907, 948, 951, 951, 950, 896}};
	for (int p = 0; p < 40000; p++)
		if (tile(p) == 908)
		{
			int tall = tile(p + 20000) == 948, i = 0;
			while (i < 7 && tile(p + i * 10000) == recipes[tall][i])
				i++;
			if (i == 7)
				place(homes[tall], p, 0, 7);
		}
	roads();
	std::map<int, sp<Model>> slopes;
	for (int p = 0; p < 100000; p++)
	{
		int t = tile(p);
		if (t < 60 || t > 71)
			continue;
		auto &m = slopes[t];
		if (!m)
		{
			m = mksp<Model>();
			Point c[] = {{-16, -16, 0}, {16, -16, 0}, {16, 16, 0}, {-16, 16, 0}};
			for (auto &a : c)
				if (occupied(t, (a.x > 0 ? 31 : 0) + 32 * (a.y > 0 ? 31 : 0) + 15 * 1024))
					a.z = 16;
			auto grass = [](int axis)
			{
				return [=](double x, double y, double z)
				{
					if (!axis)
						x = 16 - 2 * z;
					else
						y = 16 - 2 * z;
					return tileUV(60 + axis, 32 + x - y, 32 + (x + y) * .5 - z);
				};
			};
			if (t >= 64)
			{
				int n = 0;
				while (n < 3 && c[n].z != (t < 68 ? 16 : 0))
					n++;
				auto b = c[(n + 1) % 4], d = c[(n + 2) % 4], e = c[(n + 3) % 4];
				m->quad(c[n], b, d, d, grass(n % 2));
				m->quad(c[n], d, e, e, grass(1 - n % 2));
			}
			else
				m->quad(c[0], c[1], c[2], c[3], grass(t % 2));
			for (int i = 0; i < 4; i++)
			{
				auto a = c[i], b = c[(i + 1) % 4];
				int sign = i == 0 || i == 3 ? -1 : 1;
				if (a.z || b.z)
					m->quad(a, b, {b.x, b.y, 0}, {a.x, a.y, 0},
					        [&](double x, double y, double z) {
						        return tileUV(2, 32 + sign * (x - y), 32 + sign * (x + y) * .5 - z);
					        });
			}
		}
		place(m, p);
	}
}
} // namespace OpenApoc::City3D
