#include "game/ui/tileview/citymesh.h"

namespace OpenApoc::City3D
{
namespace
{
void post(Model &m, double r, double lo, double hi)
{
	int metal[] = {87, 189, 75, 69, 71, 18, 75, 73, 18, 19, 69, 74, 75, 87, 194, 87};
	auto point = [&](int i, double z)
	{ return Point{r * cos(i * pi / 8), r * sin(i * pi / 8), z}; };
	for (int i = 0; i < 16; i++)
		m.quad(point(i, lo), point(i + 1, lo), point(i + 1, hi), point(i, hi), metal[i]);
}

void catwalk(Model &m, Sheet deck, int k)
{
	double w = k ? 8 : 6;
	auto at = [&](double u, double v, double z) { return rotate(u, v, z, k); };
	m.quad(at(-16, -w, 3), at(16, -w, 3), at(16, w, 3), at(-16, w, 3),
	       [&](double x, double y, double) { return deck(32 + x - y, 29 + (x + y) / 2); });
	m.quad(at(-16, -w, 0), at(16, -w, 0), at(16, w, 0), at(-16, w, 0), 87);
	for (double v : {-w, w})
	{
		m.quad(at(-16, v, 0), at(16, v, 0), at(16, v, 3), at(-16, v, 3), k ? 147 : 195);
		for (double u : {-15.6, 15.6})
		{
			auto p = at(u, v, 0);
			m.frustum(p.x, p.y, .42, 0, p.x, p.y, .42, 11, {87, 147, 195, 86}, 195);
		}
		auto h = [](double u) { return 6 + 5 * u * u / 256; };
		for (int u = -16; u < 16; u += 4)
		{
			int a = u + 4;
			m.quad(at(u, v, h(u)), at(a, v, h(a)), at(a, v, h(a) - .6), at(u, v, h(u) - .6), 87);
			m.quad(at(u, v - .32, h(u)), at(a, v - .32, h(a)), at(a, v + .32, h(a)),
			       at(u, v + .32, h(u)), k ? 147 : 195);
		}
	}
}

// Every tube socket ends at the same 28-point rim, including on transfer towers.
struct Tube
{
	int glass[2][2][9];
	void span(Model &m, int k, double start, double z = 0) const;
	void junction(Model &m, int ports) const;
	void transfer(Model &m, int code, Sheet skin) const;
};
void Tube::span(Model &m, int k, double start, double z) const
{
	const UV arc[] = {{0, 11.3},   {.8, 11.25}, {1.45, 11.1}, {2.35, 10.75}, {3.75, 9.8},
	                  {4.5, 8.25}, {4.8, 7.15}, {5, 6.4},     {5.1, 5.55},   {5.1, 4.55},
	                  {6, 4.55},   {6, 3.5},    {6, 2.4},     {4.6, .6},     {0, .6}};
	const UV hoop[] = {{0, 13.25},  {1, 13.2},  {2, 13},   {3.3, 12.7}, {4.8, 11.9},
	                   {5.8, 10.6}, {6.6, 9.4}, {7, 8.25}, {7.3, 7},    {7.5, 6},
	                   {7.5, 4.55}, {7.5, 4},   {6, 2.4},  {4.6, .6},   {0, .6}};
	int lit = k % 2;
	const int enamel[] = {68, lit ? 69 : 68, lit ? 71 : 73, lit ? 71 : 147, 87},
	          ring[] = {68, 68, 68, 69, 69, 71, 141, 71, 188, 190, 71, 72, 73, 74};
	double bands[] = {0, .65, start == 0 ? .9 : start, 15.1, 15.35, 16};
	auto rib = [](int i) { return i < 2 || i >= 4; };
	for (int side : {-1, 1})
	{
		bool front = side == (k < 2 ? 1 : -1);
		auto point = [&](int i, int j)
		{
			auto p = rib(i) ? hoop[j] : arc[j];
			return rotate(side * p.x, -bands[i], z + p.y, k);
		};
		for (int i = start == 0 ? 1 : 3; i < 6; i++)
			for (int j = 0; j < 14; j++)
			{
				int edge = j < 6 ? 71 : j < 8 ? 190 : j < 10 ? 141 : 86;
				int color = j < 9 ? glass[lit][front][j] : enamel[j - 9];
				if (rib(i - 1) != rib(i))
					color = rib(i - 1) == (k == 1 || k == 2) ? edge : 68;
				else if (rib(i))
					color = ring[j];
				m.quad(point(i - 1, j), point(i, j), point(i, j + 1), point(i - 1, j + 1), color,
				       front ? 1 : .94);
			}
	}
}

void Tube::junction(Model &m, int ports) const
{
	m.quad({-5.5, -5.5, 0}, {5.5, -5.5, 0}, {5.5, 5.5, 0}, {-5.5, 5.5, 0}, 147);
	m.frustum(0, 0, 8, 2.4, 0, 0, 8, 14, {71, 75, 71, 75});
	m.frustum(0, 0, 5.5, 0, 0, 0, 8, 2.4, {73, 87, 71, 75});
	for (int k = 0; k < 4; k++)
	{
		auto at = [&](double u, double d, double z) { return rotate(u, -d, z, k); };
		bool connected = ports & (1 << k);
		if (connected)
		{
			span(m, k, 8);
			auto edge = [&](double s, double d, double h) { return at(s * 7.55, d, h); };
			m.quad(edge(-1, 8, 4.7), edge(1, 8, 4.7), edge(1, 15, 4.7), edge(-1, 15, 4.7), 68);
			m.quad(edge(-1, 8, .4), edge(1, 8, .4), edge(1, 15, .4), edge(-1, 15, .4), 87);
			for (int s : {-1, 1})
				m.quad(edge(s, 8, .4), edge(s, 15, .4), edge(s, 15, 4.7), edge(s, 8, 4.7),
				       k % 2 ? 71 : 74);
			m.quad(edge(-1, 15, .4), edge(1, 15, .4), edge(1, 15, 4.7), edge(-1, 15, 4.7), 73);
		}
		UV profile[] = {{8, 3.7},      {12.4, 3.7},   {12.4, 10},  {12.1, 11.5},
		                {11.5, 12.45}, {10.6, 13.35}, {9.3, 13.8}, {8, 13.8}};
		int paint[][7] = {{9, 7, 7, 6, 7, 7, 8}, {133, 11, 11, 11, 10, 11, 11}},
		    frames[][4] = {{100, 100, 16, 188}, {194, 191, 190, 194}};
		auto &frame = frames[k % 2];
		for (int i = 1; i < 8; i++)
		{
			auto a = profile[i - 1], b = profile[i];
			m.quad(at(-7, a.x, a.y), at(7, a.x, a.y), at(7, b.x, b.y), at(-7, b.x, b.y),
			       paint[k % 2][i - 1]);
			for (int s : {-1, 1})
			{
				m.quad(at(s * 7, 8, 3.7), at(s * 7, a.x, a.y), at(s * 7, b.x, b.y),
				       at(s * 7, 8, 3.7), k % 2 ? 7 : 11);
				auto trim = [&](double u, UV p) { return at(s * u, p.x + .22, p.y + .15); };
				m.quad(trim(6.15, a), trim(7.25, a), trim(7.25, b), trim(6.15, b),
				       frame[i < 3 ? 1 : 2]);
				for (double u : {6.15, 7.25})
					m.quad(at(s * u, a.x, a.y), trim(u, a), trim(u, b), at(s * u, b.x, b.y),
					       frame[3]);
			}
		}
		auto rail = [&](double d, double h, int c)
		{
			m.quad(at(-7.25, d, h), at(7.25, d, h), at(7.25, d, h + 1.1), at(-7.25, d, h + 1.1), c);
			m.quad(at(-7.25, d, h + 1.1), at(7.25, d, h + 1.1), at(7.25, d - .5, h + 1.1),
			       at(-7.25, d - .5, h + 1.1), frame[2]);
		};
		rail(9.4, 13.2, frame[2]);
		if (!connected)
			rail(12.63, 3.6, frame[0]);
	}
	m.frustum(0, 0, 8, 13.4, 0, 0, 8.2, 14.8, {74, 99, 141, 74});
	m.frustum(0, 0, 8.2, 14.8, 0, 0, 8.2, 16, {71, 71, 67, 69}, 68);
	if (!(ports & 16))
	{
		m.frustum(0, 0, 5.9, 16, 0, 0, 5.6, 16.65, {9, 99, 7, 8});
		m.frustum(0, 0, 5.6, 16.65, 0, 0, .55, 21.1, {9, 10, 6, 7}, 7);
	}
}

void Tube::transfer(Model &m, int code, Sheet skin) const
{
	auto roof = [&](double x, double y, double) { return skin(32 + x - y, 15.7 + (x + y) * .48); };
	for (int k = 0; k < 4; k++)
	{
		auto at = [&](double u, double d, double h) { return rotate(u, -d, h, k); };
		auto panel = [&](double x, double y, double h)
		{
			double u = turn(x, y, -k).x * .75;
			return skin((k % 2 ? 47 : 17) - u, 70 + (k % 2 ? u : -u) * .5 - h);
		};
		auto corner = [&](double x, double y, double h)
		{
			auto p = turn(x, y, -k);
			return skin(32.5 - p.x - p.y, 75 - h);
		};
		double shade[] = {.91, 1, 1, .95};
		m.quad(at(-8, 13.5, 0), at(8, 13.5, 0), at(8, 13.5, 43), at(-8, 13.5, 43), panel, shade[k]);
		// Below the glazing only the tapered lamp should sample the gold tip.
		m.quad(at(8, 13.5, 7), at(13.5, 8, 7), at(13.5, 8, 43), at(8, 13.5, 43), corner, shade[k]);
		m.quad(at(8, 13.5, 0), at(13.5, 8, 0), at(13.5, 8, 7), at(8, 13.5, 7), 87, shade[k]);
		m.quad(at(10.75, 11.25, 4), at(11.25, 10.75, 4), at(12, 9.5, 7), at(9.5, 12, 7), corner,
		       shade[k]);
		for (int s : {-1, 1})
		{
			auto p = turn(s * 7.5, -13.75, k);
			double x = p.x, y = p.y;
			Sides metal = k % 2 ? Sides{87, 75, 159, 74} : Sides{159, 72, 71, 159};
			m.frustum(x, y, .88, 0, x, y, .88, 33, metal, 69);
			for (int h : {12, 24, 33})
				m.frustum(x, y, 1.1, h - 1, x, y, 1.1, h, {74, 69, 67, 71}, 68);
			m.frustum(x, y, .64, 33, x, y, .64, 43, metal);
		}
		for (int i = 0; i < 3; i++)
			if (code & (1 << (4 * i + k)))
				span(m, k, 13.4, 16 * i);
	}
	double rings[][3] = {{13.5, 8, 43},    {13.55, 8, 45.2}, {13.55, 8, 45.65},
	                     {10.9, 6, 45.65}, {10.9, 6, 46.85}, {10.6, 6.7, 48}};
	auto course = [&](int j, int i)
	{
		auto [r, a, h] = rings[j];
		return rotate(i % 2 ? a : r, i % 2 ? r : a, h, i / 2);
	};
	int colors[] = {0, 26, 22, 18, 27, 17};
	for (int i = 0; i < 8; i++)
	{
		int j = (i + 1) % 8;
		for (int b = 1; b < 6; b++)
			m.quad(course(b - 1, i), course(b - 1, j), course(b, j), course(b, i), colors[b]);
		m.quad(course(5, i), course(5, j), {0, 0, 48}, {0, 0, 48}, roof);
	}
	double lip[][3] = {{7.4, 2, 46}, {9.4, 3.5, 46}, {11.8, 3.5, 46}, {13.65, 2, 45.45}};
	for (int k = 0; k < 4; k++)
	{
		auto tab = [&](int i, int s, double d = 0)
		{
			auto [r, w, h] = lip[i];
			return rotate(r + s * w, r - s * w, h - d, k);
		};
		auto top = [&](double x, double y, double)
		{
			auto p = turn(x, y, -k);
			return skin(32 + p.x - p.y, 21.25 - (p.x + p.y) * .5);
		};
		for (int j = 1; j < 4; j++)
		{
			m.quad(tab(j - 1, -1), tab(j - 1, 1), tab(j, 1), tab(j, -1), top);
			for (int s : {-1, 1})
				m.quad(tab(j - 1, s), tab(j, s), tab(j, s, 1), tab(j - 1, s, 1), s > 0 ? 26 : 21);
			m.quad(tab(j - 1, -1, 1), tab(j - 1, 1, 1), tab(j, 1, 1), tab(j, -1, 1), 27);
		}
		m.quad(tab(3, -1), tab(3, 1), tab(3, 1, 1), tab(3, -1, 1), 22);
	}
}
} // namespace

void Builder::transit()
{
	// Original N/E/S/W/up/down sprite sockets, independent of game routing fixes.
	auto track = [](int t)
	{
		constexpr int ports[] = {5, 10, 48, 34, 33, 36, 40, 50, 49, 52, 56, 44, 35, 38, 41, 10};
		return t >= 72 && t <= 87 ? ports[t - 72] : 0;
	};
	auto incoming = [&](int p)
	{
		int mask = 0, step[] = {-100, 1, 100, -1};
		for (int k = 0; k < 4; k++)
			if (track(tile(p + step[k])) & (1 << ((k + 2) % 4)))
				mask |= 1 << k;
		return mask;
	};
	Tube tube;
	int stripes[][9] = {{15, 16, 17, 18, 20, 22, 23, 24, 26}, {14, 15, 16, 17, 19, 20, 21, 22, 23}},
	    back[][4] = {{16, 16, 14, 14}, {14, 13, 12, 12}};
	for (int k : {0, 1})
		for (int f : {0, 1})
			for (int j = 0; j < 9; j++)
				tube.glass[k][f][j] =
				    sprite(72 + k, k ? 20 : 42, !f && j < 4 ? back[k][j] : stripes[k][j]);
	auto skin = stack({90, 89, 88});
	sp<Model> walks[] = {mksp<Model>(), mksp<Model>()};
	for (int i : {0, 1})
		catwalk(*walks[i], stack({209 + i}), i);
	std::map<int, sp<Model>> stations, tracks, posts;
	for (int p = 0; p < 100000; p++)
	{
		int t = tile(p), above = tile(p + 10000);
		if (t == 209 || t == 210)
			place(walks[t - 209], p);
		else if (t == 90 && above == 89 && tile(p + 20000) == 88)
		{
			int code = incoming(p) | (incoming(p + 10000) << 4) | (incoming(p + 20000) << 8);
			auto &m = stations[code];
			if (!m)
			{
				m = mksp<Model>();
				tube.transfer(*m, code, skin);
				clad(*m);
			}
			place(m, p, 0, 3);
		}
		else if (track(t))
		{
			int ports = track(t) | incoming(p);
			auto &m = tracks[ports];
			if (!m)
			{
				m = mksp<Model>();
				if (ports == 5 || ports == 10)
				{
					int k = ports == 5 ? 0 : 1;
					tube.span(*m, k, 0);
					tube.span(*m, k + 2, 0);
				}
				else if (ports == 48)
					post(*m, 7, 0, 16);
				else
					tube.junction(*m, ports);
			}
			place(m, p);
		}
		else if (t >= 91 && t <= 93)
		{
			bool gap = !above && track(tile(p + 20000)), extended = tile(p - 10000) == 15,
			     stacked = above >= 91 && above <= 93;
			auto &m = posts[4 * gap + 2 * extended + stacked];
			if (!m)
			{
				m = mksp<Model>();
				post(*m, 4.5, extended ? -14 : 0, gap ? 32.6 : stacked ? 16 : 16.6);
			}
			place(m, p);
		}
	}
}
} // namespace OpenApoc::City3D
