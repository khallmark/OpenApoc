#pragma once

#include "game/state/city/economyinfo.h"
#include "game/state/city/research.h"
#include "game/state/city/startingbaselayout.h"
#include "game/state/gameeventtypes.h"
#include "game/state/gametime.h"
#include "game/state/rules/city/organisationraid.h"
#include "game/state/shared/agent.h"
#include "game/state/stateobject.h"
#include "library/sp.h"
#include "library/strings.h"
#include "library/xorshift.h"
#include <array>
#include <cstdint>
#include <list>
#include <map>
#include <mutex>
#include <vector>

namespace OpenApoc
{

class SerializationArchive;
class City;
class Base;
class GameEvent;
class AEquipmentType;
class VehicleType;
class FacilityType;
class DoodadType;
class VEquipmentType;
class VAmmoType;
class BaseLayout;
class HazardType;
class UFOGrowth;
class UFOIncursion;
class Vehicle;
class UfopaediaCategory;
class UfopaediaEntry;
class SceneryTileType;
class BattleMap;
class EquipmentSet;
class Battle;
class CityCommonImageList;
class CityCommonSampleList;
class BattleCommonImageList;
class BattleCommonSampleList;
class BattleMapPartType;
class EventMessage;
class DamageType;
class Building;
class BuildingFunction;
class UFOMissionPreference;

static const int MAX_MESSAGES = 50;
static const bool UPDATE_EVERY_TICK = false;

class GameScore
{
  public:
	int tacticalMissions = 0;
	int researchCompleted = 0;
	int alienIncidents = 0;
	int craftShotDownUFO = 0;
	int craftShotDownXCom = 0;
	int incursions = 0;
	int cityDamage = 0;
	// UFO2P's eighth category: credited once per alien building destroyed by a won raid
	// (UFO2P non-4 file 0x1159E4), by the building function's destroyedScore.
	int alienBuildingsDestroyed = 0;

	int getTotal() const;
	void reset();
	//	UString getText();
};

// One week's funding decision, recorded when the simulation makes it so the report shows what
// happened rather than re-deriving it from balances the transfer has already changed.
class FundingAssessment
{
  public:
	enum class Outcome
	{
		// No assessment this week: funding was cut in an earlier week (or none has run yet).
		None,
		Assessed,
		CutForHostility,
		CutForScore,
	};
	Outcome outcome = Outcome::None;
	GameScore week;
	int previousWeeksScore = 0;
	int oldIncome = 0;
	int scoreAdjustment = 0;
	// Zero or negative: how far half the Government's balance cut F + scoreAdjustment.
	int capAdjustment = 0;
	int nextIncome = 0;
};

class GameState : public std::enable_shared_from_this<GameState>
{
  public:
	StateRefMap<VehicleType> vehicle_types;
	StateRefMap<Organisation> organisations;
	StateRefMap<FacilityType> facility_types;
	StateRefMap<DoodadType> doodad_types;
	StateRefMap<VEquipmentType> vehicle_equipment;
	StateRefMap<VAmmoType> vehicle_ammo;
	StateRefMap<BaseLayout> base_layouts;
	StateRefMap<UFOGrowth> ufo_growth_lists;
	StateRefMap<UFOMissionPreference> ufo_mission_preference;
	StateRefMap<UFOIncursion> ufo_incursions;
	StateRefMap<Base> player_bases;
	// buildings must be declared before cities so that buildings outlive
	// the City::buildings vector<StateRef<Building>> cached sp<> pointers
	// during GameState destruction (members are destroyed in reverse order).
	StateRefMap<Building> buildings;
	StateRefMap<City> cities;
	StateRefMap<SceneryTileType> scenery_tile_types;
	StateRefMap<Vehicle> vehicles;
	std::set<UString> vehiclesDeathNote;
	StateRefMap<UfopaediaCategory> ufopaedia;
	StateRefMap<UfopaediaEntry> ufopaedia_entries;
	ResearchState research;
	StateRefMap<BattleMap> battle_maps;
	StateRefMap<HazardType> hazard_types;
	StateRefMap<DamageModifier> damage_modifiers;
	StateRefMap<DamageType> damage_types;
	StateRefMap<AEquipmentType> agent_equipment;
	StateRefMap<EquipmentSet> equipment_sets;
	StateRefMap<BuildingFunction> building_functions;
	sp<Battle> current_battle;
	sp<CityCommonImageList> city_common_image_list;
	sp<CityCommonSampleList> city_common_sample_list;
	sp<BattleCommonImageList> battle_common_image_list;
	sp<BattleCommonSampleList> battle_common_sample_list;

