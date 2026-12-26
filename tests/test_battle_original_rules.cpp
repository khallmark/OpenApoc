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
#include <algorithm>
#include <stdexcept>
#include <tuple>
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

	// Gas block type skips the hit sound (no sample list here); identity modifiers for the armour
	// and its wearer, so D' is the raw roll.
	auto dt = mksp<DamageType>();
	dt->blockType = DamageType::BlockType::Gas;
	dt->effectType = DamageType::EffectType::None;
	dt->ignore_shield = true;
	dt->modifiers[armour->type->damage_modifier] = 100;
	dt->modifiers[unit->agent->type->damage_modifier] = 100;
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
	                 unit->getNaturalArmour(BodyPart::Legs) == 22 &&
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

namespace
{

// These are applied as blasts, which have no roll, so every expected value below is exact.
StateRef<DamageType> makeExactDamage(GameState &state, const UString &name,
                                     DamageType::EffectType effect)
{
	auto dt = mksp<DamageType>();
	dt->blockType = DamageType::BlockType::Gas; // no hit sound
	dt->effectType = effect;
	for (auto &m : state.damage_modifiers)
	{
		dt->modifiers[{&state, m.first}] = 100;
	}
	const UString id = "DAMAGETYPE_TEST_" + name;
	state.damage_types[id] = dt;
	return {&state, id};
}

int healthLost(GameState &state, BattleUnit &unit, int power, StateRef<DamageType> type,
               BodyPart part)
{
	const int before = unit.agent->modified_stats.health;
	unit.applyDamage(state, power, type, part, DamageSource::Blast, {});
	return before - unit.agent->modified_stats.health;
}

sp<BattleUnit> makeSturdyUnit(GameState &state, const sp<Battle> &battle,
                              StateRef<Organisation> owner, StateRef<AgentType> type, int health)
{
	auto unit = makeUnit(state, battle, owner, type);
	unit->agent->current_stats.health = health;
	unit->agent->modified_stats.health = health;
	for (auto part :
	     {BodyPart::Body, BodyPart::Legs, BodyPart::Helmet, BodyPart::LeftArm, BodyPart::RightArm})
	{
		unit->remainingNaturalArmour[part] = 0;
	}
	return unit;
}

} // namespace

// agent_type_data words 0x46..0x4E, UFO2P.EXE file 0x155574 + 106 x type
static bool test_natural_armour_is_on_the_right_part()
{
	auto &state = *g_state;
	const std::map<UString, std::array<int, 3>> expected = {{"AGENTTYPE_SKELETOID", {14, 16, 15}},
	                                                        {"AGENTTYPE_SPITTER", {7, 7, 6}},
	                                                        {"AGENTTYPE_MEGASPAWN", {28, 37, 34}},
	                                                        {"AGENTTYPE_MULTIWORM", {3, 8, 7}}};
	for (const auto &[id, armour] : expected)
	{
		StateRef<AgentType> type{&state, id};
		TEST_REQUIRE(type->armor.at(BodyPart::Legs) == armour[0] &&
		                 type->armor.at(BodyPart::Body) == armour[1] &&
		                 type->armor.at(BodyPart::Helmet) == armour[2],
		             "{0} legs {1} body {2} head {3}", id, type->armor.at(BodyPart::Legs),
		             type->armor.at(BodyPart::Body), type->armor.at(BodyPart::Helmet));
	}
	return true;
}

// 0x5FC40: arms and legs of human-shaped units lose at most a third of maximum health per hit.
static bool test_limb_hits_are_capped()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	auto damage = makeExactDamage(state, "LIMB_CAP", DamageType::EffectType::None);
	const std::vector<std::tuple<UString, BodyPart, int>> cases = {
	    {"AGENTTYPE_ANTHROPOD", BodyPart::Legs, 33},
	    {"AGENTTYPE_ANTHROPOD", BodyPart::LeftArm, 33},
	    {"AGENTTYPE_ANTHROPOD", BodyPart::RightArm, 33},
	    {"AGENTTYPE_ANTHROPOD", BodyPart::Helmet, 60},
	    {"AGENTTYPE_ANTHROPOD", BodyPart::Body, 60},
	    {"AGENTTYPE_X-COM_AGENT_HUMAN", BodyPart::Legs, 33},
	    {"AGENTTYPE_X-COM_AGENT_HUMAN", BodyPart::Helmet, 60},
	    {"AGENTTYPE_QUEENSPAWN", BodyPart::Legs, 60},
	    {"AGENTTYPE_QUEENSPAWN", BodyPart::LeftArm, 60}};
	for (const auto &[id, part, want] : cases)
	{
		auto unit = makeSturdyUnit(state, battle, state.getAliens(), {&state, id}, 101);
		const int lost = healthLost(state, *unit, 60, damage, part);
		TEST_REQUIRE(lost == want, "{0} part {1} lost {2}, want {3}", id, (int)part, lost, want);
	}
	auto unit =
	    makeSturdyUnit(state, battle, state.getAliens(), {&state, "AGENTTYPE_ANTHROPOD"}, 101);
	TEST_REQUIRE(healthLost(state, *unit, 33, damage, BodyPart::Legs) == 33, "33 was capped");
	state.current_battle = nullptr;
	return true;
}

