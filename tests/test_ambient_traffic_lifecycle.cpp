// A destination can lose its last vehicle entrance after a generated trip has launched.
// Exercise real takeoff and mover updates: a queued-only fixture misses the flyer fallback that
// keeps routing to nearby points while reserving an ambient traffic slot indefinitely.
#include "framework/configfile.h"
#include "framework/framework.h"
#include "game/state/city/agentmission.h"
#include "game/state/city/base.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/facility.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/gamestate.h"
#include "game/state/gametime.h"
#include "game/state/rules/agenttype.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/rules/city/vequipmenttype.h"
#include "game/state/shared/agent.h"
#include "game/state/shared/organisation.h"
#include "game/state/tilemap/tile.h"
#include "game/state/tilemap/tilemap.h"
#include "tests/test_helpers.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <map>
#include <vector>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

namespace
{
constexpr unsigned int STEP_TICKS = 6;
UString commonPath, gamePath;

enum class Protection
{
	None,
	Player,
	Cargo,
	Passenger,
	Permanent
};

struct RemovedAccess
{
	std::map<Tile *, sp<Scenery>> roadTiles;
	std::vector<sp<Scenery>> destroyedPads;

	void remove(GameState &state, City &city, const Building &building, bool road)
	{
		if (road)
		{
			const auto position = building.carEntranceLocation;
			if (city.map->tileIsValid(position))
			{
				auto *tile = city.map->getTile(position);
				roadTiles.emplace(tile, tile->presentScenery);
				// Scenery::die preserves bottom tiles, so model loss of this low road entrance.
				tile->presentScenery.reset();
			}
		}
		else
		{
			for (const auto &pad : building.landingPadLocations)
			{
				if (city.map->tileIsValid(pad))
				{
					auto scenery = city.map->getTile(pad)->presentScenery;
					if (scenery && !scenery->destroyed)
					{
						destroyedPads.push_back(scenery);
					}
				}
			}
			// Collect scenery before destruction callbacks update map occupancy and support.
			for (const auto &pad : destroyedPads)
			{
				pad->die(state, true);
			}
		}
	}

	bool empty() const { return roadTiles.empty() && destroyedPads.empty(); }

