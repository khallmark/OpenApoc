// Battle rules taken from the original's tactical executable (TACP.EXE v1.0, SHA-1
// af32ccc371c153c514fb8e3cc80e765de380aef9), each checked on a hand-built battle.
//
// - Worn armour loses D' x 3 / A on every hit it stops, not only on hits that get through
//   (damage routine FUN_0005F860, armour step at file 0xBA2E4..0xBA334; upstream #1741).
// - An alien building raid does not end while one of its objectives stands, even with every
//   alien down, and ends once the last one falls (evaluator FUN_00022f90, objective check
//   FUN_00025310; upstream #1756). Raids on human buildings keep the kill-all rule.
// - A stunned objective unit counts as neutralised, so the Queenspawn can be taken alive.
// - Aliens that fought at a building never return to any building, and the ones the unit limit
//   left behind all move to one neighbour (UFO2P FUN_000b32ac -> FUN_0006f738; upstream #1738).
// - Units created for a battle are scaled by difficulty (UFO2P FUN_000ad93c, TACP FUN_0001f830):
//   health, speed, stamina, reactions x(100+4D)%, inaccuracy x(100-4D)%, armour x(100+16D)%.

#include "framework/configfile.h"
#include "framework/filesystem.h"
#include "framework/framework.h"
#include "game/state/battle/battle.h"
#include "game/state/battle/battledoor.h"
#include "game/state/battle/battlemappart.h"
#include "game/state/battle/battlescanner.h"
#include "game/state/battle/battleunit.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/vehicle.h"
#include "game/state/gamestate.h"
#include "game/state/gamestateintrospect.h"
#include "game/state/rules/aequipmenttype.h"
#include "game/state/rules/agenttype.h"
#include "game/state/rules/battle/battlemap.h"
#include "game/state/rules/battle/battlemapparttype.h"
#include "game/state/rules/battle/battlemaptileset.h"
#include "game/state/rules/battle/damage.h"
#include "game/state/shared/aequipment.h"
#include "game/state/shared/agent.h"
#include "game/state/shared/organisation.h"
#include "library/strings_format.h"
#include "tests/test_helpers.h"
#include <stdexcept>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

static sp<GameState> g_state;

namespace
{

StateRef<AgentType> findSoldierType(GameState &state)
{
	for (auto &t : state.agent_types)
	{
		if (t.second && t.second->role == AgentType::Role::Soldier && t.second->playable &&
		    t.second->equipment_layout && t.second->bodyType)
		{
			return {&state, t.first};
		}
	}
	return {};
}

sp<BattleUnit> makeUnit(GameState &state, const sp<Battle> &battle, StateRef<Organisation> owner,
                        StateRef<AgentType> agentType)
{
	auto agent = state.agent_generator.createAgent(state, owner, agentType);
	auto unit = mksp<BattleUnit>();
	unit->id = BattleUnit::generateObjectID(state);
	unit->agent = agent;
	unit->owner = owner;
	battle->units[unit->id] = unit;
	return unit;
}

sp<Battle> makeBattle(GameState &state, Battle::MissionType type)
{
	auto battle = mksp<Battle>();
	battle->mode = Battle::Mode::RealTime;
	battle->mission_type = type;
	battle->currentActiveOrganisation = state.getPlayer();
	battle->locationOwner = state.getAliens();
	battle->participants = {state.getPlayer(), state.getAliens()};
	state.current_battle = battle;
	return battle;
}

sp<BattleMapPart> addObjectivePart(GameState &state, Battle &battle)
{
	static int counter = 0;
	auto type = mksp<BattleMapPartType>();
	type->missionObjective = true;
	UString id = format("BATTLEMAPPART_TEST_OBJECTIVE_{}", counter++);
	state.battleMapTiles[id] = type;
	auto part = mksp<BattleMapPart>();
	part->type = {&state, id};
	battle.map_parts.push_back(part);
	return part;
}

} // namespace