// 0x5FA00..0x5FBBC and 0x605AD..0x606C0
static bool test_wearer_modifier_applies_behind_worn_armour()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidHumans);
	auto unit = makeSturdyUnit(state, battle, state.getPlayer(),
	                           {&state, "AGENTTYPE_X-COM_AGENT_HUMAN"}, 200);
	auto armour =
	    unit->agent->addEquipmentByType(state, {&state, "AEQUIPMENTTYPE_MEGAPOL_BODY_ARMOR"}, true);
	TEST_REQUIRE((bool)armour, "could not put body armour on the test soldier");
	auto damage = makeExactDamage(state, "WORN", DamageType::EffectType::None);
	damage->modifiers[armour->type->damage_modifier] = 150;
	damage->modifiers[unit->agent->type->damage_modifier] = 50;

	// (40 x 150% - 20) x 50%
	armour->armor = 20;
	const int lost = healthLost(state, *unit, 40, damage, BodyPart::Body);
	TEST_REQUIRE(lost == 20, "lost {0}, want 20", lost);
	TEST_REQUIRE(armour->armor == 11, "armour {0}, want 20 - 60 x 3 / 20", armour->armor);

	// Stun meets the armour's full rating, however worn it is.
	damage->effectType = DamageType::EffectType::Stun;
	const int rating = armour->type->armor;
	unit->applyDamage(state, 100, damage, BodyPart::Body, DamageSource::Blast, {});
	TEST_REQUIRE(unit->stunDamage == (150 - rating) / 2, "stun {0} against rating {1}",
	             unit->stunDamage, rating);

	// Stun is reduced by the unit's own modifier both before and after natural armour.
	auto alien =
	    makeSturdyUnit(state, battle, state.getAliens(), {&state, "AGENTTYPE_ANTHROPOD"}, 200);
	damage->modifiers[alien->agent->type->damage_modifier] = 50;
	alien->remainingNaturalArmour[BodyPart::Body] = 10;
	alien->applyDamage(state, 100, damage, BodyPart::Body, DamageSource::Blast, {});
	TEST_REQUIRE(alien->stunDamage == 20, "alien stun {0}, want (100/2 - 10)/2", alien->stunDamage);
	damage->modifiers[alien->agent->type->damage_modifier] = 100;
	alien->stunDamage = 250;
	alien->applyDamage(state, 100, damage, BodyPart::Body, DamageSource::Blast, {});
	TEST_REQUIRE(alien->stunDamage == 255, "stun {0} should stop at 255", alien->stunDamage);
	state.current_battle = nullptr;
	return true;
}

