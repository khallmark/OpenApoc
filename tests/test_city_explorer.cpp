#include "game/ui/tileview/citymesh.h"
#ifdef CITY_FLIGHT
#include "game/ui/tileview/cityflight.h"
#endif
#ifdef CITY_GLES
#include "game/ui/tileview/citygl.h"
#endif
#ifdef GROUND_GLES
#include "game/ui/tileview/groundgl.h"
#endif
#include "tests/test_helpers.h"
#include <algorithm>
#include <cmath>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

static bool cameraProjection()
{
	CityCamera camera;
	camera.scale = std::sqrt(2.0);
	const auto origin = camera.center;
	const auto x = camera.project(origin + Vec3<double>{32, 0, 0});
	const auto y = camera.project(origin + Vec3<double>{0, 32, 0});
	const auto z = camera.project(origin + Vec3<double>{0, 0, 16});
	TEST_REQUIRE(std::abs(x.x - 32) < 1e-6 && std::abs(y.x + 32) < 1e-6 &&
	                 std::abs(x.y - 16) < 1e-6 && std::abs(y.y - 16) < 1e-6 &&
	                 std::abs(z.y + 16) < 1e-6,
	             "The classic projection must match the sprite grid");
	camera.orbit(123, -50);
	const Vec2<double> cursor{80, -44};
	const auto anchor = camera.plane(cursor, 96);
	camera.zoom(2.5, cursor, 96);
	const auto after = camera.project(anchor);
	TEST_REQUIRE(std::abs(after.x - 80) < 1e-6 && std::abs(after.y + 44) < 1e-6,
	             "Zoom should leave the selected roof under the cursor");
	return true;
}

static bool exposedFaces()
{
	CityMesh mesh;
	mesh.tiles.resize(3);
	mesh.tiles[1].solid.set();
	mesh.tiles[1].sprite[4] = 27;
	mesh.tiles[2].solid.set(32 * 8 + 1024 * 5);
	mesh.tiles[2].sprite[0] = 11;
	mesh.layout[99] = mesh.layout[100] = mesh.layout[101] = 1;
	mesh.layout[102] = 2;
	mesh.build();
	int area = 0, tops = 0;
	for (const auto &face : mesh.faces)
	{
		area += face.width * face.height;
		if (face.direction == 4)
		{
			tops++;
		}
	}
	TEST_REQUIRE(tops == 4, "Each roof must be a single merged rectangle");
	TEST_REQUIRE(area == 3 * (4 * 512 + 1024) + 5 - 2 * (512 + 1),
	             "Only touching voxels hide faces, never a wrapped row or a whole partial wall");
	for (auto index : mesh.tiles[1].paint)
	{
		TEST_REQUIRE(index == 27, "Extend the only opaque texel to the entire surface");
	}
	return true;
}