static bool test_armour_wears_on_hits_it_stops()
{
	auto &state = *g_state;
	auto soldierType = findSoldierType(state);
	TEST_REQUIRE((bool)soldierType, "no playable soldier agent type in gamestate");
	auto battle = makeBattle(state, Battle::MissionType::RaidHumans);
	auto unit = makeUnit(state, battle, state.getPlayer(), soldierType);

	sp<AEquipment> armour;
	for (auto &e : state.agent_equipment)
	{
		if (e.second && e.second->type == AEquipmentType::Type::Armor &&
		    e.second->body_part == BodyPart::Body)
		{
			armour = unit->agent->addEquipmentByType(state, {&state, e.first}, true);
			if (armour)
			{
				break;
			}
		}
	}
	TEST_REQUIRE((bool)armour, "could not put body armour on the test soldier");
	armour->armor = 45;

	// Gas block type skips the hit sound (no sample list here); identity modifier for the
	// armour's own damage modifier, so D' is the raw roll.
	auto dt = mksp<DamageType>();
	dt->blockType = DamageType::BlockType::Gas;
	dt->effectType = DamageType::EffectType::None;
	dt->ignore_shield = true;
	dt->modifiers[armour->type->damage_modifier] = 100;
	state.damage_types["DAMAGETYPE_TEST_ARMOUR_WEAR"] = dt;
	StateRef<DamageType> damageType{&state, "DAMAGETYPE_TEST_ARMOUR_WEAR"};

	// Power 30 rolls 15..45. Against A = 45 nothing gets through, so the old code never wore
	// the armour; the original takes D' x 3 / 45 >= 1 off it on every such hit.
	const int healthBefore = unit->agent->modified_stats.health;
	state.rng.seed(0xa53);
	unit->applyDamage(state, 30, damageType, BodyPart::Body, DamageSource::Impact, {});
	TEST_REQUIRE(unit->agent->modified_stats.health == healthBefore,
	             "a hit armour 45 stops changed health {0} -> {1}", healthBefore,
	             unit->agent->modified_stats.health);
	TEST_REQUIRE(armour->armor >= 42 && armour->armor <= 44,
	             "armour {0} after one stopped hit of 15..45, expected 45 - (D' x 3 / 45)",
	             armour->armor);
	TEST_REQUIRE(unit->remainingNaturalArmour.empty(), "worn hit also wore natural armour");

	// Stun does not wear armour.
	dt->effectType = DamageType::EffectType::Stun;
	const int armourBefore = armour->armor;
	unit->applyDamage(state, 30, damageType, BodyPart::Body, DamageSource::Impact, {});
	TEST_REQUIRE(armour->armor == armourBefore, "stun damage wore armour {0} -> {1}", armourBefore,
	             armour->armor);

	state.current_battle = nullptr;
	return true;
}

