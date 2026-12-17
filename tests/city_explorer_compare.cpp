#include "game/ui/tileview/cityflight.h"
#include "game/ui/tileview/citygl.h"
#include "game/ui/tileview/citymesh.h"
#include "game/ui/tileview/groundgl.h"
#include <algorithm>
#include <iostream>

using namespace OpenApoc;

namespace
{
template <class T> std::vector<T> readArray(size_t count)
{
	std::vector<T> data(count);
	if (!std::cin.read(reinterpret_cast<char *>(data.data()), count * sizeof(T)))
		throw std::runtime_error("Incomplete JS fixture");
	return data;
}

// Native and JS can agree on the same wrong shape. Compare the visible cyan
// regions against the original CITY + CITYOVR composite at one pixel per texel.
bool comparePlant(CityMesh &mesh)
{
	CityCamera camera;
	camera.center = {2608, 464, 16};
	camera.scale = std::sqrt(2.0);
	constexpr int side = 320, stride = side + 1; // CITY sprites include the rightmost edge.
	std::vector<uint8_t> original(stride * side);
	for (int z = 0; z < 5; z++)
		for (int y = 0; y < 7; y++)
			for (int x = 0; x < 3; x++)
			{
				int id = mesh.layout[80 + x + 100 * (11 + y) + 10000 * (1 + z)];
				const auto &sprite = mesh.tiles[id].sprite;
				int left = 32 * (6 + x - y), top = 16 * (4 + x + y - z);
				for (int i = 0; i < 65 * 49; i++)
					if (sprite[i])
						original[(top + i / 65) * stride + left + i % 65] = sprite[i];
			}

	// Isolate the plant so the adjacent people tube cannot hide its entrance.
	auto &items = mesh.scene.instances;
	items.erase(std::remove_if(items.begin(), items.end(),
	                           [&](const auto &item) { return item.center != camera.center; }),
	            items.end());
	mesh.faces.clear();
	std::vector<Colour> palette(256), pixels(side * side);
	std::fill(palette.begin() + 224, palette.begin() + 230, COLOUR_RED);
	mesh.render(camera, {side, side}, palette, pixels.data(), {CityMesh::Style::Filled, false});
	auto check = [&](const char *name, Rect<int> box)
	{
		int differences = 0, coverage = 0;
		for (int y = box.p0.y; y < box.p1.y; y++)
			for (int x = box.p0.x; x < box.p1.x; x++)
			{
				bool cyan = palette[original[y * stride + x]] == COLOUR_RED;
				coverage += cyan;
				differences += cyan != (pixels[y * side + x].r >= 128);
			}
		std::cerr << name << ": " << differences << " mask differences (" << coverage
		          << " source pixels)\n";
		return coverage && !differences;
	};
	bool ok = check("Entrance", {62, 163, 95, 215});
	ok &= check("Window", {94, 180, 137, 216});
	ok &= check("Fins", {183, 103, 220, 163});
	ok &= check("Link inset", {157, 120, 185, 142});
	ok &= check("Far inset", {154, 85, 184, 109});

	// The reverse orbit exposes a mirrored bank hidden in the original sprite.
	// Its solid silhouette spans columns 751..866 between the cap and near roof.
	camera.center = {2630, 478, 60};
	camera.yaw = 226.8;
	camera.pitch = 28.98;
	camera.scale = 720. / 226 * 1.45 * 1.45;
	pixels.resize(1280 * 720);
	mesh.render(camera, {1280, 720}, palette, pixels.data(), {CityMesh::Style::Upscaled, false});
	int differences = 0;
	for (int y = 480; y < 580; y++)
		for (int x = 750; x <= 867; x++)
			differences += (x >= 751 && x <= 866) != (pixels[y * 1280 + x].r >= 128);
	std::cerr << "Reverse fins: " << differences << " mask differences\n";
	return ok && !differences;
}
} // namespace