static bool depthAndTexture()
{
	CityMesh mesh;
	mesh.tiles.resize(3);
	for (int i : {1, 2})
	{
		mesh.tiles[i].solid.set();
		mesh.tiles[i].sprite.fill(i);
	}
	mesh.layout[0] = 1;
	mesh.layout[10000] = 2;
	mesh.tiles[2].sprite[16 * 65 + 32] = 3;
	mesh.build();
	CityCamera camera;
	camera.center = {16, 16, 32};
	camera.scale = std::sqrt(2.0);
	std::vector<Colour> palette(256);
	palette[1] = COLOUR_RED;
	palette[2] = COLOUR_WHITE;
	palette[3] = {10, 20, 30};
	TEST_REQUIRE(std::abs(mesh.pickHeight(camera, {0, 0}) - 32) < 0.4,
	             "Zoom uses the front roof rather than the ground");
	std::vector<Colour> pixels(64 * 80);
	std::reverse(mesh.faces.begin(), mesh.faces.end());
	mesh.render(camera, {64, 80}, palette, pixels.data(), {CityMesh::Style::Projection});
	TEST_REQUIRE(pixels[40 * 64 + 32] == palette[3], "Sample original sprite at pixel centers");
	TEST_REQUIRE(pixels[40 * 64 + 33] == COLOUR_WHITE, "Preserve adjacent paint");
	TEST_REQUIRE(pixels[62 * 64 + 32] == COLOUR_WHITE, "Upper wall is visible");
	TEST_REQUIRE(pixels[79 * 64 + 32] == COLOUR_RED, "Lower storey is visible below the wall");
	camera.scale = 0.2;
	mesh.render(camera, {64, 80}, palette, pixels.data(), {CityMesh::Style::Filled});
	TEST_REQUIRE(pixels[40 * 64 + 32].r > 200, "Distant roofs average neighbouring paint");
	palette[2] = COLOUR_RED;
	mesh.render(camera, {64, 80}, palette, pixels.data(), {CityMesh::Style::Filled});
	TEST_REQUIRE(pixels[40 * 64 + 32].g < 10, "Changing the palette updates distant roofs");
	camera.scale = std::sqrt(2.0);
	palette[2] = COLOUR_WHITE;
	mesh.layout[20101] = 1;
	mesh.build();
	std::reverse(mesh.faces.begin(), mesh.faces.end());
	mesh.render(camera, {64, 80}, palette, pixels.data(), {CityMesh::Style::Projection});
	TEST_REQUIRE(pixels[62 * 64 + 32] == COLOUR_RED, "Closer roof wins regardless of draw order");

	// Two coincident roofs straddle every strip of an odd-width viewport.
	mesh.faces = {{{0, 0, 1}, 1, 4, 16, 0, 0, 32, 32}, {{0, 0, 1}, 2, 4, 16, 0, 0, 32, 32}};
	for (auto expected : {COLOUR_RED, COLOUR_WHITE})
	{
		mesh.render(camera, {53, 9}, palette, pixels.data(), {CityMesh::Style::Projection});
		for (int x = 0; x < 53; x++)
			TEST_REQUIRE(pixels[3 * 53 + x] == expected,
			             "First roof wins depth ties across strips");
		std::reverse(mesh.faces.begin(), mesh.faces.end());
	}
	return true;
}

static bool rebuiltRamp()
{
	CityMesh mesh;
	mesh.tiles.resize(941);
	for (int id : {14, 54, 937, 940})
		mesh.tiles[id].solid.set();
	mesh.tiles[14].sprite.fill(1);
	mesh.tiles[14].sprite[13 * 65 + 56] = 185;
	mesh.layout[10101] = 937;
	mesh.layout[10102] = 940;
	mesh.layout[10301] = 54;
	mesh.layout[10302] = 14;
	mesh.build();
	auto height = [&](double x, double y) { return mesh.scene.detailHeight({x, y, 0}, {0, 0, 1}); };
	TEST_REQUIRE(height(32, 112) == 34 && height(48, 112) == 26 && height(64, 112) == 18 &&
	                 height(80, 112) == 18,
	             "Bridge and street must meet at the landing");
	TEST_REQUIRE(height(33, 112) > 33.9 && height(63, 112) < 18.1,
	             "The free ramp must ease into both landings");
	TEST_REQUIRE(std::abs(height(91, 98) - 31.6) < .001,
	             "Rebuilding a road must preserve its lamp");
	CityCamera camera;
	camera.pitch = 90;
	camera.scale = 2;
	camera.center = {56, 48, 0};
	// The reconstructed slope drops from 34 to 18. Its rotated neighbour rises again.
	TEST_REQUIRE(std::abs(mesh.pickHeight(camera, {0, 0}) - 22) < .001,
	             "Zoom must intersect the sloping road");
	TEST_REQUIRE(std::abs(mesh.pickHeight(camera, {0, 0}, CityMesh::Style::Voxels) - 32) < .4,
	             "Raw mode must retain the original hit box");
	camera.center.x = 88;
	TEST_REQUIRE(std::abs(mesh.pickHeight(camera, {0, 0}) - 30) < .001,
	             "Uphill ramps must face the opposite way");
	camera.center.y += 5;
	std::vector<Colour> palette(256), pixels(32 * 32);
	palette[1] = COLOUR_RED;
	mesh.render(camera, {32, 32}, palette, pixels.data(),
	            {CityMesh::Style::Upscaled, true, false, true});
	TEST_REQUIRE(pixels[16 * 32 + 16].r > 150 && pixels[16 * 32 + 16].b < 30,
	             "Camera motion must paint ramps before the full texture cache exists");
	mesh.render(camera, {32, 32}, palette, pixels.data(), {CityMesh::Style::Upscaled});
	auto surface = pixels[16 * 32 + 16];
	TEST_REQUIRE(surface.r > 150 && surface.b < 30,
	             "Continue the street asphalt up the tunnel ramp");
	mesh.render(camera, {32, 32}, palette, pixels.data(), {CityMesh::Style::Mesh});
	TEST_REQUIRE(pixels[16 * 32 + 16].b > pixels[16 * 32 + 16].r, "Mesh mode must ignore paint");
	return true;
}

