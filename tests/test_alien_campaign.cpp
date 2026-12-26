#include "framework/configfile.h"
#include "framework/framework.h"
#include "framework/logger.h"
#include "game/state/battle/battle.h"
#include "game/state/battle/battledoor.h"
#include "game/state/battle/battlescanner.h"
#include "game/state/battle/battleunit.h"
#include "game/state/city/base.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/rules/city/ufoincursion.h"
#include "game/state/rules/city/ufomissionpreference.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/shared/doodad.h"
#include "game/state/shared/organisation.h"
#include "game/state/tilemap/tilemap.h"
#include "game/state/tilemap/tileobject_scenery.h"
#include "test_helpers.h"
#include <algorithm>
#include <list>
#include <map>
#include <set>
#include <vector>

// Launches real incursions from the extracted packages and checks what the craft do.
// The expected values come from running or reading UFO2P.EXE (ISO, non-4); each test names the
// routine.

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

static UString g_common;
static UString g_gamestate;

// Loading a game takes about 150 MB that is never freed, so tests share one.
static sp<GameState> g_game;

struct OrganisationStart
{
	bool takenOver;
	std::map<StateRef<Organisation>, float> relations;
};
static std::map<UString, OrganisationStart> g_organisations;

// A started game whose only alien craft are the ones named here, all still in the dimension.
static sp<GameState> gameWithFleet(const std::map<UString, int> &fleet,
                                   UFOIncursion::PrimaryMission mission)
{
	if (!g_game)
	{
		g_game = mksp<GameState>();
		if (!loadStartedGameState(*g_game, g_common, g_gamestate))
		{
			g_game = nullptr;
			return nullptr;
		}
		g_organisations.clear();
		for (auto &org : g_game->organisations)
		{
			g_organisations[org.first] = {org.second->takenOver, org.second->current_relations};
		}
	}
	auto state = g_game;
	for (auto &org : state->organisations)
	{
		org.second->takenOver = g_organisations[org.first].takenOver;
		org.second->current_relations = g_organisations[org.first].relations;
	}
	state->totalScore.craftShotDownUFO = 0;
	std::vector<UString> old;
	for (auto &v : state->vehicles)
	{
		if (v.second->owner == state->getAliens())
		{
			old.push_back(v.first);
		}
	}
	for (auto &id : old)
	{
		state->vehicles[id]->die(*state, true);
	}
	state->cleanUpDeathNote();
	for (auto &pref : state->ufo_mission_preference)
	{
		pref.second->missionList = {mission};
	}
	auto alienCity = state->cities["CITYMAP_ALIEN"];
	for (auto &entry : fleet)
	{
		for (int i = 0; i < entry.second; i++)
		{
			alienCity->placeVehicle(*state, {state.get(), entry.first}, state->getAliens(),
			                        {40.0f, 40.0f, static_cast<float>(alienCity->size.z - 1)},
			                        0.0f);
		}
	}
	return state;
}

// The same, for a test that leaves the game unfit for others.
static sp<GameState> gameToWreck(const std::map<UString, int> &fleet,
                                 UFOIncursion::PrimaryMission mission)
{
	auto state = gameWithFleet(fleet, mission);
	g_game = nullptr;
	return state;
}

static std::list<sp<Vehicle>> launched(GameState &state, const UString &type)
{
	std::list<sp<Vehicle>> found;
	for (auto &v : state.vehicles)
	{
		if (v.second->owner == state.getAliens() && v.second->city.id == "CITYMAP_HUMAN" &&
		    v.second->type.id == type)
		{
			found.push_back(v.second);
		}
	}
	return found;
}

// Updates the craft alone until it is out of the gate. Craft come through one after another.
static bool arrive(GameState &state, Vehicle &v)
{
	for (int i = 0; i < 1000 && !v.tileObject; i++)
	{
		v.update(state, TICKS_PER_SECOND);
	}
	return (bool)v.tileObject;
}

// Heading for a gate, or already back in the dimension: a craft on its gate leaves at once.
static bool isLeaving(const Vehicle &v)
{
	return v.city.id == "CITYMAP_ALIEN" ||
	       (!v.missions.empty() &&
	        v.missions.front().type == VehicleMission::MissionType::GotoPortal);
}