	~RemovedAccess()
	{
		for (const auto &[tile, scenery] : roadTiles)
		{
			tile->presentScenery = scenery;
		}
	}
};

bool launchedAndMoving(GameState &state, Vehicle &vehicle)
{
	const auto initialPosition = vehicle.position;
	for (unsigned int elapsed = 0; elapsed < 2 * TICKS_PER_MINUTE; elapsed += STEP_TICKS)
	{
		vehicle.update(state, STEP_TICKS);
		const auto delta = vehicle.position - initialPosition;
		const bool takingOff =
		    std::any_of(vehicle.missions.begin(), vehicle.missions.end(), [](const auto &mission)
		                { return mission.type == VehicleMission::MissionType::TakeOff; });
		if (!vehicle.isDead() && vehicle.tileObject && !vehicle.currentBuilding && !takingOff &&
		    delta.x * delta.x + delta.y * delta.y > 9.0f)
		{
			return true;
		}
	}
	return false;
}

bool hasDestructiblePads(const City &city, const Building &building)
{
	bool found = false;
	for (const auto &pad : building.landingPadLocations)
	{
		if (!city.map->tileIsValid(pad))
		{
			continue;
		}
		const auto &scenery = city.map->getTile(pad)->presentScenery;
		if (scenery && !scenery->destroyed && scenery->type->isLandingPad)
		{
			// Scenery::die deliberately preserves all bottom scenery, including landing pads.
			if (scenery->initialPosition.z <= 1)
			{
				return false;
			}
			found = true;
		}
	}
	return found;
}

bool runDestinationLoss(bool road, Protection protection, bool removeDestination = true,
                        bool removeFutureReturn = false)
{
	auto state = mksp<GameState>();
	TEST_REQUIRE(loadStartedGameState(*state, commonPath, gamePath), "could not load city fixture");
	auto city = state->current_city;
	const StateRef<VehicleType> type{state.get(), road ? "VEHICLETYPE_CIVILIAN_CAR"
	                                              : protection == Protection::Cargo
	                                                  ? "VEHICLETYPE_AIRTRANS"
	                                                  : "VEHICLETYPE_AIRTAXI"};
	TEST_REQUIRE(city && type, "missing human city or traffic vehicle type");
	StateRef<Building> source, destination;
	for (const auto &candidate : city->buildings)
	{
		if (!candidate || !candidate->owner || candidate->owner == state->getPlayer() ||
		    candidate->owner == state->getAliens() || !city->hasVehicleAccess(*candidate, *type) ||
		    (!road && !hasDestructiblePads(*city, *candidate)))
		{
			continue;
		}
		if (!source)
		{
			source = candidate;
			continue;
		}
		const auto from = road ? source->carEntranceLocation : *source->landingPadLocations.begin();
		const auto to =
		    road ? candidate->carEntranceLocation : *candidate->landingPadLocations.begin();
		if (std::abs(from.x - to.x) + std::abs(from.y - to.y) < 30)
		{
			continue;
		}
		if (road)
		{
			const GroundVehicleTileHelper helper{*city->map, type->type};
			const auto &route = city->findShortestPath(from, to, helper);
			if (route.empty() || route.back() != to)
			{
				continue;
			}
		}
		destination = candidate;
		break;
	}
	TEST_REQUIRE(source && destination, "no distant accessible building pair for test trip");
	const auto owner = protection == Protection::Player ? state->getPlayer() : source->owner;
	auto vehicle = city->placeVehicle(*state, type, owner, source);
	TEST_REQUIRE(vehicle, "could not create test trip");
	vehicle->homeBuilding = source;
	vehicle->ambientTraffic = protection != Protection::Permanent;
	if (protection == Protection::Cargo)
	{
		TEST_REQUIRE(vehicle->getMaxCargo() > 0 && !state->vehicle_equipment.empty(),
		             "test freight vehicle has no cargo capacity or cargo type");
		vehicle->cargo.emplace_back(
		    *state, StateRef<VEquipmentType>{state.get(), state->vehicle_equipment.begin()->first},
		    1, 0, owner, destination);
	}
	StateRef<Agent> passenger;
	if (protection == Protection::Passenger)
	{
		TEST_REQUIRE(vehicle->getMaxPassengers() > 0, "test taxi has no passenger capacity");
		passenger = state->agent_generator.createAgent(*state, owner, AgentType::Role::Soldier);
		TEST_REQUIRE(passenger, "could not create test passenger");
		passenger->enterVehicle(*state, {state.get(), vehicle});
	}
	TEST_REQUIRE(vehicle->setMission(
	                 *state, VehicleMission::gotoBuilding(*state, *vehicle, destination, false)),
	             "could not start test trip");
	if (removeFutureReturn)
	{
		vehicle->addMission(*state, VehicleMission::gotoBuilding(*state, *vehicle, source, false),
		                    true);
	}
	TEST_REQUIRE(launchedAndMoving(*state, *vehicle), "trip did not complete takeoff and move");
	TEST_REQUIRE(!vehicle->missions.empty(), "trip finished before losing its destination");
	RemovedAccess access;
	if (removeDestination || removeFutureReturn)
	{
		access.remove(*state, *city, removeFutureReturn ? *source : *destination, road);
		TEST_REQUIRE(!access.empty(), "test removed no entrance scenery");
		TEST_REQUIRE(!city->hasVehicleAccess(removeFutureReturn ? *source : *destination, *type),
		             "test building still has vehicle access");
	}
	const auto doodadsBefore = city->doodads.size();
	const auto id = Vehicle::getId(*state, vehicle);
	vehicle->update(*state, STEP_TICKS);
	const bool shouldRetire =
	    removeDestination && !removeFutureReturn && protection == Protection::None;
	TEST_CHECK(vehicle->isDead() == shouldRetire,
	           "destination loss retired={0}, expected={1}, road={2}, protection={3}",
	           vehicle->isDead(), shouldRetire, road, static_cast<int>(protection));
	TEST_CHECK(city->doodads.size() == doodadsBefore, "retiring inaccessible trip made a doodad");
	if (passenger)
	{
		TEST_CHECK(!passenger->isDead() && vehicle->currentAgents.count(passenger),
		           "destination loss killed or unloaded the protected passenger");
	}
	if (protection == Protection::Cargo)
	{
		TEST_CHECK(vehicle->cargo.size() == 1 && vehicle->cargo.front().count == 1,
		           "destination loss discarded protected cargo");
	}
	state->cleanUpDeathNote();
	TEST_CHECK((state->vehicles.count(id) == 0) == shouldRetire,
	           "inaccessible trip did not release its vehicle slot");
	return true;
}

bool findFerryRoute(GameState &state, StateRef<Building> &from, StateRef<Building> &to)
{
	auto city = state.current_city;
	StateRef<VehicleType> road{&state, "VEHICLETYPE_AUTOTAXI"}, air{&state, "VEHICLETYPE_AIRTAXI"};
	for (auto b : city->buildings)
	{
		if (!city->hasVehicleAccess(*b, *road) || !city->hasVehicleAccess(*b, *air))
			continue;
		if (!from)
		{
			from = b;
			continue;
		}
		const GroundVehicleTileHelper helper{*city->map, road->type};
		const auto &route =
		    city->findShortestPath(from->carEntranceLocation, b->carEntranceLocation, helper);
		if (route.size() > 12 && route.back() == b->carEntranceLocation)
		{
			to = b;
			break;
		}
	}
	return from && to;
}

bool test_freight()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	auto city = state.current_city;
	StateRef<Building> from, to;
	TEST_REQUIRE(findFerryRoute(state, from, to), "no freight route");
	StateRef<Organisation> company{&state, "ORG_TRANSTELLAR"};
	from->owner = to->owner = state.getPlayer();
	company->current_relations[to->owner] = 0;
	state.player_bases["BASE_FREIGHT"] = mksp<Base>();
	to->base = {&state, "BASE_FREIGHT"};
	to->base->building = to;
	to->base->facilities.push_back(
	    mksp<Facility>(StateRef<FacilityType>{&state, "FACILITYTYPE_ALIEN_CONTAINMENT"}));
	TEST_REQUIRE(to->base->alienContainmentExists(), "bio delivery needs containment");
	auto ship = [&](Cargo::Type kind)
	{
		from->cargo.emplace_back(state, kind, "fixture", 3, 1, 1, 0, from->owner, to);
		from->updateCargo(state);
	};
	config().set("OpenApoc.NewFeature.CallExistingFerry", false);
	ship(Cargo::Type::Agent);
	sp<Vehicle> temporary;
	for (auto &entry : state.vehicles)
		if (!entry.second->cargo.empty())
			temporary = entry.second;
	TEST_REQUIRE(temporary && temporary->type.id == "VEHICLETYPE_AUTOTRANS" && from->cargo.empty(),
	             "transfer did not load a temporary road van");
	for (int i = 0; i < 10 * TICKS_PER_MINUTE && !temporary->isDead(); i += STEP_TICKS)
		temporary->update(state, STEP_TICKS);
	TEST_REQUIRE(temporary->isDead() && to->base->inventoryAgentEquipment["fixture"] == 3,
	             "temporary freight did not deliver exactly once and retire");
	state.cleanUpDeathNote();
	config().set("OpenApoc.NewFeature.CallExistingFerry", true);
	auto air = city->placeVehicle(state, {&state, "VEHICLETYPE_AIRTRANS"}, company, from);
	auto van = city->placeVehicle(state, {&state, "VEHICLETYPE_AUTOTRANS"}, company, from);
	air->homeBuilding = van->homeBuilding = from;
	from->cargo.emplace_back(state, Cargo::Type::Agent, "recovery", 2, 1, 1, 0, nullptr, to);
	from->updateCargo(state);
	TEST_REQUIRE(!van->cargo.empty() && air->missions.empty(), "fleet skipped road freight");
	ship(Cargo::Type::Bio);
	TEST_REQUIRE(!air->cargo.empty() && air->cargo.front().type == Cargo::Type::Bio,
	             "biological cargo was not separated from road freight");
	for (int i = 0; i < 10 * TICKS_PER_MINUTE && (!van->missions.empty() || !air->missions.empty());
	     i += STEP_TICKS)
	{
		van->update(state, STEP_TICKS);
		air->update(state, STEP_TICKS);
	}
	TEST_REQUIRE(to->base->inventoryAgentEquipment["fixture"] == 3 &&
	                 to->base->inventoryAgentEquipment["recovery"] == 2 &&
	                 to->base->inventoryBioEquipment["fixture"] == 3 &&
	                 van->currentBuilding == from,
	             "fleet failed delivery or return");
	RemovedAccess access;
	access.remove(state, *city, *to, true);
	ship(Cargo::Type::Agent);
	TEST_CHECK(!air->cargo.empty() && van->missions.empty(), "broken road did not divert to air");
	return true;
}

