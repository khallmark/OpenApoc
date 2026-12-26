#include "citymesh.h"
#include <algorithm>

namespace OpenApoc::City3D
{
namespace
{
struct Facade
{
	Paint front, back;
	Sides walls;
	Facade(Sheet s, double u, double v)
	    : front([=](double x, double y, double z) { return s(u + x - y, v + (x + y) * .5 - z); }),
	      back([=](double x, double y, double z) { return s(u - x + y, v - (x + y) * .5 - z); }),
	      walls{back, front, front, back}
	{
	}
};

void pitched(Model &m, const std::vector<UV> &profile, int depth, const Facade &f)
{
	for (size_t i = 1; i < profile.size(); i++)
	{
		double x = profile[i - 1].x, z = profile[i - 1].y, X = profile[i].x, Z = profile[i].y;
		m.quad({x, -depth, z}, {X, -depth, Z}, {X, depth, Z}, {x, depth, z},
		       x < 0 ? f.back : f.front, x < 0 ? 1.06 : 1);
		for (int y : {-depth, depth})
			m.quad({x, y, 0}, {X, y, 0}, {X, y, Z}, {x, y, z}, y > 0 ? f.front : f.back,
			       y > 0 ? 1 : .87);
	}
	for (auto a : {profile.front(), profile.back()})
		m.quad({a.x, -depth, 0}, {a.x, depth, 0}, {a.x, depth, a.y}, {a.x, -depth, a.y},
		       a.x > 0 ? f.front : f.back, a.x > 0 ? 1 : 1.08);
}

void rooftop(Model &m, int t, Facade f)
{
	if (t == 160)
	{
		m.frustum(0, 0, 16, 0, 0, 0, 16, 3, f.walls, f.front);
		for (int k = 0; k < 4; k++)
		{
			auto p = [&](double x, double y, double z) { return rotate(x, y, z, k); };
			m.quad(p(-16, -16, 3), p(16, -16, 3), p(15, -15, 4), p(-15, -15, 4), 107);
			m.quad(p(-15, -15, 4), p(15, -15, 4), p(14, -14, 3), p(-14, -14, 3), 108);
		}
	}
	else if (t == 896)
	{
		m.frustum(0, 0, 15, 0, 0, 0, 15, 5, f.walls);
		m.frustum(0, 0, 16, 5, 0, 0, 16, 6, f.walls);
		m.frustum(0, 0, 16, 6, 0, 0, 0, 10, f.front);
	}
	else if (t == 206)
	{
		m.frustum(0, 0, 16, 0, 0, 0, 16, 3, f.walls,
		          [&](double x, double y, double) { return f.front.project(x, y, 3); });
		double profile[][2] = {{-10, 3}, {-10, 10}, {-9, 14}, {-7, 16}, {-4, 16},
		                       {0, 14},  {3, 10},   {4, 7},   {4, 3}};
		int color[] = {0, 87, 85, 84, 193, 194, 195, 146, 147};
		for (int y : {-10, 0, 10})
			for (int i = 1; i < 9; i++)
			{
				auto [x, z] = profile[i - 1];
				auto [X, Z] = profile[i];
				m.quad({x, y - 2, z}, {x, y + 2, z}, {X, y + 2, Z}, {X, y - 2, Z}, color[i]);
				for (int d : {-2, 2})
					m.quad({x, y + d, 3}, {X, y + d, 3}, {X, y + d, Z}, {x, y + d, z},
					       d > 0 ? 85 : 87);
			}
	}
	else if (t == 900)
	{
		m.frustum(0, 0, 16, 0, 0, 0, 16, 4, f.walls, 122);
		m.frustum(0, 0, 13, 4, 0, 0, 13, 13, f.walls, 121);
		for (int k = 0; k < 4; k++)
		{
			auto p = turn(10, 10, k);
			double x = p.x, y = p.y;
			auto bay = [&](double a, double b, double h)
			{
				auto q = turn(a, b, -k);
				return f.front.project(q.x, q.y, h);
			};
			m.frustum(x, y, 5.7, 4, x, y, 5.7, 10, bay);
			m.frustum(x, y, 5.7, 10, x, y, 4.7, 13, bay);
			m.frustum(x, y, 4.7, 13, x, y, 3, 14.5, bay, 121);
		}
	}
	else if (t == 899)
	{
		UV edge[] = {{-9, -16}, {9, -16}, {16, -9}};
		for (int k = 0; k < 4; k++)
			for (int i = 0; i < 2; i++)
			{
				auto p = [&](int j, int z) { return rotate(edge[j].x, edge[j].y, z, k); };
				m.quad(p(i, 0), p(i + 1, 0), p(i + 1, 16), p(i, 16), f.walls[k]);
				m.quad({0, 0, 16}, p(i, 16), p(i + 1, 16), {0, 0, 16}, f.front);
			}
	}
	else
	{
		std::vector<UV> profile;
		if (t == 144)
			profile = {{0, 16}, {5, 15.5}, {9, 14}, {12, 11.5}, {14, 8}, {14, 4}, {16, 4}};
		else if (t == 145)
			profile = {{0, 12}, {2, 11}, {3, 9}, {13, 4}, {16, 4}};
		else
			profile = {{0, 16}, {2, 15}, {9, 8}, {16, 6}};
		std::vector<UV> full;
		for (int i = int(profile.size()) - 1; i > 0; i--)
			full.push_back({-profile[i].x, profile[i].y});
		full.insert(full.end(), profile.begin(), profile.end());
		pitched(m, full, 16, f);
	}
}

void gallery(Model &m, int t)
{
	constexpr int ids[] = {911, 909, 925, 913, 912, 910, 924, 926, 916, 914, 928, 918,
	                       917, 915, 927, 929, 921, 919, 931, 923, 922, 920, 930, 932};
	int index = std::find(std::begin(ids), std::end(ids), t) - ids, k = index % 4;
	bool corner = index % 8 < 4, cap = index < 8, plinth = index >= 16;
	int steps = corner ? 24 : 3;
	std::vector<UV> profile;
	if (cap)
		for (int i = 0; i <= 16; i++)
			profile.push_back({32 * sin(i * pi / 32), 2 + 14 * cos(i * pi / 32)});
	else if (plinth)
		profile = {{0, 16}, {32, 16}, {32, 14}, {31, 13}, {31, 3}, {32, 2}};
	else
		profile = {{0, 16}, {27, 16}, {30, 15.6}, {31.5, 14.4}, {32, 12}, {32, 2}};
	profile.push_back({32, 0});
	int lit[][16] = {
	    {225, 226, 226, 225, 226},
	    {225, 225, 225, 225, 225, 225, 224, 224, 226, 226, 225, 225, 224, 225, 226, 226}};
	int shade[][16] = {
	    {225, 226, 227, 228, 229},
	    {225, 226, 226, 227, 228, 228, 229, 229, 229, 228, 227, 226, 226, 227, 228, 229}};
	auto point = [&](int i, UV p)
	{
		double a = i * pi / (2 * steps);
		int ys[] = {-16, -14, 14, 16};
		return corner ? Point{p.x * cos(a) - 16, p.x * sin(a) - 16, p.y}
		              : Point{p.x - 16, ys[i], p.y};
	};
	for (int i = 0; i < steps; i++)
	{
		double angle = ((corner ? (i + .5) / steps : 0) + k) * pi / 2;
		double dark = clamp(.5 + .55 * (cos(angle) - sin(angle)), 0., 1.);
		auto band = [&](int lo, int hi) { return int(round(lo + (hi - lo) * dark)); };
		for (size_t j = 1; j < profile.size(); j++)
		{
			auto a = profile[j - 1], b = profile[j];
			bool frame = i == 0 || i == steps - 1 || (cap && (j == 1 || j == 16));
			m.quad(point(i, a), point(i + 1, a), point(i + 1, b), point(i, b),
			       plinth     ? (j == 4 && !frame ? band(225, 229) : band(67, 70))
			       : b.y == 0 ? band(70, 74)
			       : frame    ? band(68, 69)
			                  : band(lit[cap][j - 1], shade[cap][j - 1]));
		}
	}
	for (int i : {0, steps})
		for (size_t j = 1; j < profile.size(); j++)
		{
			auto a = profile[j - 1], b = profile[j];
			m.quad(point(i, a), point(i, b), point(i, {b.x, 0}), point(i, {a.x, 0}), i ? 69 : 75);
		}
	for (auto &q : m.quads)
		for (auto &p : q.points)
			p = rotate(p.x, p.y, p.z, k);
}

void smallHangar(Model &m, const Facade &f)
{
	pitched(m,
	        {{-33, 12},
	         {-31, 20},
	         {-24, 29},
	         {-13, 36},
	         {0, 38},
	         {13, 36},
	         {24, 29},
	         {31, 20},
	         {33, 12}},
	        40, f);
	for (int s : {-1, 1})
	{
		auto &paint = s > 0 ? f.front : f.back;
		int x = s * 33;
		m.quad({x, -22, 11}, {x, 22, 11}, {x, 22, 30}, {x, -22, 30}, paint);
		m.quad({x, -22, 30}, {x, 22, 30}, {s * 24, 22, 30}, {s * 24, -22, 30}, paint);
		for (int y : {-22, 22})
			m.quad({x, y, 11}, {x, y, 30}, {s * 24, y, 30}, {s * 24, y, 11}, paint);
		m.quad({3 * s, -40, 36}, {3 * s, 40, 36}, {3 * s, 40, 46}, {3 * s, -40, 46}, paint);
		for (int y : {-40, 40})
			m.quad({-3, y, 36}, {3, y, 36}, {3, y, 46}, {-3, y, 46}, 121);
	}
	m.quad({-3, -40, 46}, {3, -40, 46}, {3, 40, 46}, {-3, 40, 46}, f.front);
}

void largeHangar(Model &m, const Facade &f)
{
	double profile[][2] = {{0, 73},  {15, 71}, {30, 65}, {40, 59}, {45, 54},
	                       {49, 40}, {51, 26}, {57, 22}, {57, 0}};
	for (int s : {-1, 1})
	{
		auto &paint = s > 0 ? f.front : f.back;
		for (int i = 1; i < 9; i++)
		{
			auto [y, z] = profile[i - 1];
			auto [Y, Z] = profile[i];
			m.quad({-56, s * y, z}, {56, s * y, z}, {56, s * Y, Z}, {-56, s * Y, Z}, paint);
			m.quad({56, s * y, 0}, {56, s * Y, 0}, {56, s * Y, Z}, {56, s * y, z}, f.front);
			m.quad({-56, s * y, 0}, {-56, s * Y, 0}, {-56, s * Y, Z}, {-56, s * y, z},
			       [&](double, double v, double h) { return f.front.project(v, 48, h); });
		}
		m.quad({-39, 0, 79}, {39, 0, 79}, {39, s * 27, 73}, {-39, s * 27, 73}, paint);
		m.quad({-39, s * 27, 73}, {39, s * 27, 73}, {39, s * 27, 63}, {-39, s * 27, 63}, paint);
		for (int x : {-39, 39})
			m.quad({x, 0, 79}, {x, s * 27, 73}, {x, s * 27, 63}, {x, 0, 65},
			       x > 0 ? f.front : f.back);
	}
}

void whiteHall(Model &m, int h)
{
	for (int s : {-1, 1})
	{
		int x = s * 39, y = s * 25;
		m.quad({-39, y, 0}, {39, y, 0}, {39, y, h}, {-39, y, h}, 23);
		m.quad({x, -25, 0}, {x, 25, 0}, {x, 25, 12}, {x, -25, 12}, 25);
		m.quad({0, -25, h}, {x, -25, h}, {x, 25, h}, {0, 25, h}, 16);
		for (int z = h - 16; z >= 0; z -= 16)
		{
			int bands[][3] = {{0, 3, 22}, {3, 5, 10}, {5, 7, 7}, {7, 9, 10}, {9, 16, 20}};
			for (auto [a, b, c] : bands)
				m.quad({x, -25, z + a}, {x, 25, z + a}, {x, 25, z + b}, {x, -25, z + b}, c);
			for (int u : {-34, -26, -18, -10, 10, 18, 26, 34})
			{
				double v = y + s * .1;
				m.quad({u - 3, v, z + 2}, {u + 3, v, z + 2}, {u + 3, v, z + 14}, {u - 3, v, z + 14},
				       18);
			}
		}
		for (int w : {5, 14, 21})
		{
			int X = s * w, z = h + (w == 5 ? 16 : 4);
			m.quad({X, -24, 0}, {X, 24, 0}, {X, 24, z}, {X, -24, z}, 26);
			m.quad({X - 1, -24, z}, {X + 1, -24, z}, {X + 1, 24, z}, {X - 1, 24, z}, 16);
			for (int Y : {-26, 26})
				m.quad({X - 1, Y, 0}, {X + 1, Y, 0}, {X + 1, Y, z}, {X - 1, Y, z}, 21);
		}
	}
	extrusion(m, -4.9, 4.9,
	          {{-24, h}, {-24, h + 11}, {-21, h + 15.9}, {21, h + 15.9}, {24, h + 11}, {24, h}},
	          {16}, 24);
}

void steppedHall(Model &m, const Facade &f)
{
	for (int s : {-1, 1})
	{
		auto &paint = s > 0 ? f.front : f.back;
		auto p = [&](double x, double y, double h) { return Point{x * s, y * s, h}; };
		int steps[][4] = {{0, 9, 39, 35}, {9, 17, 37, 33}, {17, 25, 35, 31}};
		for (auto [z, Z, w, W] : steps)
		{
			m.quad(p(w, -17, z), p(w, 17, z), p(W, 15, Z), p(W, -15, Z), paint);
			m.quad(p(-w, 17, z), p(w, 17, z), p(W, 15, Z), p(-W, 15, Z), paint);
			Paint glass = [&](double x, double y, double)
			{ return f.front.project(-16 + .7 * (std::abs(x) - 18), y * .68, 22); };
			for (int y : {0, -17})
				m.quad(p(0, y, Z), p(w, y, Z), p(w, y + 17, Z), p(0, y + 17, Z),
				       Z == 25 ? glass : 140);
		}
		m.quad(p(4, -28, 0), p(4, 28, 0), p(4, 28, 32), p(4, -28, 32), paint);
		m.quad(p(-4, 28, 0), p(4, 28, 0), p(4, 28, 32), p(-4, 28, 32), paint);
		for (int d : {-1, 1})
			m.quad(p(6, d * 14, 25.1), p(31, d * 14, 25.1), p(31, d * 12, 25.1), p(6, d * 12, 25.1),
			       68);
	}
	m.quad({-4, -28, 32}, {4, -28, 32}, {4, 28, 32}, {-4, 28, 32}, f.front);
}

void terminal(Model &m, const Facade &f)
{
	Paint back = [&](double x, double y, double h) { return f.front.project(-x, -64 - y, h); };
	for (int s : {-1, 1})
	{
		auto p = [&](int x, int y, int z) { return Point{s * x, s * y - 32, z}; };
		auto &paint = s > 0 ? f.front : back;
		m.quad(p(-50, 13, 0), p(50, 13, 0), p(50, 13, 33), p(-50, 13, 33), paint);
		m.quad(p(50, -13, 0), p(50, 13, 0), p(50, 13, 33), p(50, -13, 33), paint);
		m.quad(p(-50, 0, 33), p(50, 0, 33), p(50, 13, 33), p(-50, 13, 33), paint);
		for (int x : {-28, 28})
			m.frustum(x, -32 + s * 13, 2, 0, x, -32 + s * 13, 1, 42, {39, 38, 35, 38}, 33);
	}
	m.frustum(0, -32, 10, 33, 0, -32, 8, 36, 108, 105);
	m.frustum(0, -32, 1, 36, 0, -32, 1, 44, 38);
	m.frustum(0, -32, 2, 42, 0, -32, 5, 46, 21);
	m.frustum(0, -32, 5, 46, 0, -32, 2, 50, {19, 25, 17, 20}, 16);
	for (int x : {-14, 0, 14})
		m.frustum(x, 3, 2, 9, x, -19, 1, 24, {74, 72, 68, 66}, 68);
	int steps[][4] = {{-19, 8, 9, 9}, {8, 14, 9, 4}, {14, 44, 4, 1}};
	for (auto [y, Y, z, Z] : steps)
	{
		m.quad({-30, y, z}, {30, y, z}, {30, Y, Z}, {-30, Y, Z}, f.front);
		for (int x : {-30, 30})
			m.quad({x, y, 0}, {x, Y, 0}, {x, Y, Z}, {x, y, z}, 24);
	}
}
} // namespace

void Builder::tower(Model &m, const Rows &rows, int type)
{
	if (type == 612)
	{
		bool compact = rows.front().size() == 4;
		Rows padded;
		for (auto r : rows)
		{
			if (compact)
				r.insert(r.begin(), 2, 0);
			padded.push_back({r[0], r[1], 0, r[2], r[3], 0, r[4], r[5], 0});
		}
		Facade f(composite(padded, 3), 80, 184);
		Paint back = [&](double x, double y, double h) { return f.front.project(-32 - x, -y, h); };
		Paint reverse = [&](double x, double y, double h)
		{ return f.front.project(-x, 32 - y, h); };
		int steps[][4] = {{0, 14, 27, 27}, {14, 17, 27, 24}, {17, 27, 24, 23}, {27, 36, 23, 15}};
		for (auto [z, Z, w, W] : steps)
			m.frustum(0, 16, w, z, 0, 16, W, Z, {reverse, f.front, f.front, reverse}, f.front);
		Sides walls = {back, f.front, f.front, back};
		m.frustum(-16, 0, 14, 27, -16, 0, 14, 112, walls);
		if (compact)
			m.frustum(-16, 0, 16, 42, -16, 0, 18, 50, {159, 156, 155, 158}, 154);
		for (int s : {-1, 1})
		{
			auto p = [&](double x, double y, double z)
			{ return Point{x * s - 16, compact ? std::max(-16., y * s) : y * s, z}; };
			m.quad(p(-15, 33, 110), p(15, 33, 110), p(15, 33, 114), p(-15, 33, 114), 159);
			m.quad(p(-15, 0, 114), p(15, 0, 114), p(15, 33, 114), p(-15, 33, 114),
			       s > 0 ? f.front : back);
			m.quad(p(15, -33, 110), p(15, 33, 110), p(15, 33, 114), p(15, -33, 114), 158);
			m.quad(p(-15, 0, 110), p(15, 0, 110), p(15, 33, 110), p(-15, 33, 110), 159);
			for (int y : {-9, 4})
				m.quad(p(14.1, y, 42), p(14.1, y + 5, 42), p(14.1, y + 5, 110), p(14.1, y, 110),
				       11);
			m.frustum(-16, 0, 1, 135, -16, s * 9, .55, 144, 21, 17);
		}
		m.frustum(-16, 0, 15, 114, -16, 0, 15, 132, walls, f.front);
		m.frustum(-16, 0, 4, 132, -16, 0, 3, 136, 20, 17);
		if (compact)
			for (auto &q : m.quads)
				for (auto &p : q.points)
					p.y -= 16;
		return;
	}
	if (type == 706)
	{
		Rows padded;
		for (auto &r : rows)
			padded.push_back({r[0], 0, r[1], 0});
		auto view = composite(padded, 2);
		Facade f(view, 48, 136);
		double profile[][2] = {{9, 11},  {27, 11}, {28, 11.5}, {29, 11}, {62, 11}, {63, 11.5},
		                       {64, 11}, {74, 11}, {97, 14},   {99, 14}, {99, 12}, {95, 12}};
		auto pt = [](int j, double r, double z)
		{ return Point{r * cos(j * pi / 12), r * 1.17 * sin(j * pi / 12), z}; };
		Paint paint = [&](double x, double y, double h)
		{ return view(clamp(46 + (x - y) * .76, 33., 58.), 136 + (x + y) * .5 - h); };
		for (int i = 0; i < 24; i++)
		{
			for (int j = 1; j < 12; j++)
			{
				auto [z, r] = profile[j - 1];
				auto [Z, R] = profile[j];
				Paint color = j == 9 || j == 10  ? 16
				              : j == 11          ? 26
				              : j == 8           ? (i % 6 ? 85 : 87)
				              : j == 2 || j == 5 ? 108
				                                 : paint;
				m.quad(pt(i, r, z), pt(i + 1, r, z), pt(i + 1, R, Z), pt(i, R, Z), color,
				       .88 + .12 * sin(i * pi / 12));
			}
			m.quad({0, 0, 95}, pt(i, 12, 95), pt(i + 1, 12, 95), {0, 0, 95}, f.front);
		}
		for (int s : {-1, 1})
		{
			auto p = [&](int x, int y, int z) { return Point{x * s, y * s, z}; };
			m.quad(p(-16, 27, 0), p(16, 27, 0), p(16, 27, 10), p(-16, 27, 10), 24);
			m.quad(p(16, -27, 0), p(16, 27, 0), p(16, 27, 10), p(16, -27, 10), 147);
			m.quad(p(-16, 0, 10), p(16, 0, 10), p(16, 27, 10), p(-16, 27, 10),
			       s > 0 ? f.front : f.back);
			m.frustum(0, 23 * s, 3, 10, 0, 13 * s, 2, 42, {123, 75, 68, 69});
			m.frustum(12 * s, 0, 1, 10, 14 * s, 0, 1, 100, {75, 71, 67, 69});
		}
		m.quad({-14, -1, 100}, {14, -1, 100}, {14, 1, 100}, {-14, 1, 100}, 68);
		return;
	}
	auto view = composite(rows, type == 889 ? 1 : 2);
	if (type == 656)
	{
		int h = 16 * rows.size();
		Facade f(view, 80, h + 24);
		Paint back = [&](double x, double y, double z) { return f.front.project(-10 - x, -y, z); };
		for (int s : {1, -1})
		{
			auto p = [&](int x, int y, int z) { return Point{s * (x + 5) - 5, s * y, z}; };
			auto &paint = s > 0 ? f.front : back;
			m.quad(p(-30, 15, 0), p(20, 15, 0), p(20, 15, h - 23), p(-30, 15, h - 23), paint);
			m.quad(p(20, 15, 0), p(20, -15, 0), p(20, -15, h - 23), p(20, 15, h - 23), paint);
		}
		int fins[] = {-30, -19, -7, 6, 20};
		for (int i = 0; i < 5; i++)
		{
			int x = fins[i], top = h - (i == 0 || i == 4 ? 8 : 1);
			for (int j = 0; j < 12; j++)
			{
				double y = -16 + j * 32. / 12, Y = y + 32. / 12, z = top - 6 * y * y / 256,
				       Z = top - 6 * Y * Y / 256;
				for (int d : {-1, 1})
					m.quad({x + d, y, h - 23}, {x + d, Y, h - 23}, {x + d, Y, Z}, {x + d, y, z},
					       [&](double, double v, double a)
					       { return view(80 + x - d * v, h + 24 + (x + d * v) * .5 - a); });
				m.quad({x - 1, y, z}, {x + 1, y, z}, {x + 1, Y, Z}, {x - 1, Y, Z}, 17);
			}
			for (int y : {-16, 16})
				m.quad({x - 1, y, h - 23}, {x + 1, y, h - 23}, {x + 1, y, top - 6},
				       {x - 1, y, top - 6}, 19);
			if (i < 4)
			{
				int X = fins[i + 1];
				m.quad({x, -15, h - 23}, {X, -15, h - 23}, {X, 15, h - 23}, {x, 15, h - 23}, 131);
			}
		}
		return;
	}
	for (int k = 0; k < 4; k++)
	{
		auto p = [&](double x, double y, double z) { return rotate(x, y, z, k); };
		if (type == 889)
		{
			auto pt = [&](int i, int r, int z)
			{ return p(r * cos(i * pi / 16), r * sin(i * pi / 16), z); };
			int profile[][2] = {{0, 12},  {14, 12}, {16, 14}, {18, 14}, {20, 10},
			                    {45, 10}, {48, 12}, {50, 12}, {52, 9},  {69, 9},
			                    {71, 12}, {73, 12}, {76, 9},  {81, 8},  {83, 9},
			                    {84, 9},  {89, 7},  {95, 2},  {96, 0}};
			Paint paint = [&](double x, double y, double h)
			{
				auto a = turn(x, y, -k);
				return view(34 + (a.x - a.y) * .83, 112 + (a.x + a.y) * .5 - h);
			};
			double light[] = {1, .94, .84, .93};
			for (int i = 0; i < 8; i++)
				for (int j = 1; j < 19; j++)
				{
					auto [z, r] = profile[j - 1];
					auto [Z, R] = profile[j];
					Paint surface = Z >= 89                                    ? (i < 4 ? 207 : 209)
					                : Z == 18 || Z == 50 || Z == 73 || Z == 84 ? 32
					                                                           : paint;
					m.quad(pt(i, r, z), pt(i + 1, r, z), pt(i + 1, R, Z), pt(i, R, Z), surface,
					       light[k]);
				}
			int outline[][2] = {{0, 15}, {12, 16}, {55, 16}, {65, 14}, {72, 11}, {79, 6}};
			for (int j = 1; j < 6; j++)
			{
				auto [z, r] = outline[j - 1];
				auto [Z, R] = outline[j];
				for (int d : {-1, 1})
				{
					m.quad(p(5, 3 * d, z), p(r, 3 * d, z), p(R, 3 * d, Z), p(5, 3 * d, Z),
					       d < 0 ? 109 : 108);
					m.quad(p(r, 3 * d, z), p(r + 1, 0, z), p(R + 1, 0, Z), p(R, 3 * d, Z),
					       j > 3 ? 106 : 109, d < 0 ? .86 : 1);
				}
			}
			continue;
		}
		int profile[][2] = {{0, 22},  {55, 22},  {58, 21},  {60, 20}, {61, 27},
		                    {65, 27}, {106, 23}, {111, 22}, {112, 20}};
		Paint skin = [&](double x, double y, double h)
		{
			auto a = turn(x, y, -k);
			return view(64 + clamp((a.x - a.y) * .88, -25., 25.),
			            clamp(169 + (a.x + a.y) / 2 - h, 54., 162.));
		};
		auto corner = [&](int r, int z, int j)
		{ return p(r * (.51 + .49 * cos(j * pi / 16)), r * (.51 + .49 * sin(j * pi / 16)), z); };
		double light[] = {1, .94, .89, .93};
		for (int i = 1; i < 9; i++)
		{
			auto [z, r] = profile[i - 1];
			auto [Z, R] = profile[i];
			for (int j = 0; j < 8; j++)
			{
				m.quad(corner(r, z, j), corner(r, z, j + 1), corner(R, Z, j + 1), corner(R, Z, j),
				       Z >= 111  ? 69
				       : Z == 61 ? 74
				                 : skin,
				       (.87 + .13 * sin(j * pi / 8)) * light[k]);
				if (Z == 112)
					m.quad({0, 0, Z}, corner(R, Z, j), corner(R, Z, j + 1), {0, 0, Z}, 68);
			}
			for (int s : {-1, 1})
			{
				Paint panel = [&](double x, double y, double h)
				{
					return view(64 + s * (16 - std::min(std::abs(x), std::abs(y)) * .8),
					            clamp(166 - h, 54., 160.));
				};
				m.quad(p(r, 0, z), p(r, .51 * r * s, z), p(R, .51 * R * s, Z), p(R, 0, Z),
				       Z > 106 ? 69 : panel, .94);
				m.quad(p(r + .3, 0, z), p(r + .3, 1.2 * s, z), p(R + .3, 1.2 * s, Z),
				       p(R + .3, 0, Z), s < 0 ? 108 : 106);
				if (Z == 112)
					m.quad({0, 0, Z}, p(R, 0, Z), p(R, .51 * R * s, Z), {0, 0, Z}, 68);
			}
		}
		auto leaf = [&](int i, int j)
		{
			double a = i * .1, b = j * pi / 6, w = 8 * sin(pi * a);
			return p(26 * a, w * cos(b), 110 + 17 * a + w * .72 * sin(b));
		};
		int color[] = {108, 106, 104, 105, 106, 107, 108, 109, 110, 110, 109, 108};
		double gain[] = {1, 1.05, .89, .95};
		for (int i = 0; i < 10; i++)
			for (int j = 0; j < 12; j++)
				m.quad(leaf(i, j), leaf(i + 1, j), leaf(i + 1, j + 1), leaf(i, j + 1), color[j],
				       gain[k]);
	}
	if (type == 417)
		m.frustum(0, 0, 12, 0, 0, 0, 12, 112, 73, 68);
}

void Builder::building(Model &m, const Rows &rows, int type)
{
	switch (type)
	{
		case 694:
			twinPlant(m, rows);
			break;
		case 257:
		{
			int n = rows.front().size() / 2;
			Rows padded(rows.size(), std::vector<int>(n * n));
			for (size_t z = 0; z < rows.size(); z++)
				for (int i = 0; i < n; i++)
					std::copy_n(rows[z].begin() + 2 * i, 2, padded[z].begin() + n * i);
			pitched(m, {{-32, 30}, {-27, 34}, {-16, 40}, {0, 44}, {16, 40}, {27, 34}, {32, 30}},
			        16 * n, {composite(padded, n), 32. + 16 * n, 64. + 8 * n});
			break;
		}
		case 234:
		{
			Facade f{composite(rows, 2), 64, 64};
			m.frustum(0, 0, 26, 0, 0, 0, 26, 33, f.walls);
			m.frustum(0, 0, 28, 33, 0, 0, 28, 34, f.walls);
			m.frustum(0, 0, 28, 34, 0, 0, 0, 40, f.walls);
			for (int y : {-16, 16})
				m.frustum(3, y, 7, 35, 3, y, 5, 40, 19, 17);
			break;
		}
		case 268:
			whiteHall(m, 16 * int(rows.size()) - 20);
			break;
		case 281:
			steppedHall(m, {composite(rows, 3), 112, 72});
			break;
		case 301:
			smallHangar(m, {composite(rows, 3), 96, 96});
			break;
		case 782:
			largeHangar(m, {composite(rows, 4), 128, 144});
			break;
		case 350:
			terminal(m, {composite(rows, 4), 144, 104});
			break;
		case 639:
			pitched(m,
			        {{-37, 26},
			         {-25, 26},
			         {-24, 29},
			         {-13, 32},
			         {0, 33},
			         {13, 32},
			         {24, 29},
			         {25, 26},
			         {37, 26}},
			        16, {composite({{634, 633, 632}, {639, 638, 636}}, 3), 139, 69.5});
			for (auto &q : m.quads)
				for (auto &p : q.points)
					p.x += 11;
			break;
		case 654:
		{
			Facade f{composite(rows, 2), 80, 56};
			auto canopy = composite({{634, 633, 632}, {639, 638, 636}}, 3);
			for (int s : {-1, 1})
			{
				int x = 32 * s, y = 16 * s;
				m.quad({x, -16, 0}, {x, 16, 0}, {x, 16, 32}, {x, -16, 32},
				       s > 0 ? f.front : f.back);
				m.quad({-32, y, 0}, {32, y, 0}, {32, y, 32}, {-32, y, 32},
				       [&](double a, double, double h)
				       { return canopy(123 + s * a, 77 + s * a * .5 - h); });
			}
			m.quad({-32, -16, 32}, {32, -16, 32}, {32, 16, 32}, {-32, 16, 32}, 133);
			break;
		}
		case 655:
			m.frustum(0, 0, 15, 0, 0, 0, 15, 12, {135, 133, 131, 135}, 131);
			for (int x = -12; x <= 12; x += 4)
			{
				m.quad({x, -14, 12}, {x + 2, -14, 12}, {x + 2, 14, 12}, {x, 14, 12}, 135);
				m.quad({x, -15.1, 3}, {x + 2, -15.1, 3}, {x + 2, -15.1, 10}, {x, -15.1, 10}, 130);
			}
			break;
		case 889:
		case 417:
		case 612:
		case 656:
		case 706:
			tower(m, rows, type);
			break;
		default:
			if (type >= 909)
				gallery(m, type);
			else if (type == 144 || type == 145 || type == 160 || type == 896 || type == 897 ||
			         type == 899 || type == 900 || type == 206)
				rooftop(m, type, {stack({type}), 32, 32});
			else
				architecture(m, rows, type);
	}
}

void Builder::buildings()
{
	// Identify complete assemblies by tile runs. Leave damaged or partial modules as voxels.
	std::map<Rows, sp<Model>> patterns;
	bool districtPass = false;
	auto rebuild = [&](int type, int p, int n, int m, int h, int low = 0, int high = 0) -> bool
	{
		if (p < 10000 || p % 100 + n > 100 || p / 100 % 100 + m > 100 || p / 10000 + h > 10)
			return false;
		Rows rows(h);
		std::vector<int> cells;
		auto include = [&](int v, int z)
		{
			bool debris = v >= 356 && v <= 369, part = v >= low && v <= high;
			switch (type)
			{
				case 232:
				case 350:
				case 478:
				case 484:
				case 639:
				case 824:
				case 466:
				case 552:
				case 354:
					return part;
				case 516:
					return part && v != 509;
				case 393:
				case 397:
					return v == 356 || v == 357 || part;
				case 244:
					return !z || v != 0;
				case 401:
					return part || (v >= 468 && v <= 473);
				case 504:
					return debris || (part && v != 506);
				case 319:
					return v == 363 || (part && mesh.tiles[v].general);
				case 781:
					return (part && v != 776) || (!z && debris);
				default:
					return debris || part;
			}
		};
		for (int z = 0; z < h; z++)
			for (int y = 0; y < m; y++)
				for (int x = 0; x < n; x++)
				{
					int q = p + x + 100 * y + 10000 * z, v = tile(q);
					if (low && !include(v, z))
					{
						rows[z].push_back(0);
						continue;
					}
					if (!v || scene.parts[q] != Part::Original)
						return false;
					cells.push_back(q);
					rows[z].push_back(v);
				}
		if (cells.empty())
			return false;
		auto &model = patterns[rows];
		if (!model)
		{
			model = mksp<Model>();
			if (districtPass)
				district(*model, rows, type);
			else
				building(*model, rows, type);
			// The parts of the Space Port's lot are smooth, not masonry.
			clad(*model,
			     !districtPass && (type == 478 || type == 484 || type == 497 || type == 506));
		}
		auto &item = place(model, p, 0, 0, 16 * std::hypot(n, m) + 2, Part::Rebuilt);
		item.center += Point{16 * (n - 1), 16 * (m - 1), 0};
		for (int q : cells)
			scene.parts[q] = Part::Rebuilt;
		return true;
	};
	for (int p = 10000; p < 100000; p++)
	{
		int t = tile(p);
		if (!t || scene.parts[p] != Part::Original)
			continue;
		auto at = [&](int d) { return tile(p + d); };
		if (t == 140 || t == 141 || (t >= 143 && t <= 145) || (t >= 148 && t <= 151) || t == 153 ||
		    t == 154 || t == 155 || t == 158 || (t >= 160 && t <= 168) || (t >= 197 && t <= 208) ||
		    (t >= 890 && t <= 932))
			rebuild(t, p, 1, 1, 1);
		if (t == 889 && at(10000) == 888 && at(20000) == 887 && at(30000) == 886 &&
		    at(40000) == 885 && at(50000) == 884)
			rebuild(t, p, 1, 1, 6);
		if (t == 257 && at(1) == 258)
		{
			int q = p + 100;
			while (tile(q) == 255 && tile(q + 1) == 256)
				q += 100;
			if (tile(q) == 253 && tile(q + 1) == 254)
				rebuild(t, p - 20000, 2, 1 + (q - p) / 100, 3);
		}
		if (t == 234 && at(1) == 235 && at(100) == 233 && at(101) == 236)
			rebuild(t, p - 10000, 2, 2, 2);
		if (t == 417 && at(1) == 416 && at(100) == 415 && at(101) == 414 && at(-70000) == 441)
			rebuild(t, p - 70000, 2, 2, 8);
		if (t == 364 && at(2) == 313 && at(20001) == 301 && at(20201) == 299)
			rebuild(301, p, 3, 3, 3, 299, 313);
		if (t == 365 && at(3) == 823 && at(30000) == 782 && at(40203) == 793)
			rebuild(782, p, 4, 4, 5, 782, 823);
		if (t == 359 && at(2) == 287 && at(10101) == 281)
			rebuild(281, p, 3, 2, 2, 280, 287);
		if (t == 340 && at(3) == 343 && at(-19997) == 353)
			rebuild(350, p - 20000, 4, 3, 3, 340, 357);
		if (t == 612 && at(-10000) == 614)
		{
			int rear = at(-10100) == 615;
			rebuild(t, p - 80000 - 100 * rear, 2, 2 + rear, 9, 612, 631);
		}
		if (t == 706 && at(100) == 705 && at(60000) == 716)
			rebuild(t, p, 1, 2, 7);
		if (t == 694 && at(201) == 686 && at(301) == 684)
		{
			int n = 4;
			while (at(100 * n + 1) == 684)
				n++;
			if (at(100 * n + 1) == 673 && at(100 * n + 20001) == 676)
				rebuild(t, p - 20000, 3, n + 3, 5, 657, 702);
		}
		if (t == 655 && at(1) == 654)
			rebuild(t, p, 1, 1, 1);
		if (t == 654 && at(1) == 635 && at(10000) == 640 && at(10001) == 637)
			rebuild(t, p, 2, 1, 2);
		if (t == 634 && !at(10000) && at(10001) == 638 && at(10002) == 636)
			rebuild(639, p, 3, 1, 2, 632, 638);
		if (t == 639 && at(1) == 638 && at(2) == 636)
		{
			if (at(-10000) == 634)
				rebuild(t, p - 10000, 3, 1, 2);
			else if (!at(-10000) && at(-9999) == 633 && at(-9998) == 632 && rebuild(t, p, 3, 1, 1))
			{
				scene.instances.back().center.z -= 16;
				scene.parts[p - 9999] = scene.parts[p - 9998] = Part::Rebuilt;
			}
		}
		if (t == 656 && at(1) == 641)
			for (int h : {5, 7})
				if (at(10000 * (h - 1)) == 652 && at(10000 * (h - 1) + 1) == 653)
					rebuild(t, p, 2, 1, h);
	}
	// Trace the copper edge first: adjacent beds may touch on any side.
	auto bed = [&](int p)
	{
		int x = p % 100, y = p / 100 % 100, n = 2;
		while (x + n <= 100 && tile(p + n - 1) == 247)
			n++;
		if (x + n > 100 || tile(p + n - 1) != 248)
			return;
		auto row = [&](int q, int left, int mid, int right)
		{
			if (tile(q) != left || tile(q + n - 1) != right)
				return false;
			for (int i = 1; i < n - 1; i++)
				if (tile(q + i) != mid)
					return false;
			return true;
		};
		if (!row(p + 10000, 0, 0, 0))
			return;
		int m = 1;
		while (m <= y && tile(p - 100 * m) == 249)
		{
			int q = p - 100 * m;
			if (!row(q, 249, 250, 251) || !row(q + 10000, 243, 242, 240))
				return;
			m++;
		}
		if (m == 1)
			return;
		int back = p - 100 * m;
		if (m <= y && row(back, 364, 363, 252) && row(back + 10000, 244, 245, 241))
			m++;
		else if (m <= y && (!row(back, 0, 0, 0) || !row(back + 10000, 0, 0, 0)))
			return;
		rebuild(244, p - 100 * (m - 1), n, m, 2, 240, 252);
	};
	// The large assemblies follow the smaller panels in the shared texture atlas.
	for (int p = 10000; p < 100000; p++)
	{
		int t = tile(p);
		if (!t || scene.parts[p] != Part::Original)
			continue;
		auto at = [&](int d) { return tile(p + d); };
		if ((t >= 134 && t <= 139) || t == 497 || t == 506 || t == 498 || t == 509)
			rebuild(t, p, 1, 1, 1);
		if (t == 357 && at(10000) == 356 && at(1) == 139 && at(10001) == 135)
			rebuild(t, p, 1, 1, 2);
		if ((t == 484 || t == 486 || t == 487 || t == 488 || t == 492 || t == 494 || t == 495 ||
		     t == 496) &&
		    at(10000) >= 481 && at(10000) <= 493)
			rebuild(484, p, t == 484 ? 2 : 1, 1, 2, 481, 496);
		if (t == 478 && at(100) == 477 && at(20000) == 474)
		{
			rebuild(t, p, 1, 2, 3, 474, 478);
			if (footprints[p % 10000])
				aprons.insert(apron(p - 10000));
		}
		if (t == 504 && at(7) == 516 && at(60002) == 518 && at(60105) == 527)
			rebuild(t, p, 8, 2, 7, 498, 564);
		if (t == 246)
			bed(p);
		if (t == 365 && at(2) == 278)
		{
			int q = p + 10000;
			while (tile(q) == 270 && tile(q + 102) == 273)
				q += 10000;
			if (tile(q + 1) == 268 && tile(q + 101) == 267)
				rebuild(268, p, 3, 2, 1 + (q - p) / 10000, 267, 278);
		}
		if (t == 232 && at(2) == 231 && at(10001) == 227)
			rebuild(t, p, 3, 1, 2, 227, 232);
		if (t == 401 && at(1) == 402 && at(10001) == 399 && at(-50000) == 470)
		{
			int h = 7;
			while (at(10000 * (h - 5)) == 398)
				h++;
			rebuild(t, p - 50000, 3, 1, h, 398, 412);
		}
		if (t == 336 && at(10001) == 331 && at(20301) == 320)
			rebuild(319, p - 1, 3, 4, 3, 314, 339);
		if (t == 781 && at(497) == 770 && at(40299) == 751)
			rebuild(t, p - 4, 5, 7, 5, 751, 781);
		if (t == 719 && at(2) == 721 && at(-49898) == 749)
			rebuild(t, p - 50100, 3, 3, 6, 719, 750);
		if (t == 362 && at(302) == 394 && at(30201) == 370)
			rebuild(t, p, 3, 4, 4, 370, 397);
	}
	districtPass = true;
	for (int p = 10000; p < 100000; p++)
	{
		int t = tile(p);
		if (t == 824 && tile(p - 202) == 832)
		{
			int h = 1;
			while (tile(p + 10000 * h) == 835)
				h++;
			if (tile(p + 10000 * (h + 3)) == 868 && domeCount < atlasWidth / 256)
				rebuild(t, p - 302, 4, 4, h + 4, 824, 874);
		}
		if (t == 466 && tile(p + 10000) == 441)
			rebuild(t, p - 101, 4, 4, 3, 442, 466);
	}
	for (int p = 10000; p < 100000; p++)
	{
		int t = tile(p);
		if (!t || scene.parts[p] != Part::Original)
			continue;
		if (t == 889 || t == 887 || t == 885)
		{
			int q = p + 10000;
			while (tile(q) >= 884 && tile(q) <= 889)
				q += 10000;
			if (tile(q - 10000) == 884 || tile(q - 10000) == 885)
				rebuild(t, p, 1, 1, (q - p) / 10000);
		}
		if ((t == 393 && tile(p + 300) == 392) || (t == 397 && tile(p + 300) == 394))
			rebuild(t, p, 1, 4, 4, 370, 397);
		if (t == 688 && tile(p + 20000) == 694)
		{
			int q = p + 301;
			while (tile(q) == 678)
				q += 300;
			if (tile(q) == 659)
				rebuild(t, p, 3, 1 + (q - p - 1) / 100, tile(q + 39800) == 676 ? 5 : 4, 657, 702);
		}
		if (t == 516 && tile(p + 60000) == 507)
			rebuild(t, p, 1, 2, 7, 507, 516);
		if (t == 552 && tile(p + 1) == 559)
		{
			int q = p + 1;
			while (tile(q) == 559 && tile(q + 3) == 562)
				q += 4;
			if (tile(q) == 563)
				rebuild(t, p, q - p + 1, 1, 7, 517, 563);
		}
		if (t == 354 && tile(p + 1) == 355)
		{
			if (tile(p - 100) == 351 && scene.parts[p - 100] == Part::Original)
				rebuild(t, p - 100, 2, 2, 2, 344, 355);
			else
				rebuild(t, p, 2, 1, 1);
		}
		if (t == 590 && tile(p + 10000) == 585)
			rebuild(t, p, 1, 1, 2);
	}
	// Single-tile details must not claim cells needed by the assemblies above.
	for (int p = 10000; p < 100000; p++)
	{
		int t = tile(p);
		if (t <= 133 || scene.parts[p] != Part::Original || !mesh.tiles[t].building)
			continue;
		constexpr int cells[] = {195, 196, 146, 147, 156, 157, 481, 483, 489, 491, 400,
		                         409, 142, 159, 226, 413, 469, 607, 717, 718, 751};
		if (std::find(std::begin(cells), std::end(cells), t) != std::end(cells))
			rebuild(t, p, 1, 1, 1);
		auto plinth = [](int v) { return v == 356 || v == 357 || v == 363; };
		if (plinth(t))
		{
			int q = p + 10000;
			while (plinth(tile(q)) && scene.parts[q] == Part::Original)
				q += 10000;
			rebuild(t, p, 1, 1, (q - p) / 10000);
		}
	}
}
} // namespace OpenApoc::City3D