// FUN_0006da88 at 0x6dbb8 sets the threshold to constitution * package percent / 100.
// FUN_000588f8, run in an emulator, sends any craft in [crash health, threshold) to a gate,
// and that includes an escort whose leader is still flying.
static bool test_damaged_craft_leave_at_package_percent()
{
	// Attack package 28: three Fast Attack Ships at 30% escorted by two Scouts at 40%.
	auto state =
	    gameWithFleet({{"VEHICLETYPE_ALIEN_FAST_ATTACK_SHIP", 3}, {"VEHICLETYPE_ALIEN_SCOUT", 2}},
	                  UFOIncursion::PrimaryMission::Attack);
	TEST_REQUIRE(state, "no game");
	state->invasion();
	auto leaders = launched(*state, "VEHICLETYPE_ALIEN_FAST_ATTACK_SHIP");
	auto escorts = launched(*state, "VEHICLETYPE_ALIEN_SCOUT");
	TEST_REQUIRE(leaders.size() == 3 && escorts.size() == 2, "launched {0} leaders, {1} escorts",
	             leaders.size(), escorts.size());

	auto escort = escorts.front();
	TEST_REQUIRE(arrive(*state, *escort), "escort did not come through the gate");
	// Scout constitution 120, so the threshold is 48. Its crash health is 35.
	escort->health = 48;
	escort->update(*state, 1);
	TEST_CHECK(!isLeaving(*escort), "escort left at the threshold");
	escort->health = 47;
	escort->update(*state, 1);
	TEST_CHECK(isLeaving(*escort), "escort at 47 of 120 stayed");

	// Subversion package 39: three Probes at 40%. Constitution 80, so the threshold is 32.
	state =
	    gameWithFleet({{"VEHICLETYPE_ALIEN_PROBE", 3}}, UFOIncursion::PrimaryMission::Subversion);
	TEST_REQUIRE(state, "no game");
	state->invasion();
	auto probes = launched(*state, "VEHICLETYPE_ALIEN_PROBE");
	TEST_REQUIRE(probes.size() == 3, "launched {0} probes", probes.size());
	auto probe = probes.front();
	TEST_REQUIRE(arrive(*state, *probe), "probe did not come through the gate");
	probe->health = 32;
	probe->update(*state, 1);
	TEST_CHECK(!isLeaving(*probe), "probe left at the threshold");
	probe->health = 31;
	probe->update(*state, 1);
	TEST_CHECK(isLeaving(*probe), "probe at 31 of 80 stayed");
	return true;
}

static bool hasShield(const Vehicle &v) { return v.getMaxShield() > 0; }

// FUN_0006da88 builds every craft through FUN_0005d6e4, which filters its gear against the
// score for UFOs shot down so far. The Escort's first gated module is its shield.
static bool test_escorts_launch_with_gear_for_the_score()
{
	for (const bool highScore : {false, true})
	{
		// Infiltration package 2: a Battleship and two Escorts.
		auto state =
		    gameWithFleet({{"VEHICLETYPE_ALIEN_BATTLESHIP", 1}, {"VEHICLETYPE_ALIEN_ESCORT", 2}},
		                  UFOIncursion::PrimaryMission::Infiltration);
		TEST_REQUIRE(state, "no game");
		state->totalScore.craftShotDownUFO = highScore ? 1000000 : 0;
		state->invasion();
		auto escorts = launched(*state, "VEHICLETYPE_ALIEN_ESCORT");
		TEST_REQUIRE(escorts.size() == 2, "launched {0} escorts", escorts.size());
		for (auto &escort : escorts)
		{
			TEST_CHECK(hasShield(*escort) == highScore, "high score {0}, shield {1}", highScore,
			           hasShield(*escort));
		}
	}
	return true;
}

// FUN_0005d288, the distance the original uses for target choice.
static int ufoDistance(Vec2<int> a, Vec2<int> b)
{
	const int dx = std::abs(a.x - b.x);
	const int dy = std::abs(a.y - b.y);
	return 2 * std::max(dx, dy) + std::min(dx, dy);
}

