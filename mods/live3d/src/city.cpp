#include "city.h"
#include "air.h"
#include "alien.h"
#include "burning.h"
#include "citygl.h"
#include "cityinput.h"
#include "fleet.h"
#include "toronto.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstring>
#include <future>
#include <iostream>
#include <string_view>
#include <utility>

namespace OpenApoc
{
namespace
{
using City3D::Point;
using namespace std::chrono_literals;

// Hand-made shapes reach past the parts they stand for, into empty cells and over parts that
// they leave alone. Find the nearest of their own parts for what is there.
std::vector<int> owners(const CityMesh &mesh)
{
	std::vector<int> owner(100000, -1), reach(100000, INT_MAX);
	std::vector<int> touched;
	const auto own = [&](int cell)
	{ return mesh.layout[cell] && mesh.scene.parts[cell] != City3D::Part::Original; };
	for (int cell = 0; cell < 100000; cell++)
		if (own(cell))
		{
			owner[cell] = cell;
			reach[cell] = 0;
		}
	for (const auto &item : mesh.scene.instances)
	{
		item.visit(touched);
		for (int cell : touched)
			for (int other : touched)
			{
				if (!own(other))
					continue;
				const int x = cell % 100 - other % 100, y = cell / 100 % 100 - other / 100 % 100,
				          z = cell / 10000 - other / 10000, distance = x * x + y * y + z * z;
				if (distance < reach[cell])
				{
					reach[cell] = distance;
					owner[cell] = other;
				}
			}
	}
	return owner;
}

// The mesh leaves out what the part above hides. Add the tops of solid tiles under other tiles,
// or the city would be open there when that part goes or fades.
void cover(CityMesh &mesh)
{
	std::vector<bool> solid(mesh.tiles.size());
	for (size_t i = 1; i < solid.size(); i++)
		solid[i] = (mesh.tiles[i].solid >> 15 * 1024).count() == 1024;
	const auto hidden = [&](int p)
	{
		const int id = mesh.layout[p];
		return id && solid[id] && mesh.layout[p + 10000] &&
		       mesh.scene.parts[p] == City3D::Part::Original;
	};
	// A hand-made model may lie in the plane of the ground that it hides. That ground stays a
	// voxel lower.
	const auto low = [&](int p)
	{ return p < 10000 && hidden(p) && mesh.scene.parts[p + 10000] != City3D::Part::Original; };
	for (int p = 0; p < 90000; p++)
	{
		if (!hidden(p))
			continue;
		const Vec3<int> cell{p % 100, p / 100 % 100, p / 10000};
		const int id = mesh.layout[p];
		const auto add = [&](int direction, int plane, int v, int height)
		{ mesh.faces.push_back({cell, id, direction, plane, 0, v, 32, height, id}); };
		if (mesh.scene.parts[p + 10000] == City3D::Part::Original)
			add(4, 16, 0, 32);
		if (!low(p))
			continue;
		add(4, 15, 0, 32);
		// Close the step up to the ground around it.
		if (cell.x > 0 && !low(p - 1))
			add(0, 0, 15, 1);
		if (cell.x < 99 && !low(p + 1))
			add(1, 32, 15, 1);
		if (cell.y > 0 && !low(p - 100))
			add(2, 0, 15, 1);
		if (cell.y < 99 && !low(p + 100))
			add(3, 32, 15, 1);
	}
}

// Paint the paving under a Space Port's fins in its own bluer shades, over the usual one, which
// other places share. buildings.js does the same for the published scenes.
void pave(CityMesh &mesh, std::vector<int> &owner)
{
	std::map<int, sp<City3D::Model>> floors;
	for (const int p : mesh.scene.decks)
	{
		const int t = mesh.layout[p];
		auto &floor = floors[t];
		if (!floor)
		{
			// To the right of the tiles' own pictures the atlas is empty.
			constexpr int width = 67, height = 35;
			const int left = 32 * 80 + 8 + (int(floors.size()) - 1) * 80, top = 8;
			for (int y = 0; y <= 32; y++)
				for (int x = 0; x <= 64; x++)
				{
					// Reach past the diamond without pulling soil into the filtered seams.
					const int edge = (std::abs(x - 32) + 1) / 2;
					const int v = std::max(edge, std::min(y, 32 - edge));
					int c = mesh.tiles[t].sprite[65 * v + x];
					if (!c)
						c = t == 941 ? 22 : 24;
					// Keep the guide lights, crosshairs and dots as they are.
					mesh.scene.atlas[(top + y + 1) * City3D::atlasWidth + left + x + 1] =
					    c == 22 || c == 24 ? c + 1 : c;
				}
			const City3D::Sheet sheet{left, top, width, height};
			floor = mksp<City3D::Model>();
			City3D::Quad quad{
			    {Point{-16, -16, 16.04}, {16, -16, 16.04}, {16, 16, 16.04}, {-16, 16, 16.04}},
			    {},
			    1,
			    -1,
			    uint8_t(t >= 941 ? 2 : 0)};
			for (int i = 0; i < 4; i++)
				quad.uv[i] = sheet(33 + quad.points[i].x - quad.points[i].y,
				                   17 + (quad.points[i].x + quad.points[i].y) / 2);
			floor->quads.push_back(quad);
		}
		mesh.scene.instances.push_back(
		    {floor, {p % 100 * 32 + 16, p / 100 % 100 * 32 + 16, p / 10000 * 16}, 0, 24});
		// It lies just inside the cell above, and goes when the paving does.
		if (p < 90000 && !mesh.layout[p + 10000])
			owner[p + 10000] = p;
	}
}

// A built city and what is worked out from it.
struct City
{
	CityMesh mesh;
	std::vector<City3D::Instance> walls;
	std::vector<int> owner;
	up<CityLightMap> light;
	up<Ground> ground;
	up<Toronto> land; // only if it differs from that of the last city
};

} // namespace

struct CityView::State
{
	std::string directory;
	std::vector<CityTile> tiles;
	std::vector<int> lots;
	std::vector<Colour> palette;
	// The parts in the city being built or shown, and the game's own as of the last frame.
	std::vector<int> requested, built, latest;
	std::vector<int> untouched; // the map before any damage
	bool dimension = false;     // whether that is the Alien Dimension
	up<AlienCity> alien;        // the viewer's scene of it
	Murk murk;
	std::vector<uint8_t> gone;
	std::chrono::steady_clock::time_point changed;
	std::vector<Colour> day, dusk;
	// The renderer needs the last city once more to see what the new one changes.
	up<City> city, last;
	CityGL gpu;
	up<Fleet> fleet;
	up<Toronto> toronto;
	Air air;
	// The bare land that `toronto` was cut for.
	std::vector<uint8_t> settled;
	// Only the worker touches a city that is being built. A view that closes waits for it here, so
	// all that the worker uses comes before this.
	std::future<up<City>> pending;
	std::future<void> freed;
	std::string problem; // why this view cannot go on
	// The last picture, what it showed and how each object was drawn.
	const Colour *pixels = nullptr;
	std::vector<double> shown;
	std::vector<int32_t> drawnAs;
	uint64_t revision = 0;