bool test_noon_traffic()
{
	auto state = mksp<GameState>();
	TEST_REQUIRE(loadStartedGameState(*state, commonPath, gamePath), "could not load city fixture");
	// The original table changes from 4 to 10 at noon. Both batches fit in an empty city.
	for (auto [hour, size] : {std::pair{11, 4}, std::pair{12, 10}})
	{
		state->gameTime = GameTime(hour * TICKS_PER_HOUR);
		state->rng.seed(137);
		auto rng = state->rng;
		const int expected = size / 2 + randBoundsInclusive(rng, 0, size);
		const int sent = state->current_city->dispatchAmbientTraffic(*state);
		TEST_CHECK(sent == expected, "at {0}:00 expected {1} trips, got {2}", hour, expected, sent);
	}
	return true;
}

bool test_liner_timers()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	state.fillOrgStartingProperty();
	auto city = state.current_city;
	StateRef<Organisation> company{&state, "ORG_TRANSTELLAR"};
	auto now = state.gameTime.getTicks();
	int flights = 0;
	for (auto &m : company->recurring_missions[city])
	{
		if (!m.usesSpaceLinerSchedule())
			continue;
		TEST_REQUIRE(m.time >= now && m.time <= now + 40000 && (m.time - now) % 4 == 0,
		             "wrong initial liner timer");
		auto before = state.vehicles.size();
		m.execute(state, city, company);
		TEST_REQUIRE(state.vehicles.size() == before + 1, "each direction needs a fresh liner");
		TEST_REQUIRE(m.time >= now + 30000 && m.time <= now + 50000 && (m.time - now) % 4 == 0,
		             "wrong repeat timer");
		auto ports = city->spaceports;
		city->spaceports.clear();
		m.time = now;
		m.execute(state, city, company);
		TEST_REQUIRE(state.vehicles.size() == before + 1 && m.time >= now + 30000 &&
		                 m.time <= now + 50000,
		             "missing port must consume the timer without allocating");
		city->spaceports = ports;
		flights++;
	}
	TEST_REQUIRE(flights == 2, "missing liner route");
	return true;
}

