#include "game/ui/tileview/citymesh.h"

namespace OpenApoc::City3D
{
namespace
{
struct Pavement
{
	Sheet sheet;
	Vec2<float> operator()(double s, double w) const
	{
		return sheet(8 + 4 * s, sheet.h / 2 + 4 * w);
	}
};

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
	const auto texels = [](int t) { return [t](double u, double v) { return tileUV(t, u, v); }; };
	paving = {{"straight", straight},
	          {"tee", tee},
	          {"crossing", crossing},
	          {"road", road},
	          {"oldstraight", oldStraight},
	          {"oldtee", oldTee},
	          {"girder", [trim](double rib, double v) { return trim(8 + 16 * rib, 8 + 16 * v); }},
	          {"grass", texels(60)},
	          {"grassalong", texels(61)},
	          {"soil", texels(2)}};
	// Each part has a node named after its number, with its own turn.
	std::map<int, sp<Model>> models;
	for (int p = 0; p < 100000; p++)
	{
		const int t = tile(p);
		const bool hill = t >= 60 && t <= 71;
		if (!hill && (t < 14 || t > 59) && (t < 178 || t > 194) && (t < 937 || t > 940) &&
		    (t < 947 || t > 951) && (t < 953 || t > 956))
			continue;
		const auto name = "scenery-" + std::to_string(t);
		if (!hasAuthored(name))
			continue;
		auto &m = models[t];
		if (!m)
		{
			auto pictures = paving;
			pictures["tile"] = texels(t);
			m = authored(name, pictures);
			m->receiveShadows = !hill;
		}
		place(m, p);
	}
}
} // namespace OpenApoc::City3D