// 0x5F8AE..0x5F95F, 0x57A04, 0x64FFC, 0x6508C and 0x60569
static bool test_shields_add_up_and_break()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	const StateRef<AEquipmentType> shieldType{&state, "AEQUIPMENTTYPE_PERSONAL_DISRUPTOR_SHIELD"};
	const StateRef<AgentType> human{&state, "AGENTTYPE_X-COM_AGENT_HUMAN"};
	auto damage = makeExactDamage(state, "SHIELD", DamageType::EffectType::None);
	auto shielded = [&](std::vector<int> charges)
	{
		auto unit = makeSturdyUnit(state, battle, state.getAliens(), human, 1000);
		for (int charge : charges)
		{
			unit->agent->addEquipmentByType(state, shieldType, true)->ammo = charge;
		}
		unit->updateDisruptorShield(state, 0);
		return unit;
	};
	auto charges = [&](const BattleUnit &unit)
	{
		std::multiset<int> left;
		for (auto &e : unit.agent->equipment)
		{
			if (e->type == shieldType)
			{
				left.insert(e->ammo);
			}
		}
		return left;
	};

	auto unit = shielded({100, 100});
	TEST_REQUIRE(unit->disruptorShieldCurrent == 200, "two shields hold {0}",
	             unit->disruptorShieldCurrent);
	TEST_REQUIRE(healthLost(state, *unit, 130, damage, BodyPart::Body) == 0,
	             "130 got through two shields");
	unit->updateDisruptorShield(state, 0);
	TEST_REQUIRE(charges(*unit) == std::multiset<int>{70} && unit->disruptorShieldCurrent == 70,
	             "130 should destroy one shield and leave 70 in the other, buffer {0}",
	             unit->disruptorShieldCurrent);

	// The shield's own modifier applies, and stays applied to a hit that breaks it.
	damage->modifiers[shieldType->damage_modifier] = 50;
	TEST_REQUIRE(healthLost(state, *unit, 120, damage, BodyPart::Body) == 0,
	             "120 x 50% should not break 70 points");
	TEST_REQUIRE(charges(*unit) == std::multiset<int>{10}, "60 should leave 10 points");
	const int lost = healthLost(state, *unit, 120, damage, BodyPart::Body);
	TEST_REQUIRE(lost == 60 && charges(*unit).empty(), "broken shield let {0} through, want 60",
	             lost);

	// Stun only loses the shield's points.
	damage->effectType = DamageType::EffectType::Stun;
	unit = shielded({30});
	unit->applyDamage(state, 100, damage, BodyPart::Body, DamageSource::Blast, {});
	TEST_REQUIRE(unit->stunDamage == 20 && charges(*unit) == std::multiset<int>{30},
	             "stun {0}, want 100 x 50% - 30 with the shield untouched", unit->stunDamage);
	state.current_battle = nullptr;
	return true;
}

// 0x5FBDF..0x5FC3E
static bool test_a_part_is_wounded_once_by_the_whole_hit()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidHumans);
	auto damage = makeExactDamage(state, "WOUND", DamageType::EffectType::None);
	const StateRef<AgentType> human{&state, "AGENTTYPE_X-COM_AGENT_HUMAN"};
	int wounded = 0;
	for (int i = 0; i < 200; i++)
	{
		// 90 of 100 health wounds 9 times in 10. The capped 33 would only do so 1 time in 3.
		auto unit = makeSturdyUnit(state, battle, state.getAliens(), human, 100);
		unit->applyDamage(state, 90, damage, BodyPart::Legs, DamageSource::Blast, {});
		wounded += unit->fatalWounds[BodyPart::Legs];
	}
	TEST_REQUIRE(wounded > 150, "{0} of 200 hits for 90% of health wounded", wounded);

	auto unit = makeSturdyUnit(state, battle, state.getAliens(), human, 1000);
	for (int i = 0; i < 4; i++)
	{
		unit->agent->modified_stats.health = 1000;
		unit->applyDamage(state, 990, damage, BodyPart::Legs, DamageSource::Blast, {});
	}
	TEST_REQUIRE(unit->fatalWounds[BodyPart::Legs] == 1, "leg has {0} wounds",
	             unit->fatalWounds[BodyPart::Legs]);
	state.current_battle = nullptr;
	return true;
}

