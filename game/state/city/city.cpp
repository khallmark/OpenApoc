#include "game/state/city/city.h"
#include "framework/configfile.h"
#include "framework/framework.h"
#include "framework/sound.h"
#include "game/state/city/agentmission.h"
#include "game/state/city/base.h"
#include "game/state/city/building.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/citycommonimagelist.h"
#include "game/state/rules/city/citycommonsamplelist.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/rules/city/vequipmenttype.h"
#include "game/state/rules/doodadtype.h"
#include "game/state/shared/agent.h"
#include "game/state/shared/doodad.h"
#include "game/state/shared/organisation.h"
#include "game/state/shared/projectile.h"
#include "game/state/tilemap/collision.h"
#include "game/state/tilemap/tilemap.h"
#include "game/state/tilemap/tileobject_projectile.h"
#include "game/state/tilemap/tileobject_scenery.h"
#include "game/state/tilemap/tileobject_vehicle.h"
#include <algorithm>
#include <functional>
#include <future>
#include <glm/glm.hpp>
#include <limits>

namespace OpenApoc
{

// An ordered list of the types drawn in each layer
// Within the same layer these are ordered by a calculated z based on the 'center' position
static std::vector<std::set<TileObject::Type>> layerMap = {
    // Draw all scenery first, then put stuff on top of that
    {TileObject::Type::Scenery, TileObject::Type::Doodad, TileObject::Type::Vehicle},
    {TileObject::Type::Projectile, TileObject::Type::Shadow},
};

City::~City()
{
	// Note due to backrefs to Tile*s etc. we need to destroy all tile objects
	// before the TileMap
	for (auto &p : this->projectiles)
	{
		if (p->tileObject)
			p->tileObject->removeFromMap();
		p->tileObject = nullptr;
	}
	this->projectiles.clear();
	for (auto &s : this->scenery)
	{
		if (s->tileObject)
			s->tileObject->removeFromMap();
		s->tileObject = nullptr;
		s->overlayDoodad = nullptr;
		s->city.clear();
		s->building.clear();
		s->clearSupportedParts();
	}
	for (auto &b : this->buildings)
	{
		b->currentVehicles.clear();
		b->currentAgents.clear();
		b->city.clear();
		b->base.clear();
	}
}

StateRef<Building> City::pickAlienTarget(GameState &state) const
{
	const size_t start = randBoundsExclusive(state.rng, size_t{0}, buildings.size());
	for (size_t i = 0; i < buildings.size(); i++)
	{
		const auto &building = buildings[(start + i) % buildings.size()];
		if (building->isAlienTarget(state))
		{
			return building;
		}
	}
	return nullptr;
}

void City::initCity(GameState &state)
{
	if (this->map)
	{
		LogError("Called on city with existing map");
		return;
	}
	this->map.reset(new TileMap(this->size, VELOCITY_SCALE_CITY,
	                            {VOXEL_X_CITY, VOXEL_Y_CITY, VOXEL_Z_CITY}, layerMap));
	activeScenery.clear();
	for (auto &s : this->scenery)
	{
		s->city = {&state, id};
		s->inActiveList = false;
		if (!s->destroyed)
		{
			this->map->addObjectToMap(s);
		}
		// A save can be taken mid-collapse.
		if (s->ticksUntilCollapse > 0 || s->falling)
		{
			s->activate();
		}
		if (!s->building)
		{
			continue;
		}
		if (s->type->isLandingPad)
		{
			s->building->landingPadLocations.insert(s->initialPosition);
		}
		if ((s->type->connection[0] || s->type->connection[1] || s->type->connection[2] ||
		     s->type->connection[3]) &&
		    s->type->road_type == SceneryTileType::RoadType::Terminal)
		{
			if (s->building->carEntranceLocation.x != -1)
			{
				LogWarning("Building has multiple car entrances? {0}", s->building->name);
			}
			s->building->carEntranceLocation = s->initialPosition;
			// crew quarters is the closest to camera spot with vehicle access
			if (s->initialPosition.z > s->building->crewQuarters.z ||
			    (s->initialPosition.z == s->building->crewQuarters.z &&
			     s->initialPosition.y > s->building->crewQuarters.y) ||
			    (s->initialPosition.z == s->building->crewQuarters.z &&
			     s->initialPosition.y == s->building->crewQuarters.y &&
			     s->initialPosition.x > s->building->crewQuarters.x))
			{
				s->building->crewQuarters = s->initialPosition;
			}
		}
	}

	for (auto &b : this->buildings)
	{
		b->originalValue = 0;
	}
	for (auto &tile : initial_tiles)
	{
		if (tile.second->tile_type != SceneryTileType::TileType::General || tile.second->value == 0)
		{
			continue;
		}
		for (auto &b : this->buildings)
		{
			if (b->bounds.within(Vec2<int>{tile.first.x, tile.first.y}))
			{
				b->originalValue += tile.second->value;
				break;
			}
		}
	}

	int subtotalIncome = 0;
	for (auto &b : this->buildings)
	{
		if (b->landingPadLocations.empty())
		{
			LogError("Building {0} has no landing pads", b.id);
		}
		LogInfo("Building {0} has {1} landing pads:", b.id,
		        (unsigned)b->landingPadLocations.size());
		for (auto &loc : b->landingPadLocations)
		{
			LogInfo("Pad: {0}", loc);
		}
		LogInfo("Car: {0}", b->carEntranceLocation);
		if (b->crewQuarters == Vec3<int>{-1, -1, -1})
		{
			// Both carEntranceLocation and crewQuarters are derived from a Terminal road tile
			// touching the building. The alien dimension has no road network at all, so every
			// alien building legitimately lacks one; only flag it for the human city, where a
			// missing car exit really would mean bad road/building data.
			if (this->id == "CITYMAP_HUMAN")
			{
				LogWarning("Building {0} has no car exit?", b.id);
			}
			else
			{
				LogInfo("Building {0} has no car exit (no road network in {1})", b.id, this->id);
			}
			b->crewQuarters = {(b->bounds.p0.x + b->bounds.p1.x) / 2,
			                   (b->bounds.p0.y + b->bounds.p1.y) / 2, 2};
		}
		LogInfo("Crew Quarters: {0}", b->crewQuarters);
		if (b->function.id == "BUILDINGFUNCTION_SPACE_PORT")
		{
			spaceports.emplace_back(&state, b.id);
		}
		b->owner->buildings.emplace_back(&state, b.id);

		populationWorking += b->currentWorkforce;
		populationUnemployed += b->maximumWorkforce - b->currentWorkforce;
		subtotalIncome += b->currentWage;
	}
	averageWage = (populationWorking) ? subtotalIncome / populationWorking : 0;
	populationUnemployed += 500; // original adjustment

	for (auto &p : this->projectiles)
	{
		this->map->addObjectToMap(p);
	}
	for (auto &d : this->doodads)
	{
		this->map->addObjectToMap(d);
	}
	for (auto &p : this->portals)
	{
		this->map->addObjectToMap(p);
	}
}

int City::getRoadSegmentID(const Vec3<int> &position) const
{
	return tileToRoadSegmentMap.at(position.z * map->size.x * map->size.y +
	                               position.y * map->size.x + position.x);
}

const RoadSegment &City::getRoadSegment(const Vec3<int> &position) const
{
	return roadSegments.at(tileToRoadSegmentMap.at(position.z * map->size.x * map->size.y +
	                                               position.y * map->size.x + position.x));
}

void City::notifyRoadChange(const Vec3<int> &position, bool intact)
{
	auto segId = getRoadSegmentID(position);
	if (segId != -1)
	{
		roadSegments.at(segId).notifyRoadChange(position, intact);
	}
	clearRouteCache();
}

void City::handleProjectileHit(GameState &state, sp<Projectile> projectile, bool displayDoodad,
                               bool playSound, bool expired)
{
	if (displayDoodad && projectile->doodadType)
	{
		placeDoodad(projectile->doodadType, projectile->position);
	}

	if (playSound && projectile->impactSfx && (!expired || projectile->splitIntoTypesCity.empty()))
	{
		fw().soundBackend->playSample(projectile->impactSfx, projectile->position);
	}
	if (expired)
	{
		std::set<sp<Sample>> fireSounds;
		for (auto &p : projectile->splitIntoTypesCity)
		{
			auto direction = (float)randBoundsInclusive(state.rng, 0, 628) / 100.0f;
			auto velocity = glm::normalize(
			    VehicleType::directionToVector(VehicleType::getDirectionLarge(direction)));
			velocity *= p->speed * PROJECTILE_VELOCITY_MULTIPLIER;
			auto newProj = mksp<Projectile>(
			    p->guided ? Projectile::Type::Missile : Projectile::Type::Beam,
			    projectile->firerVehicle, projectile->trackedVehicle, projectile->targetPosition,
			    projectile->position, velocity, p->turn_rate, p->ttl, p->damage, 0, 0, p->tail_size,
			    p->projectile_sprites, p->impact_sfx, p->explosion_graphic,
			    state.city_common_image_list->projectileVoxelMap, p->stunTicks, p->splitIntoTypes,
			    projectile->manualFire);
			map->addObjectToMap(newProj);
			projectiles.push_back(newProj);
			if (p->fire_sfx)
			{
				fireSounds.insert(p->fire_sfx);
			}
		}
		for (auto &s : fireSounds)
		{
			fw().soundBackend->playSample(s, projectile->position);
		}
	}
	projectiles.remove(projectile);
}

void City::update(GameState &state, unsigned int ticks)
{
	/* FIXME: Temporary 'get something working' HACK
	 * Every now and then give a landed vehicle a new 'goto random building' mission, so there's
	 * some activity in the city*/
	std::uniform_int_distribution<int> bld_distribution(0, (int)this->buildings.size() - 1);

	// Need to use a 'safe' iterator method (IE keep the next it before calling ->update)
	// as update() calls can erase it's object from the lists

	for (auto it = this->projectiles.begin(); it != this->projectiles.end();)
	{
		auto p = *it++;
		// Projectile can die here
		p->update(state, ticks);
	}
	// Since projectiles can kill projectiles just kill everyone in the end
	std::vector<std::tuple<sp<Projectile>, bool, bool>> deadProjectiles;
	const auto kill =
	    [&deadProjectiles](const sp<Projectile> &p, bool displayDoodad, bool playSound)
	{
		const auto dead = std::make_tuple(p, displayDoodad, playSound);
		if (std::find(deadProjectiles.begin(), deadProjectiles.end(), dead) ==
		    deadProjectiles.end())
		{
			deadProjectiles.push_back(dead);
		}
	};
	for (auto &p : projectiles)
	{
		auto c = p->checkProjectileCollision(*map);
		if (outside && p->tileObject)
		{
			Vec3<float> at;
			const auto struck =
			    outside(p->previousPosition, c ? c.position : p->position, p->damage, at);
			if (struck != Struck::Nothing)
			{
				p->position = at;
				if (struck != Struck::Ground && p->damage > 0)
				{
					ruinHits.push_back({at, p->damage});
				}
				if (struck == Struck::Collapse)
				{
					for (const auto &way :
					     {Vec3<float>{0, 0, 0}, {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}})
					{
						placeDoodad({&state, "DOODAD_5_SMOKE_EXPLOSION"}, at + way * 0.8f);
					}
					fw().soundBackend->playSample(state.city_common_sample_list->sceneryExplosion,
					                              at);
				}
				kill(p, true, true);
				continue;
			}
		}
		if (c)
		{
			bool displayDoodad = true;
			bool playSound = true;
			switch (c.obj->getType())
			{
				case TileObject::Type::Vehicle:
				{
					auto vehicle = std::static_pointer_cast<TileObjectVehicle>(c.obj)->getVehicle();
					displayDoodad = !vehicle->handleCollision(state, c, playSound);
					break;
				}
				case TileObject::Type::Scenery:
				{
					auto sceneryTile = std::static_pointer_cast<TileObjectScenery>(c.obj);
					displayDoodad = !sceneryTile->getOwner()->handleCollision(state, c);
					playSound = displayDoodad;
					break;
				}
				case TileObject::Type::Projectile:
				{
					kill(std::static_pointer_cast<TileObjectProjectile>(c.obj)->getProjectile(),
					     true, true);
					break;
				}
				default:
					LogError("Collision with non-collidable object");
			}
			kill(c.projectile->shared_from_this(), displayDoodad, playSound);
		}
	}
	// Kill projectiles that collided
	for (auto &p : deadProjectiles)
	{
		std::get<0>(p)->die(state, std::get<1>(p), std::get<2>(p));
	}

	// Only collapsing or falling scenery changes on its own. Walking all of a city's scenery
	// every tick to find them was a seventh of the simulation's time.
	auto active = std::move(activeScenery);
	activeScenery.clear();
	for (auto &s : active)
	{
		s->inActiveList = false;
	}
	for (auto &s : active)
	{
		s->update(state, ticks);
		if (s->tileObject && (s->ticksUntilCollapse > 0 || s->falling))
		{
			s->activate();
		}
	}
	for (auto it = this->doodads.begin(); it != this->doodads.end();)
	{
		auto d = *it++;
		d->update(state, ticks);
	}

	for (auto it = this->portals.begin(); it != this->portals.end();)
	{
		auto p = *it++;
		p->update(state, ticks);
	}
}

void City::hourlyLoop(GameState &state)
{
	repairVehicles(state);
	updateInfiltration(state);
}

void City::dailyLoop(GameState &state)
{
	// Alien city is never repaired
	if (state.cities["CITYMAP_ALIEN"] != shared_from_this())
	{
		repairScenery(state);
		// check if employment situation changes in the building
		for (auto &b : buildings)
		{
			b->updateWorkforce();
		}
	}
}

void City::weeklyLoop(GameState &state) { generatePortals(state); }

bool City::canPlacePortal(Vec3<float> position)
{
	if (!(map->tileIsValid(position) && map->getTile(position)->ownedObjects.empty()))
	{
		return false;
	}

	for (int i = 1; i < 5; i++)
	{
		for (int x = -1; x <= 1; x++)
		{
			for (int y = -1; y <= 1; y++)
			{
				for (int z = -2; z <= 2; z++)
				{
					const auto newTile = position + Vec3<float>(x * i, y * i, z);

					if (!(map->tileIsValid(newTile) && map->getTile(newTile)->ownedObjects.empty()))
					{
						return false;
					}
				}
			}
		}
	}
	return true;
}

int City::getNearestPortalIndex(Vec3<float> position) const
{
	if (portals.empty())
	{
		return -1;
	}
	int best = 0;
	float bestDist = std::numeric_limits<float>::max();
	for (size_t i = 0; i < portals.size(); i++)
	{
		const float d = glm::length(portals[i]->getPosition() - position);
		if (d < bestDist)
		{
			bestDist = d;
			best = static_cast<int>(i);
		}
	}
	return best;
}

void City::generatePortals(GameState &state)
{
	const static auto zWeight = {1, 1, 3, 4, 6};
	const static double portalDev = 25.0;

	if (portals.empty())
	{
		if (!initial_portals.empty())
		{
			for (auto &p : initial_portals)
			{
				auto doodad = mksp<Doodad>((Vec3<float>)p + Vec3<float>{0.5f, 0.5f, 0.5f},
				                           StateRef<DoodadType>{&state, "DOODAD_6_DIMENSION_GATE"});
				doodad->voxelMap = state.city_common_image_list->portalVoxelMap;
				map->addObjectToMap(doodad);
				this->portals.push_back(doodad);
			}
			auto pos = pickRandom(state.rng, initial_portals);
			cityViewScreenCenter = pos;
		}
		else
		{
			static const int iterLimit = 1000;
			for (auto &p : portals)
			{
				p->remove(state);
			}
			this->portals.clear();

			std::vector<Vec3<float>> linkedPositions;
			if (this->id != "CITYMAP_HUMAN")
			{
				auto humanIt = state.cities.find("CITYMAP_HUMAN");
				if (humanIt != state.cities.end())
				{
					for (auto &humanPortal : humanIt->second->portals)
					{
						linkedPositions.push_back(humanPortal->position -
						                          Vec3<float>{0.5f, 0.5f, 0.5f});
					}
					if (linkedPositions.empty())
					{
						for (auto &p : humanIt->second->initial_portals)
						{
							linkedPositions.push_back((Vec3<float>)p);
						}
					}
				}
			}

			if (!linkedPositions.empty())
			{
				for (auto &pos : linkedPositions)
				{
					Vec3<float> place = pos;
					if (!canPlacePortal(place))
					{
						bool found = false;
						for (int i = 0; i < iterLimit; i++)
						{
							Vec3<float> tryPos =
							    pos + Vec3<float>{static_cast<float>(i % 7 - 3),
							                      static_cast<float>(i / 7 % 7 - 3), 0};
							if (canPlacePortal(tryPos))
							{
								place = tryPos;
								found = true;
								break;
							}
						}
						if (!found)
						{
							continue;
						}
					}
					auto doodad =
					    mksp<Doodad>(place + Vec3<float>{0.5f, 0.5f, 0.5f},
					                 StateRef<DoodadType>{&state, "DOODAD_6_DIMENSION_GATE"});
					doodad->voxelMap = state.city_common_image_list->portalVoxelMap;
					map->addObjectToMap(doodad);
					this->portals.push_back(doodad);
					initial_portals.push_back(Vec3<int>{place});
				}
			}

			if (portals.empty())
			{
				std::normal_distribution<double> xyPos(70.0, portalDev);
				std::discrete_distribution<int> zPos(zWeight.begin(), zWeight.end());

				for (int p = 0; p < 3; p++)
				{
					for (int i = 0; i < iterLimit; i++)
					{
						Vec3<float> pos(std::clamp(static_cast<int>(xyPos(state.rng)), 20, 120),
						                std::clamp(static_cast<int>(xyPos(state.rng)), 20, 120),
						                zPos(state.rng) + 4);
						if (canPlacePortal(pos))
						{
							auto doodad = mksp<Doodad>(
							    pos + Vec3<float>{0.5f, 0.5f, 0.5f},
							    StateRef<DoodadType>{&state, "DOODAD_6_DIMENSION_GATE"});
							doodad->voxelMap = state.city_common_image_list->portalVoxelMap;
							map->addObjectToMap(doodad);
							this->portals.push_back(doodad);
							break;
						}
					}
				}
			}
		}
	}
	else
	{
		if (this->id == "CITYMAP_HUMAN")
		{
			curPortalPosList.clear();

			static const int iterLimit = 1000;
			for (auto &p : portals)
			{
				curPortalPosList.push_back(p->position);
				p->remove(state);
			}
			this->portals.clear();

			int week = state.gameTime.getWeek();
			int offset = (2 * week) + 15;
			std::uniform_int_distribution<int> newxyOffset(-offset, offset);
			std::discrete_distribution<int> newzPos(zWeight.begin(), zWeight.end());

			for (int p = 0; p < 3; p++)
			{
				bool portalPlaced = false;
				for (int i = 0; i < iterLimit; i++)
				{
					Vec3<float> newPos(std::clamp(newxyOffset(state.rng) +
					                                  static_cast<int>(curPortalPosList.back().x),
					                              20, 120),
					                   std::clamp(newxyOffset(state.rng) +
					                                  static_cast<int>(curPortalPosList.back().y),
					                              20, 120),
					                   newzPos(state.rng) + 4);

					if (canPlacePortal(newPos))
					{
						auto doodad =
						    mksp<Doodad>(newPos + Vec3<float>{0.5f, 0.5f, 0.5f},
						                 StateRef<DoodadType>{&state, "DOODAD_6_DIMENSION_GATE"});
						doodad->voxelMap = state.city_common_image_list->portalVoxelMap;
						map->addObjectToMap(doodad);
						this->portals.push_back(doodad);
						curPortalPosList.pop_back();
						portalPlaced = true;
						break;
					}
				}
				if (!portalPlaced)
				{
					auto currentPos = curPortalPosList.back();
					auto doodad =
					    mksp<Doodad>(currentPos + Vec3<float>{0.5f, 0.5f, 0.5f},
					                 StateRef<DoodadType>{&state, "DOODAD_6_DIMENSION_GATE"});
					doodad->voxelMap = state.city_common_image_list->portalVoxelMap;
					map->addObjectToMap(doodad);
					this->portals.push_back(doodad);
					curPortalPosList.pop_back();
					// break;
				}
			}
		}
	}
}

const std::vector<UString> &City::ambientTrafficTypes()
{
	static const std::vector<UString> types = {
	    "VEHICLETYPE_CIVILIAN_CAR",     "VEHICLETYPE_CONSTRUCTION_VEHICLE",
	    "VEHICLETYPE_AUTOTAXI",         "VEHICLETYPE_AIRTAXI",
	    "VEHICLETYPE_AIRTRANS",         "VEHICLETYPE_AUTOTRANS",
	    "VEHICLETYPE_RESCUE_TRANSPORT", "VEHICLETYPE_BLAZER_TURBO_BIKE"};
	return types;
}

bool City::hasVehicleAccess(const Building &building, const VehicleType &type) const
{
	if (!map)
	{
		return false;
	}
	if (type.type == VehicleType::Type::Road)
	{
		if (!map->tileIsValid(building.carEntranceLocation))
		{
			return false;
		}
		const auto &scenery = map->getTile(building.carEntranceLocation)->presentScenery;
		return scenery && !scenery->destroyed &&
		       scenery->type->road_type == SceneryTileType::RoadType::Terminal;
	}
	for (const auto &pad : building.landingPadLocations)
	{
		if (!map->tileIsValid(pad) || !map->tileIsValid(pad + Vec3<int>{0, 0, 1}) ||
		    !map->tileIsValid(pad - Vec3<int>{0, 0, 1}))
		{
			continue;
		}
		const auto &scenery = map->getTile(pad)->presentScenery;
		if (scenery && !scenery->destroyed && scenery->type->isLandingPad)
		{
			return true;
		}
	}
	return false;
}

// The original people update requests taxis, but we don't have its trip schedule.
// Use the hourly traffic table as a ceiling on concurrent civilian journeys. Reuse
// residents at their last stop rather than adding a permanent agent for every trip.
static void requestCivilianTrip(GameState &state, City &city, int limit)
{
	auto civilians = state.getCivilian();
	if (!civilians || civilians->guard_types_human.empty())
		return;
	StateRef<Organisation> company{&state, "ORG_TRANSTELLAR"};
	if (!company || !company->providesTransportationServices ||
	    company->isRelatedTo(civilians) == Organisation::Relation::Hostile ||
	    civilians->isRelatedTo(company) == Organisation::Relation::Hostile)
		return;
	auto canStop = [&](const StateRef<Building> &b)
	{
		return b && b->owner && b->owner != state.getPlayer() && b->owner != state.getAliens() &&
		       b->currentWorkforce > 0 && city.map->tileIsValid(b->crewQuarters) &&
		       city.map->getTile(b->crewQuarters)->presentScenery;
	};
	std::vector<sp<Agent>> idle;
	int active = 0;
	for (auto &[id, agent] : state.agents)
	{
		if (agent->city.id != city.id || agent->isDead())
			continue;
		if (agent->owner != civilians)
		{
			// Give outstanding player requests first access to the fleet.
			if (agent->owner == state.getPlayer() && agent->currentBuilding &&
			    !agent->missions.empty() &&
			    agent->missions.front().type == AgentMission::MissionType::AwaitPickup)
				return;
			continue;
		}
		if (!agent->homeBuilding)
			continue;
		if (agent->missions.empty() && canStop(agent->currentBuilding))
			idle.push_back(agent);
		else
			active++;
	}
	if (active >= limit)
		return;
	std::vector<StateRef<Building>> stops;
	for (auto &b : city.buildings)
	{
		if (canStop(b))
			stops.push_back(b);
	}
	if (stops.size() < 2)
		return;
	sp<Agent> rider = idle.empty() ? nullptr : pickRandom(state.rng, idle);
	auto source = rider ? rider->currentBuilding : pickRandom(state.rng, stops);
	auto target = pickRandom(state.rng, stops);
	if (target == source)
		return;
	if (!rider)
	{
		rider =
		    state.agent_generator
		        .createAgent(state, civilians, pickRandom(state.rng, civilians->guard_types_human))
		        .getSp();
		rider->city = source->city;
		rider->homeBuilding = source;
		rider->enterBuilding(state, source);
	}
	rider->setMission(state, AgentMission::awaitPickup(state, *rider, target));
	if (!source->taxiFor(state, *rider))
		rider->missions.clear();
}

int City::dispatchAmbientTraffic(GameState &state)
{
	// UFO2P FUN_00034860, run by FUN_0006d384 in the human city when its countdown runs out.
	// UFO2P4.EXE file 0x971D0 indexes the table directly with the 0–23 clock hour.
	static const int perHour[24] = {4,  2, 2, 2, 2, 2,  4,  8, 12, 8, 6, 4,
	                                10, 8, 6, 4, 4, 12, 12, 8, 4,  4, 4, 4};
	const int b = perHour[state.gameTime.getHours()];
	const int wanted = b / 2 + randBoundsInclusive(state.rng, 0, b);

	// FUN_00034b14: of the EXE's 80 vehicle slots, keep 45 free less one per X-COM vehicle (25 once
	// X-COM has 20), so at most 35 others are about -- 55 less X-COM's, from 20 X-COM vehicles.
	// Counted here over this city's map; the EXE's 80 slots cover both cities.
	const auto player = state.getPlayer();
	const auto aliens = state.getAliens();
	int playerVehicles = 0, othersAbout = 0;
	bool aliensAbout = false;
	for (const auto &entry : state.vehicles)
	{
		const auto &veh = entry.second;
		if (!veh || veh->isDead())
		{
			continue;
		}
		if (veh->owner == player)
		{
			playerVehicles++;
		}
		else if (veh->city.id == id && (veh->tileObject || veh->ambientTraffic ||
		                                (veh->owner && veh->owner->policeStock.count(veh->type))))
		{
			// ISO UFO2P.EXE 0x971CA counts allocated slots even inside buildings. Include queued
			// traffic and dispatched police, but not OpenApoc's parked commercial inventory.
			othersAbout++;
			aliensAbout = aliensAbout || (veh->tileObject && veh->owner == aliens);
		}
	}
	const int room = (playerVehicles < 20 ? 35 : 55 - playerVehicles) - othersAbout;
	const int batch = std::max(0, std::min(wanted, room));

	// The draw: a roll of 0..16 (FUN_0005d1d8(16) at 0x348ff) mapped to a vehicle type.
	static const int rollToType[17] = {0, 0, 0, 0, 0, 0, 1, 2, 2, 2, 3, 4, 5, 6, 7, 7, 7};
	const auto &types = ambientTrafficTypes();
	const GroundVehicleTileHelper roadHelper{*map, VehicleType::Type::Road};
	int sent = 0, noSource = 0, nowhereToGo = 0;
	for (int i = 0; i < batch; i++)
	{
		const auto &typeId = types[rollToType[randBoundsInclusive(state.rng, 0, 16)]];
		const StateRef<VehicleType> trafficType{&state, typeId};
		if (!trafficType)
		{
			noSource++;
			continue;
		}
		const bool road = trafficType->type == VehicleType::Type::Road;
		auto canUse = [&](const StateRef<Building> &bld)
		{ return hasVehicleAccess(*bld, *trafficType); };
		// FUN_00034860 allocates a fresh vehicle, not one bought by the building's owner.
		// Depending on that owner's parked inventory left a fresh or depleted city with no traffic.
		// While aliens are about, only an owner allied to them sends any (FUN_00091de4).
		std::vector<StateRef<Building>> sources;
		for (const auto &b : buildings)
		{
			if (!b || !b->owner || b->owner == player || b->owner == aliens ||
			    (aliensAbout && b->owner->getRelationTo(aliens) <= 74) || !canUse(b))
			{
				continue;
			}
			sources.push_back(b);
		}
		if (sources.empty())
		{
			noSource++;
			continue;
		}
		const auto source =
		    sources[randBoundsExclusive(state.rng, 0, static_cast<int>(sources.size()))];
		// To another building, somewhere it can get to: a road car sent where no road goes is
		// taken off the map when its route comes up empty.
		StateRef<Building> dest;
		for (int tries = 0; tries < 8 && !dest; tries++)
		{
			const auto &candidate =
			    buildings[randBoundsExclusive(state.rng, 0, static_cast<int>(buildings.size()))];
			if (!candidate || candidate == source || !candidate->owner ||
			    candidate->owner == player || candidate->owner == aliens || !canUse(candidate))
			{
				continue;
			}
			if (road)
			{
				const auto &route = findShortestPath(source->carEntranceLocation,
				                                     candidate->carEntranceLocation, roadHelper);
				if (route.empty() || route.back() != candidate->carEntranceLocation)
				{
					continue;
				}
			}
			dest = candidate;
		}
		if (!dest)
		{
			nowhereToGo++;
			continue;
		}
		auto veh = placeVehicle(state, trafficType, source->owner, source);
		if (!veh)
		{
			noSource++;
			continue;
		}
		veh->ambientTraffic = true;
		veh->homeBuilding = source;
		// ISO UFO2P.EXE 0xC1EDF / 0xC2061: ordinary road and air trips end at arrival.
		veh->setMission(state, VehicleMission::gotoBuilding(state, *veh, dest, false));
		LogInfo("Traffic: {0} {1} from {2} to {3}", veh->owner.id, veh->type.id, source.id,
		        dest.id);
		sent++;
	}
	if (!aliensAbout && id == "CITYMAP_HUMAN")
		requestCivilianTrip(state, *this, b);
	LogInfo("Traffic batch at {0}:00: {1} wanted, room for {2}, sent {3} ({4} with no source, "
	        "{5} with nowhere to go)",
	        state.gameTime.getHours(), wanted, room, sent, noSource, nowhereToGo);
	return sent;
}

void City::updateInfiltration(GameState &state)
{
	// UFO2P's hour tick grows aliens in every building (0x4ABDD) before moving them (0x4ABE2).
	for (auto &b : buildings)
	{
		b->alienGrowth(state);
	}
	for (auto &b : buildings)
	{
		b->alienMovement(state);
		b->detected = b->detected && b->hasAliens();
	}
}

void City::repairScenery(GameState &state, bool debugRepair)
{
	// Work Around to Save Cost Modifier and max Tile Repair to .conf File w/o user Input to enable
	// Manual Editing
	// TODO: Remove this once These Settings are available in the more Options Menu
	config().set("OpenApoc.Mod.SceneryRepairCostFactor",
	             config().getFloat("OpenApoc.Mod.SceneryRepairCostFactor"));
	config().set("OpenApoc.Mod.MaxTileRepair", config().getInt("OpenApoc.Mod.MaxTileRepair"));

	// Step 01: Repair damaged scenery one by one
	std::list<sp<Scenery>> sceneryToUndamage;
	for (auto &s : scenery)
	{
		if (s->damaged && s->isAlive())
		{
			sceneryToUndamage.push_back(s);
		}
	}
	for (auto &s : sceneryToUndamage)
	{
		auto initialType = initial_tiles[s->initialPosition];
		auto owner = s->building && !initialType->commonProperty ? s->building->owner
		                                                         : state.getGovernment();
		if (owner->balance > initialType->value)
		{
			owner->balance -= initialType->value;
			s->damaged = false;
			s->type = initialType;
			if (s->type->tile_type == SceneryTileType::TileType::Road)
			{
				notifyRoadChange(s->initialPosition, true);
			}
		}
	}

	std::set<sp<OpenApoc::Vehicle>> constructionVehicles = findConstructionVehicles(state);
	bool ownBuildingsOnly = true;

	while (!constructionVehicles.empty() || debugRepair)
	{
		// Step 02: Repair destroyed scenery
		LogInfo("Repair Cycle starting");
		std::set<sp<Scenery>> sceneryToRepair;
		for (auto &s : scenery)
		{
			if (!s->isAlive())
			{
				sceneryToRepair.insert(s);
			}
		}

		std::queue<sp<Scenery>> repairQueue;
		// Find all scenery which should be repaired this night and add them to the repair Queue
		// Allows repair for all Scenery which does not need support or has valid support below
		while (!sceneryToRepair.empty())
		{
			std::set<sp<Scenery>> repairedTogether;
			std::set<Vec3<int>> addedPositions;
			auto nextScenery = *sceneryToRepair.begin();
			repairedTogether.insert(nextScenery);
			sceneryToRepair.erase(nextScenery);

			std::string pos = std::to_string(nextScenery->initialPosition.x) + ", " +
			                  std::to_string(nextScenery->initialPosition.y) + ", " +
			                  std::to_string(nextScenery->initialPosition.z);
			LogInfo("Currently Processing Tile: " + pos);

			if (nextScenery->supportedBy.empty())
			{
				LogInfo("Tile at " + pos +
				        " is has no support requirement, adding to repair queue");
				repairQueue.push(nextScenery);
			}
			else
			{
				for (auto &p : nextScenery->supportedBy)
				{
					auto &support = map->getTile(p)->presentScenery;

					if (!support || !support->isAlive())
					{
						LogInfo("Tile at " + pos + " has no support due to destroyed tile below");
					}
					else
					{
						LogInfo("Tile at " + pos + " has support below, adding to repair queue");
						repairQueue.push(nextScenery);
					}
				}
			}
		}

		int tilesRepaired = 0;
		// Actually start repairing as long as enought funds and construction vehicles are available
		// this night
		while (!repairQueue.empty())
		{
			auto &s = repairQueue.front();
			auto initialType = initial_tiles[s->initialPosition];
			auto buildingOwner = s->building && !initialType->commonProperty
			                         ? s.get()->building->owner
			                         : state.getGovernment();

			// search for available construction vehicles
			sp<OpenApoc::Vehicle> currentVehicle = NULL;
			if (ownBuildingsOnly)
			{
				for (auto &v : constructionVehicles)
				{
					if (v->owner == buildingOwner)
					{
						currentVehicle = v;
						break;
					}
				}
			}
			else
			{
				for (auto &v : constructionVehicles)
				{
					// if relation is friendly or allied, help them bros out
					if (buildingOwner->getRelationTo(v->owner) > +24.0f)
					{
						currentVehicle = v;
						break;
					}
				}
			}
			// check if sufficient funds are available, the tile is still dead and a construction
			// vehicle is available
			if (buildingOwner->balance < initialType->value || s->isAlive() ||
			    (currentVehicle == NULL && !debugRepair))
			{
				repairQueue.pop();
				continue;
			}
			else
			{
				// pay
				buildingOwner->balance -=
				    initialType->value * config().getFloat("OpenApoc.Mod.SceneryRepairCostFactor");
				// repair
				s->repair(state);
				// delete out of list to prevent repairing again
				repairQueue.pop();
				tilesRepaired++;
				if (currentVehicle &&
				    currentVehicle->tilesRepaired++ > config().getInt("OpenApoc.Mod.MaxTileRepair"))
				{
					constructionVehicles.erase(currentVehicle);
				}
			}
		}
		// No Tiles repaired in last iteration due to no funds or vehicle match, look to help
		// allies, otherwise break
		if (tilesRepaired <= 0 || debugRepair)
		{
			if (ownBuildingsOnly && !debugRepair)
			{
				ownBuildingsOnly = false;
				continue;
			}
			else
			{
				break;
			}
		}
	}

	// Reset Vehicles to be ready for the next repair cycle
	constructionVehicles = findConstructionVehicles(state);
	for (auto &v : constructionVehicles)
	{
		v->tilesRepaired = 0;
	}

	LogInfo("Repair Cycle Complete");
}

std::set<sp<OpenApoc::Vehicle>> City::findConstructionVehicles(GameState &state)
{
	std::set<sp<OpenApoc::Vehicle>> constructionVehicles;
	// find available construction vehicles
	for (auto &v : state.vehicles)
	{
		if (v.second->name.find("Construction") != std::string::npos && !v.second->crashed)
		{
			constructionVehicles.insert(v.second);
		}
	}

	return constructionVehicles;
}

void City::repairVehicles(GameState &state [[maybe_unused]])
{
	for (auto &b : buildings)
	{
		// Players get repaired according to facilities
		if (b->base)
		{
			int repairPoints = b->base->getCapacityTotal(FacilityType::Capacity::Repair);
			std::list<StateRef<Vehicle>> vehiclesToRepair;
			for (auto &v : b->currentVehicles)
			{
				if (v->homeBuilding == v->currentBuilding && v->getHealth() < v->getMaxHealth())
				{
					vehiclesToRepair.push_back(v);
				}
			}
			if (!vehiclesToRepair.empty())
			{
				int repairPerVehicle = std::max(1, repairPoints / (int)vehiclesToRepair.size());
				// Twice since we can have a situation like 1 repair bay and 7 vehicles,
				// in this case we repair them for 1 and we have 5 points remaining
				// which we assign again
				for (int i = 0; i < 2; i++)
				{
					for (auto &v : vehiclesToRepair)
					{
						if (repairPoints == 0)
						{
							break;
						}
						int repair = std::min(std::min(repairPoints, repairPerVehicle),
						                      v->getMaxHealth() - v->getHealth());
						auto veh = v;
						veh->health += repair;
						repairPoints -= repair;
					}
				}
			}
		}
		// Corps get repaired by 12 flat
		else
		{
			for (auto &v : b->currentVehicles)
			{
				if (v->homeBuilding == v->currentBuilding)
				{
					int repair = std::min(12, v->getMaxHealth() - v->getHealth());
					auto veh = v;
					veh->health += repair;
				}
			}
		}
	}
}

void City::initialSceneryLinkUp()
{
	LogInfo("Begun scenery link up!");
	auto &mapref = *map;

	for (auto &s : this->scenery)
	{
		if (!s->destroyed)
		{
			s->queueCollapse();
		}
	}

	for (int z = 0; z < mapref.size.z; z++)
	{
		for (auto &s : this->scenery)
		{
			if ((int)s->currentPosition.z == z && !s->destroyed && s->findSupport())
			{
				s->cancelCollapse();
			}
		}
	}
	LogInfo("Begun scenery link up cycle!");
	bool foundSupport;
	// First support without clinging to establish proper links
	do
	{
		foundSupport = false;
		for (auto &s : this->scenery)
		{
			if (!s->willCollapse())
			{
				continue;
			}
			if (s->findSupport(false))
			{
				s->cancelCollapse();
				foundSupport = true;
			}
		}
	} while (foundSupport);
	// Then cling remaining items
	do
	{
		foundSupport = false;
		for (auto &s : this->scenery)
		{
			if (!s->willCollapse())
			{
				continue;
			}
			if (s->findSupport(true))
			{
				s->cancelCollapse();
				foundSupport = true;
			}
		}
	} while (foundSupport);

	// Report unlinked parts
	for (auto &mp : this->scenery)
	{
		if (mp->willCollapse())
		{
			auto pos = mp->tileObject->getOwningTile()->position;
			LogDebug("SC {0} at {1} is UNLINKED before final attach pass", mp->type.id, pos);
		}
	}

	LogInfo("Attempting link up of unlinked parts");
	do
	{
		foundSupport = false;
		for (auto &s : this->scenery)
		{
			if (!s->willCollapse())
			{
				continue;
			}
			if (s->attachToSomething())
			{
				s->cancelCollapse();
				foundSupport = true;
			}
		}
	} while (foundSupport);

	// Report unlinked parts
	for (auto &mp : this->scenery)
	{
		if (mp->willCollapse())
		{
			auto pos = mp->tileObject->getOwningTile()->position;
			LogWarning("SC {0} at {1} is going to fall", mp->type.id, pos);
		}
	}

	mapref.updateAllCityInfo();
	LogInfo("Link up finished!");
}

sp<Doodad> City::placeDoodad(StateRef<DoodadType> type, Vec3<float> position)
{
	auto doodad = mksp<Doodad>(position, type);
	map->addObjectToMap(doodad);
	this->doodads.push_back(doodad);
	return doodad;
}

sp<Vehicle> City::createVehicle(GameState &state, StateRef<VehicleType> type,
                                StateRef<Organisation> owner)
{
	auto v = mksp<Vehicle>();
	v->type = type;
	v->name = format("{0} {1}", type->name, ++type->numCreated);
	v->city = {&state, id};
	v->owner = owner;
	v->health = type->health;
	v->strategyImages = state.city_common_image_list->strategyImages;
	v->owner = owner;
	v->setupMover();

	// Vehicle::equipDefaultEquipment uses the state reference from itself, so make sure the
	// vehicle table has the entry before calling it
	UString vID = Vehicle::generateObjectID(state);
	state.vehicles[vID] = v;
	state.vehiclesChanged();

	return v;
}
sp<Vehicle> City::createVehicle(GameState &state, StateRef<VehicleType> type,
                                StateRef<Organisation> owner, StateRef<Building> building)
{
	if (building->city.id != id)
	{
		LogError("Adding vehicle to a building in a different city?");
		return nullptr;
	}
	auto v = createVehicle(state, type, owner);

	v->enterBuilding(state, building);

	return v;
}

sp<Vehicle> City::placeVehicle(GameState &state, StateRef<VehicleType> type,
                               StateRef<Organisation> owner)
{
	auto v = createVehicle(state, type, owner);
	v->equipDefaultEquipment(state);
	return v;
}

sp<Vehicle> City::placeVehicle(GameState &state, StateRef<VehicleType> type,
                               StateRef<Organisation> owner, StateRef<Building> building)
{
	if (building->city.id != id)
	{
		LogError("Adding vehicle to a building in a different city?");
		return nullptr;
	}
	auto v = placeVehicle(state, type, owner);

	v->enterBuilding(state, building);

	return v;
}

sp<Vehicle> City::placeVehicle(GameState &state, StateRef<VehicleType> type,
                               StateRef<Organisation> owner, Vec3<float> position, float facing)
{
	auto v = placeVehicle(state, type, owner);

	v->leaveBuilding(state, position, facing);

	return v;
}

template <> sp<City> StateObject<City>::get(const GameState &state, const UString &id)
{
	auto it = state.cities.find(id);
	if (it == state.cities.end())
	{
		LogError("No citymap matching ID \"{0}\"", id);
		return nullptr;
	}
	return it->second;
}

template <> const UString &StateObject<City>::getPrefix()
{
	static UString prefix = "CITYMAP_";
	return prefix;
}
template <> const UString &StateObject<City>::getTypeName()
{
	static UString name = "City";
	return name;
}

template <> const UString &StateObject<City>::getId(const GameState &state, const sp<City> ptr)
{
	static const UString emptyString = "";
	for (auto &c : state.cities)
	{
		if (c.second == ptr)
		{
			return c.first;
		}
	}
	LogError("No city matching pointer {0:p}", static_cast<void *>(ptr.get()));
	return emptyString;
}

void City::accuracyAlgorithmCity(GameState &state, Vec3<float> firePosition, Vec3<float> &target,
                                 int accuracy, bool cloaked)
{
	float dispersion = 100 - accuracy;
	// Introduce minimal dispersion?
	dispersion = std::max(0.0f, dispersion);

	if (cloaked)
	{
		dispersion *= dispersion;
		float cloakDispersion = 2000.0f / (glm::length(firePosition - target) + 3.0f);
		dispersion += cloakDispersion * cloakDispersion;
		dispersion = sqrtf(dispersion);
	}

	auto delta = (target - firePosition) * dispersion / 1000.0f;
	if (delta.x == 0.0f && delta.y == 0.0f && delta.z == 0.0f)
	{
		return;
	}

	float length_vector =
	    1.0f / std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);