static bool test_natural_armour_wears()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	StateRef<AgentType> type{&state, "AGENTTYPE_SKELETOID"};
	auto unit = makeUnit(state, battle, state.getAliens(), type);
	unit->agent->applyBattleDifficulty(4);
	auto dt = mksp<DamageType>();
	dt->blockType = DamageType::BlockType::Gas;
	state.damage_types["DAMAGETYPE_TEST_NATURAL_WEAR"] = dt;
	StateRef<DamageType> damageType{&state, "DAMAGETYPE_TEST_NATURAL_WEAR"};
	auto hit = [&](const sp<BattleUnit> &target, int roll, int percent = 100)
	{
		// Find the roll on this platform's uniform_int_distribution without consuming it.
		for (unsigned seed = 0; seed < 1000; seed++)
		{
			state.rng.seed(seed);
			auto probe = state.rng;
			if (randDamage050150(probe, roll) == roll)
			{
				dt->modifiers[target->agent->type->damage_modifier] = percent;
				const int before = target->agent->modified_stats.health;
				target->applyDamage(state, roll, damageType, BodyPart::Body, DamageSource::Impact,
				                    {});
				return before - target->agent->modified_stats.health;
			}
		}
		throw std::runtime_error("could not produce fixed damage roll");
	};
	TEST_REQUIRE(hit(unit, 8) == 0 && unit->getNaturalArmour(BodyPart::Body) == 26,
	             "sub-threshold hit changed scaled Skeletoid armour or health");
	const int first = hit(unit, 30);
	const int remaining = unit->getNaturalArmour(BodyPart::Body);
	const int second = hit(unit, 30);
	TEST_REQUIRE(first == 4 && remaining == 23 && second == 7,
	             "health losses {0}, {1}; armour after first hit {2}", first, second, remaining);
	auto other = makeUnit(state, battle, state.getAliens(), type);
	other->agent->applyBattleDifficulty(4);
	TEST_REQUIRE(unit->getNaturalArmour(BodyPart::Body) == 20 &&
	                 unit->getNaturalArmour(BodyPart::Legs) == 24 &&
	                 other->getNaturalArmour(BodyPart::Body) == 26,
	             "wear should affect only the struck unit and part");

	auto mega = makeUnit(state, battle, state.getAliens(), {&state, "AGENTTYPE_MEGASPAWN"});
	mega->agent->applyBattleDifficulty(4);
	TEST_REQUIRE(hit(mega, 39, 50) == 0 && mega->getNaturalArmour(BodyPart::Body) == 60,
	             "modified hit of 19 wore armour 60");
	TEST_REQUIRE(hit(mega, 40, 50) == 0 && mega->getNaturalArmour(BodyPart::Body) == 59,
	             "modified hit of 20 should wear exactly one point");
	dt->effectType = DamageType::EffectType::Stun;
	hit(mega, 40);
	TEST_REQUIRE(mega->getNaturalArmour(BodyPart::Body) == 59, "stun wore natural armour");
	dt->effectType = DamageType::EffectType::None;

	for (int value : {3, 2})
	{
		other->remainingNaturalArmour[BodyPart::Body] = value;
		TEST_REQUIRE(hit(other, 3) == 3 - value && other->getNaturalArmour(BodyPart::Body) == 0,
		             "depletion from {0} did not protect against the current hit", value);
	}
	TEST_REQUIRE(hit(other, 6, 50) == 3, "depleted armour blocked modified damage");
	auto soldier = makeUnit(state, battle, state.getPlayer(), findSoldierType(state));
	TEST_REQUIRE(hit(soldier, 6) == 6, "unarmoured soldier did not take the full hit");

	const auto path = fs::temp_directory_path() / format("openapoc-armour-{0}", getpid());
	TEST_REQUIRE(state.saveGame(path.string()), "could not save battle armour");
	GameState loaded;
	const bool success = loaded.loadGame(path.string());
	fs::remove(path);
	auto restored = loaded.current_battle;
	loaded.current_battle = nullptr;
	TEST_REQUIRE(success && restored, "could not reload battle armour");
	TEST_REQUIRE(restored->units.at(unit->id)->getNaturalArmour(BodyPart::Body) == 20 &&
	                 restored->units.at(other->id)->getNaturalArmour(BodyPart::Body) == 0,
	             "save restored worn or depleted armour");
	state.current_battle = nullptr;
	return true;
}

static bool test_alien_raid_waits_for_objectives()
{
	auto &state = *g_state;
	auto soldierType = findSoldierType(state);
	TEST_REQUIRE((bool)soldierType, "no playable soldier agent type in gamestate");

	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	makeUnit(state, battle, state.getPlayer(), soldierType);
	auto objective = addObjectivePart(state, *battle);
	battle->buildingCanBeDisabled = !battle->tryDisableBuilding();
	TEST_REQUIRE(battle->buildingCanBeDisabled, "an intact objective must keep the building up");

	// Every alien is down (there are none), the objective stands: the raid goes on.
	battle->checkMissionEnd(state, false, true);
	TEST_REQUIRE(battle->playerWon, "player with the field should still lead the battle");
	TEST_REQUIRE(battle->missionEndTimer == 0,
	             "alien raid ended with its objective intact (timer {0})", battle->missionEndTimer);

	// Destroying the last objective disables the building and ends the raid.
	objective->destroyed = true;
	battle->checkIfBuildingDisabled(state);
	TEST_REQUIRE(battle->buildingDisabled, "destroying the only objective did not disable it");
	TEST_REQUIRE(battle->missionEndTimer > 0, "the raid did not end once its last objective fell");

	// A raid on a human building keeps the kill-all rule.
	auto humanRaid = makeBattle(state, Battle::MissionType::RaidHumans);
	makeUnit(state, humanRaid, state.getPlayer(), soldierType);
	addObjectivePart(state, *humanRaid);
	humanRaid->buildingCanBeDisabled = true;
	humanRaid->checkMissionEnd(state, false, true);
	TEST_REQUIRE(humanRaid->missionEndTimer > 0,
	             "a human building raid with no hostiles left did not end");

	state.current_battle = nullptr;
	return true;
}