// FUN_0005B4DC in real time, FUN_000BB7AC in turn based mode
static bool test_weight_and_leg_wounds_slow_units()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidHumans);
	auto load = mksp<AEquipmentType>();
	load->id = "AEQUIPMENTTYPE_TEST_LOAD";
	state.agent_equipment[load->id] = load;
	struct Case
	{
		UString type;
		int weight, wounds, speed, timeUnits;
	};
	// Strength 10 and 66 time units, which is a speed of 8. The expected values come from the
	// original's formula: 66 x (1600 - L x L) / (1600 + L x L), and the same for 8.
	const std::vector<Case> cases = {{"AGENTTYPE_X-COM_AGENT_HUMAN", 0, 0, 8, 66},
	                                 {"AGENTTYPE_X-COM_AGENT_HUMAN", 0, 1, 7, 56},
	                                 {"AGENTTYPE_X-COM_AGENT_HUMAN", 0, 3, 7, 56},
	                                 {"AGENTTYPE_X-COM_AGENT_HUMAN", 20, 0, 5, 40},
	                                 {"AGENTTYPE_X-COM_AGENT_HUMAN", 30, 0, 2, 18},
	                                 {"AGENTTYPE_X-COM_AGENT_HUMAN", 30, 1, 1, 10},
	                                 {"AGENTTYPE_X-COM_AGENT_HUMAN", 36, 0, 1, 10},
	                                 {"AGENTTYPE_ANTHROPOD", 0, 1, 7, 56},
	                                 {"AGENTTYPE_MULTIWORM", 0, 1, 8, 66}};
	int index = 0;
	for (const auto &c : cases)
	{
		auto unit = makeUnit(state, battle, state.getAliens(), {&state, c.type});
		auto &agent = *unit->agent;
		agent.equipment.clear();
		agent.current_stats.strength = 10;
		agent.current_stats.speed = 66;
		load->weight = c.weight;
		auto item = mksp<AEquipment>();
		item->type = {&state, load->id};
		agent.equipment.push_back(item);
		agent.updateModifiedStats();
		unit->fatalWounds[BodyPart::Legs] = c.wounds;
		unit->fatalWounds[BodyPart::Body] = 1;
		unit->beginTurn(state);
		TEST_CHECK(unit->getMovementSpeed() == c.speed, "case {0}: speed {1}, want {2}", index,
		           unit->getMovementSpeed(), c.speed);
		TEST_CHECK(unit->initialTU == c.timeUnits, "case {0}: {1} time units, want {2}", index,
		           unit->initialTU, c.timeUnits);
		index++;
	}
	state.agent_equipment.erase(load->id);
	state.current_battle = nullptr;
	return true;
}

// FUN_00063B34
static bool test_hit_location()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	auto partHit = [&](const UString &type, BodyState posture, Vec2<int> facing, float x, float y,
	                   float heightShare)
	{
		auto unit = makeUnit(state, battle, state.getAliens(), {&state, type});
		unit->position = {5.5f, 5.5f, 1.0f};
		unit->facing = facing;
		unit->current_body_state = posture;
		return unit->determineBodyPartHit(
		    state,
		    unit->position + Vec3<float>{x, y, heightShare * unit->getCurrentHeight() / 40.0f});
	};
	const Vec2<int> north{0, -1}, southEast{1, 1};
	const auto standing = BodyState::Standing, kneeling = BodyState::Kneeling,
	           prone = BodyState::Prone;
	const UString human = "AGENTTYPE_X-COM_AGENT_HUMAN", worm = "AGENTTYPE_MULTIWORM";
	struct Case
	{
		UString type;
		BodyState posture;
		Vec2<int> facing;
		float x, y, height;
		BodyPart want;
	};
	const std::vector<Case> cases = {
	    {human, standing, north, 0.0f, -0.2f, 0.45f, BodyPart::Legs},
	    {human, standing, north, 0.0f, -0.2f, 0.55f, BodyPart::Body},
	    {human, standing, north, 0.0f, -0.2f, 0.77f, BodyPart::Body},
	    {human, standing, north, 0.0f, -0.2f, 0.85f, BodyPart::Helmet},
	    {human, standing, north, 0.0f, 0.2f, 0.6f, BodyPart::Body},
	    {human, standing, north, 0.2f, 0.05f, 0.6f, BodyPart::RightArm},
	    {human, standing, north, -0.2f, 0.05f, 0.6f, BodyPart::LeftArm},
	    // Facing south-east, the south-west is on the right.
	    {human, standing, southEast, -0.2f, 0.1f, 0.6f, BodyPart::RightArm},
	    {human, standing, southEast, 0.1f, -0.2f, 0.6f, BodyPart::LeftArm},
	    {human, kneeling, north, 0.0f, -0.2f, 0.37f, BodyPart::Legs},
	    {human, kneeling, north, 0.0f, -0.2f, 0.45f, BodyPart::Body},
	    {human, kneeling, north, 0.0f, -0.2f, 0.78f, BodyPart::Helmet},
	    {human, prone, north, 0.0f, 0.2f, 0.9f, BodyPart::Legs},
	    {human, prone, north, 0.2f, 0.0f, 0.9f, BodyPart::Body},
	    // A Multiworm's front (armour 3) is stored as its legs, its sides and back (8) as body and
	    // arms, and its top (7) as its head.
	    {worm, kneeling, north, 0.0f, -0.2f, 0.6f, BodyPart::Legs},
	    {worm, kneeling, north, 0.2f, 0.0f, 0.6f, BodyPart::Body},
	    {worm, kneeling, north, 0.0f, 0.2f, 0.6f, BodyPart::LeftArm},
	    {worm, kneeling, north, -0.2f, 0.0f, 0.2f, BodyPart::RightArm},
	    {worm, kneeling, north, 0.0f, 0.2f, 1.0f, BodyPart::Helmet},
	    {worm, kneeling, north, 0.0f, 0.2f, 0.0f, BodyPart::Legs}};
	int index = 0;
	for (const auto &c : cases)
	{
		const auto part = partHit(c.type, c.posture, c.facing, c.x, c.y, c.height);
		TEST_REQUIRE(part == c.want, "case {0}: part {1}, want {2}", index, (int)part, (int)c.want);
		index++;
	}
	std::map<BodyPart, int> front;
	for (int i = 0; i < 300; i++)
	{
		front[partHit(human, prone, north, 0.0f, -0.2f, 0.1f)]++;
	}
	TEST_REQUIRE(front.size() == 3 && front[BodyPart::Helmet] > 60 &&
	                 front[BodyPart::LeftArm] > 60 && front[BodyPart::RightArm] > 60,
	             "a prone unit hit from the front should share hits between head and arms");
	state.current_battle = nullptr;
	return true;
}