#ifdef GROUND_GLES
int compareGroundExplorer(bool desktop)
{
	auto header = readArray<uint32_t>(5);
	if (header[0] > 96 * 1024 * 1024 || header[3] > 4096 || header[4] > 4096)
		return EXIT_FAILURE;
	auto map = GroundMesh::decode(readArray<uint8_t>(header[0]), header[1]);
	Vec2<int> size{header[3], header[4]};
	std::vector<Colour> pixels(size.x * size.y);
	GroundGL renderer(desktop ? GroundGL::Quality::Desktop : GroundGL::Quality::Touch);
	for (auto [yaw, pitch, zoom, x, y, level, solo, walls, mesh, split, time] :
	     readArray<std::array<double, 11>>(header[2]))
	{
		GroundCamera camera{yaw,        pitch,       zoom,       {x, y}, int(level),
		                    bool(solo), bool(walls), bool(mesh), split,  time};
		camera.lit = split < 1;
		if (!renderer.render(map, camera, size, pixels.data()))
			return EXIT_FAILURE;
		std::cout.write(reinterpret_cast<const char *>(pixels.data()),
		                pixels.size() * sizeof(Colour));
	}
	return EXIT_SUCCESS;
}
#endif

// tools/check_city_explorer.mjs feeds a trusted local city fixture and the
// corresponding reference buffers, including the invisible back sides of buildings.
int compareCityExplorer(bool frames)
{
	const auto header = readArray<uint32_t>(frames ? 5 : 8);
	auto count = header[0];
	if (count > 960 ||
	    (!frames && (header[4] != City3D::atlasWidth || header[5] != City3D::atlasHeight)))
		return EXIT_FAILURE;
	CityMesh mesh;
	std::vector<uint8_t> day, evening;
	if (!count)
	{
#ifdef CITY_GLES
		if (!frames)
			return EXIT_FAILURE;
		mesh = BakedCity::decode(std::cin).mesh;
#else
		return EXIT_FAILURE;
#endif
	}
	else
	{
		for (auto [x, X, y, Y] : readArray<std::array<uint16_t, 4>>(header[1]))
			mesh.lots.emplace_back(x, y, X + 1, Y + 1);
		auto layout = readArray<uint16_t>(100000);
		if (*std::max_element(layout.begin(), layout.end()) >= count)
			return EXIT_FAILURE;
		mesh.layout.assign(layout.begin(), layout.end());
		day = readArray<uint8_t>(768);
		auto bits = readArray<uint8_t>(2048 * count), art = readArray<uint8_t>(3185 * count);
		evening = readArray<uint8_t>(768);
		auto props = readArray<uint8_t>(3 * count);
		mesh.tiles.resize(count);
		for (unsigned t = 0; t < count; t++)
		{
			auto &tile = mesh.tiles[t];
			tile.general = !props[3 * t];
			tile.building = tile.general && props[3 * t + 2];
			for (int i = 0; i < 16384; i++)
				tile.solid[i] = (bits[t * 2048 + i / 8] >> (i % 8)) & 1;
			std::copy_n(art.data() + 3185 * t, 3185, tile.sprite.begin());
		}
		mesh.build();
	}
	if (frames)
	{
#ifdef CITY_GLES
		CityGL renderer;
		Vec2<int> size(header[3], header[4]);
		auto picture = readArray<uint8_t>(!count && header[1] ? BakedCity::spriteBytes : 0);
		std::vector<Colour> pixels(size.x * size.y), palette(day.size() / 3);
		for (auto [x, y, z, yaw, pitch, scale, mode, dusk, lit] :
		     readArray<std::array<double, 9>>(header[2]))
		{
			CityCamera camera{yaw, pitch, {x, y, z}, scale};
			std::optional<FlightView> flight;
#ifdef CITY_FLIGHT
			if (mode < 0)
			{
				CityFlight battle(mesh.scene.height, {60, 57}, 1234);
				if (mode >= -2)
				{
					battle.rider = int(x);
					battle.advance(y / 144., 0, 0, 0);
				}
				flight = battle.view(size);
				if (mode == -2)
					flight->moving = true;
				if (mode <= -3)
					flight->hangar(-int(mode) - 3, yaw, pitch, scale, 1, x, y, z);
				camera = flight->camera;
				mode = 0;
			}
#endif
			auto &rgb = dusk ? evening : day;
			for (size_t i = 0; i < palette.size(); i++)
				palette[i] = {rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]};
			if (mode == 5)
				BakedCity::drawSprites(picture, camera, size, size, dusk, pixels.data());
			else if (!renderer.render(mesh, camera, size, palette, pixels.data(),
			                          {CityMesh::Style(int(mode)), bool(lit), bool(dusk),
			                           flight ? &*flight : nullptr}))
				return EXIT_FAILURE;
			std::cout.write(reinterpret_cast<const char *>(pixels.data()),
			                pixels.size() * sizeof(Colour));
		}
		return EXIT_SUCCESS;
#else
		std::cerr << "The frame comparison requires the GLES3 city renderer.\n";
		return EXIT_FAILURE;
#endif
	}
	using Packed = std::array<uint16_t, 8>;
	auto reference = readArray<Packed>(header[2]);
	std::vector<Packed> actual;
	for (auto &f : mesh.faces)
		actual.push_back({uint16_t(f.cell.x), uint16_t(f.cell.y), uint16_t(f.cell.z + f.layer),
		                  uint16_t(f.direction + 8 * f.plane), uint16_t(f.u + 32 * f.v),
		                  uint16_t(f.width + 64 * f.height), uint16_t(f.tile), uint16_t(f.rear)});
	std::sort(reference.begin(), reference.end());
	std::sort(actual.begin(), actual.end());
	bool ok = reference == actual;
	std::cerr << actual.size() << "/" << reference.size() << " rectangles, equal: " << ok << '\n';
	auto vertices = readArray<std::array<float, 8>>(3 * header[3]);
	size_t n = 0, errors = 0;
	for (auto &item : mesh.scene.instances)
		for (auto &q : item.model->quads)
			for (int j : {0, 1, 2, 0, 2, 3})
			{
				Vec3<float> p = item.world(q.points[j]);
				auto uv = q.uv[j];
				float vertex[] = {p.x,
				                  p.y,
				                  p.z,
				                  q.light,
				                  uv.x,
				                  uv.y,
				                  float(q.index >= 0),
				                  float(item.model->receiveShadows)};
				if (n < vertices.size())
					for (int i = 0; i < 8; i++)
						if (!(std::abs(vertex[i] - vertices[n][i]) <= .00025f))
						{
							if (errors++ < 5)
								std::cerr << "vertex " << n << " field " << i << " at " << p.x
								          << "," << p.y << "," << p.z << ": " << vertex[i]
								          << " expected " << vertices[n][i] << '\n';
						}
				n++;
			}
	std::cerr << n / 3 << "/" << header[3] << " triangles, differing components: " << errors
	          << '\n';
	ok = ok && !errors && n == vertices.size();
	auto compare = [&](const char *name, const std::vector<uint8_t> &image)
	{
		auto expected = readArray<uint8_t>(image.size());
		size_t diff = 0;
		for (size_t i = 0; i < image.size(); i++)
			if (image[i] != expected[i])
				diff++;
		std::cerr << name << ": " << diff << " differences in " << image.size() << " pixels\n";
		ok = ok && !diff;
	};
	compare("Atlas", mesh.scene.atlas);
	compare("Height", mesh.scene.height);
	compare("Shadows", mesh.scene.shade);
	compare("Reference shadows", mesh.scene.referenceShade);
	size_t missed = 0;
	for (auto [x, y, dx, dy, z] : readArray<std::array<double, 5>>(header[6]))
	{
		double hit = mesh.scene.detailHeight({x, y, 0}, {dx, dy, 1});
		if (!(std::abs(hit - z) < .00025))
			missed++;
	}
	std::cerr << missed << " differences in " << header[6] << " pick rays\n";
	ok = ok && !missed;
	// The independent sprite comparison is framed around the Novice plant.
	if (header[7] == 1)
		ok &= comparePlant(mesh);
	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