	explicit State(std::string directory) : directory(std::move(directory)) {}

	// The city can do without its surroundings. They depend on which of the five city maps this is,
	// but not on what falls in it, or a loaded game would get other ruins.
	up<Toronto> settle()
	{
		if (!settled.empty())
			return nullptr;
		settled = Toronto::openLand(untouched);
		try
		{
			return mkup<Toronto>(directory + "/toronto.bin", settled, std::vector<Toronto::Hit>{});
		}
		catch (const std::exception &e)
		{
			std::cerr << "Live 3D: No land around the city. " << e.what() << '\n';
			return nullptr;
		}
	}

	// Building a city takes longer than a frame. Until the first is ready the game draws the
	// classic one. After that the old city stays, without the parts that are gone, until the
	// new one can replace it.
	bool ready(const SceneFrame &frame)
	{
		const auto &city = frame.city;
		const auto now = std::chrono::steady_clock::now();
		bool moved = latest.empty() || !std::equal(latest.begin(), latest.end(), city.layout);
		if (moved)
		{
			latest.assign(city.layout, city.layout + 100000);
			changed = now;
		}
		// A collapse changes the city many times. Build it once, when that is over. A paused game
		// may hold a building up long after the hit that brings it down.
		const bool falls = std::any_of(frame.objects, frame.objects + frame.objectCount,
		                               [](const SceneObject &object) { return object.cell; });
		if (requested != latest && !pending.valid() &&
		    (!this->city || (!falls && now - changed > 1s)))
		{
			if (tiles.empty())
			{
				tiles.assign(city.tiles, city.tiles + 960);
				lots.assign(city.lots, city.lots + city.lotCount * 4);
				day.resize(256);
				dusk.resize(256);
				std::memcpy(day.data(), frame.dayPalette, 256 * 4);
				std::memcpy(dusk.data(), frame.duskPalette, 256 * 4);
				untouched.assign(frame.untouched, frame.untouched + 100000);
				dimension = frame.dimension;
			}
			requested = latest;
			pending =
			    std::async(std::launch::async,
			               [this, layout = requested]
			               {
				               auto next = mkup<City>();
				               if (!dimension)
					               next->land = settle();
				               auto &mesh = next->mesh;
				               if (dimension)
				               {
					               if (!alien)
						               alien = mkup<AlienCity>(this->directory + "/city-alien.bin",
						                                       tiles.data(), day, untouched);
					               mesh = alien->build(layout);
					               next->owner = alien->owner;
					               const auto cleared = alien->cleared(layout);
					               next->light = mkup<CityLightMap>(mesh, day, dusk, &cleared);
					               next->ground = mkup<Ground>(mesh);
					               return next;
				               }
				               loadCityTiles(mesh, tiles.data(), lots.data(), int(lots.size() / 4));
				               mesh.layout = layout;
				               mesh.build();
				               for (const auto &item : mesh.scene.instances)
					               if (item.model->wall != City3D::Model::Wall::None)
						               next->walls.push_back(item);
				               cover(mesh);
				               next->owner = owners(mesh);
				               pave(mesh, next->owner);
				               next->light = mkup<CityLightMap>(mesh, day, dusk);
				               next->ground = mkup<Ground>(mesh);
				               return next;
			               });
		}
		// The new city lacks the parts that are still falling. In the first they are sprites.
		if ((!this->city || !falls) && pending.valid() &&
		    pending.wait_for(0ms) == std::future_status::ready)
		{
			last = std::exchange(this->city, pending.get());
			if (this->city->land)
				toronto = std::move(this->city->land);
			built = requested;
			moved = true;
			if (!fleet)
				fleet = mkup<Fleet>(directory + "/models.dat");
			// Without models the classic view shows more than a city of sprites.
			if (fleet->empty())
				problem = "The model pack models.dat is missing or was made for another version";
		}
		if (this->city && moved)
		{
			if (alien)
				gone = alien->standing(latest, built);
			else
			{
				gone.resize(100000);
				for (int i = 0; i < 100000; i++)
					gone[i] = latest[i] ? 1 : built[i] ? 2 : 0;
			}
			pixels = nullptr;
		}
		return this->city && problem.empty();
	}

