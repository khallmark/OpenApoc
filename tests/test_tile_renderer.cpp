#include "game/ui/tileview/battlerenderer.h"
#include "library/vec.h"
#include "tests/test_helpers.h"
#include <SDL_loadso.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <thread>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

#include <cstdio>
#include <cstdlib>
static const auto probeStart = std::chrono::steady_clock::now();
static double since() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - probeStart).count(); }
static int probeSleep() { static int ms = std::getenv("PROBE_SLEEP_MS") ? std::atoi(std::getenv("PROBE_SLEEP_MS")) : 0; return ms; }
#define NOTE(...) do { std::fprintf(stderr, "[%7.3f] ", since()); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
#undef TEST_REQUIRE
#define TEST_REQUIRE(cond, ...) do { const bool ok_ = bool(cond); NOTE("L%d %s", __LINE__, ok_ ? "ok" : "FAIL"); \
  if (!ok_) { LogError(__VA_ARGS__); return false; } if (probeSleep()) std::this_thread::sleep_for(std::chrono::milliseconds(probeSleep())); } while (0)

// A new folder for one test, removed with it. Other runs may be using their own.
struct Folder
{
	std::filesystem::path path;
	Folder()
	{
		std::random_device random;
		do
			path = std::filesystem::temp_directory_path() /
			       ("openapoc-tile-renderer-" + std::to_string(random()));
		while (!std::filesystem::create_directory(path));
	}
	~Folder()
	{
		std::error_code ignored;
		std::filesystem::remove_all(path, ignored);
	}
	Folder(const Folder &) = delete;
	Folder &operator=(const Folder &) = delete;
};

static bool checkModule(const char *path, const char *fixture)
{
	std::unique_ptr<void, decltype(&SDL_UnloadObject)> library(SDL_LoadObject(path),
	                                                           SDL_UnloadObject);
	TEST_REQUIRE(library, "Could not load native tile module: {0}", SDL_GetError());
	auto entry = reinterpret_cast<decltype(&openapoc_tile_renderer_v1)>(
	    SDL_LoadFunction(library.get(), "openapoc_tile_renderer_v1"));
	TEST_REQUIRE(entry, "Missing renderer ABI v1");
	auto api = entry();
	TEST_REQUIRE(api && api->create && api->destroy && api->city && api->object,
	             "Voxel module must supply both passes");
	std::unique_ptr<void, decltype(api->destroy)> view(api->create(fixture), api->destroy);
	TEST_REQUIRE(view, "Could not create a tile view");
	OATileObject obj{OA_UNIT, 3, "TEST", "Idle"};
	OATileImage image{};
	TEST_REQUIRE(api->object(view.get(), &obj, &image), "Expected a model for this pose");
	TEST_REQUIRE(image.width == 2 && image.height == 1 && image.x == -9 && image.y == 7 &&
	                 image.rgba && !std::memcmp(image.rgba, "abcdefgh", 8),
	             "Model offset, dimensions or RGBA bytes changed");
	obj.facing = 4;
	TEST_REQUIRE(!api->object(view.get(), &obj, &image), "An unknown facing must draw classic");
	obj.facing = 3;
	obj.pose = "Prone";
	TEST_REQUIRE(!api->object(view.get(), &obj, &image), "An unknown pose must draw classic");

	// A solid tile at (0,0,2) projects its roof centre to (0,-32) relative
	// to the map origin. Exercise the actual ABI without private game data.
	std::vector<OACityTile> tiles(960);
	std::memset(tiles[1].sprite, 1, sizeof(tiles[1].sprite));
	std::memset(tiles[1].solid, 1, sizeof(tiles[1].solid));
	std::vector<int32_t> layout(100000);
	layout[20000] = 1;
	uint8_t palette[256 * 4] = {0, 0, 0, 0, 123, 87, 41, 255};
	OACityFrame frame{tiles.data(), layout.data(), nullptr, 0, palette, 0, 123, 97, 60, 58};
	using namespace std::chrono_literals;
	auto waitForFrame = [&]()
	{
		const double began = since();
		auto deadline = std::chrono::steady_clock::now() + 10s;
		while (!api->city(view.get(), &frame, &image))
		{
			if (std::chrono::steady_clock::now() >= deadline)
				return false;
			std::this_thread::sleep_for(5ms);
		}
		NOTE("voxel frame after %.3f s of 10", since() - began);
		return true;
	};
	auto layerAt = [&](int x, int y)
	{
		x -= image.x;
		y -= image.y;
		if (!image.rgba || x < 0 || y < 0 || x >= image.width || y >= image.height)
			return -1;
		return int(image.rgba[(y * image.width + x) * 4 + 3]);
	};
	TEST_REQUIRE(waitForFrame() && layerAt(60, 26) == 3 && layerAt(8, 26) == 0,
	             "Expected an isolated third-floor tile at the game projection");
	auto revision = image.revision;
	frame.originX += 41;
	frame.originY -= 7;
	TEST_REQUIRE(api->city(view.get(), &frame, &image) && image.revision == revision &&
	                 layerAt(101, 19) == 3 && layerAt(60, 26) == 0,
	             "A small pan must translate the existing image immediately");
	layout[20000] = 0;
	TEST_REQUIRE(waitForFrame() && image.revision != revision && layerAt(101, 19) == 0,
	             "Removed scenery must disappear on the next accepted frame");
	return true;
}

