#include "game/ui/tileview/live3d/battle.h"
#include "battlestamps.h"
#include "game/ui/tileview/burning.h"
#include <SDL_filesystem.h>
#include <SDL_stdinc.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>

namespace OpenApoc
{
namespace
{
constexpr double SQRT2 = 1.4142135623730951;

// Shapes of the ground viewer's sprites, see ground/effects.js.
enum Shape
{
	Glow,
	Fire,
	Smoke,
	Star,
	Orb,
	Flame = 13
};

void append(std::vector<float> &to, const float *from, int count)
{
	to.insert(to.end(), from, from + count);
}

GroundFx effects(const OABattleFrame &frame, const GroundCamera &camera)
{
	GroundFx fx;
	std::vector<float> added;
	auto shown = [&](float z)
	{ return z < camera.level * 20 && (!camera.solo || z >= (camera.level - 1) * 20); };
	auto sprite = [&](const float *at, float up, float size, const float *color, float alpha,
	                  Shape shape, float seed)
	{
		const bool add = shape != Smoke;
		auto &to = add ? added : fx.sprites;
		addSprite(to, camera,
		          {at[0], at[1], at[2] + up, size, color[0], color[1], color[2], alpha,
		           float(shape), std::fmod(seed, 97.f), float(add)});
	};
	for (int i = 0; i < frame.cloudCount; i++)
	{
		const auto &c = frame.clouds[i];
		if (!shown(c.position[2]))
			continue;
		// A cloud fills its tile, so spread a few puffs that drift with the game's clock.
		const float t = float(std::fmod(frame.seconds, 600.));
		if (c.kind == OA_IMPACT)
		{
			// PTANG hits already carry the frame's hue, extent and lifetime.
			sprite(c.position, 0, c.radius, c.color, c.alpha * (1 - c.age), Star, c.seed);
			continue;
		}
		if (c.kind == OA_BLAST)
		{
			// The burst of burst() in ground/battle.js, placed by the age the game gives it.
			auto part = [&](int n, int salt)
			{
				const float v =
				    std::sin(n * 12.9898f + salt * 78.233f + c.seed * 37.7f) * 43758.547f;
				return v - std::floor(v);
			};
			const float k = c.age, r = c.radius; // the size is that of the classic frame
			for (int n = 0; n < 9; n++)
			{
				const bool soot = n < 3;
				const float turn = part(n, 1) * 6.2832f, out = r * (soot ? .3f : .6f) * part(n, 2);
				const float at[3]{c.position[0] + std::cos(turn) * out,
				                  c.position[1] + std::sin(turn) * out, c.position[2]};
				const float up = r * .35f * part(n, 3) + (soot ? r * k * .4f : 0);
				if (soot)
				{
					const float dark[3]{.24f, .22f, .21f};
					sprite(at, up, r * (.5f + .5f * k), dark, .75f * std::min(1.f, k * 4) * (1 - k),
					       Smoke, c.seed * 90 + n);
					continue;
				}
				const float hot[3]{1, .95f, .7f}, cooled = std::min(1.f, k * 8);
				float color[3];
				for (int i = 0; i < 3; i++)
					color[i] = (hot[i] + (c.color[i] - hot[i]) * cooled) * (1 - k * .6f);
				sprite(at, up, r * .7f, color, .8f * c.alpha * (1 - k), Fire, c.seed * 90 + n);
			}
			continue;
		}
		if (c.kind == OA_FIRE)
		{
			const float surge = Burning::draft(frame.seconds, c.seed), heat = 1 - c.age;
			const float soot[]{.26f, .23f, .22f}, coal[]{1, .28f, .04f};
			for (int n = 0; n < 5; n++)
			{
				const auto f = Burning::tongue(frame.seconds, c.seed, n, c.radius, surge);
				float at[]{c.position[0] + f.x, c.position[1] + f.y, c.position[2]};
				const float k = f.spark, u = f.smoke;
				sprite(at, 0, f.size * (.25f + .75f * heat), c.color, c.alpha, Flame, f.gas);
				sprite(at, 1, c.radius * .38f, coal, (.25f + .45f * c.age) * surge, Glow, 0);
				at[0] += k * 3;
				sprite(at, c.radius * (.4f + k), .9f, c.color, 4 * k * (1 - k) * heat, Orb, 0);
				if (n < 3)
				{
					at[0] += u * 5 - k * 3;
					sprite(at, c.radius * (.45f + u), c.radius * (.45f + .65f * u), soot,
					       (1 + c.age) * u * (1 - u), Smoke, std::floor(f.gas));
				}
			}
			continue;
		}
		const int puffs = 3;
		for (int n = 0; n < puffs; n++)
		{
			const float turn = c.seed * 6.28f + n * 2.1f + t * .15f, out = c.radius * .35f;
			const float at[3]{c.position[0] + std::cos(turn) * out,
			                  c.position[1] + std::sin(turn) * out, c.position[2]};
			// As thin as the classic view's dots: whoever stands in it must stay in sight.
			sprite(at, 6 + n * 3.f, c.radius, c.color, c.alpha * .3f, Smoke, c.seed * 90 + n);
		}
	}
	for (int i = 0; i < std::min(8, frame.lightCount); i++)
	{
		const auto &light = frame.lights[i];
		append(fx.lights, light.position, 3);
		fx.lights.push_back(light.radius);
		append(fx.tints, light.color, 3);
		fx.tints.push_back(1);
		append(fx.tails, light.tail, 3);
	}
	fx.sprites.insert(fx.sprites.end(), added.begin(), added.end());
	return fx;
}

// Run once after actors, before the ground renderer consumes the overlay. Each muzzle is
// now in the exact pose used for this frame, including the support hand and uneven footing.
void shots(const OABattleFrame &frame, const GroundCamera &camera, GroundFx &fx)
{
	auto shown = [&](float z)
	{ return z < camera.level * 20 && (!camera.solo || z >= (camera.level - 1) * 20); };
	for (int i = 0; i < frame.shotCount; i++)
	{
		const auto &s = frame.shots[i];
		if (!shown(s.to[2]))
			continue;
		auto sprite = [&](glm::vec3 p, float size, float alpha, Shape shape)
		{
			addSprite(fx.sprites, camera,
			          {p.x, p.y, p.z, size, s.color[0], s.color[1], s.color[2], alpha, float(shape),
			           float(i), 1});
		};
		// The round leaves once. Only its flash should follow the recoiling gun.
		const auto head = releasedPosition(frame, s.release, glm::make_vec3(s.to), 48);
		auto tail = releasedPosition(frame, s.release, glm::make_vec3(s.from), 48);
		if (s.seconds < .07f && s.release.firer > 0 && s.release.firer <= frame.unitCount)
		{
			const auto &unit = frame.units[s.release.firer - 1];
			if (unit.hasMuzzle && shown(unit.muzzle[2]))
				sprite(glm::make_vec3(unit.muzzle), s.tracer ? 10 : 16, 1 - s.seconds / .07f, Star);
		}
		if (s.tracer > 0)
		{
			const float length = glm::distance(head, tail);
			if (length > s.tracer)
				tail = head + (tail - head) * (s.tracer / length);
			sprite(head, s.width * 1.5f, 1, Orb);
		}
		else
			sprite(head, s.width * 3, .8f, Glow);
		// The tracer shader tapers away from its first endpoint.
		append(fx.beams, glm::value_ptr(head), 3);
		fx.beams.push_back(s.width);
		append(fx.beams, glm::value_ptr(tail), 3);
		fx.beams.push_back(s.tracer ? 0 : 1);
		append(fx.beams, s.color, 3);
		fx.beams.push_back(1);
	}
}

// The tilesets hold art from the CD, so a download comes without them. Its player prepares them
// with tools/downloads/prepare_battles.py, which can't write into every installed game.
std::string tilesetPacks(const std::string &beside, const std::string &tileset)
{
	if (std::ifstream(beside + tileset + ".bin"))
		return beside;
	auto *folder = SDL_GetPrefPath("OpenApoc", "OpenApoc");
	const auto own = folder ? folder + std::string("live3d-battle/") : beside;
	SDL_free(folder);
	return own;
}
} // namespace

BattleScene::BattleScene(const std::string &directory) : directory(directory) {}

bool BattleScene::draw(OABattleFrame &frame, OATileImage &image)
{
	const Vec2<int> size{frame.width, frame.height};
	if (failed || size.x <= 0 || size.y <= 0 || frame.partCount <= 0)
		return false;
	if (!tiles)
	{
		const auto packs = tilesetPacks(directory + "/battle/", frame.tileset);
		tiles = mkup<BattleTiles>(packs + frame.tileset + ".bin", packs + "props.dat");
		people = mkup<People>(directory + "/battle/models.dat");
		// Without models the classic view shows more than an empty map would.
		if (people->empty())
			throw std::runtime_error("no battle models");
		gpu = mkup<GroundGL>();
		// A tileset's name starts with its number.
		outdated = people->stamp != PEOPLE_STAMP ||
		           tiles->stamp != TILESET_STAMPS[std::stoi(tiles->map.tileset.substr(0, 2))];
	}
	frame.outdated = outdated;
	static const bool timed = std::getenv("LIVE3D_TIMES");
	using Clock = std::chrono::steady_clock;
	const auto start = Clock::now();
	const bool changed = tiles->map.revision != frame.revision;
	if (changed)
		tiles->place(frame);
	const auto placed = Clock::now();
	tiles->move(frame);

	GroundCamera camera{};
	camera.yaw = frame.yaw * M_PI / 180;
	camera.pitch = frame.pitch * M_PI / 180;
	camera.zoom = frame.scale / SQRT2;
	camera.level = std::clamp(frame.level, 1, frame.size[2]);
	camera.solo = frame.solo;
	camera.walls = frame.walls;
	camera.lit = true;
	camera.milliseconds = frame.seconds * 1000;
	// The ground scene turns about the middle of the map.
	const double a = std::cos(camera.yaw), b = std::sin(camera.yaw);
	const double u = (frame.center[0] - frame.size[0] * 12) * SQRT2,
	             v = (frame.center[1] - frame.size[1] * 12) * SQRT2,
	             h = (frame.center[2] - frame.size[2] * 10) * 2.30940108;
	camera.pan = Vec2<double>{
	    -camera.zoom * (u * b - v * a),
	    -camera.zoom * ((u * a + v * b) * std::sin(camera.pitch) - h * std::cos(camera.pitch))};
	auto fx = effects(frame, camera);
	camera.effects = &fx;
	bool drawn = false;
	const std::function<void(const GroundStage &)> actors = [&](const GroundStage &stage)
	{
		drawn = people->draw(frame, camera, size, stage, fx);
		shots(frame, camera, fx);
	};
	camera.actors = &actors;
	const std::function<void(const GroundStage &)> riders = [&](const GroundStage &stage)
	{ drawn = people->draw(frame, camera, size, stage, fx, true) && drawn; };
	if (std::any_of(frame.units, frame.units + frame.unitCount,
	                [](const OABattleUnit &u) { return u.lift; }))
		camera.riders = &riders;
	pixels.resize(size_t(size.x) * size.y);
	if (!gpu->render(tiles->map, camera, size, pixels.data()) || !drawn)
		throw std::runtime_error("GLES3 pass unavailable");
	if (timed && changed)
	{
		using Milliseconds = std::chrono::duration<double, std::milli>;
		std::cerr << "Live 3D battle: revision " << frame.revision << ", "
		          << tiles->map.instances.size() << " parts placed in "
		          << Milliseconds(placed - start).count() << " ms, frame "
		          << Milliseconds(Clock::now() - start).count() << " ms\n";
	}
	for (auto &pixel : pixels)
		pixel.a = 255;
	image = {reinterpret_cast<const uint8_t *>(pixels.data()), size.x, size.y, 0, 0, 0};
	return true;
}
} // namespace OpenApoc

namespace
{
using OpenApoc::BattleScene;

void *create(const char *directory)
{
	try
	{
		return new BattleScene(directory);
	}
	catch (...)
	{
		return nullptr;
	}
}
void destroy(void *instance) { delete static_cast<BattleScene *>(instance); }
int scene(void *instance, OABattleFrame *frame, OATileImage *image)
{
	auto &battle = *static_cast<BattleScene *>(instance);
	try
	{
		return battle.draw(*frame, *image);
	}
	catch (const std::exception &e)
	{
		std::cerr << "Live 3D battle: " << e.what() << ", using the classic view\n";
		battle.failed = true;
		return 0;
	}
}
} // namespace

#ifdef _WIN32
#define OA_EXPORT __declspec(dllexport)
#else
#define OA_EXPORT __attribute__((visibility("default")))
#endif
extern "C" OA_EXPORT const OABattleRendererV1 *openapoc_battle_renderer_v1()
{
	static const OABattleRendererV1 api{sizeof(OABattleFrame), sizeof(OABattleUnit), create,
	                                    destroy, scene};
	return &api;
}