bool test_parked_response()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	auto city = state.current_city;
	StateRef<Organisation> police{&state, "ORG_MEGAPOL"};
	StateRef<VehicleType> type{&state, "VEHICLETYPE_POLICE_HOVERCAR"};
	for (auto &building : city->buildings)
	{
		if (building->owner != police || !city->hasVehicleAccess(*building, *type))
			continue;
		auto car = city->placeVehicle(state, type, police, building);
		car->homeBuilding = building;
		auto other = state.getPlayer();
		police->current_relations[other] = 0;
		auto visitor = city->placeVehicle(state, type, other, car->position + Vec3<float>{2, 0, 1});
		state.update(vanillaTicks(18));
		TEST_REQUIRE(car->missions.empty(), "neutral vehicle triggered police response");
		StateRef<Organisation> psyke{&state, "ORG_PSYKE"};
		police->current_relations[psyke] = -100;
		auto rescue = city->placeVehicle(state, {&state, "VEHICLETYPE_RESCUE_TRANSPORT"}, psyke,
		                                 car->position + Vec3<float>{1, 0, 1});
		TEST_REQUIRE(rescue->tileObject && !rescue->canDefend(),
		             "invalid civilian response fixture");
		state.update(vanillaTicks(18));
		TEST_REQUIRE(car->missions.empty(), "parked police responded to a Rescue Transport");
		police->current_relations[other] = -100;
		state.update(vanillaTicks(18));
		TEST_REQUIRE(std::any_of(car->missions.begin(), car->missions.end(),
		                         [&](const auto &m)
		                         {
			                         return m.type == VehicleMission::MissionType::AttackVehicle &&
			                                m.targetVehicle.get() == visitor.get();
		                         }),
		             "parked hovercar did not respond to a nearby hostile");
		return true;
	}
	return false;
}