static const VehicleMission *findMission(const Vehicle &v, VehicleMission::MissionType type)
{
	for (auto &m : v.missions)
	{
		if (m.type == type)
		{
			return &m;
		}
	}
	return nullptr;
}

static Vec2<int> gateOf(const Vehicle &v)
{
	const auto p = v.city->portals.at(v.destinationPortalIndex)->getPosition();
	return {static_cast<int>(p.x), static_cast<int>(p.y)};
}

// Turns most of a building's tiles into rubble, leaving `keep` percent of its value.
static void wreck(GameState &state, Building &building, int keep)
{
	auto &map = *building.city->map;
	int left = 0;
	for (int z = 0; z < map.size.z; z++)
	{
		for (int y = building.bounds.p0.y; y < building.bounds.p1.y; y++)
		{
			for (int x = building.bounds.p0.x; x < building.bounds.p1.x; x++)
			{
				auto scenery = map.getTile(x, y, z)->presentScenery;
				if (scenery && scenery->type->tile_type == SceneryTileType::TileType::General)
				{
					left += scenery->type->value;
				}
			}
		}
	}
	for (int z = map.size.z - 1; z >= 0; z--)
	{
		for (int y = building.bounds.p0.y; y < building.bounds.p1.y; y++)
		{
			for (int x = building.bounds.p0.x; x < building.bounds.p1.x; x++)
			{
				auto scenery = map.getTile(x, y, z)->presentScenery;
				if (!scenery || scenery->type->tile_type != SceneryTileType::TileType::General ||
				    (left - scenery->type->value) * 100 < building.originalValue * keep)
				{
					continue;
				}
				left -= scenery->type->value;
				scenery->tileObject->removeFromMap();
				building.buildingPartChange(state, {x, y, z}, false);
			}
		}
	}
}

// FUN_00070140: Infiltration takes any standing building whose centre is within 60 of the gate,
// whoever owns it.
static bool test_infiltration_targets_are_near_the_gate()
{
	std::set<UString> targets;
	for (int run = 0; run < 6; run++)
	{
		// Infiltration package 18: three Scouts and two Probes.
		auto state = gameWithFleet({{"VEHICLETYPE_ALIEN_SCOUT", 3}, {"VEHICLETYPE_ALIEN_PROBE", 2}},
		                           UFOIncursion::PrimaryMission::Infiltration);
		TEST_REQUIRE(state, "no game");
		state->rng.seed(100 + run);
		state->invasion();
		auto scouts = launched(*state, "VEHICLETYPE_ALIEN_SCOUT");
		TEST_REQUIRE(scouts.size() == 3, "launched {0} scouts", scouts.size());
		for (auto &scout : scouts)
		{
			const auto m = findMission(*scout, VehicleMission::MissionType::InfiltrateSubvert);
			if (!m)
			{
				continue;
			}
			TEST_REQUIRE(m->targetBuilding, "infiltration has no target at launch");
			const int distance =
			    ufoDistance(gateOf(*scout), Building::boundsCenter(m->targetBuilding->bounds));
			TEST_CHECK(distance <= 60, "target is {0} away from the gate", distance);
			targets.insert(m->targetBuilding.id);
		}
	}
	TEST_CHECK(targets.size() > 5, "only {0} different targets", targets.size());
	return true;
}

