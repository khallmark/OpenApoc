#include "game/ui/tileview/citymesh.h"

namespace OpenApoc::City3D
{
namespace
{
const Point depth{0, 0, 2};
struct Pavement
{
	Sheet sheet;
	Vec2<float> operator()(double s, double w) const
	{
		return sheet(8 + 4 * s, sheet.h / 2 + 4 * w);
	}
};

void girder(Model &m, Sheet trim, Point a, Point b, double start = 0, double end = 8)
{
	auto rib = [&](double u, int v) { return trim(8 + 16 * u, 8 + 16 * v); };
	m.quads.push_back({{a, b, b - depth, a - depth},
	                   {rib(start, 0), rib(end, 0), rib(end, 1), rib(start, 1)},
	                   1,
	                   -1});
}

void bridge(Model &m, int t, Pavement road, Pavement straight, Sheet trim)
{
	bool bend = t == 39, bank = t == 52, ramp = t == 54 || t == 55,
	     vertical = t == 32 || t == 34 || t == 55;
	auto point = [&](double s, double w)
	{
		if (bend)
		{
			double a = (s + 16) * pi / 64;
			return Point{(16 + w) * cos(a) - 16, (16 + w) * sin(a) - 16, 2};
		}
		double z = bank ? 10 - s / 2 : 2;
		if (ramp)
		{
			// Ease the first and last six units, retaining a 16-unit rise overall.
			double d = 16 - std::abs(s), rise = (d < 6 ? d * d / 12 : d - 3) * 16 / 26;
			z = s < 0 ? 18 - rise : 2 + rise;
		}
		return Point{vertical ? w : s, vertical ? s : w, z};
	};
	if (bank)
		m.quad({-16, -16, 16}, {16, -16, 0}, {16, 16, 0}, {-16, 16, 16},
		       [](double x, double y, double z)
		       { return tileUV(60, 32 + x - y, 32 + (x + y) / 2 - z); });
	int steps = bend ? 24 : ramp ? 32 : 4;
	for (int i = 0; i < steps; i++)
	{
		double s = 32. * i / steps - 16, S = 32. * (i + 1) / steps - 16;
		auto paint = [&](double x, double y, double)
		{
			if (!bend)
				return vertical ? straight(16 - y, x) : straight(16 + x, y);
			return road(48 * atan2(y + 16, x + 16) / pi - 8 * (i / 8),
			            std::hypot(x + 16, y + 16) - 16);
		};
		auto lane = [&](int l, int r)
		{ m.quad(point(s, l), point(S, l), point(S, r), point(s, r), paint); };
		if (bend)
		{
			lane(-11, -2);
			lane(-2, 2);
			lane(2, 11);
		}
		else
			lane(-11, 11);
		if (!bank)
			m.quad(point(s, -11) - depth, point(S, -11) - depth, point(S, 11) - depth,
			       point(s, 11) - depth, 86);
		for (int w : {-11, 11})
		{
			double ribs = bend ? std::round((16 + w) * pi / 8) : 8;
			girder(m, trim, point(s, w), point(S, w), ribs * i / steps, ribs * (i + 1) / steps);
		}
	}
}

// Keep the stripe on a circular arc, fanning just the sidewalk out to the square edge.
void streetBend(Model &m, Pavement paint)
{
	auto arc = [](int i, int r)
	{ return Point{r * cos(i * pi / 48) - 16, r * sin(i * pi / 48) - 16, 2}; };
	auto edge = [](int i)
	{ return i <= 12 ? Point{16, 32. * i / 12 - 16, 2} : Point{16 - 32. * (i - 12) / 12, 16, 2}; };
	for (int i = 0; i < 24; i++)
	{
		int j = i + 1;
		m.quads.push_back({{arc(i, 0), arc(i, 5), arc(j, 5), arc(j, 0)},
		                   {paint(4, -16), paint(i / 3., -11), paint(j / 3., -11), paint(4, -16)},
		                   1,
		                   -1});
		for (auto [r, R] : {std::pair{5, 14}, std::pair{14, 18}, std::pair{18, 27}})
			m.quads.push_back(
			    {{arc(i, r), arc(i, R), arc(j, R), arc(j, r)},
			     {paint(i, r - 16), paint(i, R - 16), paint(j, R - 16), paint(j, r - 16)},
			     1,
			     -1});
		double u = (i % 12) * 8 / 3., v = u + 8 / 3.;
		m.quads.push_back({{arc(i, 27), edge(i), edge(j), arc(j, 27)},
		                   {paint(u, 11), paint(u, 16), paint(v, 16), paint(v, 11)},
		                   1,
		                   -1});
	}
}

enum class Kind
{
	Deck,
	Straight,
	Tee,
	Cross
};
} // namespace

void Builder::roads()
{
	// Draw the stripes in road coordinates over unmarked asphalt from the source sprites.
	auto pavement = [&](Kind kind, bool worn = false)
	{
		bool deck = kind == Kind::Deck;
		auto sheetData = sheet(deck ? 48 : 144, deck ? 104 : 144);
		auto weathered = [&](int x, int y) { return sprite(178, 32 + x - y, 16 + (x + y) / 2); };
		auto sidewalk = [&](double s, double d)
		{
			if (deck || d < 11)
				return worn ? 87 : 26;
			double joint = std::min(16 - d, std::abs(s - 8 * std::round(s / 8)));
			if (joint < .375)
				return worn ? 195 : 24;
			if (d < 11.5 || joint < .75)
				return worn ? 85 : 21;
			return worn ? weathered(int(s + 2) % 24, 24 + int(d - 11) % 5) : 22;
		};
		auto entry = [](double x, double y)
		{
			return (x < 1 && y > 12 && y < 15) ||
			       (std::abs(y - 10) < .75 && x < 10 && std::abs(x - 4 * std::round(x / 4)) < 1);
		};
		auto mark = [&](double s, double w)
		{
			double x = std::abs(s - 16), y = std::abs(w);
			bool stripe = y < 1 && std::abs(fmod(s + 8, 8) - 4) < 3;
			if (deck || kind == Kind::Straight || (kind == Kind::Tee && w >= 0))
			{
				if (y >= 10.25)
					return sidewalk(s, y);
			}
			else
			{
				double d = 13 - std::hypot(std::max(0., 13 - x), std::max(0., 13 - y));
				if (d >= 10.25)
					return sidewalk(std::max(x, y), d);
				stripe = entry(x, y) || (kind == Kind::Cross ? entry(y, x) : stripe);
			}
			if (stripe)
				return worn ? 73 : 139;
			return worn ? weathered(int(s + 8) % 24, 6 + int(y) % 4) : 0;
		};
		for (int j = 0; j < sheetData.h; j++)
			for (int i = 0; i < sheetData.w; i++)
			{
				double x = (i + .5 - 8) / 4, y = (j + .5 - sheetData.h / 2) / 4;
				int c = mark(x, y);
				if (!c)
				{
					double a = fmod(x * 2 + 8, 8) - 4, b = fmod(y * 2 + 40, 4) - 7;
					c = sprite(14, floor(32 + a - b), floor(30 + (a + b) / 2));
				}
				pixel(sheetData.x + i, sheetData.y + j) = c;
			}
		return Pavement{sheetData};
	};
	auto road = pavement(Kind::Deck), straight = pavement(Kind::Straight),
	     oldStraight = pavement(Kind::Straight, true);
	auto tee = pavement(Kind::Tee), crossing = pavement(Kind::Cross),
	     oldTee = pavement(Kind::Tee, true);
	// Sprite 52 contains one four-pixel rib. Repeat it to cover the longest outer turn.
	auto trim = sheet(192, 32);
	for (int j = 0; j < trim.h; j++)
		for (int i = 0; i < trim.w; i++)
		{
			int u = 4 + ((i + 8) / 4) % 4;
			pixel(trim.x + i, trim.y + j) = sprite(52, u, u + 7 + clamp((j - 8) / 4, 0, 3));
		}
	std::map<int, sp<Model>> models;
	for (int p = 0; p < 100000; p++)
	{
		int t = tile(p), k = 0;
		if (t == 40 || t == 41)
		{
			k = t == 40 ? 2 : 1;
			t = 39;
		}
		if (t == 939 || t == 940)
		{
			k = 2;
			t = 1877 - t;
		}
		bool deck = t == 31 || t == 32 || t == 34 || t == 39 || t == 52 || t == 54 || t == 55;
		bool worn = t >= 178 && t <= 193;
		if (!deck && !worn && (t < 14 || t > 30) && (t < 43 || t > 51) && t != 937 && t != 938)
			continue;
		int id = worn ? t - 164 : (t >= 43 && t <= 47) ? t - 17 : t;
		bool bend = id >= 22 && id <= 25;
		if (bend)
			k = std::array<int, 4>{0, 2, 1, 3}[id - 22];
		auto &m = models[t];
		if (!m)
		{
			m = mksp<Model>();
			m->receiveShadows = true;
			if (deck)
				bridge(*m, t, road, straight, trim);
			else if (t < 937)
			{
				auto paint = worn ? oldStraight : straight;
				if (bend)
					streetBend(*m, paint);
				else
				{
					bool junction = id >= 26 && id <= 29;
					if (junction)
						paint = worn ? oldTee : tee;
					if (id == 30)
						paint = crossing;
					m->quad({-16, -16, 2}, {16, -16, 2}, {16, 16, 2}, {-16, 16, 2},
					        [&](double x, double y, double)
					        {
						        auto v = turn(x, y, junction ? id - 26 : id % 2);
						        return paint(v.x + 16, v.y);
					        });
				}
				for (int i = 0; i < 4; i++)
				{
					auto a = rotate(-16, -16, 2, i), b = rotate(16, -16, 2, i);
					if (t == 19 || (t >= 43 && !worn))
						girder(*m, trim, a, b);
					else
						m->quad(a, b, b - depth, a - depth, worn ? 87 : 26);
				}
				if (t == 19)
					for (int x : {-12, 12})
						for (int y : {-9, 9})
							m->frustum(x, y, 1.8, 2, x, y, 1.8, 16, {84, 85, 81, 79});
			}
			else
			{
				auto point = [&](int s, int w, int z)
				{ return t == 938 ? Point{w, s, z} : Point{s, w, z}; };
				m->quad(point(-16, -16, 18), point(16, -16, 2), point(16, 16, 2),
				        point(-16, 16, 18), [&](double x, double y, double)
				        { return t == 938 ? straight(y + 16, x) : straight(x + 16, y); });
				for (int w : {-16, 16})
					m->quad(point(-16, w, 0), point(16, w, 0), point(16, w, 2), point(-16, w, 18),
					        26);
			}
		}
		place(m, p, k);
	}
}
} // namespace OpenApoc::City3D
