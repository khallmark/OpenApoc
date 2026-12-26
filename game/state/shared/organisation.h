#pragma once

#include "game/state/gametime.h"
#include "game/state/rules/city/organisationraid.h"
#include "game/state/stateobject.h"
#include "library/strings.h"
#include <list>
#include <map>
#include <set>
#include <vector>

namespace OpenApoc
{

// UFO2P FUN_0006fd9c (file 0xD2440) checks one org slot every 5 minutes, cycling 2..61, so
// each real org (slots 2..26) is checked once every 5 hours. We randomize each org's phase.
static const unsigned TICKS_PER_TAKEOVER_ATTEMPT = TICKS_PER_HOUR * 5;

// Chance that hirable agent is gone by the end of the day
static const int CHANGE_HIREE_GONE = 33;

class Vehicle;
class VehicleType;
class Building;
class AgentType;
class VEquipmentType;
class City;
class AEquipmentType;
class VAmmoType;
class GameState;
class VehicleType;
class UfopaediaEntry;
class Image;

class Organisation : public StateObject<Organisation>
{
  public:
	enum class PurchaseResult
	{
		OK,
		TranportHostile,
		NoTransportAvailable,
		OrgHostile,
		OrgHasNoBuildings,
	};
	enum class Relation
	{
		Allied = 0,
		Friendly = 1,
		Neutral = 2,
		Unfriendly = 3,
		Hostile = 4
	};
	enum class LootPriority
	{
		A,
		B,
		C
	};
	class MissionPattern
	{
	  public:
		enum class Target
		{
			Owned,
			OwnedOrOther,
			Other,
			ArriveFromSpace,
			DepartToSpace,
		};
		uint64_t minIntervalRepeat = 0;
		uint64_t maxIntervalRepeat = 0;
		unsigned minAmount = 0;
		unsigned maxAmount = 0;
		std::set<StateRef<VehicleType>> allowedTypes;
		Target target = Target::Owned;
		std::set<Relation> relation;

		MissionPattern() = default;
		MissionPattern(uint64_t minIntervalRepeat, uint64_t maxIntervalRepeat, unsigned minAmount,
		               unsigned maxAmount, std::set<StateRef<VehicleType>> allowedTypes,
		               Target target, std::set<Relation> relation = {});
	};
	class RecurringMission
	{
	  public:
		uint64_t time = 0;
		MissionPattern pattern;
		int maxLiners = 16;

		bool usesSpaceLinerSchedule() const;
		void execute(GameState &state, StateRef<City> city, StateRef<Organisation> owner);

		RecurringMission() = default;
		RecurringMission(uint64_t next, uint64_t minIntervalRepeat, uint64_t maxIntervalRepeat,
		                 unsigned minAmount, unsigned maxAmount,
		                 std::set<StateRef<VehicleType>> allowedTypes,
		                 MissionPattern::Target target, std::set<Relation> relation = {});
	};
	class RaidMission
	{
	  public:
		uint64_t time = 0;
		OrganisationRaid::Type type;
		StateRef<Building> target;

		RaidMission() = default;
		RaidMission(uint64_t when, OrganisationRaid::Type type, StateRef<Building> building);
		void execute(GameState &state, StateRef<City> city, StateRef<Organisation> owner);
	};

	UString id;
	UString name;
	int balance = 0;
	int income = 0;
	unsigned int rebuildingRate = 0;
	// UFO2P organisation_data.organization_type / raiding_strength (file 0x141468).
	// Types 1 (Megapol) and 3 (Psyke/Diablo/Osiron) are militarized.
	int organizationType = 0;
	int raidingStrength = 0;
	static bool militarizedFromType(int organizationType);
	int infiltrationValue = 0;
	std::list<int> infiltrationHistory;
	// UFOPaedia and the infiltration graph show 0..100; runtime stores 0..200.
	static int infiltrationDisplayPercent(int rawValue);
	int getInfiltrationDisplayPercent() const;
	// Modified for all infiltration attempts at this org
	int infiltrationSpeed = 0;
	unsigned int ticksTakeOverAttemptAccumulated = 0;
	bool takenOver = false;
	bool militarized = false;
	bool initiatesDiplomacy = false;
	bool providesTransportationServices = false;
	bool infiltrationSelected = false;

	sp<Image> icon;

	int tech_level = 1;
	int average_guards = 1;
	// What guard types can spawn, supports duplicates to provide variable probability
	std::list<StateRef<AgentType>> guard_types_reinforcements;
	std::list<StateRef<AgentType>> guard_types_human;
	std::list<StateRef<AgentType>> guard_types_alien;

	std::map<LootPriority, std::vector<StateRef<AEquipmentType>>> loot;

	StateRef<UfopaediaEntry> ufopaedia_entry;

	std::map<StateRef<City>, std::list<RaidMission>> raid_missions;
	std::map<StateRef<City>, std::list<RecurringMission>> recurring_missions;
	std::map<StateRef<VehicleType>, int> vehiclePark;
	std::map<StateRef<VehicleType>, int> policeStock;
	std::map<StateRef<VehicleType>, int> pendingPolice;
	// UFO2P organisation index (0..27) and organisation_vehicle_park scalar.
	// FUN_00092060 skips the high-manpower bucket when the attacker is index 3.
	static constexpr int EXE_ORG_INDEX_MEGAPOL = 3;
	int exeOrgIndex = -1;
	int parkBudgetWeight = 0;
	// Hirable agent types, min and max growth per day
	std::map<StateRef<AgentType>, std::pair<int, int>> hirableAgentTypes;

