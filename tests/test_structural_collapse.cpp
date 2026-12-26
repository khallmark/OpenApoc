// Structural collapse in the battlescape and the city, on small synthetic maps and without
// rendering.
// The expected counts record what falls by OpenApoc's own rules and by the original game's, so a
// change here is a change in what falls.
#include "framework/configfile.h"
#include "framework/framework.h"
#include "game/state/battle/battle.h"
#include "game/state/battle/battledoor.h"
#include "game/state/battle/battleexplosion.h"
#include "game/state/battle/battlehazard.h"
#include "game/state/battle/battleitem.h"
#include "game/state/battle/battlemappart.h"
#include "game/state/battle/battlescanner.h"
#include "game/state/battle/battleunit.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/gamestate.h"
#include "game/state/rules/battle/battlemap.h"
#include "game/state/rules/battle/battlemapparttype.h"
#include "game/state/rules/battle/damage.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/shared/doodad.h"
#include "game/state/shared/projectile.h"
#include "game/state/tilemap/tilemap.h"
#include "game/state/tilemap/tileobject_battlemappart.h"
#include "game/state/tilemap/tileobject_scenery.h"
#include "test_helpers.h"
#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <tuple>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

namespace
{

using Type = BattleMapPartType::Type;
// Ordered by level first, so traces read from the ground up.
using Key = std::tuple<int, int, int, Type>;

sp<GameState> g_state;

Key post(int x, int y, int z) { return {z, y, x, Type::Feature}; }
Key slab(int x, int y, int z) { return {z, y, x, Type::Ground}; }
Key wall(int x, int y, int z) { return {z, y, x, Type::LeftWall}; }

StateRef<BattleMapPartType> partType(Type type, bool bedrock)
{
	const UString id = bedrock                  ? "BATTLEMAPPART_COLLAPSE_BEDROCK"
	                   : type == Type::Feature  ? "BATTLEMAPPART_COLLAPSE_POST"
	                   : type == Type::LeftWall ? "BATTLEMAPPART_COLLAPSE_WALL"
	                                            : "BATTLEMAPPART_COLLAPSE_SLAB";
	auto &entry = g_state->battleMapTiles[id];
	if (!entry)
	{
		entry = mksp<BattleMapPartType>();
		entry->type = type;
		entry->constitution = bedrock ? 255 : 20;
		entry->provides_support = type != Type::Ground;
		entry->floor = type == Type::Ground;
		entry->height = 1;
		entry->size = 6;
		entry->damageModifier = {g_state.get(), "DAMAGEMODIFIER_TERRAIN_1_"};
	}
	StateRef<BattleMapPartType> ref{g_state.get(), id};
	// Bedrock breaks into itself, so landing debris never opens the bottom of the map.
	if (bedrock)
		entry->destroyed_ground_tile = ref;
	return ref;
}

// Floors on z, each resting on a row of posts one level down.
std::set<Key> span()
{
	std::set<Key> parts{post(4, 6, 0), post(8, 6, 0)};
	for (int x = 4; x <= 8; x++)
		parts.insert(slab(x, 6, 1));
	return parts;
}
std::set<Key> cornerSlab()
{
	std::set<Key> parts{post(4, 4, 0), post(9, 4, 0), post(4, 9, 0), post(9, 9, 0)};
	for (int x = 4; x <= 9; x++)
		for (int y = 4; y <= 9; y++)
			parts.insert(slab(x, y, 1));
	return parts;
}
std::set<Key> tower()
{
	std::set<Key> parts;
	for (int z = 1; z <= 3; z++)
		for (int y = 4; y <= 6; y++)
		{
			parts.insert({post(4, y, z - 1), post(8, y, z - 1)});
			for (int x = 4; x <= 8; x++)
				parts.insert(slab(x, y, z));
		}
	return parts;
}

// Every slab has both a post and a wall to rest on, in the same tile.
std::set<Key> doubled()
{
	std::set<Key> parts;
	for (int x = 4; x <= 11; x++)
		parts.insert({post(x, 6, 0), wall(x, 6, 0), slab(x, 6, 1)});
	return parts;
}

struct Result
{
	// Raised parts that never moved.
	std::set<Key> standing;
	// Every tick on which a part started to fall or was destroyed.
	std::vector<std::tuple<int, Key, bool>> trace;
	// Which parts each part held up before the cut.
	std::vector<std::set<std::pair<Vec3<int>, Type>>> links;
	bool settled = false;
};

// Destroys the cut parts in one tick and runs the battle until nothing moves. heapSeed changes only
// the addresses of the parts, never the order in which the battle holds them.
Result collapse(const std::set<Key> &layout, const std::vector<Key> &cuts, unsigned heapSeed = 0,
                bool original = false)
{
	constexpr Vec3<int> size{16, 16, 5};
	constexpr int maxTicks = 1200;

	auto &map = g_state->battle_maps["BATTLEMAP_COLLAPSE"];
	if (!map)
		map = mksp<BattleMap>();
	auto battle = mksp<Battle>();
	battle->mode = Battle::Mode::RealTime;
	battle->mission_type = Battle::MissionType::RaidHumans;
	battle->currentActiveOrganisation = battle->currentPlayer = g_state->getPlayer();
	battle->locationOwner = g_state->getAliens();
	battle->participants = {g_state->getPlayer(), g_state->getAliens()};
	battle->size = size;
	battle->battle_map = {g_state.get(), "BATTLEMAP_COLLAPSE"};
	g_state->current_battle = battle;
	g_state->rng.seed(1);

	std::vector<Key> keys;
	for (int y = 0; y < size.y; y++)
		for (int x = 0; x < size.x; x++)
			keys.push_back(slab(x, y, 0));
	const auto ground = keys.size();
	keys.insert(keys.end(), layout.begin(), layout.end());

	std::vector<size_t> allocation(keys.size());
	for (size_t i = 0; i < allocation.size(); i++)
		allocation[i] = i;
	if (heapSeed)
		std::shuffle(allocation.begin(), allocation.end(), std::mt19937(heapSeed));
	std::vector<sp<BattleMapPart>> parts(keys.size());
	for (auto i : allocation)
		parts[i] = mksp<BattleMapPart>();

	for (size_t i = 0; i < keys.size(); i++)
	{
		const auto [z, y, x, type] = keys[i];
		parts[i]->owner = g_state->getAliens();
		parts[i]->type = partType(type, i < ground);
		parts[i]->position = {x + 0.5f, y + 0.5f, static_cast<float>(z)};
		battle->map_parts.push_back(parts[i]);
	}
	battle->tileToLosBlock.assign(size.x * size.y * size.z, 0);
	battle->blockNeedsUpdate.assign(1, false);
	battle->initMap();
	// A tile holds its objects in address order too, so those are allocated again.
	std::vector<sp<TileObjectBattleMapPart>> replaced;
	for (auto i : allocation)
	{
		replaced.push_back(parts[i]->tileObject);
		parts[i]->tileObject->removeFromMap();
		parts[i]->tileObject = nullptr;
		battle->map->addObjectToMap(parts[i]);
	}
	replaced.clear();
	battle->originalCollapse = original;
	if (!original)
		battle->initialMapPartLinkUp();

	Result result;
	for (auto &part : parts)
	{
		auto &held = result.links.emplace_back();
		for (const auto &[position, type] : part->supportedParts)
			held.emplace(position, type);
	}
	for (auto &cut : cuts)
		parts[std::find(keys.begin(), keys.end(), cut) - keys.begin()]->die(*g_state);

	std::vector<bool> fell(keys.size()), gone(keys.size());
	for (int tick = 1; tick <= maxTicks && !result.settled; tick++)
	{
		battle->update(*g_state, 1);
		result.settled = battle->collapseChecks.empty();
		for (size_t i = ground; i < keys.size(); i++)
		{
			const auto &part = *parts[i];
			if (part.falling && !fell[i])
			{
				fell[i] = true;
				result.trace.emplace_back(tick, keys[i], false);
			}
			if (part.destroyed && !gone[i])
			{
				gone[i] = true;
				result.trace.emplace_back(tick, keys[i], true);
			}
			if (!part.destroyed && (part.falling || part.willCollapse()))
				result.settled = false;
		}
	}
	for (size_t i = ground; i < keys.size(); i++)
		if (!fell[i] && !gone[i])
			result.standing.insert(keys[i]);
	g_state->current_battle = nullptr;
	return result;
}

struct Scene
{
	const char *name;
	std::set<Key> parts;
	std::vector<Key> cuts;
	size_t standing;
	// What stands in the original game, from running its own code on the same map.
	size_t original;
};

std::vector<Scene> scenes()
{
	return {
	    {"span, one post cut", span(), {post(4, 6, 0)}, 3, 2},
	    {"span, both posts cut", span(), {post(4, 6, 0), post(8, 6, 0)}, 0, 0},
	    {"slab, one corner cut", cornerSlab(), {post(4, 4, 0)}, 23, 39},
	    {"slab, all corners cut",
	     cornerSlab(),
	     {post(4, 4, 0), post(9, 4, 0), post(4, 9, 0), post(9, 9, 0)},
	     0,
	     0},
	    {"tower, ground posts cut", tower(), {post(4, 4, 0), post(4, 5, 0), post(4, 6, 0)}, 27, 18},
	    {"tower, top posts cut", tower(), {post(4, 4, 2), post(4, 5, 2), post(4, 6, 2)}, 51, 27},
	    {"doubled, posts cut", doubled(), {post(4, 6, 0), post(5, 6, 0)}, 22, 22},
	};
}

bool test_intact_structures_stand()
{
	for (const auto &layout : {span(), cornerSlab(), tower()})
	{
		const auto result = collapse(layout, {});
		TEST_CHECK(result.settled && result.trace.empty() && result.standing == layout,
		           "An undamaged structure of {0} parts lost {1}", layout.size(),
		           layout.size() - result.standing.size());
	}
	return true;
}

bool test_severed_supports()
{
	for (const auto &scene : scenes())
	{
		const auto result = collapse(scene.parts, scene.cuts);
		TEST_CHECK(result.settled, "{0}: parts were still falling at the end", scene.name);
		TEST_CHECK(result.standing.size() == scene.standing, "{0}: {1} parts stand, expected {2}",
		           scene.name, result.standing.size(), scene.standing);
	}

	// The half of the span nearest the surviving post is what stays up.
	TEST_CHECK(collapse(span(), {post(4, 6, 0)}).standing ==
	               std::set<Key>({post(8, 6, 0), slab(7, 6, 1), slab(8, 6, 1)}),
	           "The wrong half of the span fell");
	// Losing the top posts must not disturb the storeys below them.
	const auto top = collapse(tower(), {post(4, 4, 2), post(4, 5, 2), post(4, 6, 2)}).standing;
	for (const auto &part : tower())
		TEST_CHECK(std::get<0>(part) >= 2 || top.count(part),
		           "A part on level {0} fell with the top storey", std::get<0>(part));
	return true;
}

// A loop of floors, each resting only on its neighbours, with one corner on a post.
std::set<Key> loop()
{
	std::set<Key> parts{post(4, 4, 0), post(4, 4, 1)};
	for (int x = 4; x <= 8; x++)
		for (int y = 4; y <= 8; y++)
			if (x != 6 || y != 6)
				parts.insert(slab(x, y, 2));
	return parts;
}

bool test_original_rules()
{
	for (const auto &scene : scenes())
	{
		const auto intact = collapse(scene.parts, {}, 0, true);
		TEST_CHECK(intact.trace.empty(), "{0}: fell without a cut", scene.name);
		const auto result = collapse(scene.parts, scene.cuts, 0, true);
		TEST_CHECK(result.settled, "{0}: parts were still falling at the end", scene.name);
		TEST_CHECK(result.standing.size() == scene.original,
		           "{0}: {1} parts stand, the original leaves {2}", scene.name,
		           result.standing.size(), scene.original);
	}
	// Floors can hold each other up until something near them breaks.
	TEST_CHECK(collapse(loop(), {}, 0, true).standing == loop(), "The loop fell without a cut");
	TEST_CHECK(collapse(loop(), {slab(8, 8, 2)}, 0, true).standing ==
	               std::set<Key>({post(4, 4, 0), post(4, 4, 1), slab(4, 4, 2)}),
	           "The cut loop should fall up to its post");
	return true;
}

// Drops one floor onto another, both held only by a post, and says whether the lower one broke.
bool breaksFloorBelow(int size, int constitution, int levels)
{
	auto slabType = partType(Type::Ground, false);
	const auto [usualSize, usualConstitution] = std::pair{slabType->size, slabType->constitution};
	slabType->size = size;
	slabType->constitution = constitution;
	std::set<Key> parts{post(6, 6, 0), slab(6, 6, 1)};
	for (int z = 1; z <= levels; z++)
		parts.insert(post(6, 6, z));
	parts.insert(slab(6, 6, levels + 1));
	const auto standing = collapse(parts, {post(6, 6, levels)}, 0, true).standing;
	slabType->size = usualSize;
	slabType->constitution = usualConstitution;
	return !standing.count(slab(6, 6, 1));
}

bool test_original_landing_damage()
{
	// The original deals size * 4 * speed, give or take a fifth. The speed is 6 after a fall of
	// one level and 10 after three.
	TEST_CHECK(breaksFloorBelow(6, 115, 1), "A heavy floor must break the floor one level below");
	TEST_CHECK(!breaksFloorBelow(6, 173, 1), "A strong floor must hold a fall of one level");
	TEST_CHECK(!breaksFloorBelow(2, 60, 1), "A light floor must not break a stronger one");
	TEST_CHECK(breaksFloorBelow(6, 173, 3), "A longer fall must do more damage");
	TEST_CHECK(!breaksFloorBelow(60, 255, 3), "Nothing breaks a part of strength 255");
	return true;
}

bool test_collapse_ignores_memory_layout()
{
	for (const auto &scene : scenes())
	{
		const auto expected = collapse(scene.parts, scene.cuts);
		const auto original = collapse(scene.parts, scene.cuts, 0, true);
		int different = 0;
		for (unsigned seed = 1; seed <= 40; seed++)
		{
			const auto other = collapse(scene.parts, scene.cuts, seed);
			different += other.trace != expected.trace || other.links != expected.links;
			different += collapse(scene.parts, scene.cuts, seed, true).trace != original.trace;
		}
		TEST_CHECK(!different, "{0}: {1} of 40 memory layouts changed the collapse", scene.name,
		           different);
	}
	return true;
}

struct CityResult
{
	// Every tick on which a block started to fall or was destroyed.
	std::vector<std::tuple<int, Vec3<int>, bool>> trace;
	std::vector<std::set<Vec3<int>>> links;
	std::set<Vec3<int>> lost;
	bool settled = false;
};

// The same for blocks of city scenery, which stand on a solid level 1.
CityResult cityCollapse(const std::vector<Vec3<int>> &layout, const std::vector<Vec3<int>> &cuts,
                        unsigned heapSeed = 0)
{
	constexpr Vec3<int> size{12, 12, 8};
	constexpr int maxTicks = 1200;
	const UString cityId = "CITYMAP_COLLAPSE", typeId = "CITYTILE_COLLAPSE_BLOCK";

	auto &type = g_state->scenery_tile_types[typeId];
	if (!type)
	{
		type = mksp<SceneryTileType>();
		type->tile_type = SceneryTileType::TileType::General;
		type->height = 16;
		type->constitution = type->strength = 20;
		type->mass = 10;
		type->connection.assign(4, false);
		type->hill.assign(4, false);
		type->tube.assign(6, false);
	}

	std::vector<Vec3<int>> positions;
	for (int y = 0; y < size.y; y++)
		for (int x = 0; x < size.x; x++)
			positions.emplace_back(x, y, 1);
	const auto ground = positions.size();
	positions.insert(positions.end(), layout.begin(), layout.end());

	std::vector<size_t> allocation(positions.size());
	for (size_t i = 0; i < allocation.size(); i++)
		allocation[i] = i;
	if (heapSeed)
		std::shuffle(allocation.begin(), allocation.end(), std::mt19937(heapSeed));
	std::vector<sp<Scenery>> parts(positions.size());
	for (auto i : allocation)
		parts[i] = mksp<Scenery>();

	auto city = mksp<City>();
	city->id = cityId;
	city->size = size;
	g_state->cities[cityId] = city;
	g_state->rng.seed(1);
	for (size_t i = 0; i < positions.size(); i++)
	{
		parts[i]->type = {g_state.get(), typeId};
		parts[i]->initialPosition = positions[i];
		parts[i]->currentPosition = positions[i];
		city->scenery.push_back(parts[i]);
	}
	city->initCity(*g_state);
	city->fillRoadSegmentMap(*g_state);
	// City::update expects at least one building.
	city->buildings.emplace_back(g_state.get(), g_state->buildings.begin()->first);
	city->initialSceneryLinkUp();

	CityResult result;
	for (auto &part : parts)
		result.links.push_back(part->supportedParts);
	for (auto &cut : cuts)
		parts[std::find(positions.begin(), positions.end(), cut) - positions.begin()]->die(*g_state,
		                                                                                   true);

	std::vector<bool> fell(parts.size()), gone(parts.size());
	for (int tick = 1; tick <= maxTicks && !result.settled; tick++)
	{
		city->update(*g_state, 1);
		result.settled = true;
		for (size_t i = ground; i < parts.size(); i++)
		{
			const auto &part = *parts[i];
			if (part.falling && !fell[i])
			{
				fell[i] = true;
				result.trace.emplace_back(tick, positions[i], false);
			}
			if (part.destroyed && !gone[i])
			{
				gone[i] = true;
				result.trace.emplace_back(tick, positions[i], true);
			}
			if (fell[i] || gone[i])
				result.lost.insert(positions[i]);
			if (!part.destroyed && (part.falling || part.willCollapse()))
				result.settled = false;
		}
	}
	g_state->cities.erase(cityId);
	return result;
}

// Four towers, each with an arm reaching towards one hub that all four could hold up equally well.
const Vec3<int> hub{5, 5, 4};
std::vector<Vec3<int>> hubAndArms()
{
	std::vector<Vec3<int>> parts;
	for (const auto &d : {Vec3<int>{0, -1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}})
	{
		for (int z = 2; z <= 4; z++)
			parts.push_back({hub.x + 2 * d.x, hub.y + 2 * d.y, z});
		parts.push_back(hub + d);
	}
	// Linked last, once every arm can offer support.
	parts.push_back(hub);
	return parts;
}

bool test_city_collapse()
{
	const auto intact = cityCollapse(hubAndArms(), {});
	TEST_CHECK(intact.settled && intact.trace.empty(), "An undamaged city block lost {0} parts",
	           intact.lost.size());

	// A tower takes down what stood on it and the arm it carried, and nothing beyond the hub.
	const auto cut = cityCollapse(hubAndArms(), {{5, 3, 2}});
	TEST_CHECK(cut.settled, "The cut tower was still falling at the end");
	for (const auto &part : {Vec3<int>{5, 3, 2}, {5, 3, 3}, {5, 3, 4}, {5, 4, 4}})
		TEST_CHECK(cut.lost.count(part), "{0} stayed up without its tower", part);
	TEST_CHECK(cut.lost.size() == 4 + cut.lost.count(hub), "Another tower lost a part");
	return true;
}

bool test_city_collapse_ignores_memory_layout()
{
	// Whichever arms the hub leans on, one of these cuts takes it down.
	for (const auto &foot : {Vec3<int>{5, 3, 2}, {3, 5, 2}, {7, 5, 2}, {5, 7, 2}})
	{
		const auto expected = cityCollapse(hubAndArms(), {foot});
		int links = 0, falls = 0;
		for (unsigned seed = 1; seed <= 40; seed++)
		{
			const auto other = cityCollapse(hubAndArms(), {foot}, seed);
			links += other.links != expected.links;
			falls += other.trace != expected.trace;
		}
		TEST_CHECK(!links && !falls,
		           "Tower at {0} cut: of 40 memory layouts, {1} changed the supports and {2} the "
		           "collapse",
		           foot, links, falls);
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	config().addPositionalArgument("common", "Common gamestate to load");
	config().addPositionalArgument("gamestate", "Gamestate to load");
	if (config().parseOptions(argc, argv))
		return EXIT_FAILURE;
	applyDeterministicTestConfig();

	Framework fw("OpenApoc", false);
	g_state = mksp<GameState>();
	if (!loadStartedGameState(*g_state, config().getString("common"),
	                          config().getString("gamestate")))
		return EXIT_FAILURE;

	const int rc = runTestSuite({
	    {"intact_structures_stand", test_intact_structures_stand},
	    {"severed_supports", test_severed_supports},
	    {"original_rules", test_original_rules},
	    {"original_landing_damage", test_original_landing_damage},
	    {"collapse_ignores_memory_layout", test_collapse_ignores_memory_layout},
	    {"city_collapse", test_city_collapse},
	    {"city_collapse_ignores_memory_layout", test_city_collapse_ignores_memory_layout},
	});
	g_state.reset();
	return rc;
}