// A red square lying flat, four units up, with one open mount and an engine inside. The
// light of its nozzle, its gun and its lamps is blue and well above it.
static void writeModels(const std::filesystem::path &directory)
{
	std::filesystem::create_directories(directory);
	std::ofstream out(directory / "models.dat", std::ios::binary);
	const std::string place = " 1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1\n", mesh = " 0 4 128 6 152 0\n",
	                  part = "part 0 0 0 6 0 1 0 0 0 1 0 0 0 0 0\n";
	out << "OAL3\nmodel HULL" << mesh << part << "slot 3 0" << place << "slot 4 1" << place
	    << "size -8 4 -8 8 4 8\nend 0 12 0\nend 0 12 0\nend 0 12 0\nend 0 12 0\n"
	       "exhaust 0 12 0\n"
	    << "model GUN" << mesh << part << "weapon gun 4 0 0 1\nmuzzle 0 12 0\n"
	    << "model TWIN" << mesh << part << "weapon gun 1 0 0 1\nmuzzle -2 0 6\nmuzzle 2 0 6\n"
	    << "model ENGINE" << mesh << part << "move flame 0 2" << place << "model LAMPS" << mesh
	    << part
	    << "device lamps 0 0 1\n"
	    // From afar it is green, with an error of a tenth of a unit.
	    << "model LEVELS" << mesh << part << "part 1 .1 0 6 0 0 1 0 0 1 0 0 0 0 0\n";
	for (auto shape : {"flame", "flash", "shield"})
		out << "model effect:" << shape << " 152 4 128 6 280 0\n";
	out << "\n";
	for (int i = 0; i < 4; i++)
	{
		const float vertex[] = {i & 1 ? 8.f : -8.f, 4, i & 2 ? 8.f : -8.f, 0, 1, 0, 0, 0};
		out.write(reinterpret_cast<const char *>(vertex), sizeof(vertex));
	}
	const uint32_t indices[] = {0, 1, 2, 2, 1, 3};
	out.write(reinterpret_cast<const char *>(indices), sizeof(indices));
	// Light is a flat square of one unit, with its picture spread over it.
	for (int i = 0; i < 4; i++)
	{
		const float u = float(i & 1), v = float(i / 2),
		            vertex[] = {u * 2 - 1, 0, v * 2 - 1, 0, 1, 0, u, v};
		out.write(reinterpret_cast<const char *>(vertex), sizeof(vertex));
	}
}