static bool test_gate_victory_requires_last_generator()
{
	auto &state = *g_state;
	BattleMapTileset tileset;
	TEST_REQUIRE(tileset.loadTileset(state, BattleMapTileset::getTilesetPath() + "/48gate"),
	             "Gate tileset missing");
	const UString generator = "BATTLEMAPPART_48gate_FT_138";
	for (bool destroyed : {false, true})
	{
		auto site = mksp<Building>();
		site->owner = state.getAliens();
		site->victory = true;
		state.buildings["BUILDING_TEST_GATE"] = site;
		auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
		battle->mission_location_building = {&state, "BUILDING_TEST_GATE"};
		state.battleMapTiles[generator] = tileset.map_part_types.at(generator);
		auto part = mksp<BattleMapPart>();
		part->type = {&state, generator};
		battle->map_parts.push_back(part);
		battle->buildingCanBeDisabled = !battle->tryDisableBuilding();
		if (destroyed)
		{
			// The squad destroyed the last generator and evacuated.
			part->destroyed = true;
			battle->checkIfBuildingDisabled(state);
		}
		else
		{
			makeUnit(state, battle, state.getPlayer(), findSoldierType(state));
		}
		battle->checkMissionEnd(state, false, true);
		TEST_REQUIRE(battle->playerWon != destroyed, "expected opposite field control");
		state.eventFromBattle = GameEventType::None;
		Battle::finishBattle(state);
		Battle::exitBattle(state);
		TEST_REQUIRE((state.eventFromBattle == GameEventType::GameWon) == destroyed,
		             "Gate victory must depend on feature 138, not field control");
	}
	return true;
}

static bool test_spawn_objectives_can_recover()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	battle->battle_map = {&state, "BATTLEMAP_40spawn"};
	makeUnit(state, battle, state.getPlayer(), findSoldierType(state));
	auto queen = makeUnit(state, battle, state.getAliens(), {&state, "AGENTTYPE_QUEENSPAWN"});
	battle->buildingCanBeDisabled = !battle->tryDisableBuilding();
	queen->stunDamage = queen->agent->getHealth() + 1;
	battle->checkIfBuildingDisabled(state);
	queen->updateRegen(state, TICKS_PER_SECOND);
	TEST_REQUIRE(battle->buildingDisabled && battle->missionEndTimer > 0,
	             "stun equal to health should still neutralise the Queen");
	queen->updateRegen(state, TICKS_PER_SECOND);
	TEST_REQUIRE(!battle->buildingDisabled && battle->missionEndTimer == 0,
	             "recovery must reopen the raid and cancel the countdown");
	queen->current_body_state = queen->target_body_state = BodyState::Downed;
	TEST_REQUIRE(!battle->tryDisableBuilding(), "recovery need not wait for the rise animation");
	queen->stunDamage = queen->agent->getHealth();
	auto egg = makeUnit(state, battle, state.getAliens(), {&state, "AGENTTYPE_MULTIWORM_EGG"});
	TEST_REQUIRE(!battle->tryDisableBuilding(), "a live egg should hold the Spawning Chamber");
	battle->battle_map = {&state, "BATTLEMAP_39incub"};
	TEST_REQUIRE(battle->tryDisableBuilding(), "eggs should not block other raids");
	battle->battle_map = {&state, "BATTLEMAP_40spawn"};
	egg->stunDamage = egg->agent->getHealth();
	battle->checkIfBuildingDisabled(state);
	TEST_REQUIRE(battle->buildingDisabled && battle->missionEndTimer > 0,
	             "neutralising both objectives should restart the countdown");
	state.current_battle = nullptr;
	return true;
}

static bool test_stunned_objective_unit_is_neutralised()
{
	auto &state = *g_state;
	auto building = mksp<Building>();
	building->owner = state.getAliens();
	state.buildings["BUILDING_TEST_OBJECTIVE"] = building;

	for (bool stunned : {false, true})
	{
		auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
		battle->mission_location_building = {&state, "BUILDING_TEST_OBJECTIVE"};
		battle->battle_map = {&state, "BATTLEMAP_40spawn"};
		auto queen = makeUnit(state, battle, state.getAliens(), {&state, "AGENTTYPE_QUEENSPAWN"});
		battle->buildingCanBeDisabled = !battle->tryDisableBuilding();
		TEST_REQUIRE(battle->buildingCanBeDisabled, "a conscious objective must hold the building");
		// Start with a stale flag either way, as an old save can carry a prior stun.
		battle->buildingDisabled = !stunned;
		if (stunned)
		{
			queen->stunDamage = queen->agent->getHealth();
		}

		// The squad evacuated. Removing enemies for debriefing must not complete the objective.
		state.eventFromBattle = GameEventType::None;
		Battle::finishBattle(state);
		const auto report = introspectGameState(state, "battle");
		TEST_REQUIRE(report.find(stunned ? "building_disabled=1" : "building_disabled=0") !=
		                 UString::npos,
		             "debriefing must report the objective before exit: {0}", report);
		Battle::exitBattle(state);
		TEST_REQUIRE(
		    state.eventFromBattle ==
		        (stunned ? GameEventType::MissionCompletedBuildingAlien : GameEventType::None),
		    "raid credit must reflect the objective before cleanup (stunned={0})", stunned);
	}
	return true;
}

