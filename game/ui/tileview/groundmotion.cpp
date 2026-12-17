#include "game/ui/tileview/cityraster.h"
#include "game/ui/tileview/groundgl.h"
#include <glm/geometric.hpp>
#include <limits>

namespace OpenApoc
{
// Software GLES spends most of a Ground frame dispatching thousands of small
// instances, even at low resolution. Project each batch once, then translate
// the visible triangles for each copy. Only use this during camera movement.
void GroundMesh::drawMotion(const GroundCamera &c, Vec2<int> size, Colour *pixels) const
{
	using namespace City3D;
	const double a = cos(c.yaw), b = sin(c.yaw), t = sin(c.pitch), h = cos(c.pitch);
	const Point eye{a * h, b * h, t};
	const Point center = Point(this->size) * Point{12, 12, 10};
	const Point offset{UV(size) * .5 + c.pan, 0};
	const double density = atlasSize.x / 2048.;
	auto project = [&](Point p)
	{
		p *= Point{1.41421356, 1.41421356, 2.30940108};
		double d = p.x * a + p.y * b;
		return Point{(p.x * b - p.y * a) * c.zoom, (d * t - p.z * h) * c.zoom, d * h + p.z * t};
	};
	std::fill_n(pixels, size.x * size.y, Colour{0, 0, 0, 0});
	int cut = std::round(size.x * c.spriteFraction);
	if (cut)
	{
		// Follow the original painter order on the sprite side of Compare.
		for (auto [x, y, z, flags] : sprites)
		{
			int kind = flags & 3, id = flags >> 3;
			if (z >= c.level || (c.solo && z != c.level - 1) ||
			    (!c.walls && (kind == 1 || kind == 2)))
				continue;
			UV start =
			    UV(offset + project(Point{x * 24, y * 24, z * 20} - center)) - UV{24, 40} * c.zoom;
			int u = 8 + id % 32 * 64, v = 16 + id / 32 * 80;
			if (u + 49 > atlasSize.x || v + 65 > atlasSize.y)
				continue;
			for (int j = std::max(0., ceil(start.y - .5));
			     j < size.y && j + .5 < start.y + 65 * c.zoom; j++)
			{
				int row = (v + int((j + .5 - start.y) / c.zoom)) * atlasSize.x;
				for (int i = std::max(0., ceil(start.x - .5));
				     i < cut && i + .5 < start.x + 49 * c.zoom; i++)
				{
					auto color = atlas[row + u + int((i + .5 - start.x) / c.zoom)];
					if (color.a >= 128)
						pixels[j * size.x + i] = color;
				}
			}
		}
		if (cut == size.x)
			return;
	}
	std::vector<double> depth(size.x * size.y, -std::numeric_limits<double>::infinity());
	struct Vertex
	{
		Point p;
		UV uv;
	};
	struct Triangle
	{
		Vertex p, q, r;
		double light;
		bool flat;
	};
	std::vector<Triangle> faces;
	for (auto &batch : batches)
	{
		if (batch.floor >= c.level || (c.solo && batch.floor != c.level - 1))
			continue;
		faces.clear();
		for (int j = 0; j < batch.count; j += 3)
		{
			auto v = &vertices[(batch.start + j) * 8];
			Point normal{v[3], v[4], v[5]};
			if (dot(normal, eye) <= 0)
				continue;
			auto vertex = [&](const float *p)
			{ return Vertex{project({p[0], p[1], p[2]}), {p[6], p[7]}}; };
			double light = .74 + .3 * std::max(0., dot(normal, normalize(Point{-.72, .46, 1.633})));
			faces.push_back({vertex(v), vertex(v + 8), vertex(v + 16), light, v[6] <= -1});
		}
		for (int j = 0; j < batch.copies; j++)
		{
			auto [x, y, z, flags] = instances[batch.offset / sizeof(instances[0]) + j];
			int kind = flags & 3, id = flags >> 3;
			if (!c.walls && (kind == 1 || kind == 2))
				continue;
			Point origin = offset + project(Point{x * 24, y * 24, z * 20} - center);
			UV base{8 + id % 32 * 64, 16 + id / 32 * 80};
			if (!batch.count)
			{
				// Unmasked decals lie on a floor, wall or diagonal plane.
				auto corner = [&](double u, double v)
				{
					Point p = kind == 1   ? Point{.1, u, v}
					          : kind == 2 ? Point{u, .1, v}
					          : kind == 3 ? Point{u, 24 - u, v}
					                      : Point{u, v, 2.1};
					return Vertex{project(p), {24 + p.x - p.y, 40 + .5 * (p.x + p.y) - 2 * p.z}};
				};
				auto p = corner(0, 0), q = corner(24, 0), r = corner(0, kind ? 20 : 24),
				     s = corner(24, kind ? 20 : 24);
				faces = {{p, q, r, 1, false}, {r, q, s, 1, false}};
			}
			for (auto &face : faces)
			{
				const auto &p = face.p, &q = face.q, &r = face.r;
				bool cutout = !batch.count || (flags & 4);
				raster(
				    {size.x, size.y, cut}, origin + p.p, origin + q.p, origin + r.p,
				    [&](int i, double u, double v)
				    {
					    double d = origin.z + p.p.z + (q.p.z - p.p.z) * u + (r.p.z - p.p.z) * v +
					               kind * .006;
					    if (d <= depth[i])
						    return;
					    UV uv = face.flat ? UV{4 - 8 * p.uv.x, 4}
					                      : base + p.uv + (q.uv - p.uv) * u + (r.uv - p.uv) * v;
					    uv *= density;
					    if (!(uv.x >= 0 && uv.y >= 0 && uv.x < atlasSize.x && uv.y < atlasSize.y))
						    return;
					    auto color = atlas[int(uv.y) * atlasSize.x + int(uv.x)];
					    if (cutout && color.a < 128)
						    return;
					    if (c.mesh)
						    color = {166, 184, 199};
					    depth[i] = d;
					    auto shade = [&](int n) { return uint8_t(std::min(255., n * face.light)); };
					    pixels[i] = {shade(color.r), shade(color.g), shade(color.b)};
				    });
			}
		}
	}
}
} // namespace OpenApoc