static bool narrowSunBed()
{
	CityMesh mesh;
	mesh.tiles.resize(253);
	mesh.layout[10100] = 249;
	mesh.layout[10101] = 251;
	mesh.layout[10200] = 246;
	mesh.layout[10201] = 248;
	mesh.layout[20100] = 243;
	mesh.layout[20101] = 240;
	// Only wider beds include tile 247, but even the smallest bed uses its copper.
	mesh.tiles[247].sprite.fill(140);
	mesh.build();
	CityCamera camera;
	camera.center = {16, 80, 0};
	camera.pitch = 90;
	std::vector<Colour> palette(256), pixels(9 * 9);
	palette[140] = COLOUR_RED;
	mesh.render(camera, {9, 9}, palette, pixels.data(), {CityMesh::Style::Upscaled, false});
	TEST_REQUIRE(pixels[40].r > 150 && pixels[40].b < 30, "Missing borrowed copper texture");
	return true;
}

static bool rotundaCourses()
{
	CityMesh mesh;
	mesh.tiles.resize(875);
	// The 4×4 footprint starts at (0,0). Insert an extra drum on the second dome.
	for (int i : {0, 1})
	{
		int p = 10302 + 6 * i;
		mesh.layout[p - 202] = 832;
		mesh.layout[p] = 824;
		mesh.layout[p + 10000] = 835;
		if (i)
			mesh.layout[p + 20000] = 835;
		mesh.layout[p + (5 + i) * 10000] = 868;
	}
	mesh.build();
	for (int i : {0, 1})
	{
		// The cap is offset from the tile center to match its painted silhouette.
		double x = 49 + 192 * i;
		auto height = [&](double y) { return mesh.scene.detailHeight({x, y, 0}, {0, 0, 1}); };
		TEST_REQUIRE(std::abs(height(75) - (96 + 16 * i)) < .001,
		             "An extra drum must raise the dome by one floor");
		TEST_REQUIRE(height(135) == 59 + 16 * i && height(139) == 0,
		             "Entrance must follow the same offset and extend past the dome");
	}
	return true;
}

static bool plantFinJoints()
{
	CityMesh mesh;
	mesh.tiles.resize(703);
	// Minimal twin plant with a single link section at (1, 3).
	mesh.layout[30000] = 694;
	mesh.layout[30201] = 686;
	mesh.layout[30301] = 684;
	mesh.layout[30401] = 673;
	mesh.layout[50401] = 676;
	mesh.build();
	// Both stack mouths and all four banks mirror around the pipe crown.
	TEST_REQUIRE(mesh.scene.detailHeight({50, 106.1, 0}, {0, 0, 1}) == 68,
	             "The pipe crown must bisect the opening");
	for (int wing : {-1, 1})
		for (int side : {-1, 1})
		{
			auto height = [&](double x, double y)
			{ return mesh.scene.detailHeight({50 + side * x, 106.1 + wing * y, 0}, {0, 0, 1}); };
			TEST_REQUIRE(height(10.5, 41) == 86, "Stack rims must line up with the pipe");
			for (int i : {0, 1, 2})
			{
				double x = 14 + 4 * i, y = 12 + 4 * i;
				TEST_REQUIRE(height(x, 22.11) == 60 && height(x, 22.09) == 60,
				             "Each fin must sit flush with the wing roof");
				TEST_REQUIRE(height(11.99, y) == 60 && height(12.01, y) == 60,
				             "Fin must sit flush with the link roof");
				TEST_REQUIRE(height(x, y) == 60 && height(x, y - 4) == 0,
				             "Each corner must have a stepped triangular footprint");
			}
		}
	return true;
}