static bool test_building_battle_aliens_do_not_return()
{
	auto &state = *g_state;
	auto city = state.cities["CITYMAP_HUMAN"];
	StateRef<Building> building;
	for (auto &b : city->buildings)
	{
		if (b->owner != state.getPlayer() && b->owner != state.getAliens() && !b->base &&
		    b->function->detectionWeight > 0 && !b->hasAliens() &&
		    Building::pickNearbyIntact(state, *city, Building::boundsCenter(b->bounds)))
		{
			building = b;
			break;
		}
	}
	TEST_REQUIRE((bool)building, "no human building with a neighbour");
	std::map<UString, int> crewBefore;
	for (auto &b : city->buildings)
	{
		crewBefore[b.id] = b->current_crew.empty() ? 0 : 1;
	}
	const StateRef<AgentType> anthropod = {&state, "AGENTTYPE_ANTHROPOD"};

	// 40 Anthropods: the unit limit spawns 36 and the other 4 stay in the building.
	building->current_crew.clear();
	building->current_crew[anthropod] = MAX_UNITS_PER_SIDE + 4;
	std::list<StateRef<Agent>> noAgents;
	// Earlier tests left stand-in map parts behind, and loadTilesets skips any non-empty set.
	state.battleMapTiles.clear();
	Battle::beginBattle(state, false, state.getAliens(), noAgents, nullptr, nullptr, nullptr,
	                    nullptr, building);
	TEST_REQUIRE((bool)state.current_battle, "beginBattle made no battle");
	TEST_REQUIRE(building->current_crew[anthropod] == 4, "{0} Anthropods left in the building",
	             building->current_crew[anthropod]);
	state.current_battle = nullptr;

	// The player loses with 5 aliens standing and 1 retreated. None of them come back, and the 4
	// left behind all move to one neighbour.
	auto soldierType = findSoldierType(state);
	TEST_REQUIRE((bool)soldierType, "no playable soldier agent type in gamestate");
	auto battle = makeBattle(state, Battle::MissionType::RaidHumans);
	battle->mission_location_building = building;
	battle->playerWon = false;
	for (int i = 0; i < 6; i++)
	{
		auto unit = makeUnit(state, battle, state.getAliens(), anthropod);
		unit->retreated = i == 0;
	}
	Battle::finishBattle(state);
	state.current_battle = nullptr;

	TEST_REQUIRE(building->current_crew[anthropod] == 0, "{0} Anthropods back in the building",
	             building->current_crew[anthropod]);
	int neighbours = 0;
	int moved = 0;
	for (auto &b : city->buildings)
	{
		if (b == building || crewBefore[b.id])
		{
			continue;
		}
		const int count = b->current_crew[anthropod];
		if (count > 0)
		{
			neighbours++;
			moved += count;
			b->current_crew.erase(anthropod);
		}
	}
	TEST_REQUIRE(neighbours == 1 && moved == 4, "{0} Anthropods spread over {1} buildings", moved,
	             neighbours);
	return true;
}

