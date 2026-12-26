#include "citymesh.h"
#include "cityraster.h"
#include <algorithm>
#include <future>
#include <glm/geometric.hpp>
#include <thread>

namespace OpenApoc
{
using namespace City3D;
Point CityMesh::Face::point(int i) const
{
	int a = u + ((i == 1 || i == 2) ? width : 0), b = v + (i >= 2 ? height : 0);
	Point local = direction < 2   ? Point{plane, a, b}
	              : direction < 4 ? Point{a, plane, b}
	                              : Point{a, b, plane};
	return Point(cell * Vec3<int>{32, 32, 16}) + local;
}

namespace
{
float mix(float a, float b, float factor) { return a * (1 - factor) + b * factor; }

constexpr int sunSize = 3376;
UV sunlight(Point a) { return {a.x + a.z + 8, a.y - a.z * .5 + 88}; }

std::vector<uint8_t> sweep(const std::vector<uint8_t> &top)
{
	std::vector<uint8_t> shade(top.size());
	// Each sample depends only on its left neighbour or the row below it.
	for (int y = 3199; y >= 0; y--)
		for (int x = 1; x < 3200; x++)
		{
			size_t i = y * 3200 + x;
			auto prev = i - 1 + (x % 2) * 3200;
			if (prev < top.size())
				shade[i] = std::max(0, std::max(top[prev], shade[prev]) - 1);
		}
	return shade;
}
} // namespace

double Scene::detailHeight(Point base, Point delta) const
{
	double best = 0;
	for (auto &item : instances)
	{
		Point mid = base + delta * 80. - item.center;
		if (std::abs(mid.x) > item.radius + 80 * std::abs(delta.x) ||
		    std::abs(mid.y) > item.radius + 80 * std::abs(delta.y))
			continue;
		for (auto &q : item.model->quads)
		{
			Point a = item.world(q.points[0]);
			for (int i : {1, 2})
			{
				Point b = item.world(q.points[i]) - a, c = item.world(q.points[i + 1]) - a;
				UV u = b - delta * b.z, v = c - delta * c.z, d = base + delta * a.z - a;
				double area = det(u, v);
				if (std::abs(area) < 1e-7)
					continue;
				double r = det(d, v) / area, t = det(u, d) / area;
				if (r >= 0 && t >= 0 && r + t <= 1)
					best = std::max(best, a.z + r * b.z + t * c.z);
			}
		}
	}
	return best;
}

void Scene::skyline(const CityMesh &mesh)
{
	height.resize(3200 * 3200);
	// Published exteriors have no raw voxel pass and bake sun depth on the GPU.
	std::vector<uint8_t> raw;
	if (swatches.empty())
	{
		raw.resize(height.size());
		sun.resize(sunSize * sunSize);
	}
	// Keep depth in light space so raised decks can admit light underneath. Offset
	// by the steepest slope plus six 16-bit depth units, like polygonOffset(1.25,6).
	auto cast = [&](Point a, Point b, Point c)
	{
		UV p = sunlight(a), q = sunlight(b), s = sunlight(c), u = q - p, v = s - p;
		double area = det(u, v);
		if (std::abs(area) < 1e-5)
			return;
		double dz = b.z - a.z, ez = c.z - a.z;
		UV gradient = (dz * UV{v.y, -v.x} + ez * UV{-u.y, u.x}) / area;
		double offset = 1.25 * std::max(std::abs(gradient.x), std::abs(gradient.y));
		raster({sunSize, sunSize}, p, q, s,
		       [&](int i, double r, double t)
		       {
			       double h = a.z + dz * r + ez * t - offset;
			       sun[i] =
			           std::max<int>(sun[i], int(clamp((h + 24) * 65535 / 192 - 5.5, 0., 65535.)));
		       });
	};
	for (auto &f : mesh.faces)
	{
		if (f.direction == 4)
			for (int j = 0; j < f.height; j++)
			{
				int i = (32 * f.cell.y + f.v + j) * 3200 + 32 * f.cell.x + f.u,
				    z = f.cell.z * 16 + f.plane;
				if (f.layer != 32)
					std::fill_n(raw.begin() + i, f.width, z);
				if (f.layer != 16)
					std::fill_n(height.begin() + i, f.width, z);
			}
		if (f.layer != 16)
		{
			cast(f.point(0), f.point(1), f.point(2));
			cast(f.point(0), f.point(2), f.point(3));
		}
	}
	if (!raw.empty())
		referenceShade = sweep(raw);
	for (auto &item : instances)
		for (auto &q : item.model->quads)
			for (int j : {1, 2})
			{
				Point a = item.world(q.points[0]), b = item.world(q.points[j]),
				      c = item.world(q.points[j + 1]);
				if (!sun.empty())
					cast(a, b, c);
				raster({3200, 3200}, a, b, c,
				       [&](int i, double r, double t)
				       {
					       height[i] = std::max<int>(
					           height[i], int(a.z + (b.z - a.z) * r + (c.z - a.z) * t + .5));
				       });
			}
	shade = sweep(height);
}

namespace
{
using RGB = Vec3<float>;
RGB rgb(Colour c) { return RGB{c.r, c.g, c.b} / 255.f; }
Colour pack(RGB value)
{
	auto channel = [](float f) { return uint8_t(clamp(f * 255 + .5f, 0.f, 255.f)); };
	return {channel(value.x), channel(value.y), channel(value.z)};
}
float smooth(float low, float high, float x)
{
	float t = clamp((x - low) / (high - low), 0.f, 1.f);
	return t * t * (3 - 2 * t);
}

// Compare heights before filtering so a roof edge doesn't turn into a ramp.
float shadowCoverage(const std::vector<uint8_t> &shade, Point p)
{
	auto weights = [](float f)
	{
		std::array<float, 4> w;
		float sum = 0;
		for (int i = 0; i < 4; i++)
		{
			float d = i - 1 - f, s = 1 - .25f * d * d;
			w[i] = s * s;
			sum += w[i];
		}
		for (auto &v : w)
			v /= sum;
		return w;
	};
	int x = floor(p.x - .5), y = floor(p.y - .5);
	auto wx = weights(p.x - .5 - x), wy = weights(p.y - .5 - y);
	float coverage = 0;
	for (int j = 0; j < 4; j++)
	{
		int row = clamp(y + j - 1, 0, 3199) * 3200;
		for (int i = 0; i < 4; i++)
			coverage += wy[j] * wx[i] * smooth(1, 3, shade[row + clamp(x + i - 1, 0, 3199)] - p.z);
	}
	return coverage;
}

template <typename F> auto linear(UV uv, int width, int height, F fetch)
{
	double x = clamp(uv.x - .5, 0., width - 1.00001), y = clamp(uv.y - .5, 0., height - 1.00001);
	int i = int(y) * width + int(x);
	float s = x - int(x), t = y - int(y);
	return (fetch(i) * (1 - s) + fetch(i + 1) * s) * (1 - t) +
	       (fetch(i + width) * (1 - s) + fetch(i + width + 1) * s) * t;
}

// Follow the stronger of the two diagonals, then test both 2:1 isometric
// continuations. Reweight complete colours to avoid adding hues at trim edges.
RGB reconstruct(const Colour *data, UV uv)
{
	uv -= .5;
	int i = int(uv.y) * atlasWidth + int(uv.x);
	float x = uv.x - int(uv.x), y = uv.y - int(uv.y);
	auto sample = [&](int offset) { return rgb(data[i + offset]); };
	RGB a = sample(0), b = sample(1), c = sample(atlasWidth), d = sample(atlasWidth + 1);
	if (a == b && a == c && a == d)
		return a;
	float ad = length(a - d), bc = length(b - c), edge = (bc - ad) / (ad + bc + .08f);
	float w = mix(x * y, edge > 0 ? std::min(x, y) : std::max(x + y - 1, 0.f), std::abs(edge));
	float weights[] = {1 - x - y + w, x - w, y - w, w};
	float down = mix(length(sample(-1) - d), length(a - sample(atlasWidth + 2)), x);
	float up = mix(length(sample(atlasWidth - 1) - b), length(c - sample(2)), x);
	float slope = (up - down) / (up + down + .025f), t = 2 * y - (slope > 0 ? x : 1 - x);
	float run[] = {0, -1, 2, 1};
	RGB taps[] = {a, b, c, d}, v{};
	for (int j = 0; j < 4; j++)
	{
		float r = std::max(0.f, 1 - std::abs(t - run[j ^ (slope <= 0)]));
		weights[j] = mix(weights[j], r, smooth(.4, .95, std::abs(slope)));
		v += taps[j] * weights[j];
	}
	float dist[4], sum = .002f;
	for (int j = 0; j < 4; j++)
	{
		dist[j] = dot(taps[j] - v, taps[j] - v);
		sum += .32f * weights[j] * dist[j];
	}
	float total = 0;
	RGB result{};
	for (int j = 0; j < 4; j++)
	{
		float f = weights[j] / (sum + dist[j]);
		total += f;
		result += f * taps[j];
	}
	return result / total;
}

struct Light
{
	RGB eye, sun = normalize(RGB{-1, .5, 1}), halfway = normalize(sun + eye);
	RGB apply(RGB paint, RGB n, float visible, bool flat, bool dusk) const
	{
		float direct = std::max(0.f, dot(n, sun)) * visible;
		float strength = (flat ? 1.f : .72f) * (dusk ? .66f : 1.f);
		RGB ambient = RGB{.67, .72, .80} + .08f * n.z,
		    key = dusk ? RGB{.48, .29, .13} : RGB{.375, .30, .18};
		RGB result = paint * (1.f + (ambient + key * direct - 1.f) * strength);
		float glass = smooth(.16, .44, paint.b - paint.r) * smooth(.25, .6, paint.b);
		float brass = smooth(.25, .58, paint.r - paint.b) * smooth(.07, .31, paint.g - paint.b);
		float chroma = std::max(std::abs(paint.b - paint.r), std::abs(paint.b - paint.g));
		float steel = (1 - smooth(.12, .25, chroma)) * smooth(.28, .64, paint.b);
		float shine = std::pow(std::max(0.f, dot(n, halfway)), 24.f) * visible;
		float rim = 1 - clamp(dot(n, eye), 0.f, 1.f);
		rim = rim * rim * rim;
		RGB sky = dusk ? RGB{.92, .56, .59} : RGB{.65, .89, 1};
		float horizon = 1 - smooth(0, .32, std::abs(reflect(-eye, n).z - .16f));
		RGB reflection = sky * glass * (.04f + .25f * rim + .26f * shine + .20f * horizon);
		reflection += (steel * RGB{.86, .92, 1} + brass * RGB{1, .79, .39}) *
		              (.32f * shine + .08f * rim + .10f * horizon);
		result += (1.f - result) * reflection * (dusk ? .62f : 1.f);
		float lamp = smooth(.83, .97, std::min(paint.r, paint.g)) *
		             (dusk ? 1 : 1 - smooth(.72, .87, paint.b));
		return result + (paint - result) * lamp;
	}
};
} // namespace

void CityMesh::updateTextures(const std::vector<Colour> &palette)
{
	if (colours == palette && !colours.empty())
		return;
	colours = palette;
	// Keep the cache key intact even when the source palette uses a nonblack background.
	auto indexed = palette;
	indexed.resize(256);
	indexed[0] = {0, 0, 0};
	auto &base = mipmaps[0];
	base.resize(scene.atlas.size());
	for (size_t i = 0; i < base.size(); i++)
		base[i] = indexed[scene.atlas[i]];
	for (int level = 1; level <= 3; level++)
	{
		int w = atlasWidth >> level;
		auto &src = mipmaps[level - 1], &dest = mipmaps[level];
		dest.resize(src.size() / 4);
		for (size_t i = 0; i < dest.size(); i++)
		{
			auto p = src.data() + 4 * i - 2 * (i % w);
			auto avg = [&](uint8_t Colour::*c)
			{ return uint8_t((p[0].*c + p[1].*c + p[2 * w].*c + p[2 * w + 1].*c + 2) / 4); };
			dest[i] = {avg(&Colour::r), avg(&Colour::g), avg(&Colour::b)};
		}
	}
}

Colour CityMesh::background(Vec2<int> size, int x, int y)
{
	float radius =
	    std::hypot((x + .5) / size.x - .5, (y + .5) / size.y - .55) / std::hypot(.5, .55);
	RGB mid{16, 30, 48};
	return pack((radius < .71f
	                 ? mid + (RGB{40, 63, 84} - mid) * (1 - radius / .71f)
	                 : mid + (RGB{12, 23, 38} - mid) * clamp((radius - .71f) / .29f, 0.f, 1.f)) /
	            255.f);
}

void CityMesh::render(const CityCamera &camera, Vec2<int> size, const std::vector<Colour> &palette,
                      Colour *pixels, Settings settings)
{
	const auto style = settings.style;
	const bool lighting = settings.lighting, dusk = settings.dusk, motion = settings.motion;
	const bool reference = style == Style::Projection || style == Style::Voxels,
	           upscale = style == Style::Upscaled;
	// Only the full pass owns the mipmap cache. Motion can run concurrently
	// because it samples the immutable indexed atlas directly.
	if (!motion && scene.swatches.empty() && !reference && style != Style::Mesh)
		updateTextures(palette);
	std::vector<float> depth(size.x * size.y, -1);
	UV x = camera.project(camera.center + Point{1, 0, 0}),
	   y = camera.project(camera.center + Point{0, 1, 0}),
	   z = camera.project(camera.center + Point{0, 0, 1});
	UV center = UV(size) * .5;
	auto project = [&](Point a)
	{
		a -= camera.center;
		return center + a.x * x + a.y * y + a.z * z;
	};
	Light light{normalize(RGB{-y.x * (-z.y), x.x * (-z.y), det(x, y)})};
	const int rows = scene.atlas.size() / atlasWidth;
	auto sample = [&](UV uv, float footprint, bool flat)
	{
		auto nearest = [&]() { return rgb(mipmaps[0][int(uv.y) * atlasWidth + int(uv.x)]); };
		if (flat || (!upscale && footprint <= 1))
			return nearest();
		auto mip = [&](int level)
		{
			return linear(uv / double(1 << level), atlasWidth >> level, rows >> level,
			              [&](int i) { return rgb(mipmaps[level][i]); });
		};
		if (uv.y > atlasHeight - 1 && uv.y < atlasHeight)
			return mip(0);
		if (upscale && footprint <= .4)
			return reconstruct(mipmaps[0].data(), uv);
		float lod = clamp(std::log2(footprint) + (upscale ? .2f : 0.f), 0.f, 3.f);
		int level = int(lod);
		RGB color = mip(level);
		if (level < lod)
			color += (mip(level + 1) - color) * (lod - level);
		if (upscale && footprint < 1)
		{
			auto sharp = reconstruct(mipmaps[0].data(), uv);
			color = sharp + (color - sharp) * smooth(.4, 1, footprint);
		}
		return color;
	};
	auto draw = [&](Target target, const std::array<Point, 4> &points,
	                const std::array<Vec2<float>, 4> &uv, const Face *face, float gain, bool flat,
	                bool shadows)
	{
		UV screen[] = {project(points[0]), project(points[1]), project(points[2]),
		               project(points[3])};
		for (int j : {2, 1})
		{
			UV p = screen[0], u = screen[j] - p, v = screen[j + 1] - p;
			double area = det(u, v);
			if (std::abs(area) < 1e-5)
				continue;
			int dir = face ? face->direction : 0;
			if (face && (area > 0) != (dir == 0 || dir == 3 || dir == 4))
				continue;
			Point a = points[0], b = points[j] - a, c = points[j + 1] - a;
			RGB normal = normalize(RGB(cross(b, c))) * (area > 0 ? 1.f : -1.f);
			UV s = uv[0], du = UV(uv[j]) - s, dv = UV(uv[j + 1]) - s;
			float footprint =
			    std::max(length(du * v.y - dv * u.y), length(dv * u.x - du * v.x)) / std::abs(area);
			constexpr float levels[] = {.68, .92, .87, .74, 1};
			RGB clay{.78, .87, .96};
			RGB meshColor = clay * (.7f + .32f * dot(normal, normalize(RGB{-.7, .45, 1})));
			raster(
			    target, p, screen[j], screen[j + 1],
			    [&](int i, double r, double t)
			    {
				    Point world = a + b * r + c * t;
				    if (float(world.z) < depth[i] || float(world.z) <= -1)
					    return;
				    depth[i] = world.z;
				    if (style == Style::Mesh)
				    {
					    pixels[i] = pack(meshColor);
					    return;
				    }
				    UV coord = s + du * r + dv * t;
				    // MPD3 motion pass: sample the packed atlas directly. Its full sun
				    // depth map lives on the GPU, which may still be resolving a prior view.
				    if (!scene.swatches.empty())
				    {
					    auto value =
					        scene.swatches[int(coord.y) * 4096 + int(coord.x)] >> (dusk ? 0 : 12);
					    RGB paint{(value >> 8) & 15, (value >> 4) & 15, value & 15};
					    float shade =
					        lighting ? .78f + .30f * std::max(0.f, dot(normal, light.sun)) : gain;
					    pixels[i] = pack(paint * (shade / 15));
					    return;
				    }
				    if (style == Style::Projection)
				    {
					    auto index = tiles[face->tile].sprite[clamp(int(coord.y), 0, 48) * 65 +
					                                          clamp(int(coord.x), 0, 64)];
					    if (index)
					    {
						    pixels[i] = palette[index];
						    return;
					    }
				    }
				    if (reference)
				    {
					    float h = linear(world, 3200, 3200,
					                     [&](int k) { return float(scene.referenceShade[k]); });
					    float sun = 1 - .26f * smooth(1, 3, h - world.z);
					    pixels[i] = pack(clay * (levels[dir] * sun));
					    return;
				    }
				    int id = face ? face->rear % 1024 : -1;
				    if (face)
					    coord = tileUV(id, coord.x, coord.y);
				    if (motion)
				    {
					    int index = scene.atlas[int(coord.y) * atlasWidth + int(coord.x)];
					    float shade =
					        lighting ? .78f + .30f * std::max(0.f, dot(normal, light.sun)) : gain;
					    pixels[i] = pack(rgb(palette[index]) * shade);
					    return;
				    }
				    bool paving = dir == 4 && id >= 941 && id <= 946;
				    if (paving)
					    world.z += 2;
				    RGB paint = sample(coord, footprint, flat);
				    if (id >= 169 && id <= 174)
					    paint =
					        (dusk ? RGB{.16, .16, .22} : RGB{.24, .30, .29}) * .91f + paint * .09f;
				    if (lighting)
				    {
					    float visible = 0;
					    UV pos = sunlight(world);
					    for (auto offset : {UV{-1, 0}, UV{1, 0}, UV{0, -1}, UV{0, 1}})
						    visible +=
						        .25f * linear(pos + offset, sunSize, sunSize,
						                      [&](int k)
						                      {
							                      return float((world.z + 24) * 65535 / 192 >=
							                                   scene.sun[k]);
						                      });
					    paint = light.apply(paint, normal, visible, flat, dusk);
				    }
				    else if (!(paint.r > .88 && paint.g > .88 && paint.b < .74))
				    {
					    paint *= face && !paving ? .56f + .46f * levels[dir] : gain;
					    if (!face && std::abs(normal.z) < .01)
						    world.z -= 2;
					    if (shadows)
						    paint *= 1 - .26f * shadowCoverage(scene.shade, world);
				    }
				    pixels[i] = pack(paint);
			    },
			    1e-7);
		}
	};
	const double vertical = std::hypot(x.y, y.y);
	// Each strip owns disjoint colour and depth pixels. Walk the JS draw list backwards
	// so roofs reject hidden ground before texturing. Equal depths still favour the
	// first JS triangle, which now draws last.
	auto renderStrip = [&](int left, int right)
	{
		Target target{size.x, size.y, left, right};
		auto visible = [&](Point pos, double radius)
		{
			pos.z = 80;
			UV p = project(pos);
			return p.x >= left - radius * camera.scale && p.x <= right + radius * camera.scale &&
			       std::abs(p.y - center.y) <= center.y + radius * vertical - 80 * z.y;
		};
		if (!reference)
			for (auto item = scene.instances.rbegin(); item != scene.instances.rend(); ++item)
			{
				if (!visible(item->center, item->radius))
					continue;
				const auto &quads = item->model->quads;
				for (auto q = quads.rbegin(); q != quads.rend(); ++q)
				{
					std::array<Point, 4> points;
					for (int i = 0; i < 4; i++)
						points[i] = item->world(q->points[i]);
					draw(target, points, q->uv, nullptr, q->light, q->index >= 0,
					     item->model->receiveShadows);
				}
			}
		for (auto it = faces.rbegin(); it != faces.rend(); ++it)
		{
			const auto &f = *it;
			if (f.layer == (reference ? 32 : 16))
				continue;
			Point base = Point(f.cell * Vec3<int>{32, 32, 16});
			if (!visible(base + Point{16, 16, 0}, 23))
				continue;
			std::array<Point, 4> points;
			std::array<Vec2<float>, 4> uv;
			for (int i = 0; i < 4; i++)
			{
				points[i] = f.point(i);
				auto local = points[i] - base;
				if (!reference && f.rear >= 32768)
				{
					local.x = 32 - local.x;
					local.y = 32 - local.y;
				}
				int plane = reference ? 32 - f.plane : 1 + (f.rear / 1024) % 32;
				if (f.direction == 1)
					local.x = plane;
				if (f.direction == 3)
					local.y = plane;
				uv[i] = {32 + local.x - local.y, 16 + (local.x + local.y) * .5 - local.z};
			}
			draw(target, points, uv, &f, 1, false, true);
		}
		for (int j = 0; j < size.y; j++)
			for (int i = left; i < right; i++)
			{
				int p = j * size.x + i;
				if (settings.layers)
					pixels[p].a = depth[p] == -1 ? 0 : clamp(int(std::ceil(depth[p] / 16)), 1, 10);
				else if (depth[p] == -1)
					pixels[p] = background(size, i, j);
			}
	};
	int strips = clamp(int(std::thread::hardware_concurrency()), 1, 4);
	std::vector<std::future<void>> tasks;
	for (int i = 1; i < strips; i++)
		tasks.push_back(std::async(renderStrip, size.x * i / strips, size.x * (i + 1) / strips));
	renderStrip(0, size.x / strips);
	for (auto &task : tasks)
		task.get();
}
} // namespace OpenApoc