static bool checkScene(const char *path)
{
	std::unique_ptr<void, decltype(&SDL_UnloadObject)> library(SDL_LoadObject(path),
	                                                           SDL_UnloadObject);
	TEST_REQUIRE(library, "Could not load the 3D module: {0}", SDL_GetError());
	auto entry = reinterpret_cast<decltype(&openapoc_tile_renderer_v2)>(
	    SDL_LoadFunction(library.get(), "openapoc_tile_renderer_v2"));
	TEST_REQUIRE(entry, "Missing renderer ABI v2");
	auto api = entry();
	TEST_REQUIRE(api && api->frameSize == sizeof(OASceneFrame) &&
	                 api->objectSize == sizeof(OASceneObject) && api->strike,
	             "The module and the game disagree about the frame");

	// Flat ground around one square model.
	std::vector<OACityTile> tiles(960);
	std::memset(tiles[1].sprite, 1, sizeof(tiles[1].sprite));
	std::memset(tiles[1].solid, 1, sizeof(tiles[1].solid));
	std::vector<int32_t> layout(100000);
	for (int y = 40; y < 60; y++)
		std::fill_n(layout.begin() + y * 100 + 40, 20, 1);
	uint8_t palette[256 * 4] = {0, 0, 0, 0, 120, 120, 120, 255};
	// Red as well, for the tall city. The frame keeps pointing at it until the end.
	uint8_t colours[256 * 4] = {0, 0, 0, 0, 120, 120, 120, 255, 200, 30, 30, 255};
	const uint8_t green[] = {0, 255, 0, 255};
	const OAMount unknown{"NOTHING", 3, -1};
	OASceneObject object{};
	object.health = 1;
	object.id = "VEHICLE_1";
	object.type = "HULL";
	object.position[0] = object.position[1] = 1600;
	object.position[2] = object.shadow = 16;
	std::fill_n(object.tint, 4, 255);
	object.sprite = {green, 1, 1, -.5f, -.5f, 1};
	const OALight blast{{1580, 1600, 24}, {0, 0, 0}, {1, .6f, .2f}, 110};
	OASceneFrame frame{};
	frame.city = {tiles.data(), layout.data(), nullptr, 0, palette, 0, 160, 120, 0, 0};
	frame.yaw = 45;
	frame.pitch = 30;
	frame.scale = 4;
	frame.center[0] = frame.center[1] = 1600;
	frame.center[2] = 16;
	frame.objects = &object;
	frame.objectCount = 1;
	frame.dynamic = 1;
	frame.hour = 12;
	frame.dayPalette = frame.duskPalette = palette;
	frame.untouched = layout.data();
	OATileImage image{};
	using namespace std::chrono_literals;
	auto waitForScene = [&](void *view)
	{
		const double began = since();
		auto deadline = std::chrono::steady_clock::now() + 60s;
		while (!api->scene(view, &frame, &image))
		{
			if (std::chrono::steady_clock::now() >= deadline)
				return false;
			std::this_thread::sleep_for(20ms);
		}
		NOTE("scene after %.3f s of 60", since() - began);
		return true;
	};
	auto at = [&](int x, int y) { return image.rgba + (y * image.width + x) * 4; };
	auto sum = [&](int x, int y) { return at(x, y)[0] + at(x, y)[1] + at(x, y)[2]; };

	const Folder owned;
	const auto &folder = owned.path;
	writeModels(folder);
	{
		std::unique_ptr<void, decltype(api->destroy)> view(api->create(folder.string().c_str()),
		                                                   api->destroy);
		TEST_REQUIRE(view && waitForScene(view.get()), "Expected a 3D frame");
		TEST_REQUIRE(image.width == 160 && image.height == 120, "The frame has the wrong size");
		// The square floats four library units, or 4.9 map units, above its position.
		const auto red = at(80, 60 - 14);
		NOTE("scene-red rgb=%d %d %d margin_g=%d margin_b=%d drawn=%d", red[0], red[1], red[2], red[0]-2*red[1], red[0]-2*red[2], object.drawn);
		TEST_REQUIRE(object.drawn == OA_DRAWN_MODEL && red[0] > 2 * red[1] && red[0] > 2 * red[2],
		             "Expected the red model above its position: {0} {1} {2}", red[0], red[1],
		             red[2]);
		const int noon = sum(20, 60);
		frame.hour = 0;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image), "Night must draw");
		const int night = sum(20, 60), dark = sum(60, 60);
		NOTE("noon=%d night=%d limit=%d margin=%d dark=%d", noon, night, noon*2/3, noon*2/3-night, dark);
		TEST_REQUIRE(night > 0 && night < noon * 2 / 3, "Night {0} must be darker than noon {1}",
		             night, noon);
		// Equipment works as the game's state says, and only for a player who may know it.
		auto shown = [&](int channel = 2)
		{
			int total = 0;
			if (!api->scene(view.get(), &frame, &image))
				return -1;
			for (int y = 5; y < 32; y++)
				for (int x = 60; x < 100; x++)
					total += at(x, y)[channel];
			return total;
		};
		OAMount fitted[] = {{"GUN", 3, -1}, {"ENGINE", 4, -1}, {"LAMPS", -1, -1}};
		object.mounts = fitted;
		object.mountCount = 2;
		frame.seconds = .5;
		const int still = shown();
		TEST_REQUIRE(object.drawn == OA_DRAWN_MODEL && still >= 0, "Expected a fitted craft");
		fitted[0].shot = 0;
		const int flash = shown();
		{ const int again = shown(); NOTE("still=%d flash=%d margin=%d hold=%d", still, flash, flash-still-1000, again); }
		TEST_REQUIRE(flash > still + 1000 && shown() == flash,
		             "A shot must flash, and hold while the clock stands: {0} {1}", still, flash);
		auto fireEntry = reinterpret_cast<decltype(&openapoc_tile_fire_v1)>(
		    SDL_LoadFunction(library.get(), "openapoc_tile_fire_v1"));
		TEST_REQUIRE(fireEntry && fireEntry(), "Missing City firing extension");
		const auto fire = fireEntry();
		OAMount twin{"TWIN", 3, 0};
		OAFire round{&twin, {1700, 1600, 16.4f}, 0, 1};
		float tip[3];
		TEST_REQUIRE(fire->muzzle(view.get(), 0, &object, &round, tip) &&
		                 std::abs(tip[0] - 1606) < .01f && std::abs(tip[1] - 1602) < .01f,
		             "A north-facing craft must turn its first barrel east");
		round.barrel = 1;
		TEST_REQUIRE(fire->muzzle(view.get(), 0, &object, &round, tip) &&
		                 std::abs(tip[0] - 1606) < .01f && std::abs(tip[1] - 1598) < .01f,
		             "The next shot must leave the other barrel");
		twin.slot = 4;
		TEST_REQUIRE(!fire->muzzle(view.get(), 0, &object, &round, tip),
		             "A hidden mount has no visible muzzle");
		fitted[0].shot = 3;
		{ const int v = shown(); NOTE("flash-end=%d still=%d diff=%d", v, still, v-still); }
		TEST_REQUIRE(shown() == still, "A flash must end");
		object.thrust = 1;
		{ const int v = shown(); NOTE("engine=%d margin=%d", v, v-still-1000); }
		TEST_REQUIRE(shown() > still + 1000, "A hidden engine must burn at the craft's nozzle");
		const int jet = shown(0);
		object.burner = 1;
		{ const int v = shown(0); NOTE("jet=%d burner=%d margin=%d", jet, v, v-jet-1000); }
		TEST_REQUIRE(shown(0) > jet + 1000, "A fast craft must burn with a full, warm flame");
		object.mountCount = -1;
		{ const int v = shown(); NOTE("unknown=%d still=%d diff=%d", v, still, v-still); }
		TEST_REQUIRE(shown() == still, "Unknown equipment must not show by its light");
		object.thrust = object.burner = 0;
		object.mountCount = 3;
		{ const int v = shown(); NOTE("lamps=%d margin=%d", v, v-still-1000); }
		TEST_REQUIRE(shown() > still + 1000, "The lamps of a device must flash");
		object.mountCount = 0;
		object.shield = 1;
		const int shield = shown();
		object.hit = 1;
		{ const int v = shown(); NOTE("shield=%d still=%d hit=%d m1=%d m2=%d", shield, still, v, shield-still, v-shield); }
		TEST_REQUIRE(shield > still && shown() > shield,
		             "A shield must show, and more when struck");
		object.shield = object.hit = 0;
		// The red square hides the grey ground until it cloaks.
		shown();
		const int solid = at(80, 60 - 14)[1];
		object.tint[3] = 95;
		shown();
		const int cloaked = at(80, 60 - 14)[1];
		NOTE("solid=%d cloaked=%d margin=%d", solid, cloaked, cloaked-solid);
		TEST_REQUIRE(object.drawn == OA_DRAWN_MODEL && cloaked > solid,
		             "The ground must show through a cloaked craft: {0} {1}", solid, cloaked);
		object.tint[3] = 255;
		// The simpler shape serves up to 7.5 pixels to a unit, and takes over again below 6.5.
		// These are the answers of choose() in models/tiers.js.
		object.type = "LEVELS";
		const std::pair<double, bool> zooms[] = {{8, false},   {7, false},  {6.6, false},
		                                         {6.4, true},  {7.4, true}, {7, true},
		                                         {7.6, false}, {7.4, false}};
		for (auto [scale, simpler] : zooms)
		{
			frame.scale = scale;
			TEST_REQUIRE(api->scene(view.get(), &frame, &image), "Every zoom must draw");
			const auto pixel = at(80, 60 - int(3.5 * scale));
			NOTE("city-zoom scale=%.2f want=%s rgb=%d %d %d g-r=%d", scale, simpler?"simpler":"full", pixel[0], pixel[1], pixel[2], pixel[1]-pixel[0]);
			TEST_REQUIRE((pixel[1] > pixel[0]) == simpler,
			             "Expected the {0} shape at {1} pixels to a unit: {2} {3}",
			             simpler ? "simpler" : "full", scale, pixel[0], pixel[1]);
		}
		frame.scale = 4;
		object.type = "HULL";
		frame.lights = &blast;
		frame.lightCount = 1;
		{ const bool d = api->scene(view.get(), &frame, &image); NOTE("blast drew=%d sum=%d limit=%d margin=%d", d, sum(60,60), dark*5/4, sum(60,60)-dark*5/4); }
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && sum(60, 60) > dark * 5 / 4,
		             "A blast must light the ground beside it");
		// The wrong equipment would mislead, so the whole craft falls back.
		object.mounts = &unknown;
		object.mountCount = 1;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && object.drawn == OA_DRAWN_SPRITE,
		             "A craft with an unknown fitting must keep its classic picture");
	}
	// A tower and a hill of the original city, red on grey ground, in front of a vehicle. From
	// low and close they must keep their full height, whether or not there is a vehicle.
	{
		const auto paint = [&](int id, int colour)
		{
			std::memset(tiles[id].sprite, colour, sizeof(tiles[id].sprite));
			std::memset(tiles[id].solid, 1, sizeof(tiles[id].solid));
		};
		const int tower[] = {908, 907, 906, 904, 908, 907, 896}, soil = 2, slope = 60;
		for (int id : {908, 907, 906, 904, 896, soil, slope})
			paint(id, 2);
		for (int i = 0; i < 16384; i++)
			tiles[slope].solid[i] = i % 32 / 2 >= i / 1024;
		for (int z = 1; z <= 7; z++)
			layout[z * 10000 + 5252] = tower[z - 1];
		for (int z = 1; z <= 4; z++)
			layout[z * 10000 + 5054] = soil;
		layout[5 * 10000 + 5054] = slope;
		frame.dayPalette = frame.duskPalette = frame.city.palette = colours;
		frame.city.width = 320;
		frame.city.height = 280;
		frame.pitch = 12;
		frame.scale = 1.5;
		frame.hour = 12;
		frame.lightCount = object.mountCount = 0;
		std::unique_ptr<void, decltype(api->destroy)> view(api->create(folder.string().c_str()),
		                                                   api->destroy);
		TEST_REQUIRE(view && waitForScene(view.get()), "Expected a city with a tower and a hill");
		const auto red = [&](double x, double y, double z)
		{
			// CityCamera::project(), where a height is drawn sqrt(2 / 3) as long.
			const double turn = std::sqrt(.5), pitch = std::acos(-1.) * frame.pitch / 180;
			x -= frame.center[0];
			y -= frame.center[1];
			const auto pixel =
			    at(int(160 + frame.scale * (x - y) * turn),
			       int(140 + frame.scale *
			                     ((x + y) * turn * std::sin(pitch) -
			                      (z - frame.center[2]) * std::sqrt(2. / 3) * std::cos(pitch))));
			NOTE("tall x=%.0f y=%.0f z=%.0f rgb=%d %d %d r-1.5g=%.1f", x+frame.center[0], y+frame.center[1], z, pixel[0], pixel[1], pixel[2], pixel[0]-1.5*pixel[1]);
			return pixel[0] > 1.5 * pixel[1];
		};
		for (int vehicles : {0, 1})
		{
			frame.objectCount = vehicles;
			TEST_REQUIRE(api->scene(view.get(), &frame, &image), "The tall city must draw");
			TEST_REQUIRE(!red(1600, 1680, 60), "The ground must not pass for a building");
			for (int z : {100, 120})
				TEST_REQUIRE(red(1680, 1680, z), "The tower is missing at height {0} of 120", z);
			for (int z : {50, 84})
				TEST_REQUIRE(red(1744, 1616, z), "The hill is missing at height {0} of 88", z);
		}
	}
	// The real ruins of Toronto, which lie beside the module. Shots at the foot of the highest one
	// near the city bring it down, and it is down as well in a game that starts from these hits.
	const auto toronto = std::filesystem::path(path).parent_path() / "toronto.bin";
	if (std::filesystem::exists(toronto))
	{
		std::filesystem::copy_file(toronto, folder / "toronto.bin");
		const auto create = [&]
		{
			return std::unique_ptr<void, decltype(api->destroy)>(
			    api->create(folder.string().c_str()), api->destroy);
		};
		// The game keeps them in tiles, and gives them back from those.
		const Vec3<float> tile{32, 32, 16}, border{20, 20, 1};
		std::vector<OARuinHit> hits;
		bool exact = true;
		const auto strike =
		    [&](void *view, Vec3<float> from, Vec3<float> to, float power, Vec3<float> &at)
		{
			const int struck = api->strike(view, &from.x, &to.x, power, &at.x);
			if (power > 0 && struck >= OA_STRUCK_RUIN)
			{
				const Vec3<float> kept = at / tile + border, back = (kept - border) * tile;
				hits.push_back({{back.x, back.y, back.z}, power});
				exact &= back == at;
			}
			return struck;
		};
		// How high the ruins are at a place.
		const auto height = [&](void *view, float x, float y)
		{
			Vec3<float> at{x, y, 0};
			return strike(view, {x, y, 900}, {x, y, 0}, 0, at) == OA_STRUCK_RUIN ? at.z : 0;
		};
		auto view = create();
		TEST_REQUIRE(view && waitForScene(view.get()), "Expected a city among ruins");
		Vec3<float> top{0, 0, 0};
		for (float y = 3300; y < 4200; y += 20)
			for (float x = 0; x < 3200; x += 20)
				if (const float z = height(view.get(), x, y); z > top.z)
					top = {x, y, z};
		NOTE("ruins top=%.1f %.1f %.1f", top.x, top.y, top.z);
		TEST_REQUIRE(top.z > 100, "Expected a tower south of the city, not {0} units", top.z);
		frame.center[0] = top.x;
		frame.center[1] = top.y;
		frame.center[2] = top.z / 2;
		frame.pitch = 30;
		frame.scale = 1;
		const auto draw = [&](void *view)
		{
			std::vector<uint8_t> copy;
			if (api->scene(view, &frame, &image))
				copy.assign(image.rgba, image.rgba + image.width * image.height * 4);
			return copy;
		};
		// The part of the pixels that differ.
		const auto differ = [](const std::vector<uint8_t> &a, const std::vector<uint8_t> &b)
		{
			if (a.empty() || a.size() != b.size())
				return 1.;
			int count = 0;
			for (size_t i = 0; i < a.size(); i += 4)
				count += std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) +
				             std::abs(a[i + 2] - b[i + 2]) >
				         30;
			return count * 4. / double(a.size());
		};
		const auto whole = draw(view.get());
		Vec3<float> at;
		TEST_REQUIRE(strike(view.get(), {top.x, top.y, top.z + 60}, {0, top.y, top.z + 60}, 80,
		                    at) == OA_STRUCK_NOTHING &&
		                 height(view.get(), top.x, top.y) == top.z,
		             "A shot over the ruins must not touch them");
		const float foot = 16 + (top.z - 16) / 3;
		bool collapsed = false;
		for (int i = 0; i < 60 && !collapsed; i++)
		{
			const float aside = float(i % 5 - 2) * 12;
			collapsed =
			    strike(view.get(), {top.x + aside, top.y - 150.3f, foot + .7f},
			           {top.x + aside + .1f, top.y + 150, foot}, 80, at) == OA_STRUCK_COLLAPSE &&
			    height(view.get(), top.x, top.y) < top.z / 2;
		}
		NOTE("ruins collapsed=%d hits=%zu", collapsed, hits.size());
		TEST_REQUIRE(collapsed, "{0} hits did not bring the tower down", hits.size());
		TEST_REQUIRE(exact, "The game's units must keep the exact place of a hit");

		// Damaged ground at the edge of the city looks like bare land. It is no new room for ruins.
		const auto untouched = layout;
		frame.untouched = untouched.data();
		std::fill_n(layout.begin() + 9700, 300, 169);
		frame.ruinHits = hits.data();
		frame.ruinHitCount = int(hits.size());
		auto later = create();
		TEST_REQUIRE(later && waitForScene(later.get()), "Expected the city among broken ruins");
		for (float y = top.y - 200; y <= top.y + 200; y += 5)
			for (float x = top.x - 200; x <= top.x + 200; x += 5)
				TEST_REQUIRE(height(view.get(), x, y) == height(later.get(), x, y),
				             "The same hits left other ruins at {0}, {1}", x, y);
		// The view that saw it fall ends with the same picture.
		const auto broken = draw(later.get());
		later.reset();
		NOTE("ruins differ(whole,broken)=%.5f limit=0.01", differ(whole, broken));
		TEST_REQUIRE(differ(whole, broken) > .01, "The picture does not show the collapse");
		const auto deadline = std::chrono::steady_clock::now() + 60s;
		double left = 1;
		while ((left = differ(draw(view.get()), broken)) > .001)
		{
			TEST_REQUIRE(std::chrono::steady_clock::now() < deadline,
			             "The ruins fell to another picture: {0} of it differs", left);
			frame.seconds += .5;
			std::this_thread::sleep_for(20ms);
		}
