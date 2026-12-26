// Alien reinforcements, read from TACP.EXE v1.0: FUN_000243c0 (timer, unit), FUN_00024528 (pad),
// FUN_00024780 (species), FUN_00024890 (tile) and FUN_000b8c50 (turn based timer).

#include "framework/configfile.h"
#include "framework/framework.h"
#include "game/state/battle/battle.h"
#include "game/state/battle/battlemappart.h"
#include "game/state/battle/battleunit.h"
#include "game/state/city/vehicle.h"
#include "game/state/gamestate.h"
#include "game/state/rules/agenttype.h"
#include "game/state/rules/battle/battlemap.h"
#include "game/state/rules/battle/battlemapparttype.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/shared/agent.h"
#include "game/state/tilemap/tile.h"
#include "game/state/tilemap/tilemap.h"
#include "tests/test_helpers.h"
#include <algorithm>
#include <map>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

static sp<GameState> g_state;

namespace
{

// A real UFO battle: spawning a unit needs the vision blocks only map generation makes
sp<Battle> startBattle(GameState &state, const std::map<UString, int> &crew)
{
	state.current_battle = nullptr;
	// Each battle loads the packs of its own species, but only when none are left from the last one
	state.battle_unit_image_packs.clear();
	state.battle_unit_animation_packs.clear();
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
	std::map<StateRef<AgentType>, int> aliens;
	for (const auto &[type, count] : crew)
	{
		aliens[{&state, type}] = count;
	}
	std::list<StateRef<Agent>> noAgents;
	Battle::beginBattle(state, false, state.getAliens(), noAgents, &aliens, {},
	                    StateRef<Vehicle>{&state, id});
	if (!state.current_battle)
	{
		return nullptr;
	}
	Battle::enterBattle(state);
	state.current_battle->mode = Battle::Mode::RealTime;
	return state.current_battle;
}

using Pad = std::vector<sp<BattleMapPart>>;

// Ground 208 and 209 over 210 and 211, only listed among the parts so the real map stays as it is
Pad addPad(GameState &state, Battle &battle, Vec3<int> corner)
{
	Pad pad;
	for (int i = 0; i < 4; i++)
	{
		const auto id = format("BATTLEMAPPART_TEST_GD_{0}", 208 + i);
		if (!state.battleMapTiles.count(id))
		{
			auto type = mksp<BattleMapPartType>();
			type->type = BattleMapPartType::Type::Ground;
			type->reinforcementSpawner = true;
			state.battleMapTiles[id] = type;
		}
		auto part = mksp<BattleMapPart>();
		part->type = {&state, id};
		part->position = Vec3<float>(corner) + Vec3<float>{i % 2 + 0.5f, i / 2 + 0.5f, 0.0f};
		battle.map_parts.push_back(part);
		pad.push_back(part);
	}
	return pad;
}

// The first count free 2x2 squares of tiles, apart from each other
std::vector<Vec3<int>> freeSquares(Battle &battle, int count)
{
	std::vector<Vec3<int>> squares;
	for (int y = 1; y + 2 < battle.size.y; y += 3)
	{
		for (int x = 1; x + 2 < battle.size.x; x += 3)
		{
			bool isFree = true;
			for (int i = 0; i < 4; i++)
			{
				isFree =
				    isFree &&
				    !battle.map->getTile(x + i % 2, y + i / 2, 0)->getUnitIfPresent(false, false);
			}
			if (isFree && (int)squares.size() < count)
			{
				squares.push_back({x, y, 0});
			}
		}
	}
	return squares;
}

std::vector<sp<BattleUnit>> newUnits(const Battle &battle, const std::set<UString> &before)
{
	std::vector<sp<BattleUnit>> units;
	for (const auto &u : battle.units)
	{
		if (!before.count(u.first))
		{
			units.push_back(u.second);
		}
	}
	return units;
}

std::set<UString> unitIds(const Battle &battle)
{
	std::set<UString> ids;
	for (const auto &u : battle.units)
	{
		ids.insert(u.first);
	}
	return ids;
}

} // namespace