// 0x7E2CD..0x7E376 and 0x7BF65
static bool test_blasts()
{
	auto &state = *g_state;
	auto battle = makeBattle(state, Battle::MissionType::RaidAliens);
	const StateRef<AgentType> human{&state, "AGENTTYPE_X-COM_AGENT_HUMAN"};
	auto damage = makeExactDamage(state, "BLAST", DamageType::EffectType::None);
	StateRef<DamageType> stun{&state, "DAMAGETYPE_STUN"};
	const int stunModifier = stun->modifiers.at(human->damage_modifier);
	const auto stunBlockType = stun->blockType;
	stun->blockType = DamageType::BlockType::Gas; // no hit sound
	for (int i = 0; i < 20; i++)
	{
		auto unit = makeSturdyUnit(state, battle, state.getAliens(), human, 1000);
		unit->applyBlast(state, 80, damage, {});
		TEST_REQUIRE(unit->agent->modified_stats.health == 920 &&
		                 unit->stunDamage == 10 * stunModifier / 100,
		             "a blast of 80 left {0} of 1000 health and {1} stun",
		             unit->agent->modified_stats.health, unit->stunDamage);
	}
	auto weak = makeSturdyUnit(state, battle, state.getAliens(), human, 1000);
	weak->applyBlast(state, 8, damage, {});
	TEST_REQUIRE(weak->stunDamage == 0, "a blast of 8 stunned");
	stun->blockType = stunBlockType;

	auto parts = [&](const UString &type, const DamageType &damageType)
	{
		auto unit = makeUnit(state, battle, state.getAliens(), {&state, type});
		std::map<BodyPart, int> hits;
		for (int i = 0; i < 600; i++)
		{
			hits[unit->pickBlastBodyPart(state, damageType)]++;
		}
		return hits;
	};
	auto hits = parts(human.id, *damage);
	TEST_REQUIRE(hits.size() == 5 && hits[BodyPart::Legs] < 170, "human blast parts");
	hits = parts("AGENTTYPE_QUEENSPAWN", *damage);
	TEST_REQUIRE(hits.size() == 5 && hits[BodyPart::Legs] > 160,
	             "a creature's front and underside should take a third of blasts, got {0}",
	             hits[BodyPart::Legs]);
	const auto &smoke = *state.damage_types.at("DAMAGETYPE_SMOKE");
	hits = parts(human.id, smoke);
	TEST_REQUIRE(hits[BodyPart::Helmet] == 600, "people should breathe smoke");
	hits = parts("AGENTTYPE_ANTHROPOD", smoke);
	TEST_REQUIRE(hits.size() == 5, "smoke should reach any part of an Anthropod");
	state.current_battle = nullptr;
	return true;
}