NOTE("ruins converged left=%.5f after %.3f s of 60 (seconds=%.1f)", left, 60 - std::chrono::duration<double>(deadline - std::chrono::steady_clock::now()).count(), frame.seconds);
		frame.untouched = layout.data();
		frame.ruinHits = nullptr;
		frame.ruinHitCount = 0;
	}
	std::filesystem::remove(folder / "models.dat");
	{
		std::unique_ptr<void, decltype(api->destroy)> view(api->create(folder.string().c_str()),
		                                                   api->destroy);
		TEST_REQUIRE(view, "Could not create a view without models");
		for (int i = 0; i < 100; i++)
		{
			TEST_REQUIRE(!api->scene(view.get(), &frame, &image),
			             "Without models the view must stay classic");
			std::this_thread::sleep_for(50ms);
		}
	}
	return true;
}

// A green floor and a red square that lies flat, 20 library units above the feet of a unit. From
// afar the square is blue, with an error of .6 units.
static void writeBattle(const std::filesystem::path &directory)
{
	std::filesystem::create_directories(directory / "battle");
	auto write = [](std::ofstream &out, const auto &data)
	{ out.write(reinterpret_cast<const char *>(data.data()), data.size() * sizeof(data[0])); };
	const int corners[] = {0, 1, 2, 2, 1, 3};
	std::vector<float> floor;
	for (int i : corners)
		for (float value : {i % 2 * 24.f, i / 2 * 24.f, 2.f, 0.f, 0.f, 1.f, 24.f, 50.f})
			floor.push_back(value);
	// A prop: the same square a little higher, with a smooth normal that points up. Its picture
	// is blue on the left, for the full shape, and white on the right, for the simpler one.
	std::vector<uint16_t> coat(12);
	for (int left : {1024, 3072})
		for (int i : corners)
		{
			for (float value : {i % 2 * 24.f, i / 2 * 24.f, 4.f, 0.f, 0.f, 1.f, -1.f,
			                    128.f + 255 + 512 * 255 + (15 << 18)})
				floor.push_back(value);
			coat.push_back(uint16_t(left | 1 << 12));
			coat.push_back(2048);
		}
	const std::vector<uint32_t> atlas(2048 * 80, 0xff28a028);
	const std::string tileset = R"({"set":"09TEST","finishes":[],"tops":[],)"
	                            R"("meshes":[[0,6,0,0,-1,-1,-1,-1,-1,""]],)"
	                            R"("parts":[[1,0,0,0,0,"09G1"],[257,0,0,0,0,"09L1"],)"
	                            R"([258,0,0,0,0,"09L2"],[769,0,0,0,0,"09F1"],)"
	                            R"([770,0,0,0,0,"09F2"]],)"
	                            R"("tube":-1,"joined":-1,"faces":[-1,-1,-1],)"
	                            R"("props":{"whole":[[[0,0,0,0,["09F1"],[[6,6,0],[12,6,0.5]],[]],)"
	                            R"([0,1,0,0,["09F2"],[[6,6,0],[12,6,0.5]],[]]]],)"
	                            R"("single":[],"old":[],"layers":1,)"
	                            R"("fixtures":[["09L1",[[6,6,0],[12,6,0.5]],[]]],)"
	                            R"("pictures":[["test",0,0,0,1024]]}})";
	std::ofstream tiles(directory / "battle/09test.bin", std::ios::binary);
	write(tiles, std::vector<uint32_t>{0x324c4e47, uint32_t(floor.size()), 2048, 80,
	                                   uint32_t(tileset.size())});
	write(tiles, floor);
	write(tiles, coat);
	write(tiles, atlas);
	write(tiles, tileset);

	const std::string place = R"({"test":[0,512]})";
	std::vector<uint32_t> color(512 * 512), form(512 * 512, 0xff008080);
	for (size_t i = 0; i < color.size(); i++)
		color[i] = i % 512 < 256 ? 0xffc82020 : 0xffe0e0e0;
	std::ofstream pictures(directory / "battle/props.dat", std::ios::binary);
	write(pictures, std::vector<uint32_t>{uint32_t(place.size())});
	write(pictures, place);
	write(pictures, color);
	write(pictures, form);

	const std::string unit =
	    R"({"format":2,"names":["root","spine","grip_r","muzzle"],"clips":{},"models":{)"
	    R"("test":{"kind":"agent","art":"","rig":"humanoid","hands":1,)"
	    R"("nodes":[[0,-1,0,0,0,0,0,0,1,1,1,1],[1,0,0,10,0,0,0,0,1,1,1,1],)"
	    R"([2,1,2,0,3,0,0,0,1,1,1,1]],"skins":[],)"
	    R"("parts":[["body",0,0,-1,0,6,0,1,0,0,0,1,0,0,0,1],)"
	    R"(["body",1,0,-1,0,6,0,0,0,1,0,1,0,0,0,1]],"errors":[0.6],"clips":{},"vertices":[0,4],)"
	    R"("indices":[256,6],"pictures":[280,0],"covers":["AGENTTYPE_TEST"]},)"
	    R"("gun":{"kind":"weapon","art":"","rig":"","hands":1,"skins":[],"parts":[],)"
	    R"("nodes":[[0,-1,0,2,1,0,0,0,1,1,1,1],[3,0,0,0,5,0,0,0,1,1,1,1]],)"
	    R"("errors":[],"clips":{},"vertices":[0,4],"indices":[256,6],"pictures":[280,0],)"
	    R"("covers":["AEQUIPMENTTYPE_TEST"]}}})";
	std::ofstream models(directory / "battle/models.dat", std::ios::binary);
	write(models, std::vector<uint32_t>{uint32_t(unit.size())});
	write(models, unit);
	for (int i = 0; i < 4; i++)
	{
		std::vector<float> vertex(16);
		vertex[0] = i % 2 ? 8 : -8;
		vertex[1] = 20;
		vertex[2] = i / 2 ? 8 : -8;
		vertex[4] = 1;
		write(models, vertex);
	}
	write(models, std::vector<uint32_t>{0, 1, 2, 2, 1, 3});
}