	std::vector<float> rnd(3);
	while (true)
	{
		rnd[1] = (float)randBoundsExclusive(state.rng, 0, 100000) / 100000.0f;
		rnd[2] = (float)randBoundsExclusive(state.rng, 0, 100000) / 100000.0f;
		rnd[0] = rnd[1] * rnd[1] + rnd[2] * rnd[2];
		if (rnd[0] > 0.0f && rnd[0] < 1.0f)
		{
			break;
		}
	}

	float k1 = (2 * randBoundsInclusive(state.rng, 0, 1) - 1) * rnd[1] *
	           std::sqrt(-2 * std::log(rnd[0]) / rnd[0]);
	float k2 = (2 * randBoundsInclusive(state.rng, 0, 1) - 1) * rnd[2] *
	           std::sqrt(-2 * std::log(rnd[0]) / rnd[0]);

	// Misses can go both ways on the axis
	auto diffVertical =
	    Vec3<float>{length_vector * delta.x * delta.z, length_vector * delta.y * delta.z,
	                -length_vector * (delta.x * delta.x + delta.y * delta.y)} *
	    k1;
	auto diffHorizontal = Vec3<float>{-delta.y, delta.x, 0.0f} * k2;
	auto diff = (diffVertical + diffHorizontal) * Vec3<float>{1.0f, 1.0f, 0.33f};