bool test_flight_speed()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	auto v = state.current_city->placeVehicle(state, {&state, "VEHICLETYPE_AIRTAXI"},
	                                          state.getPlayer(), Vec3<float>{60.5f, 60.5f, 9.5f});
	v->goalPosition = v->position + Vec3<float>{10, 0, 0};
	v->requestedFlightSpeed = 12;
	v->update(state, 1);
	float first = glm::length(v->velocity);
	TEST_REQUIRE(first >= 1 && first <= 10, "aircraft did not accelerate from rest");
	state.gameTime.addTicks(1);
	v->update(state, 7);
	TEST_REQUIRE(glm::length(v->velocity) == first, "accelerated twice inside two vanilla ticks");
	state.gameTime.addTicks(7);
	v->update(state, 8);
	TEST_REQUIRE(glm::length(v->velocity) == std::min(12.0f, first * 2), "wrong second step");
	state.gameTime.addTicks(8);
	v->requestedFlightSpeed = 0.5f;
	v->update(state, 96);
	TEST_REQUIRE(glm::length(v->velocity) == 0.5f, "deceleration overshot requested speed");
	return true;
}

bool test_civilian_flight_timing()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	auto city = state.current_city;
	StateRef<VehicleType> type{&state, "VEHICLETYPE_AIRTRANS"};
	StateRef<Organisation> owner{&state, "ORG_TRANSTELLAR"};
	for (int diagonal : {0, 1})
	{
		const Vec3<int> start{60, 60 + diagonal * 5, 9};
		auto v = city->placeVehicle(state, type, owner, Vec3<float>(start) + Vec3<float>(0.5f));
		v->ambientTraffic = true;
		TEST_REQUIRE(v->setMission(state, VehicleMission::gotoLocation(
		                                      state, *v, start + Vec3<int>{1, diagonal, 0})),
		             "could not start cruise leg");
		v->update(state, 1);
		// Airtrans requests speed 8: 384 / (8 * 3) straight or 384 / (8 * 2) diagonal.
		const float distance = diagonal ? std::sqrt(2.0f) * 32 : 32;
		const float duration = distance * TICK_SCALE / v->requestedFlightSpeed;
		TEST_REQUIRE(std::abs(duration - vanillaTicks(diagonal ? 24 : 16)) < 0.01f,
		             "unexpected cruise duration {0}", duration);
	}
	StateRef<Building> source, destination;
	TEST_REQUIRE(findFerryRoute(state, source, destination), "no accessible pad");
	const Vec3<float> above =
	    Vec3<float>(*source->landingPadLocations.begin()) + Vec3<float>{0.5f, 0.5f, 1.5f};
	auto v = city->placeVehicle(state, type, owner, above);
	v->ambientTraffic = true;
	TEST_REQUIRE(v->setMission(state, VehicleMission::gotoBuilding(state, *v, source)),
	             "could not start landing");
	for (unsigned elapsed = 0; elapsed < vanillaTicks(48) - STEP_TICKS; elapsed += STEP_TICKS)
		v->update(state, STEP_TICKS);
	TEST_REQUIRE(v->tileObject && v->position.z < above.z, "landing ended early or never began");
	v->update(state, STEP_TICKS);
	TEST_REQUIRE(v->isDead(), "empty flight did not retire after the pad countdown");
	state.cleanUpDeathNote();

	auto liner = city->placeVehicle(state, {&state, "VEHICLETYPE_SPACE_LINER"}, owner, source);
	liner->ambientTraffic = true;
	TEST_REQUIRE(liner->setMission(state, VehicleMission::gotoBuilding(state, *liner, destination)),
	             "could not start departure");
	auto launching = [&]()
	{
		return !liner->missions.empty() &&
		       liner->missions.front().type == VehicleMission::MissionType::TakeOff;
	};
	for (unsigned elapsed = 0; elapsed < vanillaTicks(48) - STEP_TICKS; elapsed += STEP_TICKS)
		liner->update(state, STEP_TICKS);
	TEST_REQUIRE(launching() && liner->tileObject, "liner skipped part of the launch countdown");
	liner->update(state, STEP_TICKS);
	TEST_REQUIRE(!launching() && liner->tileObject, "liner still launching after the countdown");
	return true;
}