	// Loaded temporarily for the duration of the battle
	StateRefMap<BattleUnitImagePack> battle_unit_image_packs;
	StateRefMap<BattleUnitAnimationPack> battle_unit_animation_packs;
	StateRefMap<BattleMapPartType> battleMapTiles;

	std::list<EventMessage> messages;
	std::list<EventMessage> cityMessages;

	int baseIndex = 1;
	int difficulty = 0;
	bool fundingTerminated = false;
	uint64_t nextInvasion = 0;
	// Set by winning the Control Chamber raid: the next incursion is a mass assault.
	bool massAssaultArmed = false;

	StateRefMap<AgentType> agent_types;
	StateRefMap<AgentBodyType> agent_body_types;
	StateRefMap<AgentEquipmentLayout> agent_equipment_layouts;
	StateRefMap<Agent> agents;
	std::set<UString> agentsDeathNote;
	AgentGenerator agent_generator;
	OrganisationRaid organisation_raid_rules;

	std::vector<std::pair<int, int>> weekly_rating_rules;
	std::map<AgentType::Role, int> agent_salary;
	std::map<AgentType::Role, int> agent_fired_penalty;

	std::map<AgentType::Role, unsigned> initial_agents;
	std::map<UString, unsigned> initial_facilities;
	std::list<std::list<StateRef<AEquipmentType>>> initial_agent_equipment;
	std::list<std::pair<StateRef<VehicleType>, std::list<StateRef<VEquipmentType>>>>
	    initial_vehicles;
	std::list<std::pair<StateRef<VEquipmentType>, int>> initial_vehicle_equipment;
	std::list<std::pair<StateRef<VAmmoType>, int>> initial_vehicle_ammo;
	std::map<UString, int> initial_base_agent_equipment;
	std::map<int, std::list<std::pair<StateRef<AgentType>, Vec2<int>>>> initial_aliens;

	std::map<UString, EconomyInfo> economy;
	// UFO2P FUN_000962cc spawn pool (40 IDs) and per-type caps (33).
	std::vector<StateRef<VehicleType>> vehicleParkSpawnTable;
	std::map<UString, int> vehicleParkSpawnCap;
	// TACP FUN_0007ae18 fire overlay power bytes (27).
	std::vector<int> fireHazardPowerTable;

	StateRef<Organisation> player;
	StateRef<Organisation> aliens;
	StateRef<Organisation> government;
	StateRef<Organisation> civilian;

	StateRef<City> current_city;
	StateRef<Base> current_base;

	std::vector<EquipmentTemplate> agentEquipmentTemplates;

	GameScore totalScore = {};
	GameScore weekScore = {};
	int previousWeekIncome = 0;

	// Used to move events from battle to city and remember time

	GameTime gameTimeBeforeBattle = GameTime(0);
	StateRef<Building> missionLocationBattleBuilding;
	UString eventFromBattleText;
	GameEventType eventFromBattle = GameEventType::None;

	// Used to generate unique names, an incrementing ID for each object type (keyed by StateObject
	// prefix)
	std::mutex objectIdCountLock;
	std::map<UString, uint64_t> objectIdCount;

	GameState();
	~GameState();

	Xorshift128Plus<uint32_t> rng;

	UString getPlayerBalance() const;
	UString formatCurrency(int64_t amount) const;
	StateRef<Organisation> getOrganisation(const UString &orgID);
	const StateRef<Organisation> &getPlayer() const;
	StateRef<Organisation> getPlayer();
	const StateRef<Organisation> &getAliens() const;
	StateRef<Organisation> getAliens();
	const StateRef<Organisation> &getGovernment() const;
	StateRef<Organisation> getGovernment();
	const StateRef<Organisation> &getCivilian() const;
	StateRef<Organisation> getCivilian();

	// The time from game start in ticks
	GameTime gameTime;

	// high level api for loading game
	bool loadGame(const UString &path);

	// high level api for saving game
	// WARNING! Does not save metadata
	bool saveGame(const UString &path, bool pack = true, bool pretty = true);
	bool saveGameDelta(const UString &path, const GameState &reference, bool pack = true,
	                   bool pretty = true);

	// serializes gamestate to archive
	bool serialize(SerializationArchive *archive) const;
	// Serializes gamestate to archive with a reference (IE values the same as the reference are not
	// saved)
	bool serialize(SerializationArchive *archive, const GameState &reference) const;