// Drivers finish compiling a shader when it first draws, so only a drawn battle proves that its
// shaders work.
static bool checkBattle(const char *path)
{
	std::unique_ptr<void, decltype(&SDL_UnloadObject)> library(SDL_LoadObject(path),
	                                                           SDL_UnloadObject);
	TEST_REQUIRE(library, "Could not load the 3D module: {0}", SDL_GetError());
	auto entry = reinterpret_cast<decltype(&openapoc_battle_renderer_v1)>(
	    SDL_LoadFunction(library.get(), "openapoc_battle_renderer_v1"));
	TEST_REQUIRE(entry, "Missing battle renderer");
	auto api = entry();
	TEST_REQUIRE(api && api->frameSize == sizeof(OABattleFrame) &&
	                 api->unitSize == sizeof(OABattleUnit),
	             "The module and the game disagree about the battle's frame");

	std::vector<OABattlePart> parts;
	for (uint16_t i = 0; i < 64; i++)
		parts.push_back({uint16_t(i % 8), uint16_t(i / 8), 0, OA_GROUND, 1});
	OABattleUnit unit{};
	unit.type = "AGENTTYPE_TEST";
	unit.look = "";
	unit.position[0] = unit.position[1] = 96;
	unit.position[2] = 1.5;
	unit.ground = -1;
	OABattleFrame frame{};
	frame.tileset = "09test";
	frame.size[0] = frame.size[1] = 8;
	frame.size[2] = 1;
	frame.parts = parts.data();
	frame.partCount = int(parts.size());
	frame.revision = 1;
	frame.units = &unit;
	frame.unitCount = 1;
	frame.yaw = 45;
	frame.pitch = 30;
	frame.scale = 2;
	frame.center[0] = frame.center[1] = 96;
	frame.center[2] = 2;
	frame.level = frame.walls = 1;
	frame.width = 160;
	frame.height = 120;
	OATileImage image{};
	const Folder owned;
	const auto &folder = owned.path;
	writeBattle(folder);
	{
		std::unique_ptr<void, decltype(api->destroy)> view(api->create(folder.string().c_str()),
		                                                   api->destroy);
		TEST_REQUIRE(view && api->scene(view.get(), &frame, &image),
		             "The battle fell back to the classic view");
		TEST_REQUIRE(image.width == 160 && image.height == 120, "The battle has the wrong size");
		auto at = [&](int x, int y) { return image.rgba + (y * image.width + x) * 4; };
		// A height is drawn sqrt(2) * cos(pitch) / sqrt(3 / 2) times as long as in the map.
		const auto floor = at(30, 60), red = at(80, 60 - 34);
		NOTE("battle-floor rgb=%d %d %d m40=%d m_r=%d m_b=%d", floor[0], floor[1], floor[2], floor[1]-40, floor[1]-3*floor[0]/2, floor[1]-3*floor[2]/2);
		TEST_REQUIRE(floor[1] > 40 && floor[1] > 3 * floor[0] / 2 && floor[1] > 3 * floor[2] / 2,
		             "Expected the green floor: {0} {1} {2}", floor[0], floor[1], floor[2]);
		NOTE("battle-red rgb=%d %d %d m_g=%d m_b=%d drawn=%d", red[0], red[1], red[2], red[0]-2*red[1], red[0]-2*red[2], unit.drawn);
		TEST_REQUIRE(unit.drawn == OA_DRAWN_MODEL && red[0] > 2 * red[1] && red[0] > 2 * red[2],
		             "Expected the red model above the unit's feet: {0} {1} {2}", red[0], red[1],
		             red[2]);
		// The simpler shape serves up to 1.25 pixels to a unit, and takes over again below 1.09.
		const std::pair<double, bool> zooms[] = {{1.2, false}, {1.1, false}, {1.07, true},
		                                         {1.2, true},  {1.3, false}, {1.2, false}};
		for (auto [zoom, simpler] : zooms)
		{
			frame.scale = zoom * std::sqrt(2.);
			TEST_REQUIRE(api->scene(view.get(), &frame, &image), "Every zoom must draw");
			const auto pixel = at(80, 60 - int(24 * zoom));
			NOTE("battle-zoom zoom=%.2f want=%s rgb=%d %d %d b-r=%d rb-g=%d", zoom, simpler?"simpler":"full", pixel[0], pixel[1], pixel[2], pixel[2]-pixel[0], pixel[0]+pixel[2]-pixel[1]);
			TEST_REQUIRE((pixel[2] > pixel[0]) == simpler && pixel[1] < pixel[0] + pixel[2],
			             "Expected the {0} shape at {1} pixels to a unit: {2} {3} {4}",
			             simpler ? "simpler" : "full", zoom, pixel[0], pixel[1], pixel[2]);
		}
		frame.scale = 2;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image), "The first view must draw again");
		const int before = at(30, 60)[0];
		const OAShot shot{{0, 96, 2}, {192, 96, 2}, {1, 0, 0}, 4, {}, 0, 0};
		const OACloud smoke{OA_SMOKE, {96, 140, 2}, 12, {.5f, .5f, .5f}, 1, .5f, .5f};
		const OALight light{{40, 150, 8}, {0, 0, 0}, {1, .2f, .1f}, 90};
		frame.shots = &shot;
		frame.clouds = &smoke;
		frame.lights = &light;
		frame.shotCount = frame.cloudCount = frame.lightCount = 1;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image), "A shot must draw");
		NOTE("battle-light before=%d after=%d margin=%d", before, at(30,60)[0], at(30,60)[0]-before-10);
		TEST_REQUIRE(at(30, 60)[0] > before + 10, "A red light must reach the floor: {0} {1}",
		             before, at(30, 60)[0]);

		frame.shotCount = frame.cloudCount = frame.lightCount = 0;
		unit.item = "AEQUIPMENTTYPE_TEST";
		unit.hand = unit.nextHand = OA_AIMING;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && unit.hasMuzzle &&
		                 std::abs(unit.muzzle[0] - 94) < .01f &&
		                 std::abs(unit.muzzle[1] - 87) < .01f &&
		                 std::abs(unit.muzzle[2] - (2 + 12 / 1.633f)) < .01f,
		             "The muzzle must include the grip and the weapon's parent transform");
		unit.position[0] += 7;
		unit.aim = .4f;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && unit.hasMuzzle &&
		                 std::abs(unit.muzzle[0] - 101) < .01f && unit.muzzle[2] > 11,
		             "The muzzle must follow movement and pitched aim");
		unit.position[0] -= 7;
		unit.aim = 0;
		unit.hand = unit.nextHand = OA_AT_EASE;
		unit.item = nullptr;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && !unit.hasMuzzle,
		             "Removing the weapon must clear the muzzle");
		// Compare the rendered round, not just the socket returned by the model. Even
		// with no gun left in hand, its trail must start at the saved barrel tip.
		OAShot round{
		    {96, 96, 8}, {96, 84, 8}, {0, 0, 1}, 3, {0, {96, 96, 8}, {104, 88, 8}, 1}, .1f, 8};
		frame.shots = &round;
		frame.shotCount = 1;
		const auto pixels = [&]()
		{ return std::vector<uint8_t>(image.rgba, image.rgba + 4 * image.width * image.height); };
		TEST_REQUIRE(api->scene(view.get(), &frame, &image), "A released round must draw");
		const auto released = pixels();
		round.release = {};
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && pixels() != released,
		             "The round must not fire from the body centre");
		round.from[0] = 104;
		round.from[1] = 88;
		round.to[0] = 102;
		round.to[1] = 78;
		TEST_REQUIRE(api->scene(view.get(), &frame, &image) && pixels() == released,
		             "The rendered path must match the barrel after switching weapons");
		frame.shotCount = 0;
		// Whether the pixel at the middle of a tile of the prop is blue, white or neither.
		const auto look = [&](int y)
		{
			const float across = 5.5f - 4 - (y + .5f - 4), down = 5.5f - 4 + (y + .5f - 4);
			const float step = 24 * std::sqrt(.5f) * float(frame.scale);
			const auto pixel =
			    at(int(80 + across * step), int(60 + down * step / 2 - 2.8f * float(frame.scale)));
			NOTE("prop y=%d scale=%.2f rgb=%d %d %d blue_m=%d,%d white_m=%d,%d", y, frame.scale, pixel[0], pixel[1], pixel[2], pixel[2]-3*pixel[0]/2, pixel[2]-3*pixel[1]/2, pixel[0]-3*pixel[1]/4, pixel[2]-3*pixel[1]/4);
			return pixel[2] > 3 * pixel[0] / 2 && pixel[2] > 3 * pixel[1] / 2   ? "blue"
			       : pixel[0] > 3 * pixel[1] / 4 && pixel[2] > 3 * pixel[1] / 4 ? "white"
			                                                                    : "neither";
		};
		const auto expect = [&](double scale, std::string first, std::string second)
		{
			frame.scale = scale;
			TEST_REQUIRE(api->scene(view.get(), &frame, &image), "A prop must draw");
			TEST_REQUIRE(look(3) == first && look(4) == second,
			             "Expected {0} and {1} at {2} pixels to a unit: {3} {4}", first, second,
			             scale, look(3), look(4));
			return true;
		};
		parts.push_back({5, 3, 0, OA_FEATURE, 1});
		parts.push_back({5, 4, 0, OA_FEATURE, 2});
		frame.parts = parts.data();
		frame.partCount = int(parts.size());
		frame.revision = 2;
		// The rule of models/tiers.js, for an error of half a unit.
		if (!expect(2, "blue", "blue") || !expect(1.4, "blue", "blue") ||
		    !expect(1.2, "white", "white") || !expect(1.4, "white", "white") ||
		    !expect(1.6, "blue", "blue"))
			return false;
		// Half a prop is none: what is left has its original shape.
		frame.partCount--;
		frame.revision = 3;
		if (!expect(2, "neither", "neither"))
			return false;
		// A lamp hangs on one kind of wall only, and has its own levels.
		parts.pop_back();
		parts.back() = {5, 3, 0, OA_LEFT_WALL, 1};
		parts.push_back({5, 4, 0, OA_LEFT_WALL, 2});
		frame.parts = parts.data();
		frame.partCount = int(parts.size());
		frame.revision = 4;
		if (!expect(2, "blue", "neither") || !expect(1.2, "white", "neither"))
			return false;
	}
	return true;
}

int main(int argc, char **argv)
{
	// The framework's own options follow the modules.
	const bool scene = argc > 3 && std::strncmp(argv[3], "--", 2);
	NOTE("start");
	if (const char *only = std::getenv("PROBE_ONLY")) {
		const std::string o = only;
		bool ok = true;
		for (size_t at = 0; ok && at < o.size();) {
			size_t comma = o.find(char(44), at); if (comma == std::string::npos) comma = o.size();
			const std::string part = o.substr(at, comma - at); at = comma + 1;
			ok = part == "battle" ? checkBattle(argv[3]) : part == "scene" ? checkScene(argv[3]) : checkModule(argv[1], argv[2]);
		}
		NOTE("only %s -> %d", only, ok);
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}
	return argc >= 3 && checkModule(argv[1], argv[2]) &&
	               (!scene || (checkScene(argv[3]) && checkBattle(argv[3])))
	           ? EXIT_SUCCESS
	           : EXIT_FAILURE;
}