bool test_police_patrols()
{
	auto state = mksp<GameState>();
	TEST_REQUIRE(loadStartedGameState(*state, commonPath, gamePath), "could not load city fixture");
	StateRef<Organisation> police{state.get(), "ORG_MEGAPOL"};
	StateRef<VehicleType> type{state.get(), "VEHICLETYPE_POLICE_HOVERCAR"};
	StateRef<VehicleType> road{state.get(), "VEHICLETYPE_POLICE_CAR"};
	auto patrols = [&]()
	{
		std::vector<sp<Vehicle>> result;
		for (auto &[id, v] : state->vehicles)
			if (v->owner == police && v->type == type && !v->isDead() && v->currentBuilding &&
			    v->missions.empty() && !v->tileObject)
				result.push_back(v);
		return result;
	};
	state->fillOrgStartingProperty();
	auto opening = patrols();
	for (auto mode : {type, road})
		TEST_REQUIRE(police->policeStock.at(mode) == 2 && police->pendingPolice.at(mode) == 0,
		             "opening dispatch did not consume three of five vehicles");
	TEST_REQUIRE(opening.size() == 3, "expected three parked response hovercars");
	state->updateEndOfHour();
	TEST_REQUIRE(patrols() == opening, "hourly dispatch duplicated active patrols");
	opening.front()->die(*state, true);
	TEST_REQUIRE(patrols().size() == 2 && police->pendingPolice.at(type) == 1,
	             "lost patrol was not queued for replacement");
	police->policeStock[type] = 0;
	state->updateEndOfHour();
	TEST_REQUIRE(patrols().size() == 2 && police->pendingPolice.at(type) == 1,
	             "lost request while out of stock");
	police->policeStock[type] = 1;
	state->updateEndOfHour();
	TEST_REQUIRE(patrols().size() == 3 && police->pendingPolice.at(type) == 0 &&
	                 police->policeStock.at(type) == 0 && police->policeStock.at(road) == 2,
	             "reserve did not replace only the lost patrol");
	// Three parked hovercars and three road patrols leave 29 slots for civilian traffic.
	state->gameTime = GameTime(12 * TICKS_PER_HOUR);
	int sent = 0;
	for (int i = 0; i < 8; i++)
		sent += state->current_city->dispatchAmbientTraffic(*state);
	TEST_CHECK(sent == 29, "expected six police slots to be reserved, got {0} trips", sent);
	return true;
}