static bool test_one_alien_per_interval()
{
	auto &state = *g_state;
	auto battle = startBattle(state, {{"AGENTTYPE_SKELETOID", 1}});
	TEST_REQUIRE((bool)battle, "no battle");
	for (const auto &square : freeSquares(*battle, 3))
	{
		addPad(state, *battle, square);
	}
	battle->reinforcementsInterval = 20 * TICKS_PER_SECOND;
	battle->ticksUntilNextReinforcement = battle->reinforcementsInterval;
	const auto before = unitIds(*battle);

	battle->updateRT(state, 20 * TICKS_PER_SECOND - 1);
	TEST_REQUIRE(newUnits(*battle, before).empty(), "reinforced before the interval was over");
	battle->updateRT(state, 1);
	auto arrived = newUnits(*battle, before);
	TEST_REQUIRE(arrived.size() == 1, "{0} aliens after one interval, want 1", arrived.size());
	battle->updateRT(state, 60 * TICKS_PER_SECOND);
	arrived = newUnits(*battle, before);
	TEST_REQUIRE(arrived.size() == 4, "{0} aliens after four intervals, want 4", arrived.size());
	for (const auto &unit : arrived)
	{
		TEST_REQUIRE(unit->agent->type.id == "AGENTTYPE_SKELETOID" &&
		                 unit->owner == state.getAliens(),
		             "{0} came to a battle with only Skeletoids", unit->agent->type.id);
	}
	return true;
}

// The timer runs for 400 of the original's 1/36 second ticks when every side has had its turn, so
// what arrives waits for the aliens' next turn.
static bool test_turn_based_interval()
{
	auto &state = *g_state;
	auto battle = startBattle(state, {{"AGENTTYPE_ANTHROPOD", 1}});
	TEST_REQUIRE((bool)battle && battle->participants.size() > 1, "no battle with two sides");
	for (const auto &square : freeSquares(*battle, 3))
	{
		addPad(state, *battle, square);
	}
	battle->mode = Battle::Mode::TurnBased;
	battle->currentActiveOrganisation = battle->participants.front();
	// Sleeping Chamber: 40 s is 1440 ticks, so rounds 4, 8, 11, 15 and 18 bring one each.
	battle->reinforcementsInterval = 40 * TICKS_PER_SECOND;
	battle->ticksUntilNextReinforcement = battle->reinforcementsInterval;
	const auto before = unitIds(*battle);
	const std::map<int, size_t> want = {{3, 0}, {4, 1}, {7, 1}, {8, 2}, {10, 2}, {11, 3}};
	for (int round = 1; round <= 11; round++)
	{
		for (size_t side = 0; side < battle->participants.size(); side++)
		{
			const auto count = newUnits(*battle, before).size();
			battle->endTurn(state);
			TEST_REQUIRE(side + 1 == battle->participants.size() ||
			                 newUnits(*battle, before).size() == count,
			             "round {0}: reinforced before the last side had its turn", round);
		}
		const auto count = newUnits(*battle, before).size();
		TEST_REQUIRE(!want.count(round) || want.at(round) == count,
		             "{0} aliens after round {1}, want {2}", count, round, want.at(round));
	}
	return true;
}