#ifdef CITY_FLIGHT
static bool manualFlight()
{
	std::vector<uint8_t> heights(3200 * 3200);
	// A single high sample in the next roof cell should stop the bike's nose.
	heights[1760 * 3200 + 1616] = 100;
	CityFlight flight(heights, {50, 50}, 17);
	flight.paused = true;
	flight.following = false;
	auto &bike = flight.actors[0];
	auto wing = flight.actors[1].position;
	flight.advance(.5, 1, 0, 0);
	TEST_REQUIRE(bike.position.y >= 1769 && bike.position.y < 1769.4,
	             "The five-unit clearance must stop the bike before the roof");
	flight.advance(.5, 0, 0, 1);
	flight.advance(.5, 1, 0, 0);
	TEST_REQUIRE(std::abs(bike.position.z - 116) < 1e-8 && bike.position.y < 1742,
	             "Climbing above the roof must allow forward movement");
	TEST_REQUIRE(flight.ticks == 0 && flight.actors[1].position == wing && flight.pulses.empty(),
	             "Manual controls must leave the paused encounter frozen");
	flight.paused = false;
	flight.following = true;
	for (int i = 0; i < 30; i++)
		flight.advance(1. / 60, 0, 0, 0);
	TEST_REQUIRE(flight.ticks == 72 && flight.view({640, 360}).camera.center == bike.position,
	             "Follow must resume on the rider and preserve fractional simulation steps");
	return true;
}
#endif

#ifdef CITY_GLES
static bool citySprites()
{
	std::vector<uint8_t> image(BakedCity::spriteBytes);
	image[4] = image[7] = image[1029] = image[1031] = 255;
	// (0, 3200, 16) projects to the very left edge at row 1744. At this
	// density each output column spans two source pixels and each row three.
	CityCamera camera{45, 30, {0, 3200, 16}, std::sqrt(2.)};
	image[2048 + 1744 * 6400] = image[2048 + 1747 * 6400 + 2] = 1;
	std::array<Colour, 9> pixels;
	for (bool dusk : {false, true})
	{
		pixels.fill(COLOUR_WHITE);
		BakedCity::drawSprites(image, camera, {6, 9}, {3, 3}, dusk, pixels.data());
		for (int i = 0; i < 9; i++)
		{
			Colour expected = dusk ? Colour{0, 255, 0} : COLOUR_RED;
			TEST_REQUIRE((i == 4 || i == 8) ? pixels[i] == expected : !pixels[i].a,
			             "City sprite sampling must preserve pixel centers, clipping and palette");
		}
	}
	return true;
}
#endif