bool test_civilian_demand()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	config().set("OpenApoc.NewFeature.CallExistingFerry", true);
	auto city = state.current_city;
	const auto before = state.agents.size();
	for (int i = 0; i < 30; i++)
		city->dispatchAmbientTraffic(state);
	TEST_REQUIRE(state.agents.size() > before && state.agents.size() <= before + 12,
	             "idle city did not generate bounded passenger demand");
	for (auto &[id, rider] : state.agents)
	{
		if (rider->owner != state.getCivilian() || rider->missions.empty())
			continue;
		auto source = rider->currentBuilding;
		auto target = rider->missions.front().targetBuilding;
		TEST_REQUIRE(source && target && source != target && source->currentWorkforce > 0 &&
		                 target->currentWorkforce > 0,
		             "invalid civilian endpoints");
		source->updateCargo(state);
		auto taxi = rider->currentVehicle.getSp();
		TEST_REQUIRE(taxi && !taxi->ambientTraffic, "civilian did not board a service taxi");
		// Advance the traffic we just dispatched too. A frozen car can block the taxi's route.
		for (int i = 0; i < 10 * TICKS_PER_MINUTE && rider->currentVehicle; i += STEP_TICKS)
		{
			for (auto &[vehicleId, vehicle] : state.vehicles)
				if (vehicle->city == city && !vehicle->isDead())
					vehicle->update(state, STEP_TICKS);
			state.cleanUpDeathNote();
		}
		TEST_REQUIRE(rider->currentBuilding == target, "civilian did not reach destination");
		rider->update(state, STEP_TICKS);
		const auto population = state.agents.size();
		for (int i = 0; i < 20 && rider->missions.empty(); i++)
			city->dispatchAmbientTraffic(state);
		TEST_CHECK(state.agents.size() == population && !rider->missions.empty(),
		           "did not reuse resident");
		rider->update(state, PICKUP_TIMEOUT);
		TEST_CHECK(rider->missions.empty() && rider->currentBuilding == target,
		           "unserved civilian remained queued indefinitely");
		config().set("OpenApoc.NewFeature.CallExistingFerry", true);
		return true;
	}
	TEST_REQUIRE(false, "no civilian requested a taxi");
}

bool test_taxi_pickup()
{
	GameState state;
	TEST_REQUIRE(loadStartedGameState(state, commonPath, gamePath), "could not load city fixture");
	auto city = state.current_city;
	StateRef<Organisation> company{&state, "ORG_TRANSTELLAR"};
	StateRef<VehicleType> road{&state, "VEHICLETYPE_AUTOTAXI"}, air{&state, "VEHICLETYPE_AIRTAXI"};
	StateRef<Building> from, to;
	TEST_REQUIRE(findFerryRoute(state, from, to) && company, "missing taxi route or provider");
	auto player = state.getPlayer();
	company->current_relations[player] = 0;
	player->current_relations[company] = -100;
	auto rider = state.agent_generator.createAgent(state, player, AgentType::Role::Soldier);
	rider->city = city;
	rider->enterBuilding(state, from);
	rider->transfer(state, to);
	config().set("OpenApoc.NewFeature.CallExistingFerry", false);
	const auto before = state.vehicles.size();
	from->updateCargo(state);
	TEST_REQUIRE(state.vehicles.size() == before && !rider->currentVehicle,
	             "hostile rider got a taxi");
	player->current_relations[company] = 0;
	for (auto rank : {Rank::Colonel, Rank::Commander})
	{
		rider->rank = rank;
		// On the return journey a wounded commander is leaving home, not arriving.
		if (rank == Rank::Commander)
			rider->modified_stats.health--;
		rider->setMission(state, AgentMission::gotoBuilding(state, *rider, to, false, true));
		from->updateCargo(state);
		from->updateCargo(state);
		auto taxi = rider->currentVehicle.getSp();
		TEST_REQUIRE(taxi && taxi->owner == company &&
		                 taxi->type == (rank == Rank::Commander ? air : road) &&
		                 state.vehicles.size() == before + 1,
		             "wrong or duplicate passenger taxi");
		TEST_REQUIRE(launchedAndMoving(state, *taxi), "taxi did not leave with passenger");
		for (int i = 0; i < 10 * TICKS_PER_MINUTE && !taxi->isDead(); i += STEP_TICKS)
			taxi->update(state, STEP_TICKS);
		state.cleanUpDeathNote();
		TEST_REQUIRE(rider->currentBuilding == to && !rider->currentVehicle && !rider->isDead() &&
		                 state.vehicles.size() == before,
		             "taxi failed to unload and retire");
		std::swap(from, to);
	}
	config().set("OpenApoc.NewFeature.CallExistingFerry", true);
	auto flyer = city->placeVehicle(state, air, company, from);
	flyer->homeBuilding = from;
	auto parked = city->placeVehicle(state, road, company, to);
	parked->homeBuilding = to;
	rider->rank = Rank::Rookie;
	rider->transfer(state, to);
	from->updateCargo(state);
	TEST_REQUIRE(!parked->missions.empty() && flyer->missions.empty(),
	             "wrong fleet taxi dispatched");
	auto spare = city->placeVehicle(state, road, company, from);
	spare->homeBuilding = from;
	from->updateCargo(state);
	TEST_REQUIRE(spare->missions.empty(), "incoming taxi failed to reserve the pickup");
	for (int i = 0; i < 10 * TICKS_PER_MINUTE && !rider->currentVehicle; i += STEP_TICKS)
		parked->update(state, STEP_TICKS);
	TEST_REQUIRE(rider->currentVehicle.getSp() == parked && state.vehicles.size() == before + 3,
	             "existing-fleet option did not reuse the parked Autotaxi");
	for (int i = 0; i < 10 * TICKS_PER_MINUTE && rider->currentVehicle; i += STEP_TICKS)
		parked->update(state, STEP_TICKS);
	TEST_REQUIRE(rider->currentBuilding == to && parked->isDead(), "fleet taxi did not retire");
	RemovedAccess access;
	access.remove(state, *city, *from, true);
	rider->transfer(state, from);
	to->updateCargo(state);
	TEST_CHECK(!flyer->missions.empty(), "missing road entrance did not switch request to air");
	return true;
}

