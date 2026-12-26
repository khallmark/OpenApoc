#include "game/state/city/building.h"
#include "framework/configfile.h"
#include "framework/framework.h"
#include "game/state/city/agentmission.h"
#include "game/state/city/base.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/gameevent.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/shared/organisation.h"
#include <algorithm>
#include <array>
#include <vector>

// Uncomment to make cargo system output warnings
#define DEBUG_VERBOSE_CARGO_SYSTEM

namespace OpenApoc
{

template <>
sp<BuildingFunction> StateObject<BuildingFunction>::get(const GameState &state, const UString &id)
{
	auto it = state.building_functions.find(id);
	if (it == state.building_functions.end())
	{
		LogError("No building_function matching ID \"{0}\"", id);
		return nullptr;
	}
	return it->second;
}

template <> const UString &StateObject<BuildingFunction>::getPrefix()
{
	static const UString prefix = "BUILDINGFUNCTION_";
	return prefix;
}
template <> const UString &StateObject<BuildingFunction>::getTypeName()
{
	static const UString name = "BuildingFunction";
	return name;
}

template <> sp<Building> StateObject<Building>::get(const GameState &state, const UString &id)
{
	auto it = state.buildings.find(id);
	if (it == state.buildings.end())
	{
		LogError("No building type matching ID \"{0}\"", id);
		return nullptr;
	}
	return it->second;
}

template <> const UString &StateObject<Building>::getPrefix()
{
	static UString prefix = "BUILDING_";
	return prefix;
}
template <> const UString &StateObject<Building>::getTypeName()
{
	static UString name = "Building";
	return name;
}

template <>
const UString &StateObject<Building>::getId(const GameState &state, const sp<Building> ptr)
{
	static const UString emptyString = "";
	for (auto &b : state.buildings)
	{
		if (b.second == ptr)
			return b.first;
	}
	LogError("No building matching pointer {0:p}", static_cast<void *>(ptr.get()));
	return emptyString;
}

bool Building::hasAliens() const
{
	if (!preset_crew.empty())
	{
		return true;
	}
	for (auto &pair : current_crew)
	{
		if (pair.second > 0)
		{
			return true;
		}
	}
	return false;
}

void Building::initBuilding(GameState &state)
{
	// Initialize economy data, done in the map/city editor or when game starts for the first time
	// Not on save/load, that's why values are serialized
	currentWage = city->civilianSalary;
	maximumWorkforce = countActiveTiles() * function->workersPerTile / 2;
	currentWorkforce = maximumWorkforce * 70 / 100;
	maintenanceCosts = randBoundsInclusive(state.rng, 90, 110) * function->baseCost / 100;
	incomePerCapita = randBoundsInclusive(state.rng, 90, 110) * function->baseIncome / 100;
	investment = function->investmentValue;
	prestige = function->prestige;
}

void Building::updateWorkforce()
{
	maximumWorkforce = countActiveTiles() * function->workersPerTile / 2;
	if (maximumWorkforce < currentWorkforce)
	{
		city->populationUnemployed -= currentWorkforce - maximumWorkforce;
		currentWorkforce = maximumWorkforce;
	}
}

int Building::calculateIncome() const
{
	return currentWorkforce * (incomePerCapita - currentWage) - maintenanceCosts;
}

unsigned Building::countActiveTiles() const
{
	unsigned relevantTiles = 0;
	for (const auto &p : buildingParts)
	{
		const auto tile = city->map->getTile(p);
		if (tile && tile->presentScenery && tile->presentScenery->type->isBuildingPart)
		{
			relevantTiles++;
		}
	}
	return relevantTiles;
}

void Building::updateDetection(GameState &state, unsigned int ticks)
{
	if (ticksDetectionTimeOut > 0)
	{
		if (ticksDetectionTimeOut < ticks)
		{
			ticksDetectionTimeOut = 0;
		}
		else
		{
			ticksDetectionTimeOut -= ticks;
		}
		return;
	}
	detected = false;
	ticksDetectionAttemptAccumulated += ticks;
	while (ticksDetectionAttemptAccumulated >= TICKS_PER_DETECTION_ATTEMPT[state.difficulty])
	{
		ticksDetectionAttemptAccumulated -= TICKS_PER_DETECTION_ATTEMPT[state.difficulty];
		// FUN_0006f964 never forces a detection, not even the first or in X-COM buildings.
		detect(state);
	}
}

bool Building::canFerryTo(const Building &target, const VehicleType &type) const
{
	if (target.city != city || !city->hasVehicleAccess(*this, type) ||
	    !city->hasVehicleAccess(target, type))
		return false;
	if (!type.isGround() || this == &target)
		return true;
	const GroundVehicleTileHelper helper{*city->map, type.type};
	const auto &route =
	    city.getSp()->findShortestPath(carEntranceLocation, target.carEntranceLocation, helper);
	return !route.empty() && route.back() == target.carEntranceLocation;
}

StateRef<VehicleType> Building::taxiFor(GameState &state, const Agent &passenger)
{
	if (passenger.missions.empty() ||
	    passenger.missions.front().type != AgentMission::MissionType::AwaitPickup)
		return nullptr;
	const auto &target = passenger.missions.front().targetBuilding;
	if (!target || target.get() == this || target->city != city || passenger.isDead())
		return nullptr;
	// UFO2P 0xDCE28: commander rank selects an Airtaxi (+0x22 maps to TACP rank +0x2F).
	// Also allow air service when road access has been lost.
	StateRef<VehicleType> road{&state, "VEHICLETYPE_AUTOTAXI"};
	if (passenger.rank != Rank::Commander && road && road->provideFreightAgent &&
	    canFerryTo(*target, *road))
		return road;
	StateRef<VehicleType> air{&state, "VEHICLETYPE_AIRTAXI"};
	if (air && air->provideFreightAgent && canFerryTo(*target, *air))
		return air;
	return nullptr;
}

void Building::updateCargo(GameState &state)
{
	// Every step below only acts on cargo or on an agent waiting for a ferry. Most buildings have
	// neither, and this runs for every building every game second -- a turbo step crosses 300 of
	// them -- so don't even look up our own id (a search through all buildings) just to find that
	// out.
	if (cargo.empty())
	{
		bool agentAwaitsPickup = false;
		for (auto &a : currentAgents)
		{
			if (!a->missions.empty() &&
			    a->missions.front().type == AgentMission::MissionType::AwaitPickup)
			{
				agentAwaitsPickup = true;
				break;
			}
		}
		if (!agentAwaitsPickup)
		{
			return;
		}
	}
	StateRef<Building> thisRef = {&state, getId(state, shared_from_this())};

	// Step 01: Consume cargo with destination = this or zero count or hostile destination
	for (auto it = cargo.begin(); it != cargo.end();)
	{
		if (it->count != 0 && it->destination == thisRef)
		{
			it->arrive(state);
		}
		if (it->count == 0)
		{
			it = cargo.erase(it);
		}
		else if (owner->isRelatedTo(it->destination->owner) == Organisation::Relation::Hostile)
		{
			it->seize(state, owner);
			it = cargo.erase(it);
		}
		else
		{
			it++;
		}
	}

	// Step 02: Check expiry dates and expire cargo
	for (auto &c : cargo)
	{
		if (c.checkExpiryDate(state, thisRef) && c.destination->owner == state.getPlayer())
		{
			fw().pushEvent(new GameBuildingEvent(GameEventType::CargoExpiresSoon, thisRef));
		}
	}

	const bool callExisting = config().getBool("OpenApoc.NewFeature.CallExistingFerry");
	if (!callExisting && !cargo.empty())
	{
		std::list<StateRef<Organisation>> ferryCompanies;
		for (auto &o : state.organisations)
		{
			if (!o.second->providesTransportationServices)
			{
				continue;
			}
			ferryCompanies.emplace_back(&state, o.first);
		}
		bool spawnedFerry = false;
		do
		{
			spawnedFerry = false;
			for (auto &c : cargo)
			{
				// Find org that will ferry for us
				bool checkRelationship =
				    config().getBool("OpenApoc.NewFeature.FerryChecksRelationshipWhenBuying") ||
				    c.cost == 0;
				StateRef<Organisation> ferryCompany;
				for (auto &o : ferryCompanies)
				{
					if (checkRelationship)
					{
						if (o->isRelatedTo(c.destination->owner) == Organisation::Relation::Hostile)
						{
							continue;
						}
						if (c.originalOwner &&
						    o->isRelatedTo(c.originalOwner) == Organisation::Relation::Hostile)
						{
							continue;
						}
					}
					ferryCompany = o;
					break;
				}
				// Noone wants to ferry for us
				if (!ferryCompany)
				{
					continue;
				}
				// Find a vehicle type that will work for this type of cargo
				bool needBio = c.type == Cargo::Type::Bio;
				StateRef<VehicleType> ferry;
				for (auto &t : state.vehicle_types)
				{
					if (!(needBio ? t.second->provideFreightBio : t.second->provideFreightCargo) ||
					    !canFerryTo(*c.destination, *t.second))
						continue;
					ferry = {&state, t.first};
					if (t.second->isGround() == (c.cost == 0))
						break;
				}
				if (!ferry)
					continue;
				auto v = city->placeVehicle(state, ferry, ferryCompany, thisRef);
				v->provideService(state, true);
				if (v->cargo.empty())
				{
					v->die(state, true);
					break;
				}
				v->setMission(state, VehicleMission::offerService(state, *v));
				spawnedFerry = true;
#ifdef DEBUG_VERBOSE_CARGO_SYSTEM
				LogInfo("Spawned cargo ferry {0} owned by {1} at {2}", v->type.id, ferryCompany.id,
				        thisRef.id);
#endif
				break;
			}
			// Finally clear empty cargo
			for (auto it = cargo.begin(); it != cargo.end();)
			{
				if (it->count == 0)
				{
					it = cargo.erase(it);
				}
				else
				{
					it++;
				}
			}
		} while (spawnedFerry);
	}

	// Step 03.02: Compile list of carrying capacity required
	// Bio, cargo, air passengers, road passengers. An incoming Airtaxi cannot reserve
	// seats for road passengers (or vice versa).
	using Demand = std::array<int, 4>;
	std::map<StateRef<Building>, std::map<StateRef<Organisation>, Demand>> spaceNeeded;
	std::set<StateRef<Building>> inboundFerries;
	std::set<StateRef<Building>> containsPurchase;
	for (auto &c : cargo)
	{
		if (c.count == 0)
		{
			// Cargo expired
			continue;
		}
		auto sourceOrg = (!c.originalOwner || c.destination->owner == c.originalOwner)
		                     ? nullptr
		                     : c.originalOwner;
		if (c.type == Cargo::Type::Bio)
		{
#ifdef DEBUG_VERBOSE_CARGO_SYSTEM
			LogInfo("BIOCARGO: {0} needs to deliver {1} to {2}", thisRef.id,
			        c.count * c.space / c.divisor, c.destination.id);
#endif
			spaceNeeded[c.destination][sourceOrg][0] += std::max(1, c.count * c.space / c.divisor);
		}
		else
		{
#ifdef DEBUG_VERBOSE_CARGO_SYSTEM
			LogInfo("CARGO: {0} needs to deliver {1} to {2}", thisRef.id,
			        c.count * c.space / c.divisor, c.destination.id);
#endif
			spaceNeeded[c.destination][sourceOrg][1] += std::max(1, c.count * c.space / c.divisor);
		}
		if (c.cost > 0)
		{
			containsPurchase.insert(c.destination);
		}
	}
	std::vector<std::pair<StateRef<Agent>, StateRef<VehicleType>>> waiting;
	for (auto &a : currentAgents)
	{
		if (a->missions.empty() ||
		    a->missions.front().type != AgentMission::MissionType::AwaitPickup)
		{
			continue;
		}
#ifdef DEBUG_VERBOSE_CARGO_SYSTEM
		LogInfo("AGENT: {0} needs to deliver to {1}", thisRef.id,
		        a->missions.front().targetBuilding.id);
#endif
		auto taxi = taxiFor(state, *a);
		if (taxi && taxi->passengers)
		{
			waiting.emplace_back(a, taxi);
			spaceNeeded[a->missions.front().targetBuilding][a->owner][taxi->isGround() ? 3 : 2]++;
		}
	}
	auto reservePassengers = [&](Vehicle &v, const StateRef<Organisation> &org, Demand &demand)
	{
		auto &needed = demand[v.type->isGround() ? 3 : 2];
		if (!callExisting || !v.type->provideFreightAgent || !needed || !org || v.ambientTraffic ||
		    v.isDead() || v.crashed || v.falling || v.sliding || !v.hasEngine() ||
		    org->isRelatedTo(v.owner) == Organisation::Relation::Hostile ||
		    v.owner->isRelatedTo(org) == Organisation::Relation::Hostile ||
		    (v.currentBuilding && !v.currentBuilding->canFerryTo(*this, *v.type)))
			return false;
		const int seats = std::min(v.getMaxPassengers() - v.getPassengers(), needed);
		if (seats <= 0)
			return false;
		needed -= seats;
		return true;
	};
	auto reserveCargo = [&](Vehicle &v, const Building &target, Demand &demand)
	{
		if ((!v.type->provideFreightCargo || !demand[1]) &&
		    (!v.type->provideFreightBio || !demand[0]))
			return false;
		if (v.ambientTraffic || v.isDead() || v.crashed || v.falling || v.sliding ||
		    !v.hasEngine() || !canFerryTo(target, *v.type) ||
		    (v.currentBuilding && !v.currentBuilding->canFerryTo(*this, *v.type)))
			return false;
		const int cargoSpace = v.type->provideFreightCargo
		                           ? std::clamp(v.getMaxCargo() - v.getCargo(), 0, demand[1])
		                           : 0;
		const int bioSpace =
		    v.type->provideFreightBio ? std::clamp(v.getMaxBio() - v.getBio(), 0, demand[0]) : 0;
		demand[1] -= cargoSpace;
		demand[0] -= bioSpace;
		return cargoSpace || bioSpace;
	};

	// Step 04: Find if carrying capacity is satisfied by incoming ferries
	if (!spaceNeeded.empty())
	{
		for (auto &v : state.vehicles)
		{
			// Check if in this city
			if (v.second->city != city)
			{
				continue;
			}
			// Check if is a ferry
			if (v.second->missions.empty() ||
			    v.second->missions.back().type != VehicleMission::MissionType::OfferService ||
			    v.second->missions.back().missionCounter > 0)
			{
				continue;
			}
			// Check which target building can reserve this transport
			for (auto &bld : spaceNeeded)
			{
				// Already satisfied
				if (bld.second.empty())
				{
					continue;
				}
				// Not bound for this building
				if (v.second->missions.back().targetBuilding != thisRef)
				{
					continue;
				}
				// Check if agrees to ferry for us:
				// - if this is not a purchase
				// - or if we're set to check purchases
				bool checkRelationship =
				    config().getBool("OpenApoc.NewFeature.FerryChecksRelationshipWhenBuying") ||
				    containsPurchase.find(bld.first) == containsPurchase.end();
				bool checkBuildingRelationship = false;
				for (auto &e : bld.second)
				{
					if (e.second[0] != 0 || e.second[1] != 0)
					{
						checkBuildingRelationship = true;
					}
				}
				if (checkRelationship && checkBuildingRelationship &&
				    v.second->owner->isRelatedTo(bld.first->owner) ==
				        Organisation::Relation::Hostile)
				{
					continue;
				}
				// Check for every cargo sending org
				bool reserved = false;
				for (auto &e : bld.second)
				{
					// Check it agrees to ferry for this org
					if (checkRelationship)
					{
						if (e.first && v.second->owner->isRelatedTo(e.first) ==
						                   Organisation::Relation::Hostile)
						{
							continue;
						}
					}
					// Check what exactly can it ferry
					reserved |= reservePassengers(*v.second, e.first, e.second);
					reserved |= reserveCargo(*v.second, *bld.first, e.second);
					if (reserved)
					{
						inboundFerries.insert(bld.first);
						break;
					}
				}
				// Clear up orgs that no longer need ferry
				if (reserved)
				{
					std::set<StateRef<Organisation>> orgsToRemove;
					for (auto &e : bld.second)
					{
						if (e.second == Demand{})
						{
							orgsToRemove.insert(e.first);
						}
					}
					for (auto &o : orgsToRemove)
					{
						bld.second.erase(o);
					}
					break;
				}
			}
		}
		// Clear those satisfied
		std::set<StateRef<Building>> satisfiedBuildings;
		for (auto &bld : spaceNeeded)
		{
			// Already satisfied
			if (bld.second.empty())
			{
				satisfiedBuildings.insert(bld.first);
			}
		}
		for (auto &b : satisfiedBuildings)
		{
			spaceNeeded.erase(b);
		}
	}

	// Step 05: Order new ferries for remaining capacity
	if (!spaceNeeded.empty())
	{
		// Keep Airtrans available for bio and purchases. Use it for ordinary freight
		// when no road van can reach the pickup and delivery.
		std::list<StateRef<Vehicle>> available;
		for (auto &v : state.vehicles)
		{
			// Check if in this city
			if (v.second->city != city)
			{
				continue;
			}
			// Check if company provides ferries and vehicle available
			if (!v.second->missions.empty() || !v.second->owner->providesTransportationServices)
			{
				continue;
			}
			// Check if is a ferry
			if (!v.second->type->provideFreightAgent && !v.second->type->provideFreightBio &&
			    !v.second->type->provideFreightCargo)
			{
				continue;
			}
			if (v.second->type->provideFreightCargo &&
			    v.second->type->isGround() == containsPurchase.empty())
				available.emplace_front(&state, v.first);
			else
				available.emplace_back(&state, v.first);
		}
		for (auto &v : available)
		{
			// Check which target building can reserve this transport
			for (auto &bld : spaceNeeded)
			{
				// Already satisfied
				if (bld.second.empty())
				{
					continue;
				}
				bool checkRelationship =
				    config().getBool("OpenApoc.NewFeature.FerryChecksRelationshipWhenBuying") ||
				    containsPurchase.find(bld.first) == containsPurchase.end();
				// Agrees to ferry for us
				bool checkBuildingRelationship = false;
				for (auto &e : bld.second)
				{
					if (e.second[0] != 0 || e.second[1] != 0)
					{
						checkBuildingRelationship = true;
					}
				}
				if (checkRelationship && checkBuildingRelationship &&
				    v->owner->isRelatedTo(bld.first->owner) == Organisation::Relation::Hostile)
				{
					continue;
				}
				bool reserved = false;
				for (auto &e : bld.second)
				{
					// Check it agrees to ferry for this org
					if (checkRelationship)
					{
						if (e.first &&
						    v->owner->isRelatedTo(e.first) == Organisation::Relation::Hostile)
						{
							continue;
						}
					}
					const bool passengers = reservePassengers(*v, e.first, e.second);
					const bool freight = reserveCargo(*v, *bld.first, e.second);
					reserved = passengers || freight;
					// Order if we need it
					if (reserved)
					{
#ifdef DEBUG_VERBOSE_CARGO_SYSTEM
						LogInfo(
						    "Ordered ferry {0} name {1} in {2} type {3} owned by {4} bound for {5}",
						    freight && passengers ? "CA" : (freight ? "C" : "A"), v.id,
						    v->currentBuilding.id, v->type.id, v->owner.id, bld.first.id);
#endif
						v->setMission(state, VehicleMission::offerService(state, *v, thisRef));
						inboundFerries.insert(bld.first);
						break;
					}
				}
				// Clear up orgs that no longer need ferry
				if (reserved)
				{
					std::set<StateRef<Organisation>> orgsToRemove;
					for (auto &e : bld.second)
					{
						if (e.second == Demand{})
						{
							orgsToRemove.insert(e.first);
						}
					}
					for (auto &o : orgsToRemove)
					{
						bld.second.erase(o);
					}
					break;
				}
			}
		}
		// Clear those satisfied
		std::set<StateRef<Building>> satisfiedBuildings;
		for (auto &e : spaceNeeded)
		{
			// Already satisfied
			if (e.second.empty())
			{
				satisfiedBuildings.insert(e.first);
			}
		}
		for (auto &b : satisfiedBuildings)
		{
			spaceNeeded.erase(b);
		}
	}

	// UFO2P.EXE 0xDCE28 allocates a taxi at pickup. Honour existing reservations first,
	// then serve remaining passengers even when the last fleet taxi has retired.
	for (auto &[passenger, taxi] : waiting)
	{
		if (passenger->currentBuilding != thisRef)
			continue;
		auto dest = spaceNeeded.find(passenger->missions.front().targetBuilding);
		if (dest == spaceNeeded.end())
			continue;
		auto &needed = dest->second[passenger->owner][taxi->isGround() ? 3 : 2];
		if (!needed)
			continue;
		for (auto &[id, company] : state.organisations)
		{
			if (!company->providesTransportationServices ||
			    company->isRelatedTo(passenger->owner) == Organisation::Relation::Hostile ||
			    passenger->owner->isRelatedTo({&state, id}) == Organisation::Relation::Hostile)
				continue;
			auto v = city->placeVehicle(state, taxi, {&state, id}, thisRef);
			if (!v)
				continue;
			passenger->enterVehicle(state, {&state, v});
			if (v->setMission(state, VehicleMission::offerService(state, *v)))
				needed--;
			else
			{
				passenger->enterBuilding(state, thisRef);
				v->die(state, true);
			}
			break;
		}
	}

	// Step 06: Try to load cargo on owner's vehicles if:
	// - Allowed by game option
	// - Cargo is expiring
	// - Cargo had no ferries ordered for it
	if (config().getBool("OpenApoc.NewFeature.AllowManualCargoFerry"))
	{
		for (auto &c : cargo)
		{
			if (c.count == 0)
			{
				continue;
			}
			if (c.warned || inboundFerries.find(c.destination) == inboundFerries.end())
			{
				// First try those with matching home
				for (auto v : currentVehicles)
				{
					if (v->homeBuilding == c.destination)
					{
						v->provideService(state, false);
					}
				}
				// Then those with matching owner
				for (auto v : currentVehicles)
				{
					if (v->homeBuilding != c.destination && v->owner == c.destination->owner)
					{
						v->provideService(state, false);
					}
				}
			}
		}
	}

	// Step 07: Try to load agents on owner's vehicles if:
	// - Allowed by game option
	// - Agents are not to be serviced by incoming ferries
	if (config().getBool("OpenApoc.NewFeature.AllowManualCargoFerry"))
	{
		for (auto &bld : spaceNeeded)
		{
			for (auto &e : bld.second)
			{
				if (e.second[2] > 0 || e.second[3] > 0)
				{
					// First try those with matching home
					for (auto v : currentVehicles)
					{
						if (v->homeBuilding == bld.first)
						{
							v->provideService(state, false);
						}
					}
					// Then those with matching owner
					for (auto v : currentVehicles)
					{
						if (v->homeBuilding != bld.first && v->owner == bld.first->owner)
						{
							v->provideService(state, false);
						}
					}
				}
			}
		}
	}

	// Step 08: Clear empty cargo
	for (auto it = cargo.begin(); it != cargo.end();)
	{
		if (it->count == 0)
		{
			it = cargo.erase(it);
		}
		else
		{
			it++;
		}
	}
}

void Building::detect(GameState &state, bool forced)
{
	if (ticksDetectionTimeOut > 0)
	{
		return;
	}
	if (!forced)
	{
		// FUN_0006f964 (UFO2P file 0xD2008). Going through the present species, the k-th one is
		// reported when inclusive random(100) < 100 / k; nothing is detected if none is reported.
		bool alien_spotted = false;
		int presentSpecies = 0;
		int detectionValue = 0;
		for (auto &pair : current_crew)
		{
			if (pair.second == 0)
			{
				continue;
			}
			presentSpecies++;
			if (randBoundsInclusive(state.rng, 0, 100) < 100 / presentSpecies)
			{
				alien_spotted = true;
			}
			detectionValue += pair.first->detectionWeight * pair.second;
		}
		// Day-one boost: week 1, starting day, before 16:00.
		if (state.gameTime.getDay() == 1 && state.gameTime.getHours() < 16)
		{
			detectionValue *= 100;
		}
		detectionValue *= function->detectionWeight - 2 * state.difficulty;
		detectionValue /= 100;
		// Halved once for an owner allied to the aliens, otherwise once for one hostile to X-COM.
		if (owner->isRelatedTo(state.getAliens()) == Organisation::Relation::Allied ||
		    owner->isRelatedTo(state.getPlayer()) == Organisation::Relation::Hostile)
		{
			detectionValue /= 2;
		}
		if (owner->takenOver)
		{
			detectionValue /= 2;
		}
		if (!alien_spotted || randBoundsInclusive(state.rng, 0, 100) >= detectionValue - 10)
		{
			return;
		}
	}
	else
	{
		bool alien_spotted = false;
		for (auto &pair : current_crew)
		{
			if (pair.second == 0)
			{
				continue;
			}
			alien_spotted = true;
			break;
		}
		if (!alien_spotted)
		{
			return;
		}
	}
	ticksDetectionTimeOut = TICKS_DETECTION_TIMEOUT;
	// Aliens found inside an X-COM base's building raise the same alert as anywhere else. UFO2P
	// starts a base defence from exactly three places -- an infiltration UFO landing on the base,
	// a subversion UFO reaching a base the aliens already know, and a hostile organisation's
	// attack -- and detection is not one of them: FUN_0006f964 raises an ordinary incident in a
	// base building, not a base-defence mission. See docs/original-game/findings/base-defence.md.
	detected = true;
	state.totalScore.alienIncidents += ALIEN_INCIDENT_SCORE;
	state.weekScore.alienIncidents += ALIEN_INCIDENT_SCORE;

	fw().pushEvent(new GameBuildingEvent(GameEventType::AlienSpotted,
	                                     {&state, Building::getId(state, shared_from_this())}));
}

namespace
{
// Every species of the city alien table in its order, then any others in `crew`.
std::vector<StateRef<AgentType>> inSpeciesOrder(GameState &state,
                                                const std::map<StateRef<AgentType>, int> &crew)
{
	static const char *const SPECIES_ORDER[] = {
	    "AGENTTYPE_MULTIWORM_EGG",      "AGENTTYPE_BRAINSUCKER", "AGENTTYPE_MULTIWORM",
	    "AGENTTYPE_HYPERWORM",          "AGENTTYPE_CHRYSALIS",   "AGENTTYPE_ANTHROPOD",
	    "AGENTTYPE_SKELETOID",          "AGENTTYPE_SPITTER",     "AGENTTYPE_POPPER",
	    "AGENTTYPE_MEGASPAWN",          "AGENTTYPE_PSIMORPH",    "AGENTTYPE_QUEENSPAWN",
	    "AGENTTYPE_MICRONOID_AGGREGATE"};
	std::vector<StateRef<AgentType>> order;
	for (auto id : SPECIES_ORDER)
	{
		order.emplace_back(&state, id);
	}
	for (auto &pair : crew)
	{
		if (std::find(order.begin(), order.end(), pair.first) == order.end())
		{
			order.push_back(pair.first);
		}
	}
	return order;
}
} // namespace

void Building::alienGrowth(GameState &state)
{
	// FUN_0006f3a8 (UFO2P file 0xD1A4C). Species are processed in the city alien table order and
	// counts change in place, so aliens hatched earlier in the pass roll again later this hour
	// (an egg can become a multiworm, then hyperworms, then chrysalises).
	for (auto &type : inSpeciesOrder(state, current_crew))
	{
		auto it = current_crew.find(type);
		if (it == current_crew.end() || it->second <= 0)
		{
			continue;
		}
		int growth = 0;
		for (int i = 0; i < it->second; i++)
		{
			if (randBoundsInclusive(state.rng, 0, 100) < type->growthChance)
			{
				growth++;
			}
		}
		if (growth == 0)
		{
			continue;
		}
		// Growing aliens are removed and replaced by what they grow into, if anything.
		it->second -= growth;
		if (!type->growthOptions.empty())
		{
			// Only the chrysalis has a choice: one inclusive random(100) roll for the group;
			// a roll past every threshold takes the last option (poppers).
			auto option = std::prev(type->growthOptions.end());
			if (type->growthOptions.size() > 1)
			{
				int rand = randBoundsInclusive(state.rng, 0, 100);
				for (auto g = type->growthOptions.begin(); g != type->growthOptions.end(); g++)
				{
					if (rand < g->first)
					{
						option = g;
						break;
					}
				}
			}
			current_crew[option->second.first] += option->second.second * growth;
		}
		// Additionally, suckers apply infiltration here
		if (type->growthInfiltration > 0)
		{
			owner->infiltrationValue += growth * type->growthInfiltration *
			                            function->infiltrationSpeed * owner->infiltrationSpeed;
			if (owner->infiltrationValue > 200)
			{
				owner->infiltrationValue = 200;
			}
		}
	}
	// After the pass each queenspawn lays one egg, which waits until the next hour.
	StateRef<AgentType> queen = {&state, "AGENTTYPE_QUEENSPAWN"};
	auto queens = current_crew.find(queen);
	if (queens != current_crew.end() && queens->second > 0)
	{
		current_crew[{&state, "AGENTTYPE_MULTIWORM_EGG"}] += queens->second;
	}
	// Disable detection if no aliens are there
	detected = detected && hasAliens();
}

Vec2<int> Building::boundsCenter(const Rect<int> &bounds)
{
	// The original halves inclusive bounds; p1 is exclusive here.
	return (bounds.p0 + bounds.p1 - Vec2<int>{1, 1}) / 2;
}

std::vector<int> Building::rankNearbyIntact(const std::vector<Rect<int>> &bounds,
                                            const std::vector<bool> &intact, Vec2<int> origin,
                                            int maxDistance, int maxCount)
{
	// FUN_0006f5e4 (UFO2P file 0xD1C88): the first maxCount intact buildings in building order
	// whose centre lies strictly inside a +-maxDistance box (|dx| and |dy| < 15), not the nearest.
	std::vector<int> ranked;
	const auto n = std::min(bounds.size(), intact.size());
	for (size_t i = 0; i < n; i++)
	{
		if (maxCount >= 0 && static_cast<int>(ranked.size()) >= maxCount)
		{
			break;
		}
		if (!intact[i])
		{
			continue;
		}
		const auto center = boundsCenter(bounds[i]);
		const int dx = std::abs(center.x - origin.x);
		const int dy = std::abs(center.y - origin.y);
		if ((dx > 0 || dy > 0) && dx < maxDistance && dy < maxDistance)
		{
			ranked.push_back(static_cast<int>(i));
		}
	}
	return ranked;
}

StateRef<Building> Building::pickNearbyIntact(GameState &state, City &city, Vec2<int> origin)
{
	std::vector<StateRef<Building>> refs;
	std::vector<Rect<int>> bounds;
	std::vector<bool> intact;
	refs.reserve(city.buildings.size());
	bounds.reserve(city.buildings.size());
	intact.reserve(city.buildings.size());
	for (auto &building : city.buildings)
	{
		if (!building)
		{
			continue;
		}
		refs.push_back(building);
		bounds.push_back(building->bounds);
		intact.push_back(!building->isRuined());
	}
	const auto ranked = rankNearbyIntact(bounds, intact, origin);
	if (ranked.empty())
	{
		return {};
	}
	std::list<StateRef<Building>> candidates;
	for (int index : ranked)
	{
		candidates.push_back(refs[static_cast<size_t>(index)]);
	}
	return pickRandom(state.rng, candidates);
}

void Building::relocateAliens(GameState &state)
{
	// FUN_0006f738 (UFO2P file 0xD1DDC): every alien moves to one FUN_0006f5e4 neighbour, with no
	// chance roll and no minimum. A base there becomes known on random(100) < 5 x that species'
	// count, rolled per species.
	if (!hasAliens())
	{
		return;
	}
	auto bld = pickNearbyIntact(state, *city, boundsCenter(bounds));
	if (!bld)
	{
		return;
	}
	for (auto &e : current_crew)
	{
		if (e.second <= 0)
		{
			continue;
		}
		if (bld->base &&
		    Base::alienExposureRollSucceeds(randBoundsInclusive(state.rng, 0, 100), e.second))
		{
			bld->base->knownToAliens = true;
		}
		bld->current_crew[e.first] += e.second;
		e.second = 0;
	}
	detected = false;
}

void Building::depositAliens(GameState &state, const std::map<StateRef<AgentType>, int> &crew)
{
	// UFO2P FUN_0003a910 at 0x3ae7d: a building holds up to 100 of a species (FUN_0005fddc), and
	// its aliens get a chance to spread after each species that lands.
	static const int MAX_PER_SPECIES = 100;
	for (auto &type : inSpeciesOrder(state, crew))
	{
		const auto landing = crew.find(type);
		if (landing == crew.end() || landing->second <= 0)
		{
			continue;
		}
		current_crew[type] = std::min(current_crew[type] + landing->second, MAX_PER_SPECIES);
		alienMovement(state);
	}
}

void Building::alienMovement(GameState &state)
{
	if (!hasAliens())
	{
		return;
	}
	// FUN_0006f7f8 (UFO2P file 0xD1E9C), run every hour after growth and after each deposit.
	// One bonus roll is shared by every species: moving = count x (move% + bonus) / 100.
	const int bonus = randBoundsInclusive(state.rng, 0, 30);
	std::map<StateRef<AgentType>, int> moveAmounts;
	int totalMoveAmount = 0;
	for (auto &e : current_crew)
	{
		if (e.second <= 0)
		{
			continue;
		}
		int moveAmount = e.second * (e.first->movementPercent + bonus) / 100;
		if (moveAmount > 0)
		{
			moveAmounts[e.first] = moveAmount;
			totalMoveAmount += moveAmount;
		}
	}
	// Fewer than 3 movers never spread.
	if (totalMoveAmount < 3)
	{
		return;
	}
	auto bld = pickNearbyIntact(state, *city, boundsCenter(bounds));
	if (!bld)
	{
		return;
	}
	// Chance to move is 15 + 3 x movers, +20 when the owner of the building they are leaving
	// has been taken over or is allied (relation >= 75) to the aliens.
	int chance = 15 + 3 * totalMoveAmount;
	if (owner->takenOver || owner->isRelatedTo(state.getAliens()) == Organisation::Relation::Allied)
	{
		chance += 20;
	}
	if (randBoundsInclusive(state.rng, 0, 100) >= chance)
	{
		return;
	}
	for (auto &e : moveAmounts)
	{
		current_crew[e.first] -= e.second;
		bld->current_crew[e.first] += e.second;
	}
	if (bld->base)
	{
		// UFO2P FUN_0006f7f8 @ object-page file 0x5F7F7: aliens moving into a base's building
		// expose the base, at a moved-count x 5 roll -- and that is all they do. Neither this nor
		// FUN_0006f738 starts a base defence or deletes an unmanned base; the aliens now known to
		// be there are found like any others (detect), and the base is attacked only by the
		// UFO and organisation missions that target exposed bases.
		if (Base::alienExposureRollSucceeds(randBoundsInclusive(state.rng, 0, 100),
		                                    totalMoveAmount))
		{
			bld->base->knownToAliens = true;
		}
	}
}

void Building::underAttack(GameState &state, StateRef<Organisation> attacker)
{
	if (owner->isRelatedTo(attacker) == Organisation::Relation::Hostile)
	{
		// A destroyed building launches no defenders (upstream #1752)
		const bool alive = isAlive();
		std::list<StateRef<Vehicle>> toLaunch;
		for (auto &v : currentVehicles)
		{
			if (alive && v->owner == owner && v->canDefend())
			{
				toLaunch.push_back(v);
			}
		}
		for (auto &v : toLaunch)
		{
			v->setMission(state, VehicleMission::patrol(state, *v, true, 5));
		}
		if (timeOfLastAttackEvent + TICKS_ATTACK_EVENT_TIMEOUT < state.gameTime.getTicks())
		{
			timeOfLastAttackEvent = state.gameTime.getTicks();
			fw().pushEvent(new GameBuildingEvent(GameEventType::BuildingAttacked,
			                                     {&state, shared_from_this()}, attacker));
		}
	}
}

void Building::collapse(GameState &state)
{
	std::list<sp<Scenery>> sceneryToCollapse;
	for (auto &p : buildingParts)
	{
		auto tile = city->map->getTile(p);
		if (tile->presentScenery)
		{
			sceneryToCollapse.push_back(tile->presentScenery);
		}
	}
	for (auto &s : sceneryToCollapse)
	{
		s->collapse(state);
	}
}

void Building::buildingPartChange(GameState &state, Vec3<int> part, bool intact)
{
	// Base dies when no building-part tiles remain (isAlive). Crew die when quarters are gone.
	if (intact)
	{
		buildingParts.insert(part);
	}
	else
	{
		buildingParts.erase(part);
		if (buildingParts.find(crewQuarters) == buildingParts.end())
		{
			// Copy the list before iterating since die() modifies currentAgents
			auto agentsCopy = currentAgents;
			for (auto agent : agentsCopy)
			{
				agent->die(state, true);
			}
		}
		if (isRuined())
		{
			// FUN_00070acc clears the crew of every ruin it meets.
			current_crew.clear();
			detected = false;
		}
		if (!isAlive())
		{
			if (base)
			{
				base->die(state, true);
			}
		}
	}
}

void Building::decreasePendingInvestigatorCount(GameState &state)
{
	--this->pendingInvestigatorCount;
	if (this->pendingInvestigatorCount == 0)
	{
		fw().pushEvent(new GameBuildingEvent(GameEventType::CommenceInvestigation,
		                                     {&state, shared_from_this()}));
	}
	else if (this->pendingInvestigatorCount < 0) // shouldn't happen
	{
		LogError("Building investigate count < 0?");
		this->pendingInvestigatorCount = 0;
	}
}

int Building::getAverageConstitution() const
{
	int totalConst = 0;
	unsigned relevantTiles = 0;
	for (const auto &p : buildingParts)
	{
		const auto tile = city->map->getTile(p);
		if (tile && tile->presentScenery && tile->presentScenery->type->isBuildingPart)
		{
			totalConst += tile->presentScenery->type->constitution;
			relevantTiles++;
		}
	}
	return (relevantTiles > 0) ? totalConst / relevantTiles : 0;
}

bool Building::occupied() const
{
	if (!this->currentAgents.empty())
	{
		return true;
	}
	if (!this->currentVehicles.empty())
	{
		for (auto &v : this->currentVehicles)
		{
			if (!v->currentAgents.empty())
			{
				return true;
			}
		}
	}
	return false;
}

bool Building::isAlive() const { return countActiveTiles() > 0; }

bool Building::isRuined() const
{
	// UFO2P FUN_00070acc: only general tiles count, and damaged ones count at their own value.
	if (!city || !city->map)
	{
		return false;
	}
	int value = 0;
	for (int z = 0; z < city->size.z; z++)
	{
		for (int y = bounds.p0.y; y < bounds.p1.y; y++)
		{
			for (int x = bounds.p0.x; x < bounds.p1.x; x++)
			{
				const auto &scenery = city->map->getTile(x, y, z)->presentScenery;
				if (scenery && scenery->type->tile_type == SceneryTileType::TileType::General)
				{
					value += scenery->type->value;
				}
			}
		}
	}
	return value * 10 < originalValue;
}

bool Building::isAlienTarget(GameState &state) const
{
	return state.getAliens()->isRelatedTo(owner) != Organisation::Relation::Allied &&
	       !owner->takenOver && !isRuined();
}

} // namespace OpenApoc