// With nothing to infiltrate the craft wanders for its package's count of legs, then leaves
// (FUN_0006da88 at 0x6dd52, FUN_0003a910 at 0x3acf3). Package 18 gives its Scouts three.
static bool test_craft_without_a_target_wander_then_leave()
{
	auto state = gameToWreck({{"VEHICLETYPE_ALIEN_SCOUT", 3}, {"VEHICLETYPE_ALIEN_PROBE", 2}},
	                         UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	for (auto &b : state->cities["CITYMAP_HUMAN"]->buildings)
	{
		wreck(*state, *b, 0);
		TEST_REQUIRE(b->isRuined(), "{0} still stands", b.id);
	}
	state->invasion();
	auto scouts = launched(*state, "VEHICLETYPE_ALIEN_SCOUT");
	TEST_REQUIRE(scouts.size() == 3, "launched {0} scouts", scouts.size());
	for (auto &scout : scouts)
	{
		int legs = 0;
		for (auto &m : scout->missions)
		{
			TEST_CHECK(m.type != VehicleMission::MissionType::InfiltrateSubvert,
			           "scout infiltrates a ruin");
			if (m.type == VehicleMission::MissionType::GotoLocation)
			{
				legs++;
				// Zone 1 is the ring 10..90 of the original map, which starts at tile 20 here.
				TEST_CHECK(m.targetLocation.x >= 30 && m.targetLocation.x <= 110 &&
				               m.targetLocation.y >= 30 && m.targetLocation.y <= 110,
				           "leg to {0} is outside the package's zone", m.targetLocation);
			}
		}
		TEST_CHECK(legs == 3, "scout has {0} legs", legs);
	}
	return true;
}

// Only package 42 has escorts without a leader. They wander five legs.
static bool test_leaderless_escorts_wander()
{
	auto state = gameWithFleet({{"VEHICLETYPE_ALIEN_MOTHERSHIP", 1},
	                            {"VEHICLETYPE_ALIEN_ESCORT", 3},
	                            {"VEHICLETYPE_ALIEN_BOMBER", 2}},
	                           UFOIncursion::PrimaryMission::Overspawn);
	TEST_REQUIRE(state, "no game");
	state->invasion();
	auto escorts = launched(*state, "VEHICLETYPE_ALIEN_ESCORT");
	TEST_REQUIRE(escorts.size() == 3, "launched {0} escorts", escorts.size());
	for (auto &escort : escorts)
	{
		const auto legs = std::count_if(
		    escort->missions.begin(), escort->missions.end(), [](const VehicleMission &m)
		    { return m.type == VehicleMission::MissionType::GotoLocation; });
		TEST_CHECK(legs == 5, "escort has {0} legs", legs);
	}
	for (auto &bomber : launched(*state, "VEHICLETYPE_ALIEN_BOMBER"))
	{
		TEST_CHECK(findMission(*bomber, VehicleMission::MissionType::AttackBuilding),
		           "bomber does not attack");
	}
	return true;
}

// FUN_0006cfb4 at 0x6d1e0: one attack target per gate. The best of
// 200 - distance - the Aliens' view of the owner + random(100), never an ally or a victim.
static bool test_attack_targets()
{
	int enemies = 0;
	int attacks = 0;
	for (int run = 0; run < 12; run++)
	{
		// Attack package 27: three Destroyers.
		auto state = gameWithFleet({{"VEHICLETYPE_ALIEN_DESTROYER", 3}},
		                           UFOIncursion::PrimaryMission::Attack);
		TEST_REQUIRE(state, "no game");
		state->rng.seed(200 + run);
		auto taken = state->organisations["ORG_MEGAPOL"];
		taken->takenOver = true;
		// Government is the one organisation the Aliens hate in this test.
		auto aliens = state->getAliens();
		for (auto &org : state->organisations)
		{
			aliens->current_relations[{state.get(), org.first}] =
			    org.first == "ORG_GOVERNMENT" || org.first == "ORG_MEGAPOL" ? -100.0f : 60.0f;
		}
		state->invasion();
		std::map<int, UString> targetOfGate;
		for (auto &craft : launched(*state, "VEHICLETYPE_ALIEN_DESTROYER"))
		{
			const auto m = findMission(*craft, VehicleMission::MissionType::AttackBuilding);
			TEST_REQUIRE(m && m->targetBuilding, "no attack target at launch");
			attacks++;
			TEST_CHECK(!m->targetBuilding->owner->takenOver, "attacks a taken-over owner");
			enemies += m->targetBuilding->owner.id == "ORG_GOVERNMENT" ? 1 : 0;
			const auto known =
			    targetOfGate.emplace(craft->destinationPortalIndex, m->targetBuilding.id);
			TEST_CHECK(known.first->second == m->targetBuilding.id, "two targets for gate {0}",
			           craft->destinationPortalIndex);
		}
	}
	TEST_CHECK(attacks == 36, "{0} attacks", attacks);
	// Government owns a small part of the city. A 160 point lead outweighs most of the distance.
	TEST_CHECK(enemies >= 24, "only {0} of {1} attacks hit the enemy", enemies, attacks);
	return true;
}

// FUN_000702e4: with no known base, Subversion goes anywhere in the city, but not to an ally or
// an organisation the Aliens already run.
static bool test_subversion_targets()
{
	int far = 0;
	for (int run = 0; run < 6; run++)
	{
		auto state = gameWithFleet({{"VEHICLETYPE_ALIEN_PROBE", 3}},
		                           UFOIncursion::PrimaryMission::Subversion);
		TEST_REQUIRE(state, "no game");
		state->rng.seed(300 + run);
		for (auto &org : state->organisations)
		{
			org.second->takenOver = org.first != "ORG_GOVERNMENT" && org.first != "ORG_MEGAPOL";
		}
		state->getAliens()->current_relations[{state.get(), "ORG_MEGAPOL"}] = 75.0f;
		state->invasion();
		for (auto &craft : launched(*state, "VEHICLETYPE_ALIEN_PROBE"))
		{
			const auto m = findMission(*craft, VehicleMission::MissionType::InfiltrateSubvert);
			TEST_REQUIRE(m && m->targetBuilding, "no subversion target at launch");
			TEST_CHECK(m->targetBuilding->owner.id == "ORG_GOVERNMENT", "subverts {0}",
			           m->targetBuilding->owner.id);
			far +=
			    ufoDistance(gateOf(*craft), Building::boundsCenter(m->targetBuilding->bounds)) > 60;
		}
	}
	TEST_CHECK(far > 0, "every target was near the gate");
	return true;
}

// FUN_00070acc: a building is out once less than a tenth of its value stands, and its aliens die
// with it. The starting value in each .bld record equals the sum this engine computes.
static bool test_ruined_buildings()
{
	auto state = gameToWreck({}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	auto city = state->cities["CITYMAP_HUMAN"];
	auto building = city->buildings.front();
	TEST_REQUIRE(building->originalValue > 0, "building has no value");
	const StateRef<AgentType> spitter = {state.get(), "AGENTTYPE_SPITTER"};
	building->current_crew[spitter] = 10;
	wreck(*state, *building, 12);
	TEST_CHECK(!building->isRuined() && building->current_crew[spitter] == 10,
	           "a building with 12% left counts as ruined");
	wreck(*state, *building, 5);
	TEST_CHECK(building->isRuined() && building->isAlive(), "a building with 5% left still stands");
	TEST_CHECK(building->current_crew[spitter] == 0, "{0} aliens live in a ruin",
	           building->current_crew[spitter]);
	return true;
}

// The original halves inclusive bounds, so a building over tiles 10 to 13 has its centre at 11.
static bool test_building_centre()
{
	TEST_CHECK((Building::boundsCenter({{10, 20}, {14, 25}}) == Vec2<int>{11, 22}), "centre {0}",
	           Building::boundsCenter({{10, 20}, {14, 25}}));
	return true;
}

// The last step of a UFO's landing on a building, after its beam has played out.
static void land(GameState &state, const UString &craft, StateRef<Building> building, bool subvert)
{
	Vehicle ufo;
	ufo.type = {&state, craft};
	ufo.owner = state.getAliens();
	auto mission = VehicleMission::infiltrateOrSubvertBuilding(state, ufo, subvert, building);
	mission.missionCounter = 1;
	mission.start(state, ufo);
}

// FUN_0003a910 at 0x3ae7d: each species that lands gets its own chance to spread, and FUN_0005fddc
// fills a building up to 100 of a species.
static bool test_landed_aliens()
{
	auto state = gameWithFleet({}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	const StateRef<AgentType> spitter = {state.get(), "AGENTTYPE_SPITTER"};
	StateRef<Building> target = {state.get(), "BUILDING_RESCUE_ONE"};
	auto &buildings = state->cities["CITYMAP_HUMAN"]->buildings;
	const auto clear = [&buildings]()
	{
		for (auto &b : buildings)
		{
			b->current_crew.clear();
		}
	};

	clear();
	target->current_crew[spitter] = 98;
	target->depositAliens(*state, {{spitter, 4}});
	int spitters = 0;
	for (auto &b : buildings)
	{
		spitters += b->current_crew[spitter];
	}
	TEST_CHECK(spitters == 100, "4 spitters joined 98 and made {0}", spitters);

	int landedApart = 0;
	for (int run = 0; run < 100; run++)
	{
		clear();
		// A Mothership lands 5 eggs, 4 anthropods, 6 skeletoids, 4 spitters and 5 poppers.
		land(*state, "VEHICLETYPE_ALIEN_MOTHERSHIP", target, false);
		int neighbours = 0;
		for (auto &b : buildings)
		{
			neighbours += b.id != target.id && b->hasAliens();
		}
		landedApart += neighbours > 1;
	}
	TEST_CHECK(landedApart > 0, "no landing spreads to two buildings");
	return true;
}

// FUN_0003a910 at 0x3ae40 and 0x3b043: a crew that lands on a base attacks it and does not move
// in. A base with nobody in it is lost at once.
static bool test_landing_on_a_base()
{
	for (bool subvert : {false, true})
	{
		auto state = gameToWreck({}, UFOIncursion::PrimaryMission::Infiltration);
		TEST_REQUIRE(state, "no game");
		TEST_REQUIRE(!state->player_bases.empty(), "no base");
		const auto base = state->player_bases.begin()->second;
		auto building = base->building;
		TEST_REQUIRE(!building->currentAgents.empty(), "nobody is at the base");
		building->current_crew.clear();
		if (subvert)
		{
			land(*state, "VEHICLETYPE_ALIEN_PROBE", building, true);
			TEST_CHECK(base->knownToAliens && !building->hasAliens(),
			           "the first Subversion only finds the base");
		}
		for (int run = 0; run < 100; run++)
		{
			land(*state, "VEHICLETYPE_ALIEN_MOTHERSHIP", building, subvert);
			TEST_REQUIRE(!building->hasAliens(), "the attackers moved into the base");
			TEST_REQUIRE(base->knownToAliens == subvert, "the landing exposed the base");
		}
		TEST_CHECK(state->player_bases.size() == 1, "a base with agents was lost");
		building->currentAgents.clear();
		land(*state, "VEHICLETYPE_ALIEN_MOTHERSHIP", building, subvert);
		TEST_CHECK(state->player_bases.empty(), "an empty base survived");
	}
	return true;
}

// The base is defended against the crew that landed, not against aliens that already live there.
static bool test_base_attackers_are_the_landed_crew()
{
	auto state = gameToWreck({}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	auto building = state->player_bases.begin()->second->building;
	const StateRef<AgentType> spitter = {state.get(), "AGENTTYPE_SPITTER"};
	const StateRef<AgentType> anthropod = {state.get(), "AGENTTYPE_ANTHROPOD"};
	building->current_crew.clear();
	building->current_crew[spitter] = 7;
	const std::map<StateRef<AgentType>, int> crew = {{anthropod, 3}};
	std::list<StateRef<Agent>> agents;
	Battle::beginBattle(*state, false, state->getAliens(), agents, &crew, nullptr, nullptr, nullptr,
	                    building);
	TEST_REQUIRE((bool)state->current_battle, "no battle");
	int attackers = 0;
	for (auto &u : state->current_battle->units)
	{
		if (u.second->owner == state->getAliens())
		{
			attackers++;
			TEST_CHECK(u.second->agent->type == anthropod, "{0} attacks", u.second->agent->type.id);
		}
	}
	TEST_CHECK(attackers == 3, "{0} attackers", attackers);
	TEST_CHECK(building->current_crew[spitter] == 7, "{0} aliens left in the building",
	           building->current_crew[spitter]);
	state->current_battle = nullptr;
	return true;
}

// Ends a raid on the alien building with its objectives destroyed.
static void winRaid(GameState &state, const UString &building)
{
	auto battle = mksp<Battle>();
	battle->mode = Battle::Mode::RealTime;
	battle->mission_type = Battle::MissionType::RaidAliens;
	battle->mission_location_building = {&state, building};
	battle->currentActiveOrganisation = state.getPlayer();
	battle->locationOwner = state.getAliens();
	battle->participants = {state.getPlayer(), state.getAliens()};
	battle->buildingDisabled = true;
	state.current_battle = battle;
	Battle::exitBattle(state);
}

static int inDimension(const GameState &state, const UString &type)
{
	return std::count_if(state.vehicles.begin(), state.vehicles.end(),
	                     [&type](const auto &v)
	                     {
		                     return v.second->type.id == type && v.second->health > 0 &&
		                            v.second->city.id == "CITYMAP_ALIEN";
	                     });
}

// FUN_0006edac adds the week's craft, trims every type to its limit, and stops for good once the
// Control Chamber raid is won. The Organic Factory has nothing to do with it.
static bool test_ufo_growth()
{
	const UString probe = "VEHICLETYPE_ALIEN_PROBE";
	const UString scout = "VEHICLETYPE_ALIEN_SCOUT";
	auto state = gameToWreck({{scout, 18}}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	winRaid(*state, "BUILDING_ORGANIC_FACTORY");
	StateRef<Building>{state.get(), "BUILDING_ORGANIC_FACTORY"}->buildingParts.clear();
	state->updateUfoGrowth();
	TEST_CHECK(inDimension(*state, probe) == 9, "{0} Probes after a week",
	           inDimension(*state, probe));
	TEST_CHECK(inDimension(*state, scout) == 15, "{0} Scouts, the limit is 15",
	           inDimension(*state, scout));
	winRaid(*state, "BUILDING_CONTROL_CHAMBER");
	state->updateUfoGrowth();
	TEST_CHECK(inDimension(*state, probe) == 9, "{0} Probes after the Control Chamber fell",
	           inDimension(*state, probe));
	return true;
}

// FUN_000b32ac at 0xb33a6 arms the assault and FUN_00070938 gathers it: 10 to 20 craft of every
// type but the Probe, one of each type in turn.
static bool test_mass_assault()
{
	const UString probe = "VEHICLETYPE_ALIEN_PROBE";
	const UString scout = "VEHICLETYPE_ALIEN_SCOUT";
	const UString bomber = "VEHICLETYPE_ALIEN_BOMBER";
	auto state = gameToWreck({{probe, 15}, {scout, 15}, {bomber, 6}},
	                         UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	winRaid(*state, "BUILDING_CONTROL_CHAMBER");
	state->invasion();
	auto scouts = launched(*state, scout);
	auto bombers = launched(*state, bomber);
	TEST_CHECK(launched(*state, probe).empty(), "Probes joined the assault");
	TEST_CHECK(scouts.size() == 14 && bombers.size() == 6, "{0} Scouts and {1} Bombers attack",
	           scouts.size(), bombers.size());
	TEST_CHECK(inDimension(*state, scout) == 15, "{0} Scouts left in the dimension",
	           inDimension(*state, scout));
	std::set<UString> targets;
	for (auto &ufo : scouts)
	{
		const auto m = findMission(*ufo, VehicleMission::MissionType::AttackBuilding);
		TEST_REQUIRE(m && m->targetBuilding, "a Scout has nothing to attack");
		TEST_CHECK(m->missionCounter == 21, "the attack ends after {0} moves", m->missionCounter);
		targets.insert(m->targetBuilding.id);
	}
	TEST_CHECK(targets.size() > 1, "all Scouts attack the same building");

	// Once only: the next incursion is an ordinary one, three Scouts and two Probes.
	state->invasion();
	TEST_CHECK(launched(*state, scout).size() == 17 && launched(*state, probe).size() == 2,
	           "{0} Scouts and {1} Probes in the city", launched(*state, scout).size(),
	           launched(*state, probe).size());

	// Too few craft: an ordinary incursion comes at once and the assault is off.
	state = gameToWreck({{probe, 9}, {scout, 9}}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	winRaid(*state, "BUILDING_CONTROL_CHAMBER");
	state->invasion();
	TEST_CHECK(launched(*state, scout).size() == 3 && launched(*state, probe).size() == 2,
	           "{0} Scouts and {1} Probes in the city", launched(*state, scout).size(),
	           launched(*state, probe).size());
	TEST_CHECK(!state->massAssaultArmed, "the assault is still armed");
	return true;
}

// FUN_0005a918 at 0x5aca4: a craft that has levelled its target goes on to another.
static bool test_attackers_change_target()
{
	auto state =
	    gameToWreck({{"VEHICLETYPE_ALIEN_SCOUT", 1}}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	sp<Vehicle> scout;
	for (auto &v : state->vehicles)
	{
		if (v.second->type.id == "VEHICLETYPE_ALIEN_SCOUT" && v.second->health > 0)
		{
			scout = v.second;
		}
	}
	TEST_REQUIRE(scout, "no Scout");
	scout->city = {state.get(), "CITYMAP_HUMAN"};
	auto building = scout->city->buildings.front();
	auto mission = VehicleMission::attackBuilding(*state, *scout, building);
	building->buildingParts.clear();
	TEST_CHECK(!mission.isFinished(*state, *scout, false), "the attack is over");
	TEST_CHECK(mission.targetBuilding && mission.targetBuilding != building,
	           "the Scout still attacks the rubble");
	return true;
}

// FUN_000b32ac at 0xb3345.
static bool test_food_chamber_frees_the_mutants()
{
	auto state = gameToWreck({}, UFOIncursion::PrimaryMission::Infiltration);
	TEST_REQUIRE(state, "no game");
	StateRef<Organisation> mutants = {state.get(), "ORG_MUTANT_ALLIANCE"};
	mutants->takeOver(*state, true);
	winRaid(*state, "BUILDING_INCUBATOR_CHAMBER");
	TEST_CHECK(mutants->takenOver, "the wrong raid freed the Mutant Alliance");
	winRaid(*state, "BUILDING_FOOD_CHAMBER");
	TEST_CHECK(!mutants->takenOver && mutants->infiltrationValue == 0,
	           "taken over: {0}, infiltration {1}", mutants->takenOver, mutants->infiltrationValue);
	TEST_CHECK(mutants->getRelationTo(state->getPlayer()) == 100 &&
	               state->getPlayer()->getRelationTo(mutants) == 100,
	           "relation to X-COM {0}, back {1}", mutants->getRelationTo(state->getPlayer()),
	           state->getPlayer()->getRelationTo(mutants));
	TEST_CHECK(mutants->getRelationTo(state->getAliens()) == -100, "relation to the Aliens {0}",
	           mutants->getRelationTo(state->getAliens()));
	return true;
}

int main(int argc, char **argv)
{
	config().addPositionalArgument("common", "Common gamestate to load");
	config().addPositionalArgument("gamestate", "Gamestate to load");
	if (config().parseOptions(argc, argv))
	{
		return EXIT_FAILURE;
	}
	applyDeterministicTestConfig();
	g_common = config().getString("common");
	g_gamestate = config().getString("gamestate");
	if (g_common.empty() || g_gamestate.empty())
	{
		LogError("Must provide common and gamestate paths");
		return EXIT_FAILURE;
	}
	Framework fw("OpenApoc", false);
	const int result = runTestSuite({
	    {"damaged_craft_leave_at_package_percent", test_damaged_craft_leave_at_package_percent},
	    {"escorts_launch_with_gear_for_the_score", test_escorts_launch_with_gear_for_the_score},
	    {"infiltration_targets_are_near_the_gate", test_infiltration_targets_are_near_the_gate},
	    {"craft_without_a_target_wander_then_leave", test_craft_without_a_target_wander_then_leave},
	    {"leaderless_escorts_wander", test_leaderless_escorts_wander},
	    {"attack_targets", test_attack_targets},
	    {"subversion_targets", test_subversion_targets},
	    {"ruined_buildings", test_ruined_buildings},
	    {"building_centre", test_building_centre},
	    {"landed_aliens", test_landed_aliens},
	    {"landing_on_a_base", test_landing_on_a_base},
	    {"base_attackers_are_the_landed_crew", test_base_attackers_are_the_landed_crew},
	    {"ufo_growth", test_ufo_growth},
	    {"mass_assault", test_mass_assault},
	    {"attackers_change_target", test_attackers_change_target},
	    {"food_chamber_frees_the_mutants", test_food_chamber_frees_the_mutants},
	});
	// Before the framework goes
	g_game = nullptr;
	g_organisations.clear();
	return result;
}
