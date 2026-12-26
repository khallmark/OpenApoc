#include "game/state/shared/organisation.h"
#include "framework/configfile.h"
#include "framework/framework.h"
#include "game/state/city/base.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/gameevent.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/baselayout.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/rules/city/vehicletype.h"
#include "library/strings.h"
#include "library/vec.h"
#include "library/xorshift.h"
#include <algorithm>

// Uncomment to turn off org missions
// #define DEBUG_TURN_OFF_ORG_MISSIONS

namespace OpenApoc
{

static void settleMarketPurchase(Organisation &seller, StateRef<Organisation> buyer, int count,
                                 int price)
{
	const int total = count * price;
	buyer->balance -= total;
	if (seller.id != buyer.id)
	{
		seller.balance += total;
	}
}

int Organisation::guardCountFromRoll(int averageGuards, int rollInclusive0to50)
{
	// FUN_000aec70 @ VA 0xAEC70 / file 0x101314 (on-disk MOV EAX,0x32 @ 0x111373).
	const int roll = std::max(0, std::min(50, rollInclusive0to50));
	const int count = (std::max(0, averageGuards) * (roll + 75)) / 100;
	return count > 20 ? 20 : count;
}

int Organisation::getGuardCount(GameState &state) const
{
	return guardCountFromRoll(average_guards, randBoundsInclusive(state.rng, 0, 50));
}

int Organisation::raidManpower(int quantity, int averageGuards)
{
	const int q = std::max(0, quantity);
	const int g = std::max(0, averageGuards);
	return (q / 100) * g * g;
}

Organisation::RaidManpowerBucket
Organisation::raidManpowerBucket(int attackerStrength, int defenderStrength, bool attackerIsMegapol)
{
	if (attackerStrength < defenderStrength)
	{
		return RaidManpowerBucket::Low;
	}
	if (defenderStrength * 2 < attackerStrength && !attackerIsMegapol)
	{
		return RaidManpowerBucket::High;
	}
	return RaidManpowerBucket::Normal;
}

StateRef<Building> Organisation::pickRandomBuilding(GameState &state, StateRef<City> city) const
{
	std::list<StateRef<Building>> ownedBuildingsList;
	for (const auto &b : buildings)
	{
		if (b->city == city)
		{
			ownedBuildingsList.push_back(b);
		}
	}
	return (ownedBuildingsList.empty()) ? nullptr : pickRandom(state.rng, ownedBuildingsList);
}

void Organisation::takeOver(GameState &state, bool forced)
{
	// FUN_0006fd9c: inclusive random(100) < infiltration - 100; impossible at 100 or below.
	if (!forced && randBoundsInclusive(state.rng, 0, 100) >= infiltrationValue - 100)
	{
		return;
	}
	takenOver = true;
	militarized = true;
	infiltrationValue = 200;
	StateRef<Organisation> org = {&state, id};
	establishRelation(state.getPlayer(), -100.0f);
	state.getPlayer()->establishRelation(org, -100.0f);
	establishRelation(state.getAliens(), 100.0f);
	state.getAliens()->establishRelation(org, 100.0f);
	for (auto &pair : state.organisations)
	{
		if (pair.second->id == id || !pair.second->takenOver)
		{
			continue;
		}
		establishRelation({&state, pair.first}, 90.0f);
		pair.second->establishRelation(org, 90.0f);
	}
	auto event = new GameOrganisationEvent(GameEventType::AlienTakeover, {&state, id});
	fw().pushEvent(event);
}

void Organisation::breakWithAliens(GameState &state)
{
	// UFO2P FUN_000b32ac at 0xb334e
	const auto player = state.getPlayer();
	const auto aliens = state.getAliens();
	takenOver = false;
	infiltrationValue = 0;
	adjustRelationTo(state, player, 100.0f - getRelationTo(player));
	// Other organisations react to a change of -50.
	adjustRelationTo(state, aliens, -50.0f, true);
	current_relations[aliens] = -100.0f;
}

Organisation::PurchaseResult
Organisation::canPurchaseFrom(GameState &state, const StateRef<Building> &buyer, bool vehicle) const
{
	// Step 01: Check if org likes buyer
	if (isRelatedTo(buyer->owner) == Relation::Hostile)
	{
		return PurchaseResult::OrgHostile;
	}
	// Step 02: Check if org has buildings in buyer's city
	if (!getPurchaseBuilding(state, buyer))
	{
		return PurchaseResult::OrgHasNoBuildings;
	}
	// Step 03: Checks for cargo delivery
	if (!vehicle)
	{
		// Step 03.01: Find out who provides transportation services
		std::list<StateRef<Organisation>> ferryCompanies;
		for (auto &o : state.organisations)
		{
			if (o.second->providesTransportationServices)
			{
				ferryCompanies.emplace_back(&state, o.first);
			}
		}
		// Step 03.02: Check if a ferry provider exists that likes us both
		if (config().getBool("OpenApoc.NewFeature.FerryChecksRelationshipWhenBuying"))
		{
			// Clear those that don't like either
			for (auto it = ferryCompanies.begin(); it != ferryCompanies.end();)
			{
				if ((*it)->isRelatedTo({&state, id}) == Relation::Hostile ||
				    (*it)->isRelatedTo(buyer->owner) == Relation::Hostile)
				{
					it = ferryCompanies.erase(it);
				}
				else
				{
					it++;
				}
			}
			if (ferryCompanies.empty())
			{
				return PurchaseResult::TranportHostile;
			}
		}
		// Step 03.03: Check if ferry provider has free ferries
		if (config().getBool("OpenApoc.NewFeature.CallExistingFerry"))
		{
			bool ferryFound = false;
			for (auto &o : ferryCompanies)
			{
				for (auto &v : state.vehicles)
				{
					if (v.second->owner != o || !v.second->type->provideFreightCargo ||
					    !v.second->missions.empty())
					{
						continue;
					}
					ferryFound = true;
					break;
				}
			}
			if (!ferryFound)
			{
				return PurchaseResult::NoTransportAvailable;
			}
		}
	}
	return PurchaseResult::OK;
}

StateRef<Building> Organisation::getPurchaseBuilding(GameState &state,
                                                     const StateRef<Building> &buyer) const
{
	std::list<StateRef<Building>> purchaseBuildings;
	for (auto &b : buildings)
	{
		if (b->city == buyer->city && b != buyer && b->isAlive())
		{
			purchaseBuildings.push_back(b);
		}
	}
	if (purchaseBuildings.empty())
	{
		return nullptr;
	}
	else
	{
		// Prioritize building with cargo already bound to this buyer
		for (auto &b : purchaseBuildings)
		{
			for (auto &c : b->cargo)
			{
				if (c.destination == buyer)
				{
					return b;
				}
			}
		}
		return pickRandom(state.rng, purchaseBuildings);
	}
}

void Organisation::purchase(GameState &state, const StateRef<Building> &buyer,
                            StateRef<VEquipmentType> vehicleEquipment, int count)
{
	int price = 0;
	if (state.economy.find(vehicleEquipment.id) == state.economy.end())
	{
		LogError("Economy not found for {0}: How are we buying it then!?", vehicleEquipment.id);
	}
	else
	{
		auto &economy = state.economy[vehicleEquipment.id];
		price = economy.currentPrice;
		if (buyer->owner == state.getPlayer())
		{
			economy.currentStock -= count;
			if (economy.currentStock < 0)
			{
				LogInfo("Economy went into negative stock for {0}: Was it because we used economy "
				        "to transfer?",
				        vehicleEquipment.id);
			}
		}
	}

	// Expecting to be able to purchase
	auto building = buyer->owner->id == id ? buyer : getPurchaseBuilding(state, buyer);
	building->cargo.emplace_back(state, vehicleEquipment, count, price,
	                             StateRef<Organisation>{&state, id}, buyer);
	LogWarning("PURCHASE: {0} bought {1}x{2} at {3} to {4} ", buyer->owner.id, count,
	           vehicleEquipment.id, building.id, buyer.id);
	settleMarketPurchase(*this, buyer->owner, count, price);
}

void Organisation::purchase(GameState &state, const StateRef<Building> &buyer,
                            StateRef<VAmmoType> vehicleAmmo, int count)
{
	int price = 0;
	if (state.economy.find(vehicleAmmo.id) == state.economy.end())
	{
		LogError("Economy not found for {0}: How are we buying it then!?", vehicleAmmo.id);
	}
	else
	{
		auto &economy = state.economy[vehicleAmmo.id];
		price = economy.currentPrice;
		if (buyer->owner == state.getPlayer())
		{
			economy.currentStock -= count;
			if (economy.currentStock < 0)
			{
				LogInfo("Economy went into negative stock for {0}: Was it because we used economy "
				        "to transfer?",
				        vehicleAmmo.id);
			}
		}
	}

	// Expecting to be able to purchase
	auto building = buyer->owner->id == id ? buyer : getPurchaseBuilding(state, buyer);
	building->cargo.emplace_back(state, vehicleAmmo, count, price,
	                             StateRef<Organisation>{&state, id}, buyer);
	LogWarning("PURCHASE: {0} bought {1}x{2} at {3} to {4} ", buyer->owner.id, count,
	           vehicleAmmo.id, building.id, buyer.id);
	settleMarketPurchase(*this, buyer->owner, count, price);
}

void Organisation::purchase(GameState &state, const StateRef<Building> &buyer,
                            StateRef<AEquipmentType> agentEquipment, int count)
{
	int price = 0;
	if (state.economy.find(agentEquipment.id) == state.economy.end())
	{
		LogError("Economy not found for {0}: How are we buying it then!?", agentEquipment.id);
	}
	else
	{
		auto &economy = state.economy[agentEquipment.id];
		price = economy.currentPrice;
		if (buyer->owner == state.getPlayer())
		{
			economy.currentStock -= count;
			if (economy.currentStock < 0)
			{
				LogInfo("Economy went into negative stock for {0}: Was it because we used economy "
				        "to transfer?",
				        agentEquipment.id);
			}
		}
	}

	// Expecting to be able to purchase
	auto building = buyer->owner->id == id ? buyer : getPurchaseBuilding(state, buyer);
	building->cargo.emplace_back(
	    state, agentEquipment,
	    count * (agentEquipment->type == AEquipmentType::Type::Ammo ? agentEquipment->max_ammo : 1),
	    price, StateRef<Organisation>{&state, id}, buyer);
	LogWarning("PURCHASE: {0} bought {1}x{2} at {3} to {4} ", buyer->owner.id, count,
	           agentEquipment.id, building.id, buyer.id);
	settleMarketPurchase(*this, buyer->owner, count, price);
}

void Organisation::purchase(GameState &state, const StateRef<Building> &buyer,
                            StateRef<VehicleType> vehicleType, int count)
{
	int price = 0;
	if (state.economy.find(vehicleType.id) == state.economy.end())
	{
		LogError("Economy not found for {0}: How are we buying it then!?", vehicleType.id);
	}
	else
	{
		auto &economy = state.economy[vehicleType.id];
		price = economy.currentPrice;
		if (buyer->owner == state.getPlayer())
		{
			economy.currentStock -= count;
			if (economy.currentStock < 0)
			{
				LogError("Economy went into negative stock for {0}: How the hell?", vehicleType.id);
			}
		}
	}
	// Expecting to be able to purchase
	auto building = buyer->owner->id == id ? buyer : getPurchaseBuilding(state, buyer);
	for (int i = 0; i < count; i++)
	{
		auto v = building->city->placeVehicle(state, vehicleType, buyer->owner, building);
		v->homeBuilding = buyer;
		v->setMission(state, VehicleMission::gotoBuilding(state, *v));
	}
	LogWarning("PURCHASE: {0} bought {1}x{2} at {3} to {4} ", buyer->owner.id, count,
	           vehicleType.id, building.id, buyer.id);
	settleMarketPurchase(*this, buyer->owner, count, price);
}

void Organisation::setRaidMissions(GameState &state, StateRef<City> city)
{
	OrganisationRaid &rules = state.organisation_raid_rules;

	std::list<StateRef<Building>> ownedBuildingsList;
	for (const auto &b : buildings)
	{
		if (b->city == city)
		{
			ownedBuildingsList.push_back(b);
		}
	}

	for (const auto &org : state.organisations)
	{
		const StateRef<Organisation> otherOrg{&state, org.first};
		if (isRelatedTo(otherOrg) == Relation::Hostile)
		{
			StateRef<Building> sourceBuilding;
			if (!ownedBuildingsList.empty())
			{
				sourceBuilding = pickRandom(state.rng, ownedBuildingsList);
			}

			if (raidRelationPressure(otherOrg) >
			    randBoundsInclusive(state.rng, 0, rules.nextRaidTimer))
			{
				rules.nextRaidTimer = 80 - 2 * state.difficulty;

				const StateRef<Building> targetBuilding = otherOrg->pickRandomBuilding(state, city);
				if (!targetBuilding)
				{
					continue;
				}

				const uint64_t missionTime =
				    state.gameTime.getTicks() + randBoundsInclusive(state.rng, 50, 1250) *
				                                    static_cast<uint64_t>(TICKS_PER_MINUTE);

				// FUN_00092060 @ file 0xE4704: (workforce/100)*avg², or
				// (raiding_strength/100)*avg² when FUN_00091f70 returns -1 twice.
				const int attacker = raidManpower(sourceBuilding ? sourceBuilding->currentWorkforce
				                                                 : raidingStrength,
				                                  average_guards);
				const int defender =
				    raidManpower(targetBuilding->currentWorkforce, otherOrg->average_guards);
				const auto bucket =
				    raidManpowerBucket(attacker, defender, exeOrgIndex == EXE_ORG_INDEX_MEGAPOL);

				auto &raidMissionChance = rules.neutral_low_manpower;
				if (bucket == RaidManpowerBucket::High)
				{
					raidMissionChance =
					    (militarized) ? rules.military_high_manpower : rules.neutral_high_manpower;
				}
				else if (bucket == RaidManpowerBucket::Normal)
				{
					raidMissionChance =
					    (militarized) ? rules.military_normal : rules.neutral_normal;
				}
				else if (militarized)
				{
					raidMissionChance = rules.military_low_manpower;
				}

				const OrganisationRaid::Type mission =
				    probabilityMapRandomizer(state.rng, raidMissionChance);

				if (mission != OrganisationRaid::Type::None)
				{
					raid_missions[city].emplace_back(missionTime, mission, targetBuilding);
				}
			}
			else
			{
				// timer didn't trigger, increase the chance
				rules.nextRaidTimer--;
			}
		}
	}
}

void Organisation::updateMissions(
    GameState &state, const std::vector<std::pair<UString, sp<Vehicle>>> &rescueCandidates)
{
	if (state.getPlayer().id == id)
	{
		return;
	}
	StateRef<Organisation> currentOrg{&state, id};
	auto &raidMissions = raid_missions[state.current_city];
	auto it = raidMissions.begin();
	while (it != raidMissions.end())
	{
		if (it->time < state.gameTime.getTicks())
		{
			// Raid missions are one-time only, erase if triggered
			it->execute(state, state.current_city, currentOrg);
			it = raidMissions.erase(it);
		}
		else
		{
			++it;
		}
	}
#ifdef DEBUG_TURN_OFF_ORG_MISSIONS
	return;
#endif
	for (auto &m : recurring_missions[state.current_city])
	{
		if (m.time <= state.gameTime.getTicks())
		{
			m.execute(state, state.current_city, currentOrg);
		}
	}
	// Nothing anywhere to recover: skip the rescue scan. It used to walk every vehicle in the
	// world several times per organisation per update, which with ~560 vehicles and 27
	// organisations was a sixth of a busy city's frame.
	if (rescueCandidates.empty())
	{
		return;
	}
	// Find all idle rescue-capable craft
	std::vector<StateRef<Vehicle>> rescueTransports;
	for (auto &v : state.vehicles)
	{
		if (v.second->owner.id == id && v.second->missions.empty() &&
		    v.second->type->canRescueCrashed)
		{
			rescueTransports.emplace_back(&state, v.first);
		}
	}
	if (rescueTransports.empty())
	{
		return;
	}
	// Victims already claimed by a RecoverVehicle mission, so two rescuers already dispatched
	// (or dispatched earlier in this loop) never chase the same target
	std::set<UString> claimedVictims;
	for (auto &r : state.vehicles)
	{
		for (auto &m : r.second->missions)
		{
			if (m.type == VehicleMission::MissionType::RecoverVehicle)
			{
				claimedVictims.insert(m.targetVehicle.id);
			}
		}
	}
	// Dispatch every idle rescue craft this call, instead of just the first one
	for (auto &rescueTransport : rescueTransports)
	{
		StateRef<Vehicle> target;
		// Rescue owned
		for (auto &v : rescueCandidates)
		{
			if (v.second->city == rescueTransport->city && v.second->owner.id == id &&
			    claimedVictims.find(v.first) == claimedVictims.end() &&
			    VehicleMission::canRecoverVehicle(state, *rescueTransport, *v.second))
			{
				target = {&state, v.first};
				break;
			}
		}
		// Rescue allies but not aliens
		if (!target)
		{
			for (auto &v : rescueCandidates)
			{
				if (v.second->city == rescueTransport->city &&
				    v.second->owner != state.getAliens() && v.second->owner.id != id &&
				    isRelatedTo(v.second->owner) == Relation::Allied &&
				    claimedVictims.find(v.first) == claimedVictims.end() &&
				    VehicleMission::canRecoverVehicle(state, *rescueTransport, *v.second))
				{
					target = {&state, v.first};
					break;
				}
			}
		}
		if (target)
		{
			rescueTransport->setMission(
			    state, VehicleMission::recoverVehicle(state, *rescueTransport, target));
			rescueTransport->addMission(
			    state, VehicleMission::gotoBuilding(state, *rescueTransport), true);
			claimedVictims.insert(target.id);
		}
	}
}

void Organisation::updateHirableAgents(GameState &state)
{
	if (hirableAgentTypes.empty())
	{
		return;
	}
	StateRef<Building> hireeLocation;
	if (state.getCivilian().id == this->id)
	{
		std::vector<StateRef<Building>> buildingsWithoutBases;
		for (auto &b : state.cities["CITYMAP_HUMAN"]->buildings)
		{
			if (!b->base_layout)
				buildingsWithoutBases.emplace_back(b);
		}
		if (buildingsWithoutBases.empty())
		{
			LogError("Cannot spawn new hirable agent - No building without base?");
		}
		hireeLocation = pickRandom(state.rng, buildingsWithoutBases);
	}
	else
	{
		if (buildings.empty())
		{
			LogDebug("Organization {0} has no buildings. No agents generated.", this->name);
			return;
		}
		hireeLocation = pickRandom(state.rng, buildings);
	}
	std::set<sp<Agent>> agentsToRemove;
	for (auto &a : state.agents)
	{
		if (a.second->owner.id == this->id &&
		    hirableAgentTypes.find(a.second->type) != hirableAgentTypes.end())
		{
			if (randBoundsExclusive(state.rng, 0, 100) < CHANGE_HIREE_GONE)
			{
				agentsToRemove.insert(a.second);
			}
		}
	}
	for (auto &a : agentsToRemove)
	{
		a->die(state, true);
		a->handleDeath(state);
	}
	for (auto &entry : hirableAgentTypes)
	{
		int newAgentsCount{0};
		auto orgRelationToPlayer = this->isRelatedTo(state.getPlayer());
		if (orgRelationToPlayer != Relation::Hostile)
		{
			const float relationToXcom = this->getRelationTo(state.getPlayer());
			float chanceForNewAgent{0.0f};
			if (relationToXcom < 0.0f)
			{
				chanceForNewAgent = (50.0f + relationToXcom) * 0.5f;
			}
			else
			{
				chanceForNewAgent = 25.0f + relationToXcom;
			}
			for (int i = 0; i < entry.second.second; i++)
			{
				const auto versusRoll = static_cast<float>(randBoundsInclusive(state.rng, 0, 100));
				if (versusRoll <= chanceForNewAgent)
				{
					newAgentsCount++;
				}
			}
		}
		for (int i = 0; i < newAgentsCount; i++)
		{
			auto a = state.agent_generator.createAgent(state, {&state, id}, entry.first);
			// Strip them of default equipment
			while (!a->equipment.empty())
			{
				a->removeEquipment(state, a->equipment.front());
			}
			a->homeBuilding = hireeLocation;
			a->city = hireeLocation->city;
			a->enterBuilding(state, hireeLocation);
		}
	}
}

void Organisation::updateInfiltration(GameState &state)
{
	StateRef<Organisation> org = {&state, id};
	// UFO2P FUN_0007fcc0 @ VA 0x7FCC0 / file 0xD2364 (ISO non-4 CRC 0x4749ffc1), hourly
	// from the city clock (callers file 0xAD2A4 / 0xAD514). Loop ecx 0..0x1A (27 orgs);
	// civilian is index 27 and is not updated. X-COM and Alien orgs are in the loop.
	if (org == state.getCivilian())
	{
		return;
	}

	if (org->takenOver)
	{
		org->infiltrationValue = 200;
		return;
	}

	// Divisor is 42 − ([0x10C9A] >> 16). That high word is difficulty 0..4
	// (writers at file 0xC4DA8 store 0/1/2/3/4 at obj2+0x10C9C). 4-build
	// FUN at file 0xD21EC is `42 - word[0x10C9C]`.
	int divizor = 42 - state.difficulty;

	int infiltrationModifier = 0;
	for (auto &b : buildings)
	{
		int infiltrationBuilding = 0;
		for (auto alien : b->current_crew)
		{
			infiltrationBuilding += alien.second * alien.first->infiltrationSpeed;
		}
		infiltrationBuilding *= b->function->infiltrationSpeed * org->infiltrationSpeed;
		infiltrationModifier += infiltrationBuilding;
	}
	infiltrationModifier /= divizor;
	org->infiltrationValue += infiltrationModifier;
	if (state.gameTime.getHours() % 2)
	{
		org->infiltrationValue--;
	}
	org->infiltrationValue = clamp(org->infiltrationValue, 0, 200);
}

int Organisation::infiltrationDisplayPercent(int rawValue) { return clamp(rawValue / 2, 0, 100); }

int Organisation::getInfiltrationDisplayPercent() const
{
	return infiltrationDisplayPercent(infiltrationValue);
}

bool Organisation::militarizedFromType(int organizationType)
{
	return organizationType == 1 || organizationType == 3;
}

float Organisation::raidRelationPressure(const StateRef<Organisation> &other) const
{
	// The raid rule reads the DAILY snapshot taken by updateRelations(), before it is retaken
	// (docs/original-game/parity-guide.md, O1). That snapshot is previous_relations;
	// long_term_relations is the event-gated value set by establishRelation().
	const auto snapIt = previous_relations.find(other);
	const auto curIt = current_relations.find(other);
	const float snapshot = (snapIt == previous_relations.end()) ? 0.0f : snapIt->second;
	const float current = (curIt == current_relations.end()) ? 0.0f : curIt->second;
	return std::max(1.0f, snapshot - current);
}

float Organisation::updateRelations(StateRef<Organisation> &playerOrg)
{
	float playerRelationshipDelta = 0.0;
	for (auto &pair : current_relations)
	{
		float &previous_value = previous_relations[pair.first];

		if (pair.first == playerOrg)
		{
			playerRelationshipDelta = pair.second - previous_value;
		}
		previous_value = pair.second;
	}
	return playerRelationshipDelta;
}

void Organisation::updateDailyInfiltrationHistory()
{
	infiltrationHistory.push_front(this->infiltrationValue);
}

void Organisation::updateTakeOver(GameState &state, unsigned int ticks)
{
	ticksTakeOverAttemptAccumulated += ticks;
	while (ticksTakeOverAttemptAccumulated >= TICKS_PER_TAKEOVER_ATTEMPT)
	{
		ticksTakeOverAttemptAccumulated -= TICKS_PER_TAKEOVER_ATTEMPT;
		takeOver(state);
	}
}

void Organisation::updateVehicleAgentPark(GameState &state)
{
	// Check that org owns a building
	bool found = false;
	for (auto &b : buildings)
	{
		if (b->city.id != "CITYMAP_HUMAN")
		{
			continue;
		}
		found = true;
		break;
	}
	if (!found)
	{
		return;
	}

	// if (agentPark > 0)
	//{
	//	int countAgents = 0;
	//	for (auto &a : state.agents)
	//	{
	//		if (a.second->owner.id == id)
	//		{
	//			countAgents++;
	//		}
	//	}
	//	std::list<sp<Building>> buildingsRandomizer;
	//	for (auto &b : state.cities["CITYMAP_HUMAN"]->buildings)
	//	{
	//		if (b->owner.id != id)
	//		{
	//			continue;
	//		}
	//		buildingsRandomizer.push_back(b.getSp());
	//	}
	//	sp<Building> building = pickRandom(state.rng, buildingsRandomizer);
	//	while (countAgents < agentPark)
	//	{
	//		auto agent = state.agent_generator.createAgent(state, {&state, id},
	//		                                               {&state, "AGENTTYPE_BUILDING_SECURITY"});
	//		agent->homeBuilding = {&state, building};
	//		agent->city = agent->homeBuilding->city;
	//		agent->enterBuilding(state, agent->homeBuilding);

	//		countAgents++;
	//	}
	//}

	const bool useSpawnTable = !state.vehicleParkSpawnTable.empty();
	for (auto &entry : vehiclePark)
	{
		if (policeStock.count(entry.first))
			continue;
		// Passenger trips allocate their own vehicle, not a daily fleet purchase.
		if (providesTransportationServices &&
		    (entry.first.id == "VEHICLETYPE_AUTOTAXI" || entry.first.id == "VEHICLETYPE_AIRTAXI"))
			continue;
		int countVehicles = 0;
		for (auto &v : state.vehicles)
		{
			if (v.second->owner.id == id && v.second->type == entry.first && !v.second->isDead() &&
			    !v.second->ambientTraffic)
			{
				countVehicles++;
			}
		}
		bool spaceLiner = false;
		for (auto m : recurring_missions[{&state, "CITYMAP_HUMAN"}])
		{
			if (m.pattern.target == MissionPattern::Target::ArriveFromSpace ||
			    m.pattern.target == MissionPattern::Target::DepartToSpace)
			{
				if (m.pattern.allowedTypes.find(entry.first) != m.pattern.allowedTypes.end())
				{
					spaceLiner = true;
					break;
				}
			}
		}
		const bool spawnPoolType = useSpawnTable && isParkSpawnType(state, entry.first);
		while (countVehicles < entry.second && !spawnPoolType)
		{
			int price = 0;
			auto economyIt = state.economy.find(entry.first.id);
			if (economyIt != state.economy.end())
			{
				price = economyIt->second.currentPrice;
			}
			if (price > 0 && balance < price)
			{
				break;
			}

			std::list<StateRef<Building>> buildingsRandomizer;

			if (spaceLiner)
			{
				buildingsRandomizer = state.cities["CITYMAP_HUMAN"]->spaceports;
			}
			else
			{
				for (auto &b : buildings)
				{
					if (b->city.id != "CITYMAP_HUMAN")
					{
						continue;
					}
					// Aim for at least 8 vehicles per building
					for (auto i = 0; i <= std::max(0, 8 - (int)b->currentVehicles.size()); i++)
					{
						buildingsRandomizer.emplace_back(b);
					}
				}
			}

			StateRef<Building> building = pickRandom(state.rng, buildingsRandomizer);

			auto v = building->city->placeVehicle(state, entry.first, {&state, id}, building);
			v->homeBuilding = {&state, building};
			if (price > 0)
			{
				balance -= price;
			}

			countVehicles++;
		}
		while (countVehicles > entry.second && !spaceLiner)
		{
			sp<Vehicle> surplus;
			for (auto &v : state.vehicles)
			{
				if (v.second->owner.id == id && v.second->type == entry.first &&
				    v.second->missions.empty() && v.second->currentAgents.empty() &&
				    !v.second->crashed && !v.second->isDead())
				{
					surplus = v.second;
					break;
				}
			}
			if (!surplus)
			{
				break;
			}
			int price = 0;
			auto economyIt = state.economy.find(entry.first.id);
			if (economyIt != state.economy.end())
			{
				price = economyIt->second.currentPrice;
			}
			if (price > 0)
			{
				balance += price;
			}
			surplus->die(state, true);
			countVehicles--;
		}
	}
	if (useSpawnTable)
	{
		buyFromParkSpawnTable(state);
	}
}

int Organisation::parkHostileWeight(GameState &state) const
{
	int hostile = 0;
	for (auto &orgPair : state.organisations)
	{
		if (!orgPair.second || orgPair.second.get() == this || orgPair.second->exeOrgIndex == 1)
		{
			continue;
		}
		if (getRelationTo({&state, orgPair.first}) < -49.0f)
		{
			hostile += 2;
		}
	}
	return hostile;
}

int Organisation::parkPurchaseBudget(GameState &state) const
{
	return (balance * (parkHostileWeight(state) + parkBudgetWeight)) / 100;
}

bool Organisation::isParkSpawnType(const GameState &state, const StateRef<VehicleType> &type)
{
	for (auto &entry : state.vehicleParkSpawnTable)
	{
		if (entry == type)
		{
			return true;
		}
	}
	return false;
}

void Organisation::buyFromParkSpawnTable(GameState &state)
{
	if (state.vehicleParkSpawnTable.size() < 20 || exeOrgIndex < 2 || exeOrgIndex >= 27)
	{
		return;
	}
	int budget = parkPurchaseBudget(state);
	if (budget <= 0)
	{
		return;
	}
	balance -= budget;
	const int poolOffset = (exeOrgIndex == 3) ? 20 : 0;
	std::list<StateRef<Building>> buildingsRandomizer;
	for (auto &b : buildings)
	{
		if (b->city.id != "CITYMAP_HUMAN")
		{
			continue;
		}
		for (auto i = 0; i <= std::max(0, 8 - (int)b->currentVehicles.size()); i++)
		{
			buildingsRandomizer.emplace_back(b);
		}
	}
	if (buildingsRandomizer.empty())
	{
		balance += budget;
		return;
	}
	for (int t = 0; t < 50; t++)
	{
		const int idx = randBoundsInclusive(state.rng, 0, 19) + poolOffset;
		if (idx < 0 || idx >= static_cast<int>(state.vehicleParkSpawnTable.size()))
		{
			continue;
		}
		const auto type = state.vehicleParkSpawnTable[idx];
		if (!type)
		{
			continue;
		}
		auto stock = policeStock.find(type);
		if (stock != policeStock.end() && !pendingPolice.count(type))
			continue; // New game supplies a fixed stock before the first dispatch.
		int owned = stock == policeStock.end() ? 0 : stock->second;
		for (auto &v : state.vehicles)
		{
			if (v.second->owner.id == id && v.second->type == type && !v.second->isDead() &&
			    !v.second->ambientTraffic)
			{
				owned++;
			}
		}
		int cap = 0;
		auto capIt = state.vehicleParkSpawnCap.find(type.id);
		if (capIt != state.vehicleParkSpawnCap.end())
		{
			cap = capIt->second;
		}
		if (owned >= cap)
		{
			continue;
		}
		int price = 0;
		auto economyIt = state.economy.find(type.id);
		if (economyIt != state.economy.end())
		{
			price = economyIt->second.currentPrice;
		}
		if (price <= 0 || price > budget)
		{
			continue;
		}
		if (stock != policeStock.end())
		{
			stock->second++;
			budget -= price;
			continue;
		}
		StateRef<Building> building = pickRandom(state.rng, buildingsRandomizer);
		auto v = building->city->placeVehicle(state, type, {&state, id}, building);
		if (!v)
		{
			continue;
		}
		v->homeBuilding = {&state, building};
		budget -= price;
	}
	balance += budget;
}

float Organisation::getRelationTo(const StateRef<Organisation> &other) const
{
	if (other == this)
	{
		// Assume maximum relations
		return 100.0f;
	}
	float x;

	auto it = this->current_relations.find(other);
	if (it == this->current_relations.end())
	{
		x = 0;
	}
	else
	{
		x = it->second;
	}
	return x;
}

void Organisation::adjustRelationTo(GameState &state, StateRef<Organisation> other, float value,
                                    bool applyReputationRipple)
{
	// UFO2P.EXE file 0xC2194. Relations are whole numbers and every division truncates.
	const StateRef<Organisation> thisOrg{&state, id};
	const StateRef<Organisation> player = state.getPlayer();
	const int delta = (int)value;
	// Neither the Cult nor a taken-over organisation changes its mind about the Aliens
	const auto isFixed = [&](const StateRef<Organisation> &org)
	{ return other == state.getAliens() && (org.id == "ORG_CULT_OF_SIRIUS" || org->takenOver); };

	// X-COM has no view of its own, only the mirror below
	if (thisOrg != player && thisOrg != other && !isFixed(thisOrg))
	{
		current_relations[other] = clamp((int)getRelationTo(other) + delta, -100, 100);

		// Third parties react in proportion to how much they like us, and half as much if they
		// dislike us. The ripple uses the requested delta, not what was left after clamping. It
		// never runs in the alien dimension or mid-battle.
		if (applyReputationRipple && !state.current_battle &&
		    state.current_city.id != "CITYMAP_ALIEN")
		{
			for (auto &pair : state.organisations)
			{
				StateRef<Organisation> k{&state, pair.first};
				if (k == thisOrg || k == other || k == player || k == state.getCivilian() ||
				    isFixed(k))
				{
					continue;
				}
				int factor = (int)k->getRelationTo(thisOrg) / 2;
				if (factor < 0)
				{
					factor /= 2;
				}
				const int rippled = (int)k->getRelationTo(other) + factor * delta / 100;
				// Dropped, not clamped, when it would reach the end of the scale
				if (rippled > -100 && rippled < 100)
				{
					k->current_relations[other] = rippled;
				}
			}
		}
	}

	// X-COM and the Aliens are always at war, and X-COM's relation to everyone else always
	// mirrors what that org thinks of X-COM. This runs unconditionally, even mid-battle.
	StateRef<Organisation> playerOrg = state.getPlayer();
	StateRef<Organisation> alienOrg = state.getAliens();
	if (thisOrg == playerOrg || other == playerOrg)
	{
		playerOrg->current_relations[alienOrg] = -100.0f;
		alienOrg->current_relations[playerOrg] = -100.0f;
		for (auto &pair : state.organisations)
		{
			StateRef<Organisation> k{&state, pair.first};
			if (k == playerOrg)
			{
				continue;
			}
			playerOrg->current_relations[k] = pair.second->getRelationTo(playerOrg);
		}
	}
}

void Organisation::establishRelation(StateRef<Organisation> other, float relation)
{
	current_relations[other] = relation;
	long_term_relations[other] = relation;
}

// UFO2P.EXE file 0xF62EC. Only the funding cut treats exactly -50 as not hostile.
static Organisation::Relation relationTier(float x)
{
	if (x <= -50)
	{
		return Organisation::Relation::Hostile;
	}
	else if (x <= -25)
	{
		return Organisation::Relation::Unfriendly;
	}
	else if (x < 25)
	{
		return Organisation::Relation::Neutral;
	}
	else if (x < 75)
	{
		return Organisation::Relation::Friendly;
	}
	else
	{
		return Organisation::Relation::Allied;
	}
}

// How far a bribe moves a relation: steps of five until the label changes (file 0xF98D8)
static int bribeImprovement(float relation)
{
	int improvement = 0;
	while (relationTier(relation) != Organisation::Relation::Allied &&
	       relationTier(relation + improvement) == relationTier(relation))
	{
		improvement += 5;
	}
	return improvement;
}

Organisation::Relation Organisation::isRelatedTo(const StateRef<Organisation> &other) const
{
	return relationTier(getRelationTo(other));
}

bool Organisation::isPositiveTo(const StateRef<Organisation> &other) const
{
	float x = this->getRelationTo(other);
	return x >= 0;
}

bool Organisation::isNegativeTo(const StateRef<Organisation> &other) const
{
	float x = this->getRelationTo(other);
	return x < 0;
}

/**
 * Calculate the cost of a bribe
 * @param state - GameState
 * @param other - other organisation
 * @return - minimum sum of the bribe
 */
int Organisation::costOfBribeBy(GameState &state, const StateRef<Organisation> &other) const
{
	const int improvement = bribeImprovement(getRelationTo(other));
	// An ally cannot be improved, and friends of the Aliens refuse to negotiate
	if (improvement == 0 || takenOver ||
	    (state.getAliens() && isRelatedTo(state.getAliens()) == Relation::Allied))
	{
		return 0;
	}

	const int wealth = clamp(std::abs(balance), 1000, 400000) / 10;
	return improvement * (state.difficulty + 1) * wealth / 100 + state.difficulty * 3000 + 5000;
}

/**
 * Calculate the diplomatic rift offer amount
 * @param state - GameState
 * @param other - other organisation
 * @return - sum offered
 */
int Organisation::diplomaticRiftOffer(GameState &state, const StateRef<Organisation> &other) const
{
	float relationship = this->getRelationTo(other);

	// Organization won't offer this if relationship is good already
	if (relationship > 25)
	{
		return 0;
	}

	const int difficultyMod = state.difficulty + 1;
	const int randomValue = randBoundsInclusive(state.rng, 0, (difficultyMod + 1) * 2000);

	return std::max((int)-relationship / 2, 1) * difficultyMod * clamp(balance / 1000, 1, 400) +
	       difficultyMod * 1000 + randomValue;
}

/**
 * The organisation is bribed by other org
 * @param state - GameState
 * @param other - other organisation
 * @param bribe - sum of the bribe
 * @return - true/false if success/fail
 */
bool Organisation::bribedBy(GameState &state, StateRef<Organisation> other, int bribe)
{
	const int cost = costOfBribeBy(state, other);
	if (cost == 0 || other->balance < bribe || bribe < cost)
	{
		return false;
	}

	balance += bribe;
	other->balance -= bribe;
	adjustRelationTo(state, other, bribeImprovement(getRelationTo(other)));
	return true;
}

/**
 * The organisation signs a diplomatic rift treaty (either to neutral or alliance state)
 * @param other - other organisation
 * @param bribe - sum of the bribe by other org
 * @param forceAlliance - whenether relationships go straight to maximum
 */
void Organisation::signTreatyWith(GameState &state, StateRef<Organisation> other, int bribe,
                                  bool forceAlliance)
{
	// it's either an alliance offer or we have some sort of bribe
	if (bribe <= 0 && !forceAlliance)
	{
		return;
	}

	StateRef<Organisation> currentOrg{&state, id};
	const float myRelation = this->getRelationTo(other);
	const float newValue = (forceAlliance)    ? 100.0f
	                       : (myRelation < 0) ? 0.0f
	                                          : std::min(myRelation + 25, 100.0f);

	establishRelation(other, newValue);
	other->establishRelation(currentOrg, newValue);

	balance += bribe;
	other->balance -= bribe;
}

template <>
sp<Organisation> StateObject<Organisation>::get(const GameState &state, const UString &id)
{
	auto it = state.organisations.find(id);
	if (it == state.organisations.end())
	{
		LogError("No organisation matching ID \"{0}\"", id);
		return nullptr;
	}
	return it->second;
}

template <> const UString &StateObject<Organisation>::getPrefix()
{
	static UString prefix = "ORG_";
	return prefix;
}
template <> const UString &StateObject<Organisation>::getTypeName()
{
	static UString name = "Organisation";
	return name;
}
Organisation::RaidMission::RaidMission(uint64_t when, OrganisationRaid::Type type,
                                       StateRef<Building> building)
    : time(when), type(type), target(building)
{
}

void Organisation::RaidMission::execute(GameState &state, StateRef<City> city,
                                        StateRef<Organisation> owner)
{
	switch (type)
	{
		case OrganisationRaid::Type::Attack:
		{
			target->owner->adjustRelationTo(state, owner, -5.0f, true);
			owner->adjustRelationTo(state, target->owner, +2.0f);
			fw().pushEvent(
			    new GameBuildingEvent(GameEventType::OrganisationAttackBuilding, target, owner));
		}
		break;
		case OrganisationRaid::Type::Raid:
		{
			if (target->owner == state.player && target->base)
			{
				// Destroy base if its empty
				if (target->currentAgents.empty())
				{
					target->base->die(state, false);
				}
				else
				{
					fw().pushEvent(
					    new GameDefenseEvent(GameEventType::DefendTheBase, target->base, owner));
				}
			}
			else
			{
				target->owner->adjustRelationTo(state, owner, -15.0f, true);
				owner->adjustRelationTo(state, target->owner, +7.0f);
				fw().pushEvent(
				    new GameBuildingEvent(GameEventType::OrganisationRaidBuilding, target, owner));
			}
		}
		break;
		case OrganisationRaid::Type::Storm:
		{
			if (target->owner == state.player && target->base)
			{
				// Destroy base if its empty
				if (target->currentAgents.empty())
				{
					target->base->die(state, false);
				}
				else
				{
					fw().pushEvent(
					    new GameDefenseEvent(GameEventType::DefendTheBase, target->base, owner));
				}
			}
			else
			{
				target->owner->adjustRelationTo(state, owner, -25.0f, true);
				owner->adjustRelationTo(state, target->owner, +12.0f);
				fw().pushEvent(
				    new GameBuildingEvent(GameEventType::OrganisationStormBuilding, target, owner));
			}
		}
		break;
		case OrganisationRaid::Type::UnauthorizedVehicle:
		{
			// Initialize the map
			std::map<StateRef<VehicleType>, std::list<StateRef<Vehicle>>> availableVehicles;

			// Search for available vehicles
			for (auto &b : owner->buildings)
			{
				// A destroyed building launches no raiders (upstream #1752)
				if (b->city != city || !b->isAlive())
				{
					continue;
				}

				for (auto &v : b->currentVehicles)
				{
					if (v->owner == owner)
					{
						auto mapIterator = availableVehicles.find(v->type);
						if (mapIterator != availableVehicles.end())
						{
							mapIterator->second.emplace_back(v);
						}
						else
						{
							std::list<StateRef<Vehicle>> newList{{v}};
							availableVehicles.emplace(v->type, std::move(newList));
						}
					}
				}
			}

			StateRef<Vehicle> firstVehicleSent;

			int requiredVehicleCount =
			    (owner->buildings.size() + availableVehicles.size() - 1) / owner->buildings.size();

			if (requiredVehicleCount > state.organisation_raid_rules.max_attack_vehicles)
			{
				requiredVehicleCount = state.organisation_raid_rules.max_attack_vehicles;
			}

			// Send vehicles on mission
			for (auto &type : state.organisation_raid_rules.attack_vehicle_types)
			{
				auto it = availableVehicles.find(type);
				if (it != availableVehicles.end())
				{
					while (!it->second.empty() && requiredVehicleCount > 0)
					{
						auto v = it->second.front();
						it->second.pop_front();
						if (!firstVehicleSent)
						{
							firstVehicleSent = v;
						}

						v->altitude = Vehicle::Altitude::High;
						v->setMission(state, VehicleMission::attackBuilding(state, *v, target));
						v->addMission(
						    state, VehicleMission::snooze(state, *v, 10 * TICKS_PER_SECOND), true);
						v->addMission(state,
						              VehicleMission::gotoBuilding(state, *v, v->currentBuilding),
						              true);

						--requiredVehicleCount;
					}
				}

				if (requiredVehicleCount <= 0)
					break;
			}

			if (firstVehicleSent)
			{
				fw().pushEvent(
				    new GameVehicleEvent(GameEventType::UnauthorizedVehicle, firstVehicleSent));
			}
		}
		break;
		case OrganisationRaid::Type::Treaty:
		{
			if (target->owner != state.player && target->owner != state.aliens)
			{
				// File 0xF5441: the target meets the raider by as much as the raider was past
				// -50, and the raider stops being hostile.
				const float hostility = -50.0f - owner->getRelationTo(target->owner);
				target->owner->adjustRelationTo(state, owner, hostility, true);
				if (hostility >= 0)
				{
					owner->adjustRelationTo(state, target->owner, hostility + 5);
				}
				fw().pushEvent(
				    new GameBuildingEvent(GameEventType::OrganisationTreatySigned, target, owner));
			}
		}
		break;
		default: // skip if None or Unknown
			break;
	}
	return;
}

Organisation::MissionPattern::MissionPattern(uint64_t minIntervalRepeat, uint64_t maxIntervalRepeat,
                                             unsigned minAmount, unsigned maxAmount,
                                             std::set<StateRef<VehicleType>> allowedTypes,
                                             Target target, std::set<Relation> relation)
    : minIntervalRepeat(minIntervalRepeat), maxIntervalRepeat(maxIntervalRepeat),
      minAmount(minAmount), maxAmount(maxAmount), allowedTypes(allowedTypes), target(target),
      relation(relation)
{
}

bool Organisation::RecurringMission::usesSpaceLinerSchedule() const
{
	// Existing saves keep their next due time and the old extractor's 2–6 minute bounds.
	return (pattern.target == MissionPattern::Target::ArriveFromSpace ||
	        pattern.target == MissionPattern::Target::DepartToSpace) &&
	       pattern.allowedTypes.size() == 1 &&
	       pattern.allowedTypes.begin()->id == "VEHICLETYPE_SPACE_LINER" &&
	       ((pattern.minIntervalRepeat == 2 * TICKS_PER_MINUTE &&
	         pattern.maxIntervalRepeat == 6 * TICKS_PER_MINUTE) ||
	        (pattern.minIntervalRepeat == vanillaTicks(7500) &&
	         pattern.maxIntervalRepeat == vanillaTicks(12500)));
}

void Organisation::RecurringMission::execute(GameState &state, StateRef<City> city,
                                             StateRef<Organisation> owner)
{
	if (owner.id == "ORG_TRANSTELLAR" && city.id == "CITYMAP_HUMAN" && usesSpaceLinerSchedule())
	{
		// UFO2P.EXE 0xC57C0: reset even when no port can accept the flight.
		time =
		    state.gameTime.getTicks() + vanillaTicks(randBoundsInclusive(state.rng, 7500, 12500));
		auto type = *pattern.allowedTypes.begin();
		std::vector<StateRef<Building>> ports;
		for (auto &port : city->spaceports)
			if (port->isAlive() && city->hasVehicleAccess(*port, *type))
				ports.push_back(port);
		if (ports.empty())
			return;
		auto port = pickRandom(state.rng, ports);
		const bool inbound = pattern.target == MissionPattern::Target::ArriveFromSpace;
		auto liner =
		    inbound ? city->placeVehicle(state, type, owner,
		                                 VehicleMission::getRandomMapEdgeCoordinates(state, city))
		            : city->placeVehicle(state, type, owner, port);
		liner->homeBuilding = port;
		liner->ambientTraffic = true;
		liner->setMission(state, inbound ? VehicleMission::gotoBuilding(state, *liner)
		                                 : VehicleMission::departToSpace(state, *liner));
		return;
	}
	time = state.gameTime.getTicks() +
	       randBoundsInclusive(state.rng, pattern.minIntervalRepeat, pattern.maxIntervalRepeat);

	int count = randBoundsInclusive(state.rng, pattern.minAmount, pattern.maxAmount);
	// Special case
	if (pattern.target == Organisation::MissionPattern::Target::ArriveFromSpace)
	{
		if (city->spaceports.empty())
		{
			LogError("No spaceports in city!?");
			return;
		}
		// Make list of functional spaceports
		std::list<StateRef<Building>> spaceports;
		std::list<sp<Vehicle>> linerList;
		for (auto &b : city->spaceports)
		{
			if (b->isAlive())
			{
				bool intactPad = false;
				for (auto &p : b->landingPadLocations)
				{
					auto scenery = city->map->getTile(p)->presentScenery;
					if (scenery && scenery->type->isLandingPad)
					{
						intactPad = true;
						break;
					}
				}
				if (intactPad)
				{
					spaceports.push_back(b);
				}
				for (auto &v : b->currentVehicles)
				{
					if (pattern.allowedTypes.find(v->type) != pattern.allowedTypes.end())
					{
						linerList.push_back(v);
					}
				}
			}
		}
		if (spaceports.empty())
		{
			return;
		}
		/* FIXME:
		 *  This limits the total number of space liners that can be
		 *  sent from space. This should be removed when the proper economy
		 *  is working as this would limit the amount of raw materials that
		 *  come into the city.
		 */
		if (linerList.size() > maxLiners)
		{
			return;
		}
		auto linerType = pickRandom(state.rng, pattern.allowedTypes);
		auto liner = city->placeVehicle(state, linerType, owner,
		                                VehicleMission::getRandomMapEdgeCoordinates(state, city));

		auto building = pickRandom(state.rng, spaceports);
		liner->homeBuilding = building;
		liner->setMission(state, VehicleMission::gotoBuilding(state, *liner));
		return;
	}
	// Compile list of matching buildings with vehicles
	// StateRef orders by ID, so the pick below survives a reload. Pointers would order by address.
	std::map<StateRef<Building>, std::list<StateRef<Vehicle>>> availableVehicles;
	for (auto &b : owner->buildings)
	{
		// A destroyed building launches no vehicles (upstream #1752)
		if (b->city != city || !b->isAlive())
		{
			continue;
		}

		for (auto &v : b->currentVehicles)
		{
			if (v->owner == owner &&
			    pattern.allowedTypes.find(v->type) != pattern.allowedTypes.end())
			{
				availableVehicles[b].push_back(v);
			}
		}
	}
	if (availableVehicles.empty())
	{
		// None available to take mission
		return;
	}
	std::list<StateRef<Building>> buildingsRandomizer;
	// Try pick one that has enough vehicles
	int maxSeenCount = 0;
	for (auto &e : availableVehicles)
	{
		if ((int)e.second.size() >= count)
		{
			buildingsRandomizer.push_back(e.first);
		}
		else if (maxSeenCount < (int)e.second.size())
		{
			maxSeenCount = (int)e.second.size();
		}
	}
	// Pick one with highest count
	if (buildingsRandomizer.empty())
	{
		count = maxSeenCount;
		for (auto &e : availableVehicles)
		{
			if ((int)e.second.size() == maxSeenCount)
			{
				buildingsRandomizer.push_back(e.first);
			}
		}
	}
	auto sourceBuilding = pickRandom(state.rng, buildingsRandomizer);

	// Special case
	if (pattern.target == Organisation::MissionPattern::Target::DepartToSpace)
	{
		auto v = availableVehicles[sourceBuilding].front();
		availableVehicles[sourceBuilding].pop_front();
		v->setMission(state, VehicleMission::departToSpace(state, *v));
		return;
	}

	// Pick destination building
	buildingsRandomizer.clear();
	for (auto &b : city->buildings)
	{
		if (b == sourceBuilding)
		{
			continue;
		}
		// Check if building fits
		switch (pattern.target)
		{
			case Organisation::MissionPattern::Target::Owned:
				if (b->owner == owner)
				{
					break;
				}
				continue;
			case Organisation::MissionPattern::Target::OwnedOrOther:
			case Organisation::MissionPattern::Target::Other:
				if (b->owner == owner)
				{
					if (pattern.target == Organisation::MissionPattern::Target::OwnedOrOther)
					{
						break;
					}
					else
					{
						continue;
					}
				}
				if (pattern.relation.empty())
				{
					break;
				}
				if (pattern.relation.find(owner->isRelatedTo(b->owner)) != pattern.relation.end())
				{
					break;
				}
				continue;
			case Organisation::MissionPattern::Target::ArriveFromSpace:
			case Organisation::MissionPattern::Target::DepartToSpace:
				LogError("Impossible to arrive/depart at this point?");
				return;
		}
		buildingsRandomizer.push_back(b);
	}
	if (buildingsRandomizer.empty())
	{
		return;
	}

	auto destBuilding = pickRandom(state.rng, buildingsRandomizer);

	// Do it
	while (count-- > 0)
	{
		auto v = availableVehicles[sourceBuilding].front();
		availableVehicles[sourceBuilding].pop_front();
		v->setMission(state, VehicleMission::gotoBuilding(state, *v, destBuilding, false));
		// Come back if we are going to another org
		if (destBuilding->owner != owner)
		{
			v->addMission(state, VehicleMission::snooze(state, *v, 10 * TICKS_PER_SECOND), true);
			v->addMission(state, VehicleMission::gotoBuilding(state, *v, sourceBuilding), true);
		}
	}
	return;
}

Organisation::RecurringMission::RecurringMission(uint64_t next, uint64_t minIntervalRepeat,
                                                 uint64_t maxIntervalRepeat, unsigned minAmount,
                                                 unsigned maxAmount,
                                                 std::set<StateRef<VehicleType>> allowedTypes,
                                                 MissionPattern::Target target,
                                                 std::set<Relation> relation)
    : time(next)
{
	pattern = {minIntervalRepeat, maxIntervalRepeat, minAmount, maxAmount, allowedTypes, target,
	           relation};
}
}; // namespace OpenApoc
