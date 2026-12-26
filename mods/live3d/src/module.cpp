// The game's map renderer interface: reads its frame, keeps the camera and has the city drawn.
#include "battlemodule.h"
#include "city.h"
#include "cityinput.h"
#include "citymesh.h"
#include "game/ui/tileview/mapframe_api.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <iostream>
#include <list>
#include <map>
#include <optional>
#include <string>

namespace OpenApoc
{
namespace
{
const Vec3<float> tile{32, 32, 16}, border{20, 20, 1};
const Vec3<float> battleTile{BattleModule::tile[0], BattleModule::tile[1], BattleModule::tile[2]};
constexpr double pi = 3.141592653589793, classicScale = 1.4142135623730951;

Vec3<float> vec(const float (&v)[3]) { return {v[0], v[1], v[2]}; }
Vec3<float> toCity(Vec3<float> position) { return (position - border) * tile; }
float smooth(float from, float to, float x)
{
	const float t = std::clamp((x - from) / (to - from), 0.f, 1.f);
	return t * t * (3 - 2 * t);
}

class Module
{
	const std::string directory;
	CityInput input;
	CityView city;
	up<BattleModule> battlefield;
	// Pixels of a tile at the Classic size, and the tile where the renderer's space begins.
	Vec3<float> unit = tile, start = border;
	// The player's camera, and the one of the image on screen.
	CityCamera player, shown;
	uint64_t shownId = 0;
	double middle[2]{}, top = 0;

	Vec2<double> turning{0, 0}; // from the keys, -1 to 1
	uint64_t lastMs = 0;
	bool classic = false, dynamic = true, battle = false, walls = true;
	int weather = Clear;

	struct Heading
	{
		float shown;
		uint64_t ticks;
	};
	struct Shield
	{
		float strength;
		uint64_t ticks, struck;
	};
	std::map<std::string, Heading> headings;
	std::map<std::string, Shield> shields;

	// Pictures in the palette of now, by the game's key.
	std::vector<uint8_t> palette;
	std::map<uint64_t, std::vector<uint8_t>> pictures;
	std::map<uint64_t, Vec3<float>> glows;

	std::vector<SceneObject> objects;
	std::list<std::vector<SceneMount>> mounts;
	std::vector<SceneLight> lights, flames;

	ScenePicture picture(const OASprite &sprite);
	Vec3<float> glow(const ScenePicture &sprite);
	void shine(Vec3<float> from, Vec3<float> to, const ScenePicture &sprite, float radius);
	SceneObject *add(const OAMapFrame &frame, Vec3<float> position, const ScenePicture &sprite);
	void addVehicles(const OAMapFrame &frame);
	void addEffects(const OAMapFrame &frame);
	void pickLights(const OAMapFrame &frame);
	void aim(const OAMapFrame &frame);
	int show(const OAMapFrame &frame, const SceneImage &drawn, OAMapImage &image);

  public:
	explicit Module(const char *directory) : directory(directory), city(directory)
	{
		player.scale = classicScale;
	}
	int render(const OAMapFrame &frame, OAMapImage &image, std::string &why);
	bool project(uint64_t id, const float world[3], float screen[2]) const;
	bool ray(uint64_t id, const float screen[2], float nearest[3], float farthest[3]) const;
	bool scroll(uint64_t id, const float pixels[2], float tiles[2]) const;
	bool key(const OAInput &event);