#ifdef GROUND_GLES
static bool groundMotion()
{
	GroundMesh map;
	map.size = {2, 1, 2};
	map.atlasSize = {1024, 40};
	map.atlas.resize(1024 * 40);
	// Two instances use the same upward-facing triangle, different sprite columns.
	map.vertices = {0, 0, 0, 0, 0, 1, 4, 4, 24, 0, 0, 0, 0, 1, 4, 4, 0, 24, 0, 0, 0, 1, 4, 4};
	map.atlas[10 * 1024 + 6] = COLOUR_RED;
	map.atlas[10 * 1024 + 38] = {0, 255, 0};
	map.instances = {{0, 0, 0, 0}, {1, 0, 0, 8}, {0, 0, 1, 9}};
	map.batches = {{0, 3, 2, 0, 0}, {0, 3, 1, 1, 16}};
	double top = City3D::pi / 2;
	GroundCamera camera{top, top, 1 / sqrt(2.), {3, -2}, 2, false, true, false, 0};
	std::vector<Colour> pixels(64 * 40);
	const auto &left = pixels[10 * 64 + 15], &right = pixels[10 * 64 + 39];
	map.drawMotion(camera, {64, 40}, pixels.data());
	TEST_REQUIRE(left.g > 200 && right.g > 200, "Upper wall must cover the left floor");
	camera.walls = false;
	map.drawMotion(camera, {64, 40}, pixels.data());
	TEST_REQUIRE(left.r > 200 && right.g > 200, "Hiding walls must reveal both floor textures");
	camera.solo = true;
	map.drawMotion(camera, {64, 40}, pixels.data());
	TEST_REQUIRE(!left.a && !right.a, "Solo must leave hidden floors transparent");
	map.sprites = {{1, 0, 1, 0}, {1, 0, 1, 8}};
	map.atlasSize = {2048, 160};
	map.atlas.assign(2048 * 160, {0, 0, 0, 0});
	map.atlas[56 * 2048 + 32] = COLOUR_RED;
	map.atlas[56 * 2048 + 96] = COLOUR_WHITE;
	camera = {City3D::pi / 4, City3D::pi / 6, 1, {0, 0}, 2, true, true, false, .75};
	map.drawMotion(camera, {64, 40}, pixels.data());
	TEST_REQUIRE(pixels[14 * 64 + 44] == COLOUR_WHITE,
	             "Overlapping sprites must retain painter order while panning");
	camera.spriteFraction = .5;
	map.drawMotion(camera, {64, 40}, pixels.data());
	TEST_REQUIRE(!pixels[14 * 64 + 44].a, "Sprites must stop at the moving comparison split");
	return true;
}

static bool groundDestination()
{
	BakedCity city;
	city.views = {{"57", {100, 200, 60}, 1, 1, 45, 30},
	              {"62", {180, 200, 18}, 1, 1, 45, 30},
	              {"ramp", {141, 200, 0}, 1, 1, 45, 30}};
	TEST_REQUIRE(city.groundSet(1, {4, 200, 60}) == 2 && city.groundSet(1, {5, 200, 0}) == 32,
	             "Only landmarks strictly within three tiles count, regardless of altitude");
	TEST_REQUIRE(city.groundSet(1, {140, 200, 18}) == 32 && city.groundSet(1, {141, 200, 0}) == 25,
	             "Nearest mapped view wins, with the first view breaking ties");
	TEST_REQUIRE(city.groundSet(2, {180, 200, 0}) == 22 && city.groundSet(5, {180, 200, 0}) == 26,
	             "The same landmark can have a different function on another difficulty");
	return true;
}
#endif

int compareCityExplorer(bool frames);
int compareGroundExplorer(bool desktop);
int main(int argc, char **argv)
{
#ifdef GROUND_GLES
	if (argc == 2 && (std::string(argv[1]) == "--render-ground" ||
	                  std::string(argv[1]) == "--render-ground-desktop"))
		return compareGroundExplorer(std::string(argv[1]) == "--render-ground-desktop");
#endif
	if (argc == 2 &&
	    (std::string(argv[1]) == "--compare-js" || std::string(argv[1]) == "--render-js"))
		return compareCityExplorer(std::string(argv[1]) == "--render-js");
	if (config().parseOptions(argc, argv))
		return EXIT_FAILURE;
	return runTestSuite({{"Orbit and zoom", cameraProjection},
	                     {"Exposed faces", exposedFaces},
#ifdef CITY_GLES
	                     {"City sprite camera and palettes", citySprites},
#endif
#ifdef CITY_FLIGHT
	                     {"Manual flight and paused encounters", manualFlight},
#endif
#ifdef GROUND_GLES
	                     {"Ground destination", groundDestination},
	                     {"Ground camera motion", groundMotion},
#endif
	                     {"Reconstructed road and raw collision geometry", rebuiltRamp},
	                     {"Two-tile sun bed", narrowSunBed},
	                     {"District rotunda and entrance", rotundaCourses},
	                     {"Twin plant fin joints", plantFinJoints},
	                     {"Sprite projection and depth", depthAndTexture}});
}