	Organisation() = default;

	void setRaidMissions(GameState &state, StateRef<City> city);
	// long_term − current, floored at 1. Call before updateRelations snapshots long_term.
	float raidRelationPressure(const StateRef<Organisation> &other) const;
	// rescueCandidates: every vehicle a rescue craft could go for (alive, crashed/sliding/falling,
	// not already carried), in state.vehicles order. Found once per update by the caller.
	void updateMissions(GameState &state,
	                    const std::vector<std::pair<UString, sp<Vehicle>>> &rescueCandidates);
	void updateHirableAgents(GameState &state);
	void updateInfiltration(GameState &state);
	void updateTakeOver(GameState &state, unsigned int ticks);
	void updateVehicleAgentPark(GameState &state);
	int parkHostileWeight(GameState &state) const;
	int parkPurchaseBudget(GameState &state) const;
	void buyFromParkSpawnTable(GameState &state);
	static bool isParkSpawnType(const GameState &state, const StateRef<VehicleType> &type);
	void updateDailyInfiltrationHistory();
	float updateRelations(StateRef<Organisation> &playerOrg);

	// UFO2P FUN_000aec70 @ VA 0xAEC70 / file 0x101314: FUN_0005d1d8(50),
	// (average_guards * (roll + 75)) / 100, cap 20. Same formula in FUN_000aedb0.
	static int guardCountFromRoll(int averageGuards, int rollInclusive0to50);
	int getGuardCount(GameState &state) const;
	// FUN_00092060 @ VA 0x92060 / file 0xE4704: (quantity / 100) * avg * avg.
	// quantity is building+0xC2 workforce, or org+2 raiding_strength if no building.
	static int raidManpower(int quantity, int averageGuards);
	enum class RaidManpowerBucket
	{
		Low,
		Normal,
		High,
	};
	// att < def → Low; def*2 < att && attacker is not Megapol (exe index 3) → High.
	static RaidManpowerBucket raidManpowerBucket(int attackerStrength, int defenderStrength,
	                                             bool attackerIsMegapol);
	StateRef<Building> pickRandomBuilding(GameState &state, StateRef<City> city) const;

	void takeOver(GameState &state, bool forced = false);
	// Ends a takeover and any infiltration, and makes the organisation an ally of X-COM.
	void breakWithAliens(GameState &state);

	PurchaseResult canPurchaseFrom(GameState &state, const StateRef<Building> &buyer,
	                               bool vehicle) const;
	StateRef<Building> getPurchaseBuilding(GameState &state, const StateRef<Building> &buyer) const;
	void purchase(GameState &state, const StateRef<Building> &buyer,
	              StateRef<VEquipmentType> vehicleEquipment, int count);
	void purchase(GameState &state, const StateRef<Building> &buyer,
	              StateRef<VAmmoType> vehicleAmmo, int count);
	void purchase(GameState &state, const StateRef<Building> &buyer,
	              StateRef<AEquipmentType> agentEquipment, int count);
	void purchase(GameState &state, const StateRef<Building> &buyer,
	              StateRef<VehicleType> vehicleType, int count);

	Relation isRelatedTo(const StateRef<Organisation> &other) const;
	bool isPositiveTo(const StateRef<Organisation> &other) const;
	bool isNegativeTo(const StateRef<Organisation> &other) const;
	// Calculate the cost of a bribe.
	int costOfBribeBy(GameState &state, const StateRef<Organisation> &other) const;
	int diplomaticRiftOffer(GameState &state, const StateRef<Organisation> &other) const;
	// The organisation is bribed by other org.
	bool bribedBy(GameState &state, StateRef<Organisation> other, int bribe);
	void signTreatyWith(GameState &state, StateRef<Organisation> other, int bribe,
	                    bool forceAlliance = false);
	float getRelationTo(const StateRef<Organisation> &other) const;
	void adjustRelationTo(GameState &state, StateRef<Organisation> other, float value,
	                      bool applyReputationRipple = false);
	// Snaps both current and long-term relation to 'other' to the same value. Used only by the
	// rare narrative-scale events (alien takeover, treaty/merger) that should re-baseline the
	// long-term relation, as opposed to the many small day-to-day adjustRelationTo() nudges.
	void establishRelation(StateRef<Organisation> other, float relation);
	std::map<StateRef<Organisation>, float> current_relations;
	// Long-term "established" relation, only moved by establishRelation(). Read by the raid
	// heuristic (how far has 'current' fallen below what's established) as a drift signal.
	std::map<StateRef<Organisation>, float> long_term_relations;
	// Snapshot of current_relations as of the last updateRelations() call. Used solely to compute
	// the day-over-day relationship delta for diplomacy triggers; kept separate from
	// long_term_relations now that the latter is event-gated rather than refreshed daily.
	std::map<StateRef<Organisation>, float> previous_relations;

	// Following members are not serialized, but rather are set in initCity method

	std::vector<StateRef<Building>> buildings;
	int lastClickedBuilding;
};

}; // namespace OpenApoc