// A real UFO recovery against one alien, with the map and everything else a save holds
static sp<BattleUnit> startUfoBattle(GameState &state, StateRef<AgentType> alien)
{
	const auto craft = std::find_if(state.vehicle_types.begin(), state.vehicle_types.end(),
	                                [](const auto &t) { return (bool)t.second->battle_map; });
	if (craft == state.vehicle_types.end())
	{
		return nullptr;
	}
	auto ufo = mksp<Vehicle>();
	const auto id = Vehicle::generateObjectID(state);
	ufo->type = {&state, craft->first};
	ufo->owner = state.getAliens();
	state.vehicles[id] = ufo;
	const std::map<StateRef<AgentType>, int> aliens = {{alien, 1}};
	std::list<StateRef<Agent>> noAgents;
	// Earlier tests left stand-in map parts behind, and loadTilesets skips any non-empty set.
	state.battleMapTiles.clear();
	Battle::beginBattle(state, false, state.getAliens(), noAgents, &aliens, {},
	                    StateRef<Vehicle>{&state, id});
	if (!state.current_battle)
	{
		return nullptr;
	}
	Battle::enterBattle(state);
	return state.current_battle->units.begin()->second;
}

// Saves carry their own agent types, and those made before hitLayout had head and legs swapped
static bool test_older_saves_get_the_right_parts()
{
	auto &state = *g_state;
	const auto path = fs::temp_directory_path() / format("openapoc-old-layout-{0}", getpid());
	auto alien = startUfoBattle(state, {&state, "AGENTTYPE_MEGASPAWN"});
	TEST_REQUIRE((bool)alien, "no battle to save");
	// An old build kept wear to the head under the legs' key
	alien->remainingNaturalArmour = {{BodyPart::Legs, 5}};
	std::map<UString, std::pair<HitLayout, std::map<BodyPart, int>>> want;
	for (auto &[id, type] : state.agent_types)
	{
		want[id] = {type->hitLayout, type->armor};
		if (type->hitLayout != HitLayout::Person)
		{
			type->hitLayout = HitLayout::Person;
			std::swap(type->armor[BodyPart::Helmet], type->armor[BodyPart::Legs]);
		}
	}
	const bool saved = state.saveGame(path.string(), true);
	for (auto &[id, type] : state.agent_types)
	{
		std::tie(type->hitLayout, type->armor) = want[id];
	}
	const auto alienId = alien->id;
	state.current_battle = nullptr;
	TEST_REQUIRE(saved, "could not write the old save");

	// Repairing twice must not swap the parts back
	for (int pass = 0; pass < 2; pass++)
	{
		auto loaded = mksp<GameState>();
		TEST_REQUIRE(loaded->loadGame(path.string()), "could not load the old save");
		loaded->initState();
		const std::map<BodyPart, int> worn = {{BodyPart::Helmet, 5}};
		const bool moved =
		    loaded->current_battle->units.at(alienId)->remainingNaturalArmour == worn;
		const bool savedAgain = loaded->saveGame(path.string(), true);
		loaded->current_battle = nullptr;
		TEST_CHECK(moved, "pass {0}: wear is on the wrong part", pass);
		TEST_REQUIRE(savedAgain, "could not save again");
		for (auto &[id, type] : loaded->agent_types)
		{
			TEST_CHECK(type->hitLayout == want[id].first, "pass {0}: {1} has layout {2}, want {3}",
			           pass, id, (int)type->hitLayout, (int)want[id].first);
			TEST_CHECK(type->armor == want[id].second, "pass {0}: {1} has head {2} legs {3}", pass,
			           id, type->armor[BodyPart::Helmet], type->armor[BodyPart::Legs]);
		}
	}
	fs::remove(path);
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
	    {"natural_armour_is_on_the_right_part", test_natural_armour_is_on_the_right_part},
	    {"limb_hits_are_capped", test_limb_hits_are_capped},
	    {"wearer_modifier_applies_behind_worn_armour",
	     test_wearer_modifier_applies_behind_worn_armour},
	    {"shields_add_up_and_break", test_shields_add_up_and_break},
	    {"a_part_is_wounded_once_by_the_whole_hit", test_a_part_is_wounded_once_by_the_whole_hit},
	    {"weight_and_leg_wounds_slow_units", test_weight_and_leg_wounds_slow_units},
	    {"hit_location", test_hit_location},
	    {"blasts", test_blasts},
	    {"older_saves_get_the_right_parts", test_older_saves_get_the_right_parts},
	});
	// The synthetic battles carry no mission location; ~GameState() would exit them.
	g_state->current_battle = nullptr;
	g_state.reset();
	return rc;
}
