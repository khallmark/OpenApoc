#include "game/ui/tileview/tileplugin.h"
#include "framework/configfile.h"
#include "framework/image.h"
#include "framework/options.h"
#include "framework/palette.h"
#include "framework/renderer.h"
#include "game/state/battle/battlemappart.h"
#include "game/state/battle/battleunit.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vequipment.h"
#include "game/state/gamestate.h"
#include "game/state/rules/battle/battleunitanimationpack.h"
#include "game/state/rules/battle/battleunitimagepack.h"
#include "game/state/rules/city/vequipmenttype.h"
#include "game/state/tilemap/tileobject_battlemappart.h"
#include "game/state/tilemap/tileobject_battleunit.h"
#include "game/state/tilemap/tileobject_vehicle.h"
#include <SDL_loadso.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace OpenApoc
{
namespace
{
// A data mod must never be able to opt the user into running native code.
ConfigOptionString rendererMod("Game", "TileRenderer",
                               "Trusted active mod containing the native tile renderer");
} // namespace

up<TilePlugin> TilePlugin::load()
{
	auto name = rendererMod.get();
	if (name.empty())
		return nullptr;
	auto mods = split(Options::modList.get(), ":");
	if (name.find_first_not_of(
	        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != UString::npos ||
	    std::find(mods.begin(), mods.end(), name) == mods.end())
	{
		LogWarning("Tile renderer must name an enabled mod folder: {0}", name);
		return nullptr;
	}
	auto path = Options::modPath.get() + "/" + name;
	auto plugin = mkup<TilePlugin>();
	plugin->library = SDL_LoadObject((path + "/tiles" TILE_PLUGIN_SUFFIX).c_str());
	if (!plugin->library)
	{
		LogWarning("Cannot load tile renderer {0}: {1}", name, SDL_GetError());
		return nullptr;
	}
	auto entry = reinterpret_cast<decltype(&openapoc_tile_renderer_v1)>(
	    SDL_LoadFunction(plugin->library, "openapoc_tile_renderer_v1"));
	plugin->api = entry ? entry() : nullptr;
	auto api = plugin->api;
	if (!api || !api->create || !api->destroy || (!api->city && !api->object) ||
	    !(plugin->instance = api->create(path.c_str())))
	{
		LogWarning("Cannot initialize v1 tile renderer {0}, using classic", name);
		return nullptr;
	}
	LogInfo("Loaded v1 tile renderer {0}", name);
	return plugin;
}

TilePlugin::~TilePlugin()
{
	if (instance)
		api->destroy(instance);
	if (library)
		SDL_UnloadObject(library);
}

bool TilePlugin::city(const GameState &state, Vec2<int> size, Vec2<int> origin,
                      const Palette &palette)
{
	if (!api->city || state.current_city.id != "CITYMAP_HUMAN" || size.x <= 0 || size.y <= 0 ||
	    palette.colours.size() < 256 || !input.update(state))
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
	if (!api->object)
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
				                 [&](const auto &slot) {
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
} // namespace OpenApoc