// Only Anthropods, Skeletoids, Spitters and Poppers come, and only when the battle has or had them
static bool test_species()
{
	auto &state = *g_state;
	auto battle = startBattle(state, {{"AGENTTYPE_POPPER", 1}, {"AGENTTYPE_BRAINSUCKER", 1}});
	TEST_REQUIRE((bool)battle, "no battle");
	for (const auto &square : freeSquares(*battle, 6))
	{
		addPad(state, *battle, square);
	}
	const auto before = unitIds(*battle);
	for (auto &u : battle->units)
	{
		u.second->agent->modified_stats.health = 0;
	}
	for (int i = 0; i < 6; i++)
	{
		battle->spawnReinforcement(state);
		for (auto &unit : newUnits(*battle, before))
		{
			unit->agent->modified_stats.health = 0; // leaves its tile to the next one
		}
	}
	const auto arrived = newUnits(*battle, before);
	TEST_REQUIRE(arrived.size() == 6, "{0} aliens, want 6", arrived.size());
	for (const auto &unit : arrived)
	{
		TEST_REQUIRE(unit->agent->type.id == "AGENTTYPE_POPPER", "{0} came", unit->agent->type.id);
	}

	battle = startBattle(state, {{"AGENTTYPE_BRAINSUCKER", 1}});
	addPad(state, *battle, freeSquares(*battle, 1).at(0));
	const auto count = battle->units.size();
	battle->spawnReinforcement(state);
	TEST_REQUIRE(battle->units.size() == count, "a battle of Brainsuckers was reinforced");
	return true;
}

static bool test_pads()
{
	auto &state = *g_state;
	auto battle = startBattle(state, {{"AGENTTYPE_ANTHROPOD", 1}});
	TEST_REQUIRE((bool)battle, "no battle");
	const auto count = battle->units.size();
	battle->spawnReinforcement(state);
	TEST_REQUIRE(battle->units.size() == count, "reinforced a map without pads");

	// One lost piece closes a pad.
	const auto squares = freeSquares(*battle, 2);
	TEST_REQUIRE(squares.size() == 2, "no room for two pads");
	for (const auto &part : addPad(state, *battle, squares[0]))
	{
		part->destroyed = true;
		battle->spawnReinforcement(state);
		TEST_REQUIRE(battle->units.size() == count, "a broken pad was used");
		part->destroyed = false;
	}

	// The four tiles of a pad fill in order, then nobody comes until one is free.
	for (int i = 0; i < 4; i++)
	{
		const auto before = unitIds(*battle);
		battle->spawnReinforcement(state);
		const auto arrived = newUnits(*battle, before);
		const auto want = squares[0] + Vec3<int>{i % 2, i / 2, 0};
		TEST_REQUIRE(arrived.size() == 1 && Vec3<int>(arrived[0]->position) == want,
		             "arrival {0} is not on tile {1}", i, want);
	}
	battle->spawnReinforcement(state);
	TEST_REQUIRE(battle->units.size() == count + 4, "a fifth alien came to a full pad");
	return true;
}

// The original has 60 unit records for the whole battle and takes back those of dead aliens
static bool test_sixty_units()
{
	auto &state = *g_state;
	auto battle = startBattle(state, {{"AGENTTYPE_ANTHROPOD", 1}});
	TEST_REQUIRE((bool)battle, "no battle");
	addPad(state, *battle, freeSquares(*battle, 1).at(0));
	std::vector<sp<BattleUnit>> others;
	while (battle->units.size() < 60)
	{
		auto unit = mksp<BattleUnit>();
		unit->id = BattleUnit::generateObjectID(state);
		unit->agent = state.agent_generator.createAgent(state, state.getAliens(),
		                                                {&state, "AGENTTYPE_ANTHROPOD"});
		unit->owner = state.getAliens();
		unit->retreated = true;
		battle->units[unit->id] = unit;
		others.push_back(unit);
	}
	battle->spawnReinforcement(state);
	TEST_REQUIRE(battle->units.size() == 60, "a 61st unit came");
	others.front()->agent->modified_stats.health = 0;
	battle->spawnReinforcement(state);
	TEST_REQUIRE(battle->units.size() == 61, "nobody replaced a dead alien");
	battle->spawnReinforcement(state);
	TEST_REQUIRE(battle->units.size() == 61, "one dead alien was replaced twice");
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
	    {"one_alien_per_interval", test_one_alien_per_interval},
	    {"turn_based_interval", test_turn_based_interval},
	    {"species", test_species},
	    {"pads", test_pads},
	    {"sixty_units", test_sixty_units},
	});
	g_state->current_battle = nullptr;
	g_state.reset();
	return rc;
}