	// Everything the picture depends on. Rain and storms never hold still.
	static std::vector<double> contents(const SceneFrame &frame, const Fleet::Fire &fire)
	{
		std::vector<double> all{frame.yaw,
		                        frame.pitch,
		                        frame.scale,
		                        frame.center[0],
		                        frame.center[1],
		                        frame.center[2],
		                        frame.dynamic ? frame.hour : 0,
		                        double(frame.city.width),
		                        double(frame.city.height),
		                        double(frame.city.dusk),
		                        double(frame.dynamic)};
		const auto add = [&](const float *values, int count)
		{ all.insert(all.end(), values, values + count); };
		const auto name = [&](const char *text)
		{ all.push_back(double(text ? std::hash<std::string_view>{}(text) >> 11 : 0)); };
		for (int i = 0; i < frame.objectCount; i++)
		{
			const auto &object = frame.objects[i];
			add(object.position, 3);
			for (auto value :
			     {object.facing, object.bank, object.pitch, object.thrust, object.burner,
			      object.health, object.shield, object.hit, float(object.aiming), object.shadow})
				all.push_back(value);
			all.insert(all.end(), object.tint, object.tint + 4);
			name(object.type);
			for (int k = 0; k < object.mountCount; k++)
			{
				name(object.mounts[k].type);
				all.push_back(object.mounts[k].slot);
				all.push_back(object.mounts[k].shot);
				if (auto found = fire.find(&object.mounts[k]); found != fire.end())
				{
					add(found->second->target, 3);
					all.push_back(found->second->barrel);
					all.push_back(found->second->rounds);
				}
			}
			all.push_back(double(object.sprite.key));
			// Fans, flames and gates move by the clock, and so do the devices of the player's
			// craft.
			if (object.thrust > 0 || Fleet::isGate(object) ||
			    (object.type && object.mountCount >= 0))
				all.push_back(frame.seconds);
		}
		for (int i = 0; i < frame.fadeCount; i++)
			all.insert(all.end(), {double(frame.fades[i].number), frame.fades[i].opacity});
		for (int i = 0; i < frame.lightCount; i++)
		{
			const auto &light = frame.lights[i];
			for (auto values : {light.position, light.tail, light.color})
				add(values, 3);
			all.push_back(light.radius);
		}
		const auto colours = frame.dynamic ? frame.dayPalette : frame.city.palette;
		all.insert(all.end(), colours, colours + 252 * 4);
		return all;
	}

