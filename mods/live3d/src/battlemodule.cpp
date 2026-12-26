#include "battlemodule.h"
#include "burning.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <glm/common.hpp>
#include <stdexcept>

namespace OpenApoc
{
namespace
{
const Vec3<float> texels{24, 24, 20};
constexpr float pi = 3.14159265f;

Vec3<float> vec(const float (&v)[3]) { return {v[0], v[1], v[2]}; }
void put(float *to, Vec3<float> v) { std::copy_n(&v.x, 3, to); }

bool startsWith(const char *text, const char *start)
{
	return text && !std::strncmp(text, start, std::strlen(start));
}
} // namespace

// The game's IDs name the tileset, the kind and the number: BATTLEMAPPART_54ufo4_GD_12.
void BattleModule::identify(const OAMapFrame &frame)
{
	static const std::string names[]{"GD", "LW", "RW", "FT"}, start = "BATTLEMAPPART_";
	while (kinds.size() < frame.partTypeCount)
	{
		const std::string id = frame.partTypes[kinds.size()].id;
		const auto last = id.rfind('_');
		const auto middle = last == std::string::npos || !last ? last : id.rfind('_', last - 1);
		const auto kind = startsWith(id.c_str(), start.c_str()) && middle != std::string::npos &&
		                          middle > start.size()
		                      ? std::find(std::begin(names), std::end(names),
		                                  id.substr(middle + 1, last - middle - 1))
		                      : std::end(names);
		if (kind == std::end(names))
			throw std::runtime_error("the map part " + id + " is unknown");
		const auto set = id.substr(start.size(), middle - start.size());
		if (tileset.empty())
			tileset = set;
		if (set != tileset)
			throw std::runtime_error("the map mixes the tilesets " + tileset + " and " + set);
		kinds.push_back({int(kind - names), std::atoi(id.c_str() + last + 1)});
	}
}

const BattleModule::Hue &BattleModule::hue(const OASprite &sprite, const uint8_t *palette)
{
	auto [found, fresh] = hues.emplace(sprite.pixels ? sprite.key : 0, Hue{});
	auto &hue = found->second;
	if (!fresh || !sprite.pixels)
		return hue;
	// The strong colours count most, or a white core would hide the orange around it.
	Vec3<float> sum{0, 0, 0};
	float light = 0;
	int count = 0;
	for (int i = 0; i < sprite.width * sprite.height; i++)
	{
		const uint8_t *pixel = sprite.pixels + size_t(i) * sprite.bytes;
		if (!(sprite.bytes == 1 ? pixel[0] : pixel[3]))
			continue;
		if (sprite.bytes == 1)
			pixel = palette + pixel[0] * 4;
		const Vec3<float> c{pixel[0], pixel[1], pixel[2]};
		const float most = std::max({c.x, c.y, c.z}), least = std::min({c.x, c.y, c.z});
		sum += c * (most - least + 1);
		light += most / 255;
		count++;
	}
	if (const float peak = std::max({sum.x, sum.y, sum.z}); peak > 0)
		hue.color = sum / peak;
	if (count)
	{
		hue.light = light / count;
		hue.radius = std::sqrt(count / pi);
	}
	return hue;
}

void BattleModule::draw(const OAMapFrame &frame, const CityCamera &camera, bool walls,
                        SceneImage &image)
{
	identify(frame);
	const auto shown = [&](float z) { return z >= frame.floorFrom && z < frame.floorTo; };
	const double seconds = double(frame.ticks) / frame.ticksPerSecond;

	if (revision != frame.partsRevision + 1)
	{
		revision = frame.partsRevision + 1;
		parts.clear();
		for (uint32_t i = 0; i < frame.partCount; i++)
		{
			const auto &part = frame.parts[i];
			const auto &type = kinds[part.type];
			parts.push_back({uint16_t(part.cell[0]), uint16_t(part.cell[1]), uint16_t(part.cell[2]),
			                 uint8_t(type.kind), uint8_t(type.number)});
		}
	}
	std::vector<MovingPart> moving;
	for (uint32_t i = 0; i < frame.movingPartCount; i++)
	{
		const auto &part = frame.movingParts[i];
		if (!shown(part.position[2]))
			continue;
		const auto &type = kinds[part.type];
		moving.push_back({{}, type.kind, type.number, part.state == OA_PART_FALLS ? 0 : part.open});
		put(moving.back().position, vec(part.position) * texels);
	}

	struct Lamp
	{
		SceneLight light;
		float pulse;
	};
	std::vector<Lamp> lamps;
	std::vector<Cloud> clouds;
	const auto shine =
	    [&](Vec3<float> from, Vec3<float> to, Vec3<float> color, float radius, float pulse = 1)
	{
		SceneLight light{};
		put(light.position, from * texels);
		put(light.tail, (to - from) * texels);
		put(light.color, color);
		light.radius = radius;
		lamps.push_back({light, pulse});
	};
	const Vec3<float> flame{1, .5f, .16f};

	std::vector<SceneUnit> units;
	std::map<std::string, int> firers;
	std::list<std::string> looks;
	for (uint32_t i = 0; i < frame.unitCount; i++)
	{
		const auto &u = frame.units[i];
		if (!shown(u.position[2]))
			continue;
		SceneUnit unit{};
		unit.type = u.type;
		// Androids differ only in the head.
		auto &look = looks.emplace_back();
		for (int k = 0; k < 2; k++)
			if (u.look[k])
				look += std::string(u.look[k]) + " ";
		unit.look = look.c_str();
		std::copy_n(u.armour, 5, unit.armour);
		unit.item = u.item;
		const auto at = vec(u.position);
		put(unit.position, at * texels);
		unit.facing = u.facing;
		unit.body = u.body;
		unit.nextBody = u.nextBody;
		unit.hand = u.hand;
		unit.nextHand = u.nextHand;
		unit.bodyDone = u.bodyDone;
		unit.handDone = u.handDone;
		unit.gait = u.gait;
		unit.stride = u.stride;
		// A floor is 40 pixels high and a tile 24 texels of 1.633 as wide.
		if (u.hand != OA_AT_EASE || u.nextHand != OA_AT_EASE)
		{
			const auto to = vec(u.target) - glm::floor(at);
			unit.aim = std::atan2(to.z * 1.361f, std::hypot(to.x, to.y));
		}
		unit.phase = float(std::hash<std::string>{}(u.id) % 1000) / 100;
		// The shadow's own height is that of the tile, below the surface of its floor.
		unit.ground = u.ground <= 0 || !shown(u.ground) ? -1
		              : at.z - u.ground < .15f          ? unit.position[2]
		                                                : (u.ground + .075f) * texels.z;
		unit.large = (u.flags & OA_UNIT_LARGE) != 0;
		unit.cloaked = (u.flags & OA_UNIT_CLOAKED) != 0;
		unit.lift = (u.flags & OA_UNIT_ON_LIFT) != 0;
		units.push_back(unit);
		if (unit.item)
			firers.emplace(u.id, int(units.size()));
		if (u.flags & OA_UNIT_BURNING)
		{
			Cloud cloud{FireCloud, {}, 10, {flame.x, flame.y, flame.z}, .8f, 0, unit.phase / 10};
			put(cloud.position, at * texels);
			clouds.push_back(cloud);
			shine(at, at, flame, 60, float(Burning::draft(seconds, cloud.seed)));
		}
	}

	std::vector<SceneItem> items;
	for (uint32_t i = 0; i < frame.itemCount; i++)
	{
		const auto at = vec(frame.items[i].position);
		if (!shown(at.z))
			continue;
		SceneItem item{};
		item.type = frame.items[i].type;
		put(item.position, at * texels);
		// Any angle will do, as long as it stays.
		item.facing = std::fmod(at.x * 1.7f + at.y * 2.9f, 2 * pi);
		items.push_back(item);
	}

	std::vector<SceneShot> shots;
	std::vector<int> groups; // of the shots that wait for their muzzle
	std::map<int, Launch> flying;
	for (uint32_t i = 0; i < frame.effectCount; i++)
	{
		const auto &effect = frame.effects[i];
		const auto at = vec(effect.position);
		if (effect.kind == OA_EFFECT_BEAM || effect.kind == OA_EFFECT_MISSILE)
		{
			// All pictures of a shot follow each other, its head first. Draw only the stretch
			// in view.
			uint32_t last = i;
			while (last + 1 < frame.effectCount && frame.effects[last + 1].kind == effect.kind &&
			       frame.effects[last + 1].group == effect.group)
				last++;
			auto tail = at;
			bool whole = shown(at.z);
			for (uint32_t k = i + 1; k <= last && whole; k++)
				if ((whole = shown(frame.effects[k].position[2])))
					tail = vec(frame.effects[k].position);
			i = last;
			const auto old = launches.find(effect.group);
			auto &launch =
			    flying
			        .emplace(effect.group,
			                 old != launches.end() ? old->second : Launch{frame.ticks, {}, false})
			        .first->second;
			if (!shown(at.z))
				continue;
			SceneShot shot{};
			const auto color = hue(effect.sprite, frame.palette).color;
			put(shot.color, color);
			shot.width = effect.kind == OA_EFFECT_MISSILE ? 1.6f : .8f;
			shine(at, tail, color, 70);
			if (whole && effect.originKnown && shown(effect.origin[2]))
			{
				put(shot.release.launch, vec(effect.origin) * texels);
				shot.release.tipKnown = launch.tipKnown;
				put(shot.release.tip, launch.tip);
				if (const auto firer = effect.firer ? firers.find(effect.firer) : firers.end();
				    firer != firers.end())
					shot.release.firer = firer->second;
				shot.seconds = float(frame.ticks - launch.ticks) / frame.ticksPerSecond;
			}
			else
				shot.seconds = 1;
			put(shot.from, tail * texels);
			put(shot.to, at * texels);
			shots.push_back(shot);
			groups.push_back(effect.group);
			continue;
		}
		if (!shown(at.z))
			continue;
		Cloud cloud{};
		put(cloud.position, at * texels);
		cloud.seed = std::fmod(at.x * .37f + at.y * .71f, 1.f);
		if (effect.kind == OA_EFFECT_FIRE)
		{
			const float strength = std::max(0.f, 1 - std::abs(effect.age / 10 - 1) / 11);
			cloud.kind = FireCloud;
			cloud.radius = 11 + 5 * strength;
			put(cloud.color, flame);
			cloud.alpha = .6f + .4f * strength;
			cloud.age = 1 - strength;
			cloud.seed = Burning::source(cloud.position);
			const auto above = at + Vec3<float>{0, 0, .3f};
			shine(above, above, flame * (.16f + .84f * strength), 70,
			      float(Burning::draft(seconds, cloud.seed)));
			clouds.push_back(cloud);
			continue;
		}
		const auto &[color, light, radius] = hue(effect.sprite, frame.palette);
		if (effect.kind == OA_EFFECT_GAS)
		{
			cloud.kind = SmokeCloud;
			cloud.radius = 15;
			put(cloud.color, color * light);
			cloud.alpha = 1 - effect.age * .6f;
			cloud.age = 1 - cloud.alpha;
			clouds.push_back(cloud);
			continue;
		}
		const auto is = [&](const char *id)
		{ return effect.type && !std::strcmp(effect.type, id); };
		const bool gas =
		    is("DOODAD_18_SMOKE") || is("DOODAD_19_ALIEN_GAS") || is("DOODAD_20_STUN_GAS");
		const bool blast = is("DOODAD_30_EXPLODING_PAYLOAD") ||
		                   startsWith(effect.type, "DOODAD_BATTLE_EXPLOSION_");
		cloud.kind = gas ? SmokeCloud : blast ? BlastCloud : ImpactCloud;
		// The classic view shows a texel along the ground as 1.41 pixels.
		cloud.radius = radius / 1.41f;
		put(cloud.color, color);
		cloud.alpha = light;
		cloud.age = effect.age;
		clouds.push_back(cloud);
		if (!gas)
			shine(at, at, color * light * (1 - cloud.age),
			      blast ? 30 + cloud.radius * 4 : 12 + cloud.radius * 2);
	}
	launches = std::move(flying);

	// The brightest lights near the middle of the view, as many as the shaders take. Rank the
	// steady light, so that a flicker cannot evict the next tile's lamp.
	const auto strength = [&](const SceneLight &light)
	{
		return std::max({light.color[0], light.color[1], light.color[2]}) * light.radius /
		       (100 + std::hypot(light.position[0] - camera.center.x,
		                         light.position[1] - camera.center.y));
	};
	std::stable_sort(lamps.begin(), lamps.end(), [&](const Lamp &a, const Lamp &b)
	                 { return strength(a.light) > strength(b.light); });
	std::vector<SceneLight> lights;
	for (size_t i = 0; i < std::min<size_t>(8, lamps.size()); i++)
	{
		lights.push_back(lamps[i].light);
		for (auto &c : lights.back().color)
			c *= lamps[i].pulse;
	}

	BattleFrame battle{};
	battle.tileset = tileset.c_str();
	std::copy_n(frame.mapSize, 3, battle.size);
	battle.parts = parts.data();
	battle.partCount = int(parts.size());
	battle.revision = revision;
	battle.moving = moving.data();
	battle.movingCount = int(moving.size());
	battle.units = units.data();
	battle.unitCount = int(units.size());
	battle.items = items.data();
	battle.itemCount = int(items.size());
	battle.clouds = clouds.data();
	battle.cloudCount = int(clouds.size());
	battle.shots = shots.data();
	battle.shotCount = int(shots.size());
	battle.lights = lights.data();
	battle.lightCount = int(lights.size());
	battle.yaw = camera.yaw;
	battle.pitch = camera.pitch;
	battle.scale = camera.scale;
	battle.center[0] = camera.center.x;
	battle.center[1] = camera.center.y;
	battle.center[2] = camera.center.z * texels.z / tile[2];
	battle.level = frame.floorTo;
	battle.solo = frame.floorFrom > 0;
	battle.walls = walls;
	battle.width = int(frame.width);
	battle.height = int(frame.height);
	battle.seconds = seconds;
	if (!scene.draw(battle, image))
		throw std::runtime_error("the battle cannot be drawn");
	const auto whole = [](const auto &things)
	{
		for (const auto &thing : things)
			if (thing.drawn != DrawnModel)
				throw std::runtime_error(std::string("there is no model of ") + thing.type);
	};
	whole(units);
	whole(items);
	// A shot keeps leaving from where its muzzle was when it was first seen.
	for (size_t i = 0; i < shots.size(); i++)
	{
		auto &launch = launches.at(groups[i]);
		if (const int firer = shots[i].release.firer;
		    firer && !launch.tipKnown && units[firer - 1].hasMuzzle)
		{
			launch.tip = vec(units[firer - 1].muzzle);
			launch.tipKnown = true;
		}
	}
}
} // namespace OpenApoc