static bool test_battle_units_scale_with_difficulty()
{
	auto &state = *g_state;
	const StateRef<AgentType> anthropod = {&state, "AGENTTYPE_ANTHROPOD"};
	TEST_REQUIRE(anthropod->min_stats.health == anthropod->max_stats.health &&
	                 anthropod->min_stats.accuracy == anthropod->max_stats.accuracy,
	             "Anthropod stats are expected to be fixed");
	const int health = anthropod->min_stats.health;
	const int accuracy = anthropod->min_stats.accuracy;
	TEST_REQUIRE(accuracy == 0, "Anthropod accuracy {0}, want 0", accuracy);

	auto novice = state.agent_generator.createAgent(state, state.getAliens(), anthropod);
	novice->applyBattleDifficulty(0);
	TEST_REQUIRE(novice->current_stats.health == health && novice->current_stats.accuracy == 0,
	             "difficulty 0 changed Anthropod stats");

	auto superhuman = state.agent_generator.createAgent(state, state.getAliens(), anthropod);
	superhuman->applyBattleDifficulty(4);
	TEST_REQUIRE(superhuman->current_stats.health == health * 116 / 100,
	             "superhuman health {0}, base {1}", superhuman->current_stats.health, health);
	// Inaccuracy 100 x 84% = 84, so shown accuracy rises to 16.
	TEST_REQUIRE(superhuman->current_stats.accuracy == 16, "superhuman accuracy {0}",
	             superhuman->current_stats.accuracy);

	StateRef<AgentType> armoured;
	for (auto &t : state.agent_types)
	{
		if (!t.second->playable && t.second->armor.count(BodyPart::Body) &&
		    t.second->armor.at(BodyPart::Body) > 0 && t.first != "AGENTTYPE_CORPORATE_BOSS")
		{
			armoured = {&state, t.first};
			break;
		}
	}
	TEST_REQUIRE((bool)armoured, "no type with natural armour");
	auto tough = state.agent_generator.createAgent(state, state.getAliens(), armoured);
	tough->applyBattleDifficulty(4);
	const int baseArmour = armoured->armor.at(BodyPart::Body);
	TEST_REQUIRE(tough->getNaturalArmour(BodyPart::Body) == baseArmour * 164 / 100,
	             "{0} superhuman armour {1}, base {2}", armoured.id,
	             tough->getNaturalArmour(BodyPart::Body), baseArmour);

	auto soldierType = findSoldierType(state);
	auto soldier = state.agent_generator.createAgent(state, state.getPlayer(), soldierType);
	const auto before = soldier->current_stats.health;
	soldier->applyBattleDifficulty(4);
	TEST_REQUIRE(soldier->current_stats.health == before, "X-COM soldier was scaled");
	return true;
}

// Reinforcements roll their equipment on arrival. Drawing a held item whose images are not
// loaded crashed alien building raids, so every item has to be ready before any arrive.
static bool test_reinforcement_items_can_be_drawn()
{
	auto &state = *g_state;
	TEST_REQUIRE(!state.getAliens()->guard_types_reinforcements.empty(),
	             "aliens have no reinforcement types");
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	battle->battle_map = {&state, "BATTLEMAP_40spawn"};
	battle->size = {20, 20, 2};
	battle->initBattle(state, true);
	int drawable = 0;
	for (auto &e : state.agent_equipment)
	{
		for (auto &pack : {e.second->held_image_pack, e.second->body_image_pack})
		{
			if (!pack.id.empty())
			{
				TEST_REQUIRE(state.battle_unit_image_packs.count(pack.id), "{0} needs {1}", e.first,
				             pack.id);
				drawable++;
			}
		}
	}
	TEST_REQUIRE(drawable > 0, "no item has battle images");
	state.current_battle = nullptr;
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

	const auto common = config().getString("common");
	const auto gamestate = config().getString("gamestate");
	if (common.empty() || gamestate.empty())
	{
		LogError("Must provide common and gamestate paths");
		return EXIT_FAILURE;
	}

	Framework fw("OpenApoc", false);
	g_state = mksp<GameState>();
	if (!loadStartedGameState(*g_state, common, gamestate))
	{
		return EXIT_FAILURE;
	}

	const int rc = runTestSuite({
	    {"armour_wears_on_hits_it_stops", test_armour_wears_on_hits_it_stops},
	    {"natural_armour_wears", test_natural_armour_wears},
	    {"alien_raid_waits_for_objectives", test_alien_raid_waits_for_objectives},
	    {"gate_victory_requires_last_generator", test_gate_victory_requires_last_generator},
	    {"spawn_objectives_can_recover", test_spawn_objectives_can_recover},
	    {"stunned_objective_unit_is_neutralised", test_stunned_objective_unit_is_neutralised},
	    {"building_battle_aliens_do_not_return", test_building_battle_aliens_do_not_return},
	    {"battle_units_scale_with_difficulty", test_battle_units_scale_with_difficulty},
	    {"reinforcement_items_can_be_drawn", test_reinforcement_items_can_be_drawn},
	});
	// The synthetic battles carry no mission location; ~GameState() would exit them.
	g_state->current_battle = nullptr;
	g_state.reset();
	return rc;
}