	bool scene(SceneFrame &frame, SceneImage &image)
	{
		// The game does not say where a weapon aims, so a flash points along its barrel.
		const Fleet::Fire fire;
		if (!problem.empty() || !ready(frame))
			return false;
		if (toronto && toronto->advance(frame.seconds))
			pixels = nullptr;
		auto now = contents(frame, fire);
		const bool still = !frame.dynamic || (frame.weather == Clear && !alien);
		if (pixels && still && now == shown)
		{
			for (int i = 0; i < frame.objectCount; i++)
				frame.objects[i].drawn = drawnAs[i];
			image = picture(frame);
			return true;
		}
		const auto &view = frame.city;
		const Vec2<int> size{view.width, view.height};
		CityCamera camera;
		camera.yaw = frame.yaw;
		camera.pitch = frame.pitch;
		camera.scale = frame.scale;
		const Vec3<double> focus{frame.center[0], frame.center[1], frame.center[2]};
		// The renderer clips 5000 units before and behind the center. The whole city is nearer
		// than that from any point in it, so nothing is ever cut open.
		camera.center = focus;
		CityLight light;
		const bool dynamic = frame.dynamic;
		if (dynamic)
		{
			light = CityLight::at(frame.hour, frame.weather != Clear);
			for (int i = 0; i < frame.lightCount; i++)
			{
				const auto &shot = frame.lights[i];
				const auto point = [](const float *v) { return Vec3<float>{v[0], v[1], v[2]}; };
				light.sources.push_back(
				    {point(shot.position), point(shot.tail), shot.radius, point(shot.color), 1});
			}
			for (int i = 0; i < frame.objectCount && light.sources.size() < 8; i++)
			{
				const auto &object = frame.objects[i];
				if (!Fleet::isWreckPlume(object))
					continue;
				const auto p = object.position;
				const float glow = Burning::draft(frame.seconds, Burning::source(p));
				light.sources.push_back({{p[0], p[1], p[2] + glow * 6},
				                         {0, 0, 0},
				                         74,
				                         {glow, glow * .42f, glow * .1f},
				                         1});
			}
		}
		// The last four entries pulse for UI indicators. A change repaints every texture.
		palette.resize(256);
		std::memcpy(palette.data(), dynamic ? frame.dayPalette : view.palette, 252 * 4);
		pixels = nullptr;
		// Parts fall as pieces of the city, if it was built with them.
		std::vector<CityGL::Falling> falling;
		for (int i = 0; i < frame.objectCount; i++)
		{
			auto &object = frame.objects[i];
			// What the alien scene built from tiles is gone in either half.
			if (!object.cell || (gone[object.cell - 1] != 2 &&
			                     (!alien || gone[AlienCity::cells + object.cell - 1] != 2)))
				continue;
			const int cell = object.cell - 1;
			// A part has a second picture when something hangs over it.
			if (falling.empty() || falling.back().cell != cell)
			{
				const float drop = cell / 10000 * 16 + 8 - object.position[2];
				// The viewer's shape of it, which stays in the scene, unless it had become
				// another tile.
				if (alien && (!built[cell] || alien->intact(cell, built)))
					falling.push_back({AlienCity::cells + cell, drop});
				falling.push_back({cell, drop});
			}
			object.sprite.rgba = nullptr;
		}
		const std::vector<SceneFade> fades(frame.fades, frame.fades + frame.fadeCount);
		bool drawn = false;
		const std::function<void()> objects = [&]
		{
			auto lamp = light;
			if (alien)
			{
				// Little of the day gets through the murk, see relight() in renderer.js.
				lamp.sky *= Vec3<float>{.66f, .61f, .74f};
				lamp.sunColor *= Vec3<float>{.66f, .52f, .6f};
				lamp.ground = lamp.sky * .38f;
			}
			drawn = fleet->draw(frame, camera, dynamic ? &lamp : nullptr, *city->ground, fire);
			if (drawn && !city->walls.empty())
				fleet->drawCurtain(frame, camera, city->walls, built);
		};
		bool finished = true;
		const std::function<void(const std::array<unsigned, 3> &)> finish =
		    [&](const std::array<unsigned, 3> &targets)
		{
			finished = air.draw(targets, camera, frame, light, *city->light,
			                    [&]
			                    {
				                    // The gates shine through the murk.
				                    return (!alien || murk.draw(camera, size, light.night)) &&
				                           fleet->drawGates(frame, camera);
			                    });
		};
		if (!gpu.render(city->mesh, camera, size, palette, nullptr,
		                {CityMesh::Style::Upscaled, true, !dynamic && view.dusk, &objects,
		                 dynamic ? &light : nullptr, city->light.get(), focus, &finish, &pixels,
		                 &gone, &city->owner, &falling, frame.faded, &fades, toronto.get()}) ||
		    !drawn || !finished)
		{
			problem = "The graphics driver cannot draw the city";
			return false;
		}
		// Freeing a city takes milliseconds.
		if (last)
			freed =
			    std::async(std::launch::async, [old = std::move(last)]() mutable { old.reset(); });
		shown = still ? std::move(now) : std::vector<double>{};
		drawnAs.clear();
		for (int i = 0; i < frame.objectCount; i++)
			drawnAs.push_back(frame.objects[i].drawn);
		++revision;
		image = picture(frame);
		return true;
	}

	SceneImage picture(const SceneFrame &frame) const
	{
		return {reinterpret_cast<const uint8_t *>(pixels),
		        frame.city.width,
		        frame.city.height,
		        0,
		        0,
		        revision};
	}
};

CityView::CityView(const std::string &directory) : state(mkup<State>(directory)) {}
CityView::~CityView() = default;
bool CityView::draw(SceneFrame &frame, SceneImage &image) { return state->scene(frame, image); }
const std::string &CityView::problem() const { return state->problem; }
} // namespace OpenApoc