	// deserializes gamestate from archive
	bool deserialize(SerializationArchive *archive);

	// Called on a newly started Game to setup initial state that isn't serialized in (random
	// vehicle positions etc.) - it is not called
	void startGame();
	// Called after serializing in to hook up 'secondary' data (stuff that is derived from stuff
	// that is serialized but not serialized itself). This should also be called on starting a new
	// game after startGame()
	void initState();
	// Stub until we have actual mods
	void applyMods();

	void setCurrentCity(StateRef<City> city);

	// Validates gamestate, sanity checks for all the possible fuck-ups
	void validate();
	void validateResearch();
	void validateScenery();
	void validateAgentEquipment();

	void fillOrgStartingProperty();
	std::vector<StateRef<Building>> getStartingBaseBuildings() const;
	bool fillPlayerStartingProperty();
	StateRef<Building> pickStartingBaseBuilding();
	bool fillPlayerStartingProperty(const UString &buildingId,
	                                const StartingBasePlan *plan = nullptr);

  private:
	void grantPlayerStartingProperty(const sp<Base> &base);

  public:
	static constexpr int UFO2P_BASE_SLOT_COUNT = 16;
	int allocateUfo2pBaseSlot() const;
	static int selectKnownBaseSlot(const std::array<bool, UFO2P_BASE_SLOT_COUNT> &active,
	                               const std::array<bool, UFO2P_BASE_SLOT_COUNT> &knownToAliens,
	                               int startSlot);
	void invasion();
	// Returns false if there are too few UFOs. Either way it is no longer armed.
	bool launchMassAssault();

	// Returns true if we can go at max speed (IE push all update loops to 5 minute intervals -
	// causes insta-completion of all routes etc.
	// Cannot be done if:
	// - there are any enemy units on the current map
	// - there are any projectiles on the current map
	bool canTurbo() const;

	// Immediately remove all dead objects.
	void cleanUpDeathNote();
	// Update progress
	void update(unsigned int ticks);
	// updateTurbo progresses 5 minutes at a time - can only be called if canTurbo() returns true.
	// canTurbo() must be re-tested after each call to see if we should drop down to normal speed
	// (e.g. enemy appeared, other user action required)
	void updateTurbo();
	// this moves non-aggressive vehicles around for some more ticks so that when time is paused
	// after turbo city appears more alive
	void updateAfterTurbo();

	void updateBeforeBattle();
	void updateAfterBattle();

	void updateEndOfSecond();
	void updateEndOfFiveMinutes();
	void updateEndOfHour();
	void updateEndOfDay();
	void updateEndOfWeek(bool gameStart);
	void updateUfoGrowth();
	void updateItemMarket();
	void updateOrgFinances();
	// Returns true if X-COM's debts end the game
	bool weeklyPlayerUpdate();
	int calculateFundingModifier() const;

	void logEvent(GameEvent *ev);

	// Following members are not serialized
	bool newGame = false;
	// The latest weekly funding assessment, for the report screens.
	FundingAssessment fundingAssessment;
	bool skipTurboCalculations = false;
	// Set when Skirmish is launched from the main menu (no CityView underneath). Debrief
	// must return to MainMenu instead of constructing a CityView on a disposable state.
	bool skirmishFromMainMenu = false;

	// The vehicles grouped by owner, each with its position in `vehicles` order.
	// Vehicle::findClosestEnemy decides hostility once per owner and then reads only the hostile
	// owners' vehicles, rather than every vehicle in the game for every armed craft every tick.
	// Rebuilt on demand; anything that adds or removes a vehicle calls vehiclesChanged().
	struct OwnedVehicles
	{
		const Organisation *owner = nullptr;
		std::vector<std::pair<unsigned, sp<Vehicle>>> vehicles;
	};
	const std::vector<OwnedVehicles> &getVehiclesByOwner() const;
	void vehiclesChanged()
	{
		vehiclesByOwner.clear();
		vehiclesByOwnerCount = 0;
	}

	// Loads all mods set in the options - note this likely requires the mod data directories to
	// already be added to the filesystem
	void loadMods();
	// appends a GameState package from "submodPath", relative to the currently set data directories
	// Returns true on success, false on failure
	bool appendGameState(const UString &gamestatePath);

  private:
	mutable std::vector<OwnedVehicles> vehiclesByOwner;
	mutable size_t vehiclesByOwnerCount = 0;
};

}; // namespace OpenApoc
