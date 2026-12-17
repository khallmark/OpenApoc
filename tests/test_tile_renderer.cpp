#include "game/ui/tileview/tilerenderer.h"
#include "tests/test_helpers.h"
#include <SDL_loadso.h>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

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
		auto deadline = std::chrono::steady_clock::now() + 10s;
		while (!api->city(view.get(), &frame, &image))
		{
			if (std::chrono::steady_clock::now() >= deadline)
				return false;
			std::this_thread::sleep_for(5ms);
		}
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

int main(int argc, char **argv)
{
	return argc >= 3 && checkModule(argv[1], argv[2]) ? EXIT_SUCCESS : EXIT_FAILURE;
}
