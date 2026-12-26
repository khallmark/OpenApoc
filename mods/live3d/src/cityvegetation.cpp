#include "citymesh.h"
#include <algorithm>

namespace OpenApoc::City3D
{
namespace
{
struct Crown
{
	double x, y;
	int w, h;
	double stem;
};
struct Tree
{
	int u, base;
	Crown crown;
};
struct Sample
{
	Crown crown;
	std::vector<std::pair<int, int>> mask;
};

// Rank partial matches so foreground trees can obscure the rear row without
// planting several copies of the same tree over the same pixels.
std::vector<Tree> grove(const std::array<uint8_t, 3185> &image, const std::vector<Sample> &samples)
{
	struct Candidate
	{
		Tree tree;
		std::vector<int> hits;
		double score, minimum;
	};
	std::vector<Candidate> candidates;
	for (const auto &sample : samples)
	{
		auto c = sample.crown;
		if (sample.mask.empty())
			continue;
		for (int base = 18; base <= 46; base++)
			for (int u = c.w / 2; u < 65 - c.w / 2; u++)
			{
				int start = (base - c.h) * 65 + u, bark = image[65 * (base - 1) + u];
				if ((start < 0 || !image[start]) && bark != 86 && bark != 87 && bark != 25 &&
				    bark != 27)
					continue;
				std::vector<int> hits;
				int empty = 0;
				for (auto [d, color] : sample.mask)
				{
					int i = start + d;
					if (i < 0)
						continue;
					if (image[i] == color)
						hits.push_back(i);
					else if (!image[i] || image[i] == 108)
						empty++;
				}
				double count = sample.mask.size(), n = hits.size();
				if (n >= count * .46 && empty <= count * .1)
					candidates.push_back(
					    {{u, base, c}, std::move(hits), n * n / count, count * .4});
			}
	}
	std::stable_sort(candidates.begin(), candidates.end(),
	                 [](auto &a, auto &b) { return a.score > b.score; });
	std::bitset<3185> used;
	std::vector<Tree> trees;
	for (const auto &a : candidates)
	{
		if (std::count_if(a.hits.begin(), a.hits.end(), [&](int i) { return !used[i]; }) <
		    a.minimum)
			continue;
		if (std::any_of(
		        trees.begin(), trees.end(), [&](Tree t)
		        { return std::abs(t.u - a.tree.u) < 3 && std::abs(t.base - a.tree.base) < 3; }))
			continue;
		for (int i : a.hits)
			used.set(i);
		trees.push_back(a.tree);
	}
	return trees;
}

void plant(Model &m, Tree tree, double ground, double clearance)
{
	auto c = tree.crown;
	double x = clamp(tree.base - 32 + (tree.u + .5 - 32) / 2, -15., 15.),
	       y = clamp(tree.base - 32 - (tree.u + .5 - 32) / 2, -15., 15.);
	double r = c.w * (ground ? .37 : .41), h = std::min(clearance - ground, c.h + .5),
	       crown = h - c.stem, phase = tree.base * 1.7 + tree.u;
	Point origin{x, y, ground + c.stem}, tip{x, y, ground + h};
	auto ring = [&](double radius, double z, double twist, int n = 6)
	{
		std::array<Point, 6> vertices{};
		for (int i = 0; i < n; i++)
		{
			double a = phase + twist + i * 2 * pi / n;
			vertices[i] = {x + radius * cos(a), y + radius * sin(a), ground + z};
		}
		return vertices;
	};
	auto foot = ring(std::min(.72, r * .34), -.2, 0, 3),
	     shaft = ring(std::min(.51, r * .26), c.stem + 1, 0, 3);
	for (int i = 0; i < 3; i++)
	{
		int j = (i + 1) % 3;
		m.quad(foot[i], foot[j], shaft[j], shaft[i],
		       (c.stem >= 4 ? 25 : 86) + (i != 0) * (c.stem >= 4 ? 2 : 1));
	}
	bool round = (ground && c.h <= 10) || (c.stem >= 4 && c.w <= 5);
	auto skirt = ring(r, c.stem + crown * .11, 0),
	     middle = ring(r * (round ? .93 : .6), c.stem + crown * .59, .29);
	auto skin = [&](double a, double b, double z)
	{
		return UV{c.x + (a - x - b + y) * .81, c.y + (ground + h - z) * (c.h - c.stem - 1) / crown};
	};
	for (int i = 0; i < 6; i++)
	{
		int j = (i + 1) % 6, k = (i + 2) % 6;
		double light = 1.03 - .14 * cos(phase + i * pi / 3 + .8);
		m.quad(skirt[i], skirt[j], middle[j], middle[i], skin, light);
		if (i % 2 == 0)
		{
			m.quad(origin, skirt[i], skirt[j], skirt[k], 110, .85);
			m.quad(tip, middle[i], middle[j], middle[k], skin, light * 1.06);
		}
	}
}

void monument(Model &m, int radius)
{
	auto p = [](int i, double r, double z)
	{ return Point{r * cos(i * pi / 8), r * sin(i * pi / 8), z}; };
	int bronze[] = {109, 109, 108, 107, 106, 105, 103, 104, 106, 107, 108, 109, 109, 110, 110, 109};
	for (int i = 0; i < 16; i++)
	{
		m.quad(p(i, radius, 0), p(i + 1, radius, 0), p(i + 1, radius, 4), p(i, radius, 4),
		       bronze[i]);
		m.quad(p(i, radius, 4), p(i + 1, radius, 4), p(i + 1, 2, 6), p(i, 2, 6), bronze[i], 1.12);
	}
	Sides silver{26, 109, 19, 21};
	m.frustum(0, 0, 2, 5, 0, 0, 2, 7, silver, 19);
	m.frustum(0, 0, 1.7, 7, -1, 1, 1.15, 15, silver);
	m.frustum(-1, 1, 1.15, 15, -2, 1, 2.1, 18, silver, 21);
	m.frustum(-2, 1, 1.35, 18, -2, 1, 1.35, 21, silver, 19);
	m.frustum(-3, 2, .9, 16, -4, 2, .8, 23, silver, 19);
	m.frustum(-2, 0, .9, 16, 1, -4, .8, 16.6, silver, 19);
	m.frustum(1, -4, .8, 16, 1, -4, .7, 18, silver, 19);
}

void shaft(Model &m, int t, double radius, bool apron)
{
	// The Space Port's liner is a GLB. Its outer sides still show the sprite's stone.
	if (apron)
		m = *authored("port-shaft");
	auto ring = [](double a, double r, double z) { return Point{r * cos(a), r * sin(a), z}; };
	auto corner = [&](double a, double z)
	{ return ring(a, 16 / std::max(std::abs(cos(a)), std::abs(sin(a))), z); };
	auto lining = [&](double x, double y, double z)
	{ return tileUV(t, 32 + (x - y) * 1.04, 8 + (16 - z) * .77); };
	auto stone = [&](double x, double y, double z)
	{ return tileUV(t, 32 + x - y, 32 + std::abs(x + y) / 2 - z); };
	Paint lip = [](double x, double y, double)
	{ return tileUV(171, 32 + x - y, 16 + (x + y) / 2); };
	for (int i = 0; i < 32; i++)
	{
		double a = i * pi / 16, b = (i + 1) * pi / 16;
		m.quad(corner(a, 0), corner(b, 0), corner(b, 16), corner(a, 16), stone);
		if (apron)
			continue;
		m.quad(corner(a, 16), corner(b, 16), ring(b, radius, 16), ring(a, radius, 16),
		       t == 13 ? 22 : lip);
		m.quad(ring(a, radius, 16), ring(b, radius, 16), ring(b, radius - .5, 15),
		       ring(a, radius - .5, 15), t == 13 ? 20 : 145);
		m.quad(ring(a, radius - .5, 15), ring(b, radius - .5, 15), ring(b, radius - 1, 0),
		       ring(a, radius - 1, 0), lining);
		if (i % 2 == 0)
			m.quad({0, 0, .1}, ring(a, radius - 1, .1), ring(b, radius - 1, .1),
			       ring(b + pi / 16, radius - 1, .1), t == 13 ? 25 : 87);
	}
}

void scaffold(Model &m)
{
	Sides metal{147, 145, 143, 144};
	for (int k = 0; k < 4; k++)
	{
		auto at = [&](double u, double v, double z) { return rotate(u, v, z, k); };
		auto p = turn(11, 11, k);
		m.frustum(p.x, p.y, .78, 0, p.x, p.y, .78, 16, metal, 144);
		for (int edge : {-11, 11})
		{
			auto a = turn(edge, 11, k), b = turn(0, 11, k);
			m.frustum(a.x, a.y, .32, 0, b.x, b.y, .32, 16, metal);
		}
		for (double v : {10.65, 11.35})
			m.quad(at(-11, v, 15.2), at(11, v, 15.2), at(11, v, 16), at(-11, v, 16), 145);
		m.quad(at(-11, 10.65, 16), at(11, 10.65, 16), at(11, 11.35, 16), at(-11, 11.35, 16), 144);
	}
}

void lamp(Model &m, int t)
{
	int u = t % 2 ? 6 : 56, x = t % 2 ? -14 : 11, y = t % 2 ? 11 : -14;
	m.frustum(
	    x, y, .53, 2, x, y, .41, 15, [&](double a, double, double z)
	    { return tileUV(t, u + (a - x) + .95, 26 - (z - 2)); }, 185);
	auto rect = [&](double z)
	{
		std::array<Point, 4> result;
		UV offsets[] = {{-5.6, -.65}, {.6, -.65}, {.6, .65}, {-5.6, .65}};
		for (int i = 0; i < 4; i++)
		{
			auto d = offsets[i];
			result[i] = t % 2 ? Point{x + d.y, y + d.x, z} : Point{x + d.x, y + d.y, z};
		}
		return result;
	};
	auto l = rect(14.3), h = rect(15.6);
	for (int i = 0; i < 4; i++)
		m.quad(l[i], l[(i + 1) % 4], h[(i + 1) % 4], h[i], i == 2 ? 185 : 191);
	m.quad(h[0], h[1], h[2], h[3], 185);
	m.quad(l[0], l[1], l[2], l[3], 229);
}
} // namespace

void Builder::vegetation()
{
	const auto gardenSheet = sheet(160, 240);
	const int ox = gardenSheet.x, oy = gardenSheet.y;
	int slot = 0;
	auto foliage = [&](int t, int u, int v, int w, int h, double stem)
	{
		int x = ox + 90 + slot % 4 * 20, y = oy + 4 + slot / 4 * 30;
		slot++;
		if (y + 26 > oy + 240)
			return Crown{ox + 90.5, oy + 4.5, w, h, stem};
		for (int j = -4; j < 26; j++)
			for (int i = -10; i < 10; i++)
			{
				int c = sprite(t, u + clamp(i, -w / 2, w / 2), v + clamp(j, 0, int(h - stem) - 1));
				pixel(x + i, y + j) =
				    c == 47 || c == 50 || c == 107 || (c >= 109 && c <= 111) ? c : 110;
			}
		return Crown{x + .5, y + .5, w, h, stem};
	};
	struct Spec
	{
		int t, u, v, w, h;
		double stem;
	};
	Spec windows[] = {{100, 31, 6, 6, 16, 1.7}, {102, 5, 20, 5, 12, 1.5}, {101, 6, 16, 5, 13, 1.5},
	                  {108, 30, 11, 6, 10, 2},  {106, 13, 24, 3, 9, 4},   {101, 32, 8, 3, 12, 4},
	                  {102, 35, 27, 5, 14, 5},  {106, 6, 25, 7, 9, 1.5},  {103, 38, 31, 9, 10, 1.5},
	                  {107, 8, 17, 14, 18, 2},  {104, 41, 0, 8, 23, 2}};
	std::vector<Sample> samples;
	for (auto [t, u, v, w, h, stem] : windows)
	{
		Sample s{foliage(t, u, v, w, h, stem), {}};
		for (int j = 0; j < h; j++)
			for (int i = -w / 2; i <= w / 2; i++)
			{
				int c = sprite(t, u + i, v + j);
				if (!c || c == 108 ||
				    std::abs(i) > 1 + w * .5 * std::min(1., j / (h - stem) * 1.5) ||
				    (j == h - 1 && std::abs(i) > 1))
					continue;
				s.mask.emplace_back(j * 65 + i, c);
			}
		samples.push_back(std::move(s));
	}
	auto garden = [&](int t)
	{
		std::vector<Tree> trees;
		auto trunk = [&](int c) { return t == 94 ? c == 145 || c == 147 : c == 86 || c == 87; };
		auto leaf = [](int c) { return c == 110 || c == 50; };
		if (t != 97)
			for (int u = 0; u < 65; u++)
				for (int base = 18; base < 48; base++)
				{
					if (!trunk(sprite(t, u, base - 1)) || trunk(sprite(t, u, base)))
						continue;
					if (std::any_of(
					        trees.begin(), trees.end(), [&](Tree a)
					        { return std::abs(a.u - u) <= 1 && std::abs(a.base - base) < 3; }))
						continue;
					int j = base - 1;
					while (trunk(sprite(t, u, j)))
						j--;
					int stem = base - 1 - j, w = 0;
					while (leaf(sprite(t, u, j)) || leaf(sprite(t, u + 1, j)))
					{
						int l = u, r = u + 1;
						while (l > u - 4 && leaf(sprite(t, l - 1, j)))
							l--;
						while (r < u + 4 && leaf(sprite(t, r + 1, j)))
							r++;
						w = std::max(w, r - l + 1);
						j--;
					}
					trees.push_back({u, base, foliage(t, u, j + 1, w, base - 1 - j, stem)});
				}
		return trees;
	};
	// Inpaint the path and pond underneath the new geometry, never the original sprite.
	auto landscape = [&](Model &m, int t)
	{
		int left = ox + 8, top = oy + 4 + 60 * (t - 94);
		auto surface = [](int c)
		{
			return c > 27 && c != 50 && c != 86 && c != 87 && (c < 102 || c > 111) && c != 145 &&
			       c != 147;
		};
		for (int v = 12; v < 53; v++)
			for (int u = 0; u < 65; u++)
			{
				int c = sprite(t, u, v);
				if (c != 108 || t == 97)
				{
					for (int d = 1; d <= 10 && !surface(c); d++)
					{
						c = sprite(t, u - d, v);
						if (!surface(c))
							c = sprite(t, u + d, v);
					}
					if (!surface(c))
					{
						c = sprite(2, u, v - 16);
						if (!c)
							c = 43;
					}
				}
				pixel(left + u, top + v) = c;
			}
		auto uv = [&](double x, double y, double)
		{ return UV{left + 32 + x - y, top + 32 + (x + y) / 2}; };
		auto point = [&](int x, int y)
		{
			int c = pixel(left + 32 + x - y, top + 32 + (x + y) / 2);
			double z = std::abs(x) == 16 || std::abs(y) == 16 ? 0
			           : c >= 129 && c <= 134                 ? .1
			           : c >= 137 && c <= 144                 ? .45
			                                                  : .25;
			return Point{x, y, z};
		};
		for (int x = -16; x < 16; x += 2)
			for (int y = -16; y < 16; y += 2)
				m.quad(point(x, y), point(x + 2, y), point(x + 2, y + 2), point(x, y + 2), uv);
	};
	std::map<int, sp<Model>> floors, shapes;
	std::map<int, std::vector<Tree>> groups;
	auto floor = [&](int p)
	{
		int ground = tile(p - 10000);
		auto &m = floors[ground];
		if (!m)
		{
			m = mksp<Model>();
			m->quad({-16, -16, .04}, {16, -16, .04}, {16, 16, .04}, {-16, 16, .04},
			        [&](double x, double y, double)
			        { return tileUV(ground, 32 + (x - y) * .97, 16 + (x + y) * .48); });
		}
		place(m, p, 0, 0, 24, Part::Rebuilt);
	};
	for (int p = 0; p < 100000; p++)
	{
		int t = tile(p);
		// Lamps sit on the reconstructed road without replacing its surface.
		if (t >= 14 && t <= 51 && sprite(t, t % 2 ? 6 : 56, 13) == 185)
		{
			auto &m = shapes[t];
			if (!m)
			{
				m = mksp<Model>();
				lamp(*m, t);
			}
			place(m, p, 0, 0, 24, Part::Rebuilt);
			continue;
		}
		if (!t || scene.parts[p] != Part::Original)
			continue;
		if (t == 13 || t == 177 || t == 211)
		{
			const bool port = t == 13 && aprons.count(apron(p));
			auto &m = shapes[port ? -1 : t];
			if (!m)
			{
				m = mksp<Model>();
				if (t == 211)
					scaffold(*m);
				else
				{
					int rim = 0;
					while (rim < 32 && occupied(t, 16 * 32 + rim))
						rim++;
					shaft(*m, t, 16 - rim * .5, port);
				}
			}
			if (t == 211 && occupied(tile(p - 10000), 15 * 1024))
				floor(p);
			place(m, p, 0, 1, 24, Part::Rebuilt);
			continue;
		}
		if (t < 94 || t > 109)
			continue;
		bool park = t < 98;
		int limit = tile(p + 10000) ? 15 : 26;
		if (!groups.count(t))
			groups[t] = park ? garden(t) : grove(mesh.tiles[t].sprite, samples);
		auto &m = shapes[t * 32 + limit];
		if (!m)
		{
			m = mksp<Model>();
			if (park)
				landscape(*m, t);
			if (t == 97)
			{
				int radius = 0;
				while (radius < 16 && occupied(97, 8 * 1024 + 16 * 32 + 16 + radius))
					radius++;
				monument(*m, radius);
			}
			for (auto tree : groups[t])
				plant(*m, tree, park ? .3 : 0, limit);
		}
		place(m, p, 0, 1, 24, Part::Rebuilt);
		if (!park)
			floor(p);
	}
}
} // namespace OpenApoc::City3D