	target += diff;
}

void RoadSegment::notifyRoadChange(const Vec3<int> &position, bool newIntact)
{
	for (size_t i = 0; i < tilePosition.size(); i++)
	{
		if (tilePosition.at(i) == position)
		{
			tileIntact.at(i) = newIntact;
			break;
		}
	}
	intact = true;
	for (size_t i = 0; i < tileIntact.size(); i++)
	{
		if (!tileIntact[i])
		{
			intact = false;
			break;
		}
	}
}

void RoadSegment::finalizeStats()
{
	length = (int)tilePosition.size();
	intact = true;
	tileIntact.resize(length, true);
	if (empty())
	{
		return;
	}
	middle = tilePosition.at(length / 2);
}

bool RoadSegment::empty() const { return tilePosition.empty(); }

const Vec3<int> &RoadSegment::getFirst() const { return tilePosition[0]; }

const Vec3<int> &RoadSegment::getLast() const { return tilePosition[length - 1]; }

const Vec3<int> &RoadSegment::getByConnectID(int id) const
{
	return id == 0 ? getFirst() : getLast();
}

bool RoadSegment::getIntactFirst() const { return tileIntact[0]; }

bool RoadSegment::getIntactLast() const { return tileIntact[length - 1]; }

bool RoadSegment::getIntactByConnectID(int id) const
{
	return id == 0 ? getIntactFirst() : getIntactLast();
}

bool RoadSegment::getIntactByTile(const Vec3<int> &position) const
{
	for (size_t i = 0; i < tilePosition.size(); i++)
	{
		if (tilePosition[i] == position)
		{
			return tileIntact[i];
		}
	}
	LogError("Invalid position supplied to getIntactByTile");
	return false;
}

RoadSegment::RoadSegment(Vec3<int> tile) { tilePosition.emplace_back(tile); }

RoadSegment::RoadSegment(Vec3<int> tile, int connection) : RoadSegment(tile)
{
	connections.emplace_back(connection);
}

} // namespace OpenApoc