  private:
	Vec3<double> place(const float (&at)[3]) const
	{
		return Vec3<double>((vec(at) - start) * unit);
	}
};

ScenePicture Module::picture(const OASprite &sprite)
{
	if (!sprite.pixels)
		return {};
	const uint8_t *rgba = sprite.pixels;
	if (sprite.bytes == 1)
	{
		auto &colours = pictures[sprite.key];
		if (colours.empty())
		{
			colours.resize(size_t(sprite.width) * sprite.height * 4);
			for (size_t i = 0; i < colours.size() / 4; i++)
				if (const int index = sprite.pixels[i])
				{
					std::copy_n(&palette[index * 4], 3, &colours[i * 4]);
					colours[i * 4 + 3] = 255;
				}
		}
		rgba = colours.data();
	}
	return {rgba, sprite.width, sprite.height, sprite.x, sprite.y, sprite.key};
}

// The hue of a picture's bright pixels, fading as they become few.
Vec3<float> Module::glow(const ScenePicture &sprite)
{
	auto [found, added] = glows.emplace(sprite.key, Vec3<float>{0, 0, 0});
	auto &color = found->second;
	if (!added || !sprite.rgba)
		return color;
	float area = 0;
	for (int i = 0; i < sprite.width * sprite.height; i++)
	{
		const auto pixel = sprite.rgba + i * 4;
		const int peak = std::max({pixel[0], pixel[1], pixel[2]});
		// Smoke is grey and dark. It only hides light.
		if (!pixel[3] || peak < 150)
			continue;
		const float weight = float(peak - 149) / 106;
		area += weight;
		color += Vec3<float>{pixel[0], pixel[1], pixel[2]} * (weight / peak);
	}
	if (area > 0)
		color *= std::min(1.f, area / 24) / area;
	return color;
}

void Module::shine(Vec3<float> from, Vec3<float> to, const ScenePicture &sprite, float radius)
{
	const auto color = glow(sprite);
	if (color == Vec3<float>{0, 0, 0})
		return;
	const auto at = toCity(from), tail = (to - from) * tile;
	lights.push_back(
	    {{at.x, at.y, at.z}, {tail.x, tail.y, tail.z}, {color.x, color.y, color.z}, radius});
}

SceneObject *Module::add(const OAMapFrame &frame, Vec3<float> position, const ScenePicture &sprite)
{
	const auto at = toCity(position);
	// A generous margin: the largest craft and its shadow, or a whole picture.
	const auto screen = shown.project(at);
	const double margin = 160 * shown.scale;
	if (std::abs(screen.x) > frame.width / 2 + margin ||
	    std::abs(screen.y) > frame.height / 2 + margin)
		return nullptr;
	SceneObject object{};
	std::copy_n(&at.x, 3, object.position);
	object.shadow = -1;
	std::fill_n(object.tint, 4, 255);
	object.sprite = sprite;
	objects.push_back(object);
	return &objects.back();
}

void Module::addVehicles(const OAMapFrame &frame)
{
	const auto ticks = frame.ticks;
	std::map<std::string, Heading> turned;
	std::map<std::string, Shield> held;
	for (uint32_t i = 0; i < frame.vehicleCount; i++)
	{
		const auto &v = frame.vehicles[i];
		const auto object = add(frame, vec(v.position), picture(v.sprite));
		if (!object)
			continue;
		const auto velocity = vec(v.velocity);
		const float speed = glm::length(velocity);
		object->id = v.id;
		object->road = (v.flags & OA_VEHICLE_GROUND) != 0;
		// The engines of aircraft reach 10 to 15. All burn small and blue at low speed.
		object->thrust = speed > 0 ? .3f + .6f * std::min(1.f, speed / 15) : 0;
		object->burner = object->road ? 0 : smooth(7, 14, speed);
		object->health = v.health;
		object->facing = v.facing;
		if (object->road)
		{
			const float flat = std::hypot(velocity.x, velocity.y);
			if (flat > 0)
				object->pitch = std::atan2(velocity.z * std::sqrt(2.f / 3), flat);
			// Turn at the pace of the drive: a right angle in about a third of a tile.
			// Without steps in between, as on pause, the shown heading holds.
			if (const auto last = headings.find(v.id);
			    last != headings.end() && ticks >= last->second.ticks)
			{
				const float limit = float((ticks - last->second.ticks) * pi / 216);
				const float turn = float(std::remainder(v.facing - last->second.shown, 2 * pi));
				object->facing = last->second.shown + std::clamp(turn, -limit, limit);
			}
			turned[v.id] = {object->facing, ticks};
			object->shadow = input.surface(vec(object->position));
		}
		else
		{
			object->bank = v.banking == OA_BANK_LEFT    ? .35f
			               : v.banking == OA_BANK_RIGHT ? -.35f
			                                            : 0;
			object->pitch = v.banking == OA_BANK_ASCENDING    ? .24f
			                : v.banking == OA_BANK_DESCENDING ? -.24f
			                                                  : 0;
			if (v.ground >= 0)
				object->shadow = (v.ground - border.z) * tile.z;
		}
		// The same tints as the classic view.
		if (v.flags & OA_VEHICLE_CLOAKED)
			object->tint[3] = 95;
		else if (v.flags & OA_VEHICLE_STUNNED)
			object->tint[0] = object->tint[1] = 128;
		if (v.flags & (OA_VEHICLE_STUNNED | OA_VEHICLE_CRASHED | OA_VEHICLE_FALLING))
			continue;
		object->type = v.type;
		object->mountCount = -1;
		if (v.mountCount < 0)
			continue;
		if (v.shield >= 0)
		{
			Shield shield{v.shield, ticks, 0};
			// A drop between two frames far apart says nothing about when it was struck.
			if (const auto last = shields.find(v.id);
			    last != shields.end() && ticks >= last->second.ticks &&
			    ticks - last->second.ticks < frame.ticksPerSecond)
				shield.struck = v.shield < last->second.strength ? ticks : last->second.struck;
			held[v.id] = shield;
			object->shield = v.shield;
			if (shield.struck)
				object->hit = std::exp(-5.f * (ticks - shield.struck) / frame.ticksPerSecond);
		}
		object->aiming = (v.flags & OA_VEHICLE_AIMING) != 0;
		auto &list = mounts.emplace_back();
		for (int k = 0; k < v.mountCount; k++)
		{
			const auto &mount = v.mounts[k];
			if (mount.slot >= 0)
				list.push_back({mount.type, mount.inside ? -1 : mount.slot, mount.sinceShot});
		}
		object->mounts = list.data();
		object->mountCount = int(list.size());
		// The full flame lights the city behind the craft. Other owners' would tell their engine.
		if (object->burner > 0)
		{
			const auto at = object->position;
			const float x = -std::sin(v.facing) * tile.x, y = std::cos(v.facing) * tile.y,
			            power = object->burner * (1 + 2 * object->burner) * object->tint[3] / 255;
			flames.push_back({{at[0] + x * .5f, at[1] + y * .5f, at[2]},
			                  {x * .7f, y * .7f, 0},
			                  {1.8f * power, .8f * power, .18f * power},
			                  140 + 80 * object->burner});
		}
	}
	headings = std::move(turned);
	shields = std::move(held);
}

void Module::addEffects(const OAMapFrame &frame)
{
	const auto cell = [](const OAMapPart &part)
	{
		const int x = part.cell[0] - 20, y = part.cell[1] - 20, z = part.cell[2] - 1;
		const bool known = x >= 0 && y >= 0 && z >= 0 && x < 100 && y < 100 && z < 10;
		return known ? 1 + x + 100 * y + 10000 * z : 0;
	};
	// What is about to fall still stands as a part of the city, which needs no picture of it.
	for (uint32_t i = 0; i < frame.partCount; i++)
		if (frame.parts[i].state == OA_PART_WILL_FALL)
			if (const int place = cell(frame.parts[i]))
				objects.emplace_back().cell = place;
	for (uint32_t i = 0; i < frame.movingPartCount; i++)
	{
		const auto &part = frame.movingParts[i];
		const auto &type = frame.partTypes[part.type];
		for (const auto &sprite : {type.sprite, type.overlay})
			if (sprite.pixels)
				if (const auto object = add(frame, vec(part.position), picture(sprite)))
					object->cell = cell(part);
	}
	for (uint32_t i = 0; i < frame.effectCount; i++)
	{
		const auto &effect = frame.effects[i];
		auto sprite = picture(effect.sprite);
		if (effect.kind == OA_EFFECT_BEAM || effect.kind == OA_EFFECT_MISSILE)
		{
			// All pictures of a shot follow each other, its head first.
			if (!i || frame.effects[i - 1].group != effect.group ||
			    frame.effects[i - 1].kind != effect.kind)
			{
				uint32_t last = i;
				while (last + 1 < frame.effectCount &&
				       frame.effects[last + 1].kind == effect.kind &&
				       frame.effects[last + 1].group == effect.group)
					last++;
				shine(vec(effect.position), vec(frame.effects[last].position), sprite, 70);
			}
			sprite.x = -.5f * sprite.width;
			sprite.y = -.5f * sprite.height;
			add(frame, vec(effect.position), sprite);
			continue;
		}
		const auto object = add(frame, vec(effect.position), sprite);
		if (effect.kind != OA_EFFECT_SMOKE)
			shine(vec(effect.position), vec(effect.position), sprite, 110);
		else if (object)
			object->type = "DOODAD_13_SMOKE_FUME";
		if (object && effect.kind == OA_EFFECT_GATE)
		{
			object->type = "DOODAD_6_DIMENSION_GATE";
			object->mountCount = -1;
		}
	}
}

// The brightest lights near the middle of the view, as many as the shaders take.
void Module::pickLights(const OAMapFrame &frame)
{
	constexpr size_t most = 8;
	const auto outside = [&](const SceneLight &light)
	{
		const Vec3<double> at(vec(light.position)), tail(vec(light.tail));
		const auto a = shown.project(at), b = shown.project(at + tail);
		const double x = frame.width * .5 + light.radius * shown.scale + 1,
		             y = frame.height * .5 + light.radius * shown.scale + 1;
		return std::min(a.x, b.x) >= x || std::max(a.x, b.x) <= -x || std::min(a.y, b.y) >= y ||
		       std::max(a.y, b.y) <= -y;
	};
	const auto strength = [&](const SceneLight &light)
	{
		return std::max({light.color[0], light.color[1], light.color[2]}) * light.radius /
		       (100 +
		        std::hypot(light.position[0] - shown.center.x, light.position[1] - shown.center.y));
	};
	for (auto *list : {&lights, &flames})
	{
		list->erase(std::remove_if(list->begin(), list->end(), outside), list->end());
		std::sort(list->begin(), list->end(), [&](const SceneLight &a, const SceneLight &b)
		          { return strength(a) > strength(b); });
	}
	// Engines take what shots and blasts leave, but the strongest always keeps its place: its
	// light would flicker in a heavy fight while the flame burns on.
	if (!flames.empty() && lights.size() >= most)
		lights.resize(most - 1);
	lights.insert(lights.end(), flames.begin(), flames.end());
	if (lights.size() > most)
		lights.resize(most);
}

void Module::aim(const OAMapFrame &frame)
{
	const double passed = lastMs ? std::min(.1, (frame.timeMs - lastMs) / 1000.) : 0;
	lastMs = frame.timeMs;
	player.orbit(turning.x * passed * 90, turning.y * passed * 45);
	shown = player;
	shown.center = place(frame.view.center);
	if (const auto *shot = frame.shot)
	{
		shown.center = place(shot->target);
		// The line of sight counts from north, the camera from the axis of x.
		shown.yaw = shot->yaw * 180 / pi + 90;
		shown.pitch = std::clamp(shot->pitch * 180 / pi, 9., 90.);
		shown.scale = std::min(frame.width / (shot->size[0] * unit.x),
		                       frame.height / (shot->size[1] * unit.x));
	}
	middle[0] = frame.width * .5;
	middle[1] = frame.height * .5;
	top = frame.mapSize[2];
}

int Module::render(const OAMapFrame &frame, OAMapImage &image, std::string &why)
{
	shownId = 0;
	if (classic)
		return OA_MAP_UNSUPPORTED;
	if (frame.view.kind == OA_BATTLE)
	{
		battle = true;
		unit = battleTile;
		start = {0, 0, 0};
		aim(frame);
		if (!battlefield)
			battlefield = mkup<BattleModule>(directory);
		SceneImage drawn{};
		battlefield->draw(frame, shown, walls, drawn);
		return show(frame, drawn, image);
	}
	if (frame.view.kind != OA_CITY || !frame.map ||
	    (std::strcmp(frame.map, "CITYMAP_HUMAN") && std::strcmp(frame.map, "CITYMAP_ALIEN")) ||
	    !input.update(frame))
		return OA_MAP_UNSUPPORTED;
	const bool dimension = !std::strcmp(frame.map, "CITYMAP_ALIEN");
	aim(frame);

	// The last four entries pulse all the time for UI indicators.
	constexpr size_t steady = 252 * 4;
	if (palette.empty() || std::memcmp(palette.data(), frame.palette, steady))
	{
		palette.assign(frame.palette, frame.palette + 256 * 4);
		pictures.clear();
		glows.clear();
	}
	objects.clear();
	mounts.clear();
	lights.clear();
	flames.clear();
	addVehicles(frame);
	addEffects(frame);
	pickLights(frame);

	// It is always noon in the Alien Dimension, and never rains.
	const double hour =
	    dimension ? 12 : std::fmod(double(frame.ticks) / frame.ticksPerSecond / 3600, 24);
	SceneFrame scene{};
	scene.city = {input.tiles.data(),
	              input.layout.data(),
	              input.lots.data(),
	              int(input.lots.size() / 4),
	              frame.palette,
	              hour < 6 || hour >= 18,
	              int(frame.width),
	              int(frame.height),
	              0,
	              0};
	scene.yaw = shown.yaw;
	scene.pitch = shown.pitch;
	scene.scale = shown.scale;
	for (int i = 0; i < 3; i++)
		scene.center[i] = shown.center[i];
	scene.objects = objects.data();
	scene.objectCount = int(objects.size());
	scene.dynamic = dynamic;
	scene.weather = dimension ? int(Clear) : weather;
	scene.hour = hour;
	scene.dayPalette = frame.dayPalette;
	scene.duskPalette = frame.duskPalette;
	scene.lights = lights.data();
	scene.lightCount = int(lights.size());
	scene.seconds = (frame.ticks + double(frame.stepFraction)) / frame.ticksPerSecond;
	scene.untouched = input.untouched.data();
	scene.dimension = dimension;
	SceneImage drawn{};
	if (!city.draw(scene, drawn))
	{
		why = city.problem();
		return why.empty() ? OA_MAP_PREPARING : OA_MAP_FAILED;
	}
	return show(frame, drawn, image);
}

int Module::show(const OAMapFrame &frame, const SceneImage &drawn, OAMapImage &image)
{
	image.frameId = shownId = frame.id;
	image.pixels = {drawn.rgba, uint32_t(drawn.width), uint32_t(drawn.height)};
	image.byteCount = uint64_t(drawn.width) * drawn.height * 4;
	return OA_MAP_DRAWN;
}

bool Module::project(uint64_t id, const float world[3], float screen[2]) const
{
	if (!id || id != shownId)
		return false;
	const auto at = shown.project(place({world[0], world[1], world[2]}));
	screen[0] = float(at.x + middle[0]);
	screen[1] = float(at.y + middle[1]);
	return true;
}

bool Module::ray(uint64_t id, const float screen[2], float nearest[3], float farthest[3]) const
{
	if (!id || id != shownId)
		return false;
	const Vec2<double> at{screen[0] - middle[0], screen[1] - middle[1]};
	const auto meet = [&](double height, float *out)
	{
		const auto place = Vec3<float>(shown.plane(at, (height - start.z) * unit.z)) / unit + start;
		std::copy_n(&place.x, 3, out);
	};
	meet(top, nearest);
	meet(0, farthest);
	return true;
}

bool Module::scroll(uint64_t id, const float pixels[2], float tiles[2]) const
{
	if (!id || id != shownId)
		return false;
	const auto moved = shown.plane({pixels[0], pixels[1]}, shown.center.z) - shown.center;
	tiles[0] = float(moved.x / unit.x);
	tiles[1] = float(moved.y / unit.y);
	return true;
}

// Q and E turn the City. E ends the turn in Battle, so Z and X turn it there and B hides its walls.
// R and F tilt the view, the wheel zooms and T restores the classic angle.
// G switches to the classic view and back. In the City, L gives its plain light and K changes
// the weather.
bool Module::key(const OAInput &event)
{
	if (event.kind == OA_WHEEL && !classic && shownId)
	{
		player.scale =
		    std::clamp(player.scale * std::pow(1.15, event.wheelY), classicScale / 4, 18.);
		return event.wheelY != 0;
	}
	if (event.kind != OA_KEY_DOWN && event.kind != OA_KEY_UP)
		return false;
	const bool down = event.kind == OA_KEY_DOWN;
	if (classic && event.code != 'g')
	{
		turning = {0, 0};
		return false;
	}
	switch (event.code)
	{
		case 'q':
		case 'e':
			if (battle)
				return false;
			turning.x = !down ? 0 : event.code == 'q' ? -1 : 1;
			return true;
		case 'z':
		case 'x':
			if (!battle)
				return false;
			turning.x = !down ? 0 : event.code == 'z' ? -1 : 1;
			return true;
		case 'b':
			walls ^= battle && down;
			return battle;
		case 'r':
		case 'f':
			turning.y = !down ? 0 : event.code == 'f' ? -1 : 1;
			return true;
		case 't':
			if (down)
			{
				player.resetAngles();
				player.scale = classicScale;
			}
			return true;
		case 'g':
			classic ^= down;
			return true;
		case 'l':
			dynamic ^= !battle && down;
			return !battle;
		case 'k':
			if (!battle && down)
				weather = (weather + 1) % 3;
			return !battle;
		default:
			return false;
	}
}

void tell(const std::string &why, char *error, uint32_t size)
{
	if (size)
	{
		std::strncpy(error, why.c_str(), size - 1);
		error[size - 1] = 0;
	}
}

// Nothing may be thrown into the game.
void *create(const char *directory, char *error, uint32_t errorSize)
{
	try
	{
		return new Module(directory);
	}
	catch (const std::exception &e)
	{
		tell(e.what(), error, errorSize);
		return nullptr;
	}
}
void destroy(void *instance) { delete static_cast<Module *>(instance); }
int render(void *instance, const OAMapFrame *frame, OAMapImage *image, char *error, uint32_t size)
{
	std::string why;
	int status = OA_MAP_FAILED;
	try
	{
		status = static_cast<Module *>(instance)->render(*frame, *image, why);
	}
	catch (const std::exception &e)
	{
		why = e.what();
	}
	if (status == OA_MAP_FAILED)
		tell(why, error, size);
	return status;
}
int project(void *instance, uint64_t id, const float world[3], float screen[2])
{
	return static_cast<Module *>(instance)->project(id, world, screen);
}
int ray(void *instance, uint64_t id, const float screen[2], float nearest[3], float farthest[3])
{
	return static_cast<Module *>(instance)->ray(id, screen, nearest, farthest);
}
int scroll(void *instance, uint64_t id, const float pixels[2], float tiles[2])
{
	return static_cast<Module *>(instance)->scroll(id, pixels, tiles);
}
int input(void *instance, const OAInput *event)
{
	return static_cast<Module *>(instance)->key(*event);
}
} // namespace
} // namespace OpenApoc

#ifdef _WIN32
#define LIVE3D_EXPORT __declspec(dllexport)
#else
#define LIVE3D_EXPORT __attribute__((visibility("default")))
#endif
extern "C" LIVE3D_EXPORT const OAMapRendererV1 *openapoc_map_renderer_v1(void)
{
	using namespace OpenApoc;
	static const OAMapRendererV1 api{sizeof(OAMapRendererV1),
	                                 OA_MAP_SCENE_SIZE,
	                                 create,
	                                 destroy,
	                                 render,
	                                 project,
	                                 ray,
	                                 scroll,
	                                 input};
	return &api;
}
