#include "game/ui/tileview/tileplugin.h"
#include "framework/configfile.h"
#include "framework/filesystem.h"
#include "framework/image.h"
#include "framework/mods.h"
#include "framework/options.h"
#include "framework/palette.h"
#include "framework/renderer.h"
#include "game/state/battle/battlemappart.h"
#include "game/state/battle/battleunit.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/city/vequipment.h"
#include "game/state/gamestate.h"
#include "game/state/rules/battle/battleunitanimationpack.h"
#include "game/state/rules/battle/battleunitimagepack.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/rules/city/vequipmenttype.h"
#include "game/state/shared/doodad.h"
#include "game/state/shared/organisation.h"
#include "game/state/shared/projectile.h"
#include "game/state/tilemap/tileobject_battlemappart.h"
#include "game/state/tilemap/tileobject_battleunit.h"
#include "game/state/tilemap/tileobject_doodad.h"
#include "game/state/tilemap/tileobject_shadow.h"
#include "game/state/tilemap/tileobject_vehicle.h"
#include "game/ui/tileview/citymesh.h"
#include "library/strings_format.h"
#include <SDL_loadso.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>

namespace OpenApoc
{
namespace
{
const Vec3<float> tile{32, 32, 16}, border{20, 20, 1};
// A data mod must never be able to opt the user into running native code.
ConfigOptionString rendererMod("Game", "TileRenderer",
                               "Trusted active mod containing the native tile renderer");

void attitude(OASceneObject &object, VehicleType::Banking banking, Vec3<float> velocity)
{
	if (object.road)
	{
		const auto flat = std::hypot(velocity.x, velocity.y);
		if (flat > 0)
			object.pitch = std::atan2(velocity.z * std::sqrt(2.f / 3), flat);
		return;
	}
	using Banking = VehicleType::Banking;
	object.bank = banking == Banking::Left ? .35f : banking == Banking::Right ? -.35f : 0;
	object.pitch = banking == Banking::Ascending    ? .24f
	               : banking == Banking::Descending ? -.24f
	                                                : 0;
}

UString toldFailure;
} // namespace

bool TilePlugin::provides(const UString &path)
{
	std::error_code error;
	return !path.empty() && fs::exists(path + "/tiles" TILE_PLUGIN_SUFFIX, error);
}

UString TilePlugin::chosen() { return rendererMod.get(); }

void TilePlugin::choose(const UString &folder)
{
	rendererMod.set(folder);
	toldFailure.clear();
}

void TilePlugin::reportFailure(void *library, UString reason)
{
	// A module may know better, and its text goes away with it
	using Problem = const char *(*)();
	if (auto problem = library ? reinterpret_cast<Problem>(
	                                 SDL_LoadFunction(library, "openapoc_tile_renderer_problem"))
	                           : nullptr)
	{
		if (auto text = problem())
			reason = text;
	}
	if (reason.empty() || reason == toldFailure)
		return;
	toldFailure = reason;
	reportProblem(
	    format(tr("The 3D view cannot start, so the game uses the Classic view. {0}"), reason));
}

void *TilePlugin::open(UString &path)
{
	auto name = rendererMod.get();
	if (name.empty())
		return nullptr;
	auto mods = split(Options::modList.get(), ":");
	if (name.find_first_not_of(
	        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != UString::npos ||
	    std::find(mods.begin(), mods.end(), name) == mods.end())
	{
		reportFailure(nullptr, format(tr("The mod {0} is not on."), name));
		return nullptr;
	}
	path = findModPath(name);
	auto library = SDL_LoadObject((path + "/tiles" TILE_PLUGIN_SUFFIX).c_str());
	if (!library)
		reportFailure(nullptr, SDL_GetError());
	return library;
}

up<TilePlugin> TilePlugin::load()
{
	UString path;
	auto plugin = mkup<TilePlugin>();
	plugin->library = open(path);
	if (!plugin->library)
		return nullptr;
	auto name = rendererMod.get();
	if (auto scene = reinterpret_cast<decltype(&openapoc_tile_renderer_v2)>(
	        SDL_LoadFunction(plugin->library, "openapoc_tile_renderer_v2")))
	{
		auto api = scene();
		// The sizes catch a module built from another version of the header.
		if (!api || api->frameSize != sizeof(OASceneFrame) ||
		    api->objectSize != sizeof(OASceneObject) || !api->create || !api->destroy ||
		    !api->scene || !api->strike || !(plugin->instance = api->create(path.c_str())))
		{
			reportFailure(plugin->library, format(tr("The mod {0} does not fit this version of the "
			                                         "game or cannot use the graphics card."),
			                                      name));
			return nullptr;
		}
		plugin->api2 = api;
		LogInfo("Loaded v2 tile renderer {0}", name);
		return plugin;
	}
	auto entry = reinterpret_cast<decltype(&openapoc_tile_renderer_v1)>(
	    SDL_LoadFunction(plugin->library, "openapoc_tile_renderer_v1"));
	plugin->api = entry ? entry() : nullptr;
	auto api = plugin->api;
	if (!api || !api->create || !api->destroy || (!api->city && !api->object) ||
	    !(plugin->instance = api->create(path.c_str())))
	{
		reportFailure(plugin->library,
		              format(tr("The mod {0} does not fit this version of the game."), name));
		return nullptr;
	}
	LogInfo("Loaded v1 tile renderer {0}", name);
	return plugin;
}

TilePlugin::~TilePlugin()
{
	if (instance)
		(api2 ? api2->destroy : api->destroy)(instance);
	if (library)
		SDL_UnloadObject(library);
}

bool TilePlugin::city(const GameState &state, Vec2<int> size, Vec2<int> origin,
                      const Palette &palette)
{
	auto &input = human;
	if (!api || !api->city || state.current_city.id != "CITYMAP_HUMAN" || size.x <= 0 ||
	    size.y <= 0 || palette.colours.size() < 256 || !input.update(state) || input.falling)
		return false;
	auto hour = state.gameTime.getHours();
	OACityFrame view{input.tiles.data(),
	                 input.layout.data(),
	                 input.lots.data(),
	                 int(input.lots.size() / 4),
	                 reinterpret_cast<const uint8_t *>(palette.colours.data()),
	                 hour < 6 || hour >= 18,
	                 size.x,
	                 size.y,
	                 origin.x,
	                 origin.y};
	OATileImage frame{};
	if (!api->city(instance, &view, &frame))
		return false;
	position = {frame.x, frame.y};
	if (!revision || revision != frame.revision)
	{
		if (!bakeLayers(frame))
			return false;
		revision = frame.revision;
	}
	return true;
}

bool TilePlugin::bakeLayers(const OATileImage &frame)
{
	if (!frame.rgba || frame.width <= 0 || frame.height <= 0 ||
	    int64_t(frame.width) * frame.height > 32000000)
		return false;
	// Crop sparse floors before upload. Each pixel belongs to exactly one floor,
	// so a low-flying vehicle can still disappear behind the next storey.
	std::array<Vec2<int>, 11> lo, hi{};
	lo.fill({frame.width, frame.height});
	for (int y = 0; y < frame.height; ++y)
		for (int x = 0; x < frame.width; ++x)
		{
			auto z = frame.rgba[4 * (y * frame.width + x) + 3];
			if (!z)
				continue;
			if (z >= layers.size())
				return false;
			lo[z] = glm::min(lo[z], Vec2<int>{x, y});
			hi[z] = glm::max(hi[z], Vec2<int>{x + 1, y + 1});
		}
	for (int z = 1; z <= 10; ++z)
	{
		auto size = hi[z] - lo[z];
		auto &layer = layers[z];
		layer = {};
		if (size.x <= 0)
			continue;
		layer.offset = lo[z];
		layer.image = mksp<RGBImage>(size);
		RGBImageLock lock(layer.image);
		auto dst = static_cast<Colour *>(lock.getData());
		for (int y = lo[z].y; y < hi[z].y; ++y)
			for (int x = lo[z].x; x < hi[z].x; ++x)
			{
				auto p = frame.rgba + 4 * (y * frame.width + x);
				*dst++ = p[3] == z ? Colour{p[0], p[1], p[2]} : Colour{0, 0, 0, 0};
			}
	}
	return true;
}

void TilePlugin::drawLayer(Renderer &r, int z) const
{
	if (z >= 1 && z <= 10 && layers[z].image)
		r.draw(layers[z].image, position + layers[z].offset);
}

bool TilePlugin::drawObject(Renderer &r, const TileObject &object, Vec2<float> pos)
{
	if (!api || !api->object)
		return false;
	int kind, facing = 0;
	UString id, pose;
	using Type = TileObject::Type;
	switch (object.getType())
	{
		case Type::Ground:
		case Type::LeftWall:
		case Type::RightWall:
		case Type::Feature:
		{
			auto part = static_cast<const TileObjectBattleMapPart &>(object).getOwner();
			if (part->getAnimationFrame() != -1 || part->falling)
				return false;
			kind = int(object.getType());
			id = part->type.id;
			break;
		}
		case Type::Unit:
		{
			auto unit = static_cast<const TileObjectBattleUnit &>(object).getUnit();
			if (!unit || unit->isLarge() || unit->isCloaked() || unit->fireDebuffTicksRemaining ||
			    unit->displayedItem || unit->current_body_state != unit->target_body_state ||
			    unit->current_hand_state != HandState::AtEase ||
			    unit->target_hand_state != HandState::AtEase)
				return false;
			switch (unit->current_body_state)
			{
				case BodyState::Standing:
					pose = "Idle";
					break;
				case BodyState::Kneeling:
					pose = "Kneeling";
					break;
				case BodyState::Prone:
					pose = "Prone";
					break;
				default:
					return false;
			}
			if (!unit->usingLift && unit->current_movement_state != MovementState::None)
			{
				if (unit->current_movement_state != MovementState::Normal ||
				    unit->current_body_state != BodyState::Standing)
					return false;
				// Follow the same distance clock as the classic animation and shadow.
				const auto &animations = unit->agent->getAnimationPack()->standart_animations;
				auto walk = animations.find({ItemWieldMode::None, HandState::AtEase,
				                             MovementState::Normal, BodyState::Standing});
				if (walk == animations.end())
					return false;
				auto direction = walk->second.find(unit->facing);
				if (direction == walk->second.end() || !direction->second)
					return false;
				const auto &clip = *direction->second;
				if (clip.frame_count <= 0 || clip.units_per_100_frames <= 0)
					return false;
				auto frame = unit->getDistanceTravelled() * 100 / clip.units_per_100_frames %
				             clip.frame_count;
				pose = "Walk" + std::to_string(clip.frame_count) + "." + std::to_string(frame);
			}
			kind = OA_UNIT;
			id = unit->agent->getImagePack(BodyPart::Body).id;
			// A torso match alone would silently replace mixed armour with a full suit.
			for (auto part :
			     {BodyPart::Legs, BodyPart::Helmet, BodyPart::LeftArm, BodyPart::RightArm})
			{
				auto pack = unit->agent->getImagePack(part);
				if (!pack.id.empty())
					id += "+" + pack.id.substr(BattleUnitImagePack::getPrefix().size());
			}
			facing = (int(std::round(std::atan2(unit->facing.x, -unit->facing.y) * 4 /
			                         3.141592653589793)) +
			          8) %
			         8;
			break;
		}
		case Type::Vehicle:
		{
			auto vehicle = static_cast<const TileObjectVehicle &>(object).getVehicle();
			if (!vehicle || vehicle->isCloaked() || vehicle->stunTicksRemaining || vehicle->crashed)
				return false;
			switch (vehicle->banking)
			{
				case VehicleType::Banking::Flat:
					break;
				case VehicleType::Banking::Left:
					pose = "Left";
					break;
				case VehicleType::Banking::Right:
					pose = "Right";
					break;
				case VehicleType::Banking::Ascending:
					pose = "Ascending";
					break;
				case VehicleType::Banking::Descending:
					pose = "Descending";
					break;
			}
			// The starting Valkyrie adds passenger and cargo modules inside the stock hull.
			const auto &initial = vehicle->type->initial_equipment_list;
			auto remaining =
			    std::count_if(initial.begin(), initial.end(), [](const auto &slot)
			                  { return slot.second->type != EquipmentSlotType::VehicleGeneral; });
			for (const auto &item : vehicle->equipment)
			{
				if (item->type->type == EquipmentSlotType::VehicleGeneral)
					continue;
				if (std::none_of(initial.begin(), initial.end(),
				                 [&](const auto &slot)
				                 {
					                 return slot.first == item->equippedPosition &&
					                        slot.second.id == item->type.id;
				                 }))
					return false;
				--remaining;
			}
			if (remaining != 0)
				return false;
			kind = OA_VEHICLE;
			id = vehicle->type.id;
			facing = (int(std::round(vehicle->facing * 4 / 3.141592653589793)) + 8) % 8;
			break;
		}
		default:
			return false;
	}
	auto [it, fresh] = sprites.try_emplace(std::make_tuple(kind, id, facing, pose));
	auto &sprite = it->second;
	if (fresh)
	{
		OATileObject descriptor{kind, facing, id.c_str(), pose.c_str()};
		OATileImage result{};
		if (api->object(instance, &descriptor, &result) && result.rgba && result.width > 0 &&
		    result.height > 0 && result.width <= 512 && result.height <= 512)
		{
			sprite.offset = {result.x, result.y};
			sprite.image = mksp<RGBImage>(Vec2<int>{result.width, result.height});
			RGBImageLock lock(sprite.image);
			std::memcpy(lock.getData(), result.rgba, result.width * result.height * 4);
		}
	}
	if (!sprite.image)
		return false;
	r.draw(sprite.image, pos + Vec2<float>(sprite.offset));
	return true;
}

OASprite TilePlugin::picture(const sp<Image> &image, Vec2<float> offset, const Palette &palette)
{
	if (!image)
		return {};
	auto &[key, rgb] = pictures[image];
	if (!rgb)
	{
		if (auto indexed = std::dynamic_pointer_cast<PaletteImage>(image))
			rgb = indexed->toRGBImage(mksp<Palette>(palette));
		else if (auto lazy = std::dynamic_pointer_cast<LazyImage>(image))
			return picture(lazy->getRealImage(), offset, palette);
		else
			rgb = std::dynamic_pointer_cast<RGBImage>(image);
		if (!rgb)
			return {};
		key = ++lastPicture;
	}
	RGBImageLock lock(rgb, ImageLockUse::Read);
	return {static_cast<const uint8_t *>(lock.getData()),
	        int(rgb->size.x),
	        int(rgb->size.y),
	        offset.x,
	        offset.y,
	        key};
}

// The hue of a picture's bright pixels, fading as they become few.
Vec3<float> TilePlugin::glow(const OASprite &sprite)
{
	auto [found, added] = glows.emplace(sprite.key, Vec3<float>{0, 0, 0});
	auto &color = found->second;
	if (!added || !sprite.rgba)
		return color;
	float area = 0;
	for (int i = 0; i < sprite.width * sprite.height; i++)
	{
		auto pixel = sprite.rgba + i * 4;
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

void TilePlugin::watchGates(const GameState &state)
{
	const auto ticks = state.gameTime.getTicks();
	const auto &city = *state.current_city;
	// Frames far apart, a loaded game or another city say nothing about when a craft crossed.
	if (watched != state.current_city.id || ticks < watchedAt ||
	    ticks - watchedAt > 2 * TICKS_PER_SECOND)
	{
		crossings.clear();
		aloft.clear();
		away.clear();
	}
	const auto cross = [&](Vec3<float> position, int way)
	{
		// Some UFOs arrive elsewhere over the city.
		constexpr float reach = 8;
		const int gate = city.getNearestPortalIndex(position);
		if (gate >= 0 && glm::length(city.portals[gate]->getPosition() - position) < reach)
			crossings.push_back({gate, way, ticks});
	};
	std::map<UString, Vec3<float>> here;
	std::set<UString> gone;
	for (const auto &[id, v] : state.vehicles)
	{
		if (v->type->isGround())
			continue;
		if (v->betweenDimensions)
			gone.insert(id);
		if (v->tileObject && v->city == state.current_city)
		{
			here[id] = v->getPosition();
			if (away.count(id))
				cross(v->getPosition(), 1);
		}
		else if (auto last = aloft.find(id); last != aloft.end())
		{
			// The game has already moved it away. Go by where it was last seen.
			if (v->betweenDimensions || v->city != state.current_city)
				cross(last->second, -1);
		}
	}
	aloft = std::move(here);
	away = std::move(gone);
	watched = state.current_city.id;
	watchedAt = ticks;
}

bool TilePlugin::scene(Renderer &r, const GameState &state, Vec2<int> size,
                       const CityCamera &camera, const Palette &palette, const SceneLook &look,
                       SceneCount &count)
{
	constexpr double pi = 3.141592653589793;
	count = {};
	const bool dimension = state.current_city.id == "CITYMAP_ALIEN";
	auto &input = dimension ? alien : human;
	if (!api2 || (!dimension && state.current_city.id != "CITYMAP_HUMAN") || size.x <= 0 ||
	    size.y <= 0 || palette.colours.size() < 256 || !input.update(state))
		return false;
	// The last four entries pulse all the time for UI indicators.
	auto colours = reinterpret_cast<const uint8_t *>(palette.colours.data());
	if (picturePalette.size() != 252 * 4 ||
	    std::memcmp(picturePalette.data(), colours, picturePalette.size()))
	{
		picturePalette.assign(colours, colours + 252 * 4);
		pictures.clear();
		glows.clear();
	}

	std::vector<OASceneObject> objects;
	const auto extension = reinterpret_cast<decltype(&openapoc_tile_fire_v1)>(
	    SDL_LoadFunction(library, "openapoc_tile_fire_v1"));
	const auto fire = extension ? extension() : nullptr;
	std::vector<OAFire> firing;
	std::map<UString, size_t> hulls;
	std::vector<OALight> lights, flames;
	auto shine = [&](Vec3<float> from, Vec3<float> to, const OASprite &sprite, float radius)
	{
		const auto color = glow(sprite);
		if (color == Vec3<float>{0, 0, 0})
			return;
		const auto at = (from - border) * tile, tail = (to - from) * tile;
		lights.push_back(
		    {{at.x, at.y, at.z}, {tail.x, tail.y, tail.z}, {color.x, color.y, color.z}, radius});
	};
	// Lists keep their elements in place, so the frame can point into them.
	std::list<std::vector<OAMount>> mounts;
	auto add = [&](Vec3<float> position, OASprite sprite) -> OASceneObject *
	{
		auto at = (position - border) * tile;
		// A generous margin: the largest craft and its shadow, or a whole picture.
		auto screen = camera.project(at);
		double margin = 160 * camera.scale;
		if (std::abs(screen.x) > size.x / 2 + margin || std::abs(screen.y) > size.y / 2 + margin)
			return nullptr;
		OASceneObject object{};
		object.position[0] = at.x;
		object.position[1] = at.y;
		object.position[2] = at.z;
		object.shadow = -1;
		std::fill_n(object.tint, 4, 255);
		object.sprite = sprite;
		objects.push_back(object);
		return &objects.back();
	};

	auto effect = [&](const sp<Doodad> &doodad, bool wreck = false)
	{
		if (doodad && doodad->tileObject)
			if (auto image = doodad->getSprite())
			{
				auto sprite =
				    picture(image, Vec2<float>(doodad->getImageOffset()) * -1.0f, palette);
				auto object = add(doodad->getPosition(), sprite);
				if (!wreck)
					shine(doodad->getPosition(), doodad->getPosition(), sprite, 110);
				else if (object)
					object->type = "DOODAD_13_SMOKE_FUME";
			}
	};
	std::map<UString, Heading> shown;
	std::map<UString, Shield> held;
	const auto ticks = state.gameTime.getTicks();
	for (const auto &[id, v] : state.vehicles)
	{
		if (!v->tileObject || v->city != state.current_city)
			continue;
		// The repeating fume belongs to the wreck, not the one-shot impact.
		effect(v->smokeDoodad, true);
		// Pick the classic picture that this camera would see. At 45 degrees it is
		// the one the classic view draws.
		sp<Image> image;
		if (v->type->type == VehicleType::Type::UFO)
			image = v->crashed ? v->type->crashed_sprite : *v->animationFrame;
		else
		{
			auto facing = float(std::remainder(v->facing + (45 - camera.yaw) * pi / 180, 2 * pi));
			if (facing < 0)
				facing += float(2 * pi);
			auto bank = v->type->directional_sprites.find(v->banking);
			if (bank == v->type->directional_sprites.end())
				bank = v->type->directional_sprites.find(VehicleType::Banking::Flat);
			if (bank != v->type->directional_sprites.end())
			{
				auto found = bank->second.find(VehicleType::getDirectionLarge(facing));
				if (found == bank->second.end())
					found = bank->second.find(VehicleType::getDirectionSmall(facing));
				if (found != bank->second.end())
					image = found->second;
			}
		}
		auto object = add(v->tileObject->getDrawCenter(),
		                  picture(image, Vec2<float>(v->type->image_offset) * -1.0f, palette));
		if (!object)
			continue;
		++count.vehicles;
		object->id = id.c_str();
		object->road = v->type->isGround();
		// The engines of aircraft reach 10 to 15. All burn small and blue at low speed.
		const float speed = glm::length(v->velocity);
		object->thrust = speed > 0 ? .3f + .6f * std::min(1.f, speed / 15) : 0;
		object->burner = v->type->isGround() ? 0 : glm::smoothstep(7.f, 14.f, speed);
		object->health = float(v->getHealth()) / std::max(1, v->getMaxHealth());
		object->facing = v->facing;
		attitude(*object, v->banking, v->velocity);
		if (v->type->isGround())
		{
			// Turn at the pace of the drive: a right angle in about a third of a tile.
			// Without steps in between, as on pause, the shown heading holds.
			auto last = headings.find(id);
			if (last != headings.end() && ticks >= last->second.ticks)
			{
				auto limit = float((ticks - last->second.ticks) * pi / 216);
				auto turn = float(std::remainder(v->facing - last->second.shown, 2 * pi));
				object->facing = last->second.shown + std::clamp(turn, -limit, limit);
			}
			shown[id] = {object->facing, ticks};
		}
		if (v->type->isGround())
			object->shadow =
			    input.surface({object->position[0], object->position[1], object->position[2]});
		// A shadow that found no ground lies at zero, below this map's floor.
		else if (v->shadowObject)
			object->shadow = (v->shadowObject->getDrawCenter().z - border.z) * tile.z;
		// The same tints as the classic view.
		if (v->isCloaked())
			object->tint[3] = 95;
		else if (v->stunTicksRemaining > 0)
			object->tint[0] = object->tint[1] = 128;
		if (v->stunTicksRemaining > 0 || v->crashed || v->falling)
			continue;
		object->type = v->type.id.c_str();
		object->mountCount = -1;
		if (v->owner != state.getPlayer())
			continue;
		// The player's own craft fade in the last moments before the cloak counts.
		constexpr float fade = .6f * TICKS_PER_SECOND;
		if (const auto left = float(CLOAK_TICKS_REQUIRED_VEHICLE) - v->cloakTicksAccumulated;
		    v->hasCloak() && left > 0 && left < fade)
			object->tint[3] = uint8_t(95 + 160 * glm::smoothstep(0.f, fade, left));
		if (const int most = v->getMaxShield(); most > 0)
		{
			const int now = v->getShield();
			Shield shield{now, ticks, 0};
			// A drop between two frames far apart says nothing about when it was struck.
			auto last = shields.find(id);
			if (last != shields.end() && ticks >= last->second.ticks &&
			    ticks - last->second.ticks < TICKS_PER_SECOND)
				shield.struck = now < last->second.strength ? ticks : last->second.struck;
			held[id] = shield;
			object->shield = std::clamp(float(now) / most, 0.f, 1.f);
			if (shield.struck)
				object->hit = std::exp(-5.f * (ticks - shield.struck) / TICKS_PER_SECOND);
		}
		using Mission = VehicleMission::MissionType;
		if (!v->missions.empty())
			object->aiming = v->missions.front().type == Mission::AttackVehicle ||
			                 v->missions.front().type == Mission::AttackBuilding;
		auto &list = mounts.emplace_back();
		// OAFire borrows pointers into this list until the scene call returns.
		list.reserve(v->equipment.size());
		hulls.emplace(id, objects.size() - 1);
		for (const auto &item : v->equipment)
		{
			int slot = 0;
			for (const auto &place : v->type->equipment_layout_slots)
			{
				if (place.bounds.within(item->equippedPosition))
				{
					const bool recent = item->firedRounds && ticks >= item->firedAt &&
					                    ticks - item->firedAt < TICKS_PER_SECOND;
					list.push_back(
					    {item->type.id.c_str(),
					     place.type == EquipmentSlotType::VehicleGeneral ? -1 : slot,
					     recent ? float(ticks - item->firedAt) / TICKS_PER_SECOND : -1.f});
					if (recent)
					{
						const auto aim = (item->firedTowards - border) * tile;
						firing.push_back({&list.back(),
						                  {aim.x, aim.y, aim.z},
						                  item->firstBarrel,
						                  item->firedRounds});
					}
					break;
				}
				++slot;
			}
		}
		object->mounts = list.data();
		object->mountCount = int(list.size());
		// The full flame lights the city behind the craft. Other owners' would tell their engine.
		if (object->burner > 0 &&
		    std::any_of(v->equipment.begin(), v->equipment.end(), [](const auto &item)
		                { return item->type->type == EquipmentSlotType::VehicleEngine; }))
		{
			const auto at = object->position;
			const float x = -std::sin(v->facing) * tile.x, y = std::cos(v->facing) * tile.y,
			            power = object->burner * (1 + 2 * object->burner) * object->tint[3] / 255;
			flames.push_back({{at[0] + x * .5f, at[1] + y * .5f, at[2]},
			                  {x * .7f, y * .7f, 0},
			                  {1.8f * power, .8f * power, .18f * power},
			                  140 + 80 * object->burner});
		}
	}
	headings = std::move(shown);
	shields = std::move(held);

	const auto &city = *state.current_city;
	for (const auto &part : city.activeScenery)
	{
		if (!part->tileObject || !(part->falling || part->willCollapse()))
			continue;
		// The city that the renderer knows leaves out the border.
		const auto from = part->initialPosition - Vec3<int>(border);
		const bool known = from.x >= 0 && from.y >= 0 && from.z >= 0 && from.x < 100 &&
		                   from.y < 100 && from.z < 10;
		const int cell = known ? 1 + from.x + 100 * from.y + 10000 * from.z : 0;
		if (!part->falling)
		{
			// It still stands as a part of the city, which needs no picture of it.
			if (cell)
				objects.emplace_back().cell = cell;
			continue;
		}
		++count.falling;
		for (const auto &image : {part->type->sprite, part->type->overlaySprite})
			if (image)
			{
				auto object =
				    add(part->getPosition(),
				        picture(image, Vec2<float>(part->type->imageOffset) * -1.0f, palette));
				if (object)
					object->cell = cell;
			}
	}
	for (const auto &doodad : city.doodads)
		effect(doodad);
	watchGates(state);
	for (size_t i = 0; i < city.portals.size(); i++)
	{
		const auto before = objects.size();
		effect(city.portals[i]);
		if (objects.size() == before)
			continue;
		auto &gate = objects.back();
		gate.type = "DOODAD_6_DIMENSION_GATE";
		gate.mountCount = -1;
		for (const auto &crossing : crossings)
			if (crossing.gate == int(i))
			{
				gate.crossing = crossing.way;
				gate.crossed = float(ticks - crossing.ticks) / TICKS_PER_SECOND;
			}
	}
	for (const auto &shot : city.projectiles)
	{
		if (!shot->tileObject || shot->delay_ticks_remaining > 0 ||
		    shot->projectile_sprites.empty())
			continue;
		auto &launch = shot->launch;
		if (fire && launch.slot >= 0 && !launch.tipKnown)
		{
			OASceneObject hull{};
			OAMount mount{shot->firingWeapon.c_str(), launch.slot, 0};
			const auto visible = hulls.find(shot->firerVehicle.id);
			// At launch use the exact interpolated pose, including a road vehicle's eased
			// turn. For a shot first seen in flight use the recorded pose, not today's hull.
			if (shot->age == 0 && visible != hulls.end())
			{
				hull = objects[visible->second];
				for (int i = 0; i < hull.mountCount; i++)
					if (hull.mounts[i].slot == launch.slot)
						mount.shot = std::max(0.f, hull.mounts[i].shot);
			}
			else
			{
				hull.type = launch.hull.c_str();
				hull.road = launch.road;
				hull.health = launch.health;
				hull.facing = launch.facing;
				attitude(hull, launch.banking, launch.velocity);
				const auto at = (shot->firerPosition - border) * tile;
				std::copy_n(&at.x, 3, hull.position);
				hull.shadow = hull.road ? input.surface(at) : (launch.shadow - border.z) * tile.z;
			}
			const auto aim = (launch.target - border) * tile;
			const OAFire round{&mount, {aim.x, aim.y, aim.z}, launch.barrel, 1};
			float tip[3];
			if (fire->muzzle(instance, dimension, &hull, &round, tip))
			{
				launch.tip = Vec3<float>{tip[0], tip[1], tip[2]} / tile + border;
				launch.tipKnown = true;
			}
		}
		// Displace each trail sample by its own distance from launch. The muzzle stays
		// in world space and the original trajectory is recovered by the aim point.
		const float range =
		    std::max(1.f, glm::length((launch.target - shot->launchPosition) * tile));
		const auto position = [&](Vec3<float> point)
		{
			if (!launch.tipKnown)
				return point;
			const float distance = glm::length((point - shot->launchPosition) * tile);
			return point +
			       (launch.tip - shot->launchPosition) * std::max(0.f, 1 - distance / range);
		};
		const auto &weapon = shot->firingWeapon;
		const bool slug = shot->type == Projectile::Type::Beam &&
		                  (weapon == "VEQUIPMENTTYPE_40MM_AUTO_CANNON" ||
		                   weapon == "VEQUIPMENTTYPE_40MM_AUTO_CANNON_TURRET" ||
		                   weapon == "VEQUIPMENTTYPE_AIRGUARD_ANTI-AIR_CANNON" ||
		                   weapon == "VEQUIPMENTTYPE_RUMBLE_CANNON");
		// A cannon round is one head and two short tracer samples, never a repeating beam.
		const auto samples = slug ? std::min({size_t(3), shot->spritePositions.size(),
		                                      shot->projectile_sprites.size()})
		                          : shot->spritePositions.size();
		if (samples && shot->projectile_sprites.front())
			shine(position(shot->spritePositions.front()),
			      position(slug ? *std::next(shot->spritePositions.begin(), samples - 1)
			                    : shot->spritePositions.back()),
			      picture(shot->projectile_sprites.front(), {0, 0}, palette), slug ? 30 : 70);
		auto image = shot->projectile_sprites.begin();
		size_t remaining = samples;
		for (const auto &point : shot->spritePositions)
		{
			if (!remaining)
				break;
			--remaining;
			if (image == shot->projectile_sprites.end())
			{
				if (slug || shot->type == Projectile::Type::Missile)
					break;
				image = shot->projectile_sprites.begin();
			}
			if (*image)
			{
				auto sprite = picture(*image, {0, 0}, palette);
				sprite.x = -.5f * sprite.width;
				sprite.y = -.5f * sprite.height;
				add(position(point), sprite);
			}
			++image;
		}
	}

	// Light that stays outside the picture must not use up a place. See reach() in citygl.cpp.
	const auto outside = [&](const OALight &light)
	{
		const Vec3<double> at{light.position[0], light.position[1], light.position[2]},
		    tail{light.tail[0], light.tail[1], light.tail[2]};
		const auto a = camera.project(at), b = camera.project(at + tail);
		const double x = size.x * .5 + light.radius * camera.scale + 1,
		             y = size.y * .5 + light.radius * camera.scale + 1;
		return std::min(a.x, b.x) >= x || std::max(a.x, b.x) <= -x || std::min(a.y, b.y) >= y ||
		       std::max(a.y, b.y) <= -y;
	};
	for (auto *list : {&lights, &flames})
		list->erase(std::remove_if(list->begin(), list->end(), outside), list->end());
	// The brightest lights near the middle of the view, as many as the shaders take.
	constexpr size_t most = 8;
	const auto strength = [&](const OALight &light)
	{
		const Vec3<double> away{light.position[0] - camera.center.x,
		                        light.position[1] - camera.center.y, 0};
		return std::max({light.color[0], light.color[1], light.color[2]}) * light.radius /
		       (100 + std::hypot(away.x, away.y));
	};
	const auto brighter = [&](const OALight &a, const OALight &b)
	{ return strength(a) > strength(b); };
	std::sort(lights.begin(), lights.end(), brighter);
	// Engines take what shots and blasts leave, but the strongest always keeps its place: its
	// light would flicker in a heavy fight while the flame burns on.
	std::sort(flames.begin(), flames.end(), brighter);
	if (!flames.empty() && lights.size() >= most)
		lights.resize(most - 1);
	lights.insert(lights.end(), flames.begin(), flames.end());
	if (lights.size() > most)
		lights.resize(most);
	count.lights = int(lights.size());
	std::vector<int> falling;
	for (const auto &object : objects)
		if (object.cell)
			falling.push_back(object.cell);
	Vec3<double> subject{};
	if (look.subject)
		subject = Vec3<double>((*look.subject - border) * tile);
	// It knows the models of the human city only.
	fade.update(input, camera, look.subject && !dimension ? &subject : nullptr, falling);
	count.faded = int(fade.list().size());
	const auto bytes = [](const Palette &colours)
	{ return reinterpret_cast<const uint8_t *>(colours.colours.data()); };
	// There are never fewer, because a loaded game gets a view of its own.
	for (size_t i = ruinHits.size(); !dimension && i < city.ruinHits.size(); i++)
	{
		const auto at = (city.ruinHits[i].position - border) * tile;
		ruinHits.push_back({{at.x, at.y, at.z}, float(city.ruinHits[i].power)});
	}
	const auto &time = state.gameTime;
	// It is always noon in the Alien Dimension, and never rains, see CityTileView::update().
	const int hour = dimension ? 12 : time.getHours();
	const double late = dimension ? 0 : time.getMinutes() / 60. + time.getSeconds() / 3600.;
	OASceneFrame frame{{input.tiles.data(), input.layout.data(), input.lots.data(),
	                    int(input.lots.size() / 4), colours, hour < 6 || hour >= 18, size.x, size.y,
	                    0, 0},
	                   camera.yaw,
	                   camera.pitch,
	                   camera.scale,
	                   {camera.center.x, camera.center.y, camera.center.z},
	                   fade.where(),
	                   fade.list().data(),
	                   int(fade.list().size()),
	                   objects.data(),
	                   int(objects.size()),
	                   look.dynamic,
	                   dimension ? int(OA_CLEAR) : look.weather,
	                   hour + late,
	                   bytes(look.day),
	                   bytes(look.dusk),
	                   lights.data(),
	                   int(lights.size()),
	                   (state.gameTime.getTicks() + state.current_city->map->stepFraction) /
	                       double(TICKS_PER_SECOND),
	                   input.untouched.data(),
	                   dimension,
	                   ruinHits.data(),
	                   int(ruinHits.size())};
	OATileImage result{};
	const int drawn =
	    fire ? fire->scene(instance, &frame, &result, firing.data(), int(firing.size()))
	         : api2->scene(instance, &frame, &result);
	if (!drawn || !result.rgba || result.width != size.x || result.height != size.y)
	{
		reportFailure(library);
		return false;
	}
	for (const auto &object : objects)
		if (object.id)
		{
			count.models += object.drawn == OA_DRAWN_MODEL;
			count.sprites += object.drawn == OA_DRAWN_SPRITE;
		}
	// A picture that has not changed is still on the GPU.
	if (!sceneImage || sceneImage->size != Vec2<unsigned>(size) || !result.revision ||
	    result.revision != revision)
	{
		if (!sceneImage || sceneImage->size != Vec2<unsigned>(size))
			sceneImage = mksp<RGBImage>(Vec2<unsigned>(size));
		RGBImageLock lock(sceneImage);
		std::memcpy(lock.getData(), result.rgba, size_t(size.x) * size.y * 4);
		sceneImage->rendererPrivateData = nullptr;
		revision = result.revision;
	}
	r.draw(sceneImage, {0, 0});
	return true;
}

bool TilePlugin::bare(Vec3<int> part) const
{
	part -= Vec3<int>(border);
	if (part.x < 0 || part.y < 0 || part.z || part.x >= 100 || part.y >= 100)
		return false;
	const int id = human.layout[part.y * 100 + part.x];
	return id >= 169 && id <= 177;
}

City::Struck TilePlugin::strike(Vec3<float> from, Vec3<float> to, int power, Vec3<float> &at) const
{
	from = (from - border) * tile;
	to = (to - border) * tile;
	Vec3<float> place{0, 0, 0};
	const int struck = api2->strike(instance, &from.x, &to.x, float(power), &place.x);
	at = place / tile + border;
	return struck == OA_STRUCK_COLLAPSE ? City::Struck::Collapse
	       : struck == OA_STRUCK_RUIN   ? City::Struck::Ruin
	       : struck == OA_STRUCK_GROUND ? City::Struck::Ground
	                                    : City::Struck::Nothing;
}
} // namespace OpenApoc