bool test_lost_air_destination() { return runDestinationLoss(false, Protection::None); }
bool test_lost_road_destination() { return runDestinationLoss(true, Protection::None); }
bool test_player_protected() { return runDestinationLoss(false, Protection::Player); }
bool test_cargo_protected() { return runDestinationLoss(false, Protection::Cargo); }
bool test_passenger_protected() { return runDestinationLoss(false, Protection::Passenger); }
bool test_permanent_protected() { return runDestinationLoss(false, Protection::Permanent); }
bool test_intact_destination() { return runDestinationLoss(false, Protection::None, false); }
bool test_future_return_not_active()
{
	return runDestinationLoss(false, Protection::None, false, true);
}
} // namespace

int main(int argc, char **argv)
{
	config().addPositionalArgument("common", "Common gamestate to load");
	config().addPositionalArgument("gamestate", "Gamestate to load");
	if (config().parseOptions(argc, argv))
	{
		return EXIT_FAILURE;
	}
	applyDeterministicTestConfig();
	commonPath = config().getString("common");
	gamePath = config().getString("gamestate");
	if (commonPath.empty() || gamePath.empty())
	{
		LogError("Must provide common and gamestate paths");
		return EXIT_FAILURE;
	}
	Framework fw("OpenApoc", false);
	return runTestSuite({{"lost_air_destination", test_lost_air_destination},
	                     {"lost_road_destination", test_lost_road_destination},
	                     {"player_protected", test_player_protected},
	                     {"cargo_protected", test_cargo_protected},
	                     {"passenger_protected", test_passenger_protected},
	                     {"permanent_protected", test_permanent_protected},
	                     {"intact_destination", test_intact_destination},
	                     {"future_return_not_active", test_future_return_not_active},
	                     {"noon_traffic", test_noon_traffic},
	                     {"liner_timers", test_liner_timers},
	                     {"flight_speed", test_flight_speed},
	                     {"civilian_flight_timing", test_civilian_flight_timing},
	                     {"parked_response", test_parked_response},
	                     {"police_patrols", test_police_patrols},
	                     {"taxi_pickup", test_taxi_pickup},
	                     {"freight", test_freight},
	                     {"civilian_demand", test_civilian_demand}});
}
