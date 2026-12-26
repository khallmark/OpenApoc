#pragma once

#include "game/state/gametime.h"
#include "game/state/stateobject.h"
#include "library/rect.h"
#include "library/vec.h"
#include <list>
#include <set>
#include <vector>

namespace OpenApoc
{

// In vanilla, 5 buildings were checked every 5 minutes.
// This meant on different difficulty levels it took different time to check every building.
// We round this to nearest 5 and make it decoupled from the amount of buildings
static const unsigned int TICKS_PER_DETECTION_ATTEMPT[5] = {
    70 * TICKS_PER_MINUTE, 80 * TICKS_PER_MINUTE, 85 * TICKS_PER_MINUTE, 95 * TICKS_PER_MINUTE,
    110 * TICKS_PER_MINUTE};
static const unsigned int TICKS_DETECTION_TIMEOUT = 6 * TICKS_PER_HOUR;
constexpr int ALIEN_INCIDENT_SCORE = -30;
// How frequently building attack events are emitted
static const unsigned int TICKS_ATTACK_EVENT_TIMEOUT = TICKS_PER_HOUR;
// Alien movement / post-battle retreat housing (FUN_0006f5e4): the first 15 intact buildings in
// building order whose centre is within 14 tiles on both axes.
static const int NEARBY_INTACT_BUILDING_RANGE = 15;
static const int NEARBY_INTACT_BUILDING_CANDIDATES = 15;

class BuildingDef;
class Agent;
class Organisation;
class Vehicle;
class VehicleType;
class AgentType;
class Base;
class BattleMap;
class BaseLayout;
class City;
class Cargo;
class UfopaediaEntry;
class ResearchTopic;

class BuildingFunction : public StateObject<BuildingFunction>
{
  public:
	UString name;
	int baseCost = 0;
	int baseIncome = 0;
	int workersPerTile = 0;
	int agentSpawnType = 0;
	int investmentValue = 0;
	int prestige = 0;
	int infiltrationSpeed = 0;
	int detectionWeight = 0;
	// Score credited to X-COM when a raid destroys an alien building of this function: the
	// "Alien Buildings Destroyed" category. UFO2P reads it from a table indexed by the building's
	// function (UFO2P non-4 file 0x191B7C, read at file 0x1159D8); data/common_patch carries them.
	int destroyedScore = 0;
	StateRef<UfopaediaEntry> ufopaedia_entry;
};

class Building : public StateObject<Building>, public std::enable_shared_from_this<Building>
{
  public:
	UString name;
	StateRef<City> city;
	StateRef<BuildingFunction> function;
	StateRef<Organisation> owner;
	Rect<int> bounds;
	StateRef<BaseLayout> base_layout;
	StateRef<Base> base;
	StateRef<BattleMap> battle_map;
	std::map<StateRef<AgentType>, int> preset_crew;
	std::map<StateRef<AgentType>, int> current_crew;

	std::set<StateRef<Vehicle>> currentVehicles;
	std::set<StateRef<Agent>> currentAgents;
	std::list<Cargo> cargo;

	// Building economy data
	bool isPurchesable = false;
	int purchasePrice = 0;
	int maintenanceCosts = 0;
	int maximumWorkforce = 0;
	int currentWorkforce = 0;
	int incomePerCapita = 0;
	int currentWage = 0;
	int investment = 0;
	int prestige = 0;

	uint64_t timeOfLastAttackEvent = 0;
	unsigned ticksDetectionTimeOut = 0;
	unsigned ticksDetectionAttemptAccumulated = 0;
	bool detected = false;
	int pendingInvestigatorCount = 0;
	// Unlocks when successful at raiding this
	std::list<StateRef<ResearchTopic>> researchUnlock;
	// Access to building
	StateRef<ResearchTopic> accessTopic;
	// Victory when successful at raiding this
	bool victory = false;
	// Initial alien building
	bool initialInfiltration = false;

	// may fire a 'commence investigation' event
	void decreasePendingInvestigatorCount(GameState &state);
	bool hasAliens() const;
	void updateDetection(GameState &state, unsigned int ticks);
	bool canFerryTo(const Building &target, const VehicleType &type) const;
	StateRef<VehicleType> taxiFor(GameState &state, const Agent &passenger);
	void updateCargo(GameState &state);
	void detect(GameState &state, bool forced = false);
	void alienGrowth(GameState &state);
	void depositAliens(GameState &state, const std::map<StateRef<AgentType>, int> &crew);
	void alienMovement(GameState &state);
	void relocateAliens(GameState &state);
	static Vec2<int> boundsCenter(const Rect<int> &bounds);
	static std::vector<int> rankNearbyIntact(const std::vector<Rect<int>> &bounds,
	                                         const std::vector<bool> &intact, Vec2<int> origin,
	                                         int maxDistance = NEARBY_INTACT_BUILDING_RANGE,
	                                         int maxCount = NEARBY_INTACT_BUILDING_CANDIDATES);
	static StateRef<Building> pickNearbyIntact(GameState &state, City &city, Vec2<int> origin);
	void initBuilding(GameState &state);
	unsigned countActiveTiles() const;
	void updateWorkforce();
	int calculateIncome() const;

	void underAttack(GameState &state, StateRef<Organisation> attacker);

	void collapse(GameState &state);
	void buildingPartChange(GameState &state, Vec3<int> part, bool intact);
	int getAverageConstitution() const;
	bool isAlive() const;
	// Less than a tenth of the starting value stands. The Aliens leave such a building alone.
	bool isRuined() const;
	// The Aliens neither attack nor subvert an ally, a taken-over organisation or a ruin.
	bool isAlienTarget(GameState &state) const;
	bool occupied() const;

	// Following members are not serialized, but rather are set in City::initCity method

	Vec3<int> crewQuarters = {-1, -1, -1};
	Vec3<int> carEntranceLocation = {-1, -1, -1};
	std::set<Vec3<int>> landingPadLocations;
	std::set<Vec3<int>> buildingParts;
	// Value of the building's tiles on the city's original map
	int originalValue = 0;
};

}; // namespace OpenApoc
