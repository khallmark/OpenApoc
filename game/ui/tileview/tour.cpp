#include "game/ui/tileview/tour.h"
#include "forms/ui.h"
#include "framework/event.h"
#include "framework/font.h"
#include "framework/framework.h"
#include "framework/image.h"
#include "framework/keycodes.h"
#include "framework/logger.h"
#include "framework/renderer.h"
#include "game/state/battle/battle.h"
#include "game/state/battle/battleunit.h"
#include "game/state/battle/battleunitmission.h"
#include "game/state/city/base.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/city/vequipment.h"
#include "game/state/gamestate.h"
#include "game/state/rules/aequipmenttype.h"
#include "game/state/rules/battle/battlemap.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/rules/city/vequipmenttype.h"
#include "game/state/shared/aequipment.h"
#include "game/state/shared/agent.h"
#include "game/state/tilemap/collision.h"
#include "game/state/tilemap/tilemap.h"
#include "game/ui/general/loadingscreen.h"
#include "game/ui/tileview/battleview.h"
#include "game/ui/tileview/citymesh.h"
#include "game/ui/tileview/cityview.h"
#include "library/strings_format.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace OpenApoc
{
namespace
{

constexpr uint64_t SEED = 7;
// The scale at which the 3D view matches the original's pictures.
constexpr double GAME_SCALE = 1.4142135623730951;
// Both the city and the battle move one tick a frame at normal speed, at 60 frames a second.
constexpr unsigned SECOND = 60;
constexpr unsigned WHOLE_TICKS = 5 * SECOND;
constexpr unsigned MAP_PART_TICKS = 4 * SECOND;
// One person starts to use their item every beat. The last has a few seconds to finish.
constexpr unsigned BEAT_TICKS = 3 * SECOND;
constexpr unsigned TAIL_TICKS = 5 * SECOND;
constexpr int SQUAD = 6;
constexpr int WING = 4;
constexpr int ARENA_LENGTH = 7;

struct Loadout
{
	UString item, ammo, name;
};

struct Shot
{
	enum class Kind
	{
		City,
		Dimension,
		Map,
		Arsenal,
		Air
	};
	Kind kind;
	UString id, name;
	unsigned ticks;
	int difficulty = 0;
	UString map;
	std::vector<Loadout> items;
};

struct State
{
	std::vector<Shot> shots;
	size_t index = 0;
	bool paused = false, leaving = false;
	uint64_t startTick = 0, tick = 0;
	size_t used = 0;
	// What the camera of this shot passes over, in tiles.
	std::vector<Vec3<float>> stops;
	std::vector<StateRef<BattleUnit>> squad;
	std::vector<Vec3<int>> targets;
	UString failure;
};
up<State> tour;

const Shot &current() { return tour->shots[tour->index]; }

sp<GameState> newGame(int difficulty)
{
	auto state = mksp<GameState>();
	state->difficulty = difficulty;
	state->loadMods();
	state->startGame(SEED);
	state->initState();
	state->fillPlayerStartingProperty();
	state->fillOrgStartingProperty();
	return state;
}

UString plain(const UString &id, const UString &prefix)
{
	return to_lower(id.substr(0, prefix.size()) == prefix ? id.substr(prefix.size()) : id);
}

// Everything that the loaded rules hold joins the tour, so new content needs no change here.
std::vector<Shot> plan(GameState &state)
{
	using Kind = Shot::Kind;
	static const std::array<const char *, 5> levels = {"Novice", "Easy", "Medium", "Hard",
	                                                   "Superhuman"};
	std::vector<Shot> shots;
	for (int i = 0; i < 5; i++)
		shots.push_back({Kind::City, format("city-{0}", i + 1),
		                 format("Mega-Primus, {0}", levels[i]), WHOLE_TICKS + 15 * SECOND, i});
	const auto number = [](const UString &map) { return std::atoi(map.c_str()); };
	std::vector<Shot> dimension;
	for (auto &[id, map] : state.battle_maps)
	{
		const auto name = plain(id, BattleMap::getPrefix());
		// Maps 39 to 48 are the buildings of the Alien Dimension.
		auto &list = number(name) >= 39 && number(name) <= 48 ? dimension : shots;
		list.push_back({Kind::Map, name, name, 3 * MAP_PART_TICKS, 0, id});
	}
	shots.push_back(
	    {Kind::Dimension, "dimension", "The Alien Dimension", WHOLE_TICKS + 25 * SECOND});
	shots.insert(shots.end(), dimension.begin(), dimension.end());

	std::vector<Loadout> items;
	for (auto &[id, type] : state.agent_equipment)
	{
		using Type = AEquipmentType::Type;
		// Turrets take no room in a store, and no hand can hold what grows on an alien.
		if (type->store_space == 0 || type->manufacturer == state.getAliens())
			continue;
		if (type->type == Type::Grenade || (type->type == Type::Weapon && type->ammo_types.empty()))
			items.push_back({id, "", type->name});
		else if (type->type == Type::Weapon)
			for (auto &ammo : type->ammo_types)
				items.push_back({id, ammo.id, format("{0}, {1}", type->name, ammo->name)});
	}
	static const std::array<const char *, 6> grounds = {"02police", "41food",  "37base",
	                                                    "47maint",  "28slums", "46contrl"};
	for (size_t i = 0; i < items.size(); i += SQUAD)
	{
		const size_t n = i / SQUAD, end = std::min(items.size(), i + SQUAD);
		const auto name = format("Weapons {0}", n + 1);
		shots.push_back({Kind::Arsenal,
		                 format("weapons-{0}", n + 1),
		                 name,
		                 unsigned(end - i) * BEAT_TICKS + TAIL_TICKS,
		                 0,
		                 BattleMap::getPrefix() + grounds[n % grounds.size()],
		                 {items.begin() + i, items.begin() + end}});
	}
	std::vector<Loadout> guns;
	for (auto &[id, type] : state.vehicle_equipment)
		if (type->type == EquipmentSlotType::VehicleWeapon && type->store_space &&
		    type->users.count(VEquipmentType::User::Air))
			guns.push_back({id, "", type->name});
	for (size_t i = 0; i < guns.size(); i += WING)
	{
		const size_t end = std::min(guns.size(), i + WING);
		shots.push_back({Kind::Air,
		                 format("air-{0}", i / WING + 1),
		                 format("City battle {0}", i / WING + 1),
		                 14 * SECOND,
		                 0,
		                 "",
		                 {guns.begin() + i, guns.begin() + end}});
	}
	return shots;
}

// The nearest building that is not yet on the way, one of each kind, starting at the Senate.
std::vector<Vec3<float>> route(City &city, size_t count)
{
	std::map<UString, Vec3<float>> kinds;
	for (auto &b : city.buildings)
	{
		const auto middle = (Vec2<float>(b->bounds.p0) + Vec2<float>(b->bounds.p1)) / 2.0f;
		kinds.emplace(b->function.id, Vec3<float>{middle.x, middle.y, 3});
	}
	std::vector<Vec3<float>> stops;
	auto next = std::find_if(kinds.begin(), kinds.end(), [](auto &kind)
	                         { return to_upper(kind.first).find("SENATE") != UString::npos; });
	if (next == kinds.end())
		next = kinds.begin();
	while (next != kinds.end() && stops.size() < count)
	{
		const auto at = next->second;
		stops.push_back(at);
		kinds.erase(next);
		next =
		    std::min_element(kinds.begin(), kinds.end(), [&](auto &a, auto &b)
		                     { return glm::distance(a.second, at) < glm::distance(b.second, at); });
	}
	return stops;
}

struct Arena
{
	std::array<Vec3<int>, 3> ours;
	Vec3<int> way;
};

// Three open lanes side by side, as near to the middle of the map as possible.
std::optional<Arena> findArena(TileMap &map)
{
	const auto open = [&](Vec3<int> at)
	{
		if (!map.tileIsValid(at) || !map.tileIsValid(at + Vec3<int>{0, 0, 1}))
			return false;
		auto tile = map.getTile(at);
		return tile->getPassable() && tile->getCanStand() && tile->height < .3f;
	};
	const auto clear = [&](Vec3<int> from, Vec3<int> to)
	{
		const Vec3<float> middle{.5f, .5f, .5f};
		return !map.findCollision(Vec3<float>(from) + middle, Vec3<float>(to) + middle,
		                          {TileObject::Type::Ground, TileObject::Type::LeftWall,
		                           TileObject::Type::RightWall, TileObject::Type::Feature});
	};
	std::optional<Arena> best;
	float nearest = 0;
	for (int z = 0; z < map.size.z; z++)
		for (int y = 0; y < map.size.y; y++)
			for (int x = 0; x < map.size.x; x++)
				for (const auto way : {Vec3<int>{1, 0, 0}, Vec3<int>{0, 1, 0}})
				{
					const Vec3<int> at{x, y, z}, side{way.y, way.x, 0};
					const auto middle = Vec2<float>(map.size.x, map.size.y) / 2.0f;
					const float far =
					    glm::distance(Vec2<float>(x, y) + Vec2<float>(way.x, way.y) * 3.5f, middle);
					if ((best && far >= nearest) || !open(at))
						continue;
					bool good = true;
					for (int row = 0; good && row < 3; row++)
					{
						const auto start = at + side * row;
						for (int i = 0; good && i <= ARENA_LENGTH; i++)
							good = open(start + way * i);
						good = good && clear(start, start + way * ARENA_LENGTH);
					}
					if (!good)
						continue;
					best = Arena{{at, at + side, at + side * 2}, way};
					nearest = far;
				}
	return best;
}

void wear(GameState &state, Agent &agent)
{
	for (auto id :
	     {"HEAD_SHIELD", "BODY_SHIELD", "LEFT_ARM_SHIELD", "RIGHT_ARM_SHIELD", "LEG_SHIELDS"})
	{
		const auto name = format("AEQUIPMENTTYPE_X-COM_{0}", id);
		if (state.agent_equipment.count(name))
			agent.addEquipmentByType(state, {&state, name}, true);
	}
}

// Fight on this map, with one of ours for each item, and at least one to look for the enemy.
void loadBattle(GameState &state, const Shot &shot)
{
	const auto player = state.getPlayer(), aliens = state.getAliens();
	StateRef<Building> place;
	for (auto &b : state.current_city->buildings)
		if (!b->base && b->owner != player)
		{
			place = {&state, b};
			break;
		}
	place->battle_map = {&state, shot.map};
	place->current_crew.clear();
	std::list<StateRef<Agent>> agents;
	for (size_t i = 0; i < std::max<size_t>(1, shot.items.size()); i++)
	{
		auto agent = state.agent_generator.createAgent(
		    state, player, StateRef<AgentType>{&state, "AGENTTYPE_X-COM_AGENT_HUMAN"});
		agent->homeBuilding = {&state, state.current_base->building};
		wear(state, *agent);
		if (i < shot.items.size())
		{
			const auto &item = shot.items[i];
			auto held = agent->addEquipmentByType(state, {&state, item.item},
			                                      EquipmentSlotType::RightHand, true);
			if (held && !item.ammo.empty())
				agent->addEquipmentByType(state, {&state, item.ammo}, true);
		}
		agent->enterBuilding(state, place);
		agents.push_back({&state, agent});
	}
	const std::map<StateRef<AgentType>, int> crew = {
	    {{&state, "AGENTTYPE_ANTHROPOD"}, shot.items.empty() ? 1 : 3}};
	const int none = 0;
	Battle::beginBattle(state, false, aliens, agents, &crew, &none, &none, {}, place);
	// Closing a skirmish also removes the stand-in base that it was fought from.
	const StateRef<Building> building = {&state, Battle::SKIRMISH_BUILDING_ID};
	const StateRef<Base> base = {&state, Battle::SKIRMISH_BASE_ID};
	state.buildings[building.id] = mksp<Building>();
	state.player_bases[base.id] = mksp<Base>();
	state.player_bases[base.id]->building = building;
	state.buildings[building.id]->base = base;
	state.current_battle->skirmish = true;
	state.current_battle->setMode(Battle::Mode::RealTime);
	Battle::enterBattle(state);

	auto &battle = *state.current_battle;
	const auto arena = findArena(*battle.map);
	std::vector<sp<BattleUnit>> ours, theirs;
	for (auto &[id, unit] : battle.units)
		(unit->owner == player ? ours : theirs).push_back(unit);
	const auto stand = [&](BattleUnit &unit, Vec3<int> tile, Vec3<int> way)
	{
		const auto rest = battle.map->getTile(tile)->getRestingPosition();
		unit.stopAttacking();
		unit.missions.clear();
		unit.setPosition(state, rest, true);
		unit.goalPosition = unit.position;
		unit.setFacing(state, {way.x, way.y});
	};
	if (!arena)
	{
		tour->stops = {Vec3<float>(battle.map->size) / 2.0f};
		if (!shot.items.empty())
			tour->failure = "this map has no room for a battle";
		return;
	}
	const auto middle = [&](Vec3<int> at)
	{
		return Vec3<float>(at) + Vec3<float>(arena->way) * (ARENA_LENGTH / 2.0f) +
		       Vec3<float>{.5f, .5f, .3f};
	};
	tour->stops = {middle(arena->ours[1])};
	if (shot.items.empty())
		return;
	// Two rows deep, so that six people share three lanes.
	std::vector<sp<BattleUnit>> inOrder;
	for (auto &agent : agents)
		if (auto unit =
		        std::find_if(ours.begin(), ours.end(), [&](auto &u) { return u->agent == agent; });
		    unit != ours.end())
			inOrder.push_back(*unit);
	for (size_t i = 0; i < inOrder.size(); i++)
	{
		auto &unit = *inOrder[i];
		stand(unit, arena->ours[i % 3] + arena->way * int(i / 3), arena->way);
		unit.fire_permission_mode = BattleUnit::FirePermissionMode::CeaseFire;
		tour->squad.push_back({&state, unit.id});
		tour->targets.push_back(arena->ours[i % 3] + arena->way * ARENA_LENGTH);
	}
	for (size_t i = 0; i < theirs.size(); i++)
		if (i < 3)
			stand(*theirs[i], arena->ours[i] + arena->way * ARENA_LENGTH, -arena->way);
}

bool fits(const VehicleType &craft, const VEquipmentType &item)
{
	return std::any_of(craft.equipment_layout_slots.begin(), craft.equipment_layout_slots.end(),
	                   [&](auto &slot)
	                   {
		                   const auto size = slot.bounds.size();
		                   return slot.type == item.type && size.x >= item.equipscreen_size.x &&
		                          size.y >= item.equipscreen_size.y;
	                   });
}

// Four craft of ours, each with another weapon, against two UFOs over the middle of the city.
void loadAir(GameState &state, const Shot &shot)
{
	auto &city = *state.current_city;
	const Vec3<float> middle{city.map->size.x / 2.0f, city.map->size.y / 2.0f, 10.5f};
	std::vector<StateRef<Vehicle>> foes;
	std::vector<UString> ufos;
	for (auto &[id, type] : state.vehicle_types)
		if (type->type == VehicleType::Type::UFO && !type->crew_downed.empty())
			ufos.push_back(id);
	for (int i = 0; i < 2 && !ufos.empty(); i++)
	{
		const auto &id = ufos[(tour->index * 2 + i) % ufos.size()];
		auto ufo = city.placeVehicle(state, {&state, id}, state.getAliens(),
		                             middle + Vec3<float>{4, i * 8 - 4, 0});
		foes.push_back({&state, ufo});
	}
	for (size_t i = 0; i < shot.items.size(); i++)
	{
		const StateRef<VEquipmentType> weapon{&state, shot.items[i].item};
		// The smallest craft that has room for it.
		sp<Vehicle> ours;
		for (auto id : {"HOVERBIKE", "VALKYRIE_INTERCEPTOR", "HAWK_AIR_WARRIOR", "ANNIHILATOR"})
		{
			const auto type = VehicleType::getPrefix() + id;
			if (!state.vehicle_types.count(type) || !fits(*state.vehicle_types[type], *weapon))
				continue;
			auto craft = city.placeVehicle(state, {&state, type}, state.getPlayer(),
			                               middle + Vec3<float>{-5, float(i) * 4 - 6, 0});
			for (auto &held : std::list<sp<VEquipment>>(craft->equipment))
				if (held->type->type == EquipmentSlotType::VehicleWeapon)
					craft->removeEquipment(held);
			if (auto fitted = craft->addEquipment(state, weapon))
				fitted->ammo = fitted->type->max_ammo;
			ours = craft;
			break;
		}
		if (ours && !foes.empty())
			ours->setMission(state,
			                 VehicleMission::attackVehicle(state, *ours, foes[i % foes.size()]));
		if (ours && !foes.empty())
			foes[i % foes.size()]->setMission(
			    state,
			    VehicleMission::attackVehicle(state, *foes[i % foes.size()], {&state, ours}));
	}
	tour->stops = {middle};
}

sp<Stage> view(sp<GameState> state)
{
	tour->startTick = state->gameTime.getTicks();
	tour->tick = 0;
	if (state->current_battle)
	{
		auto battle = mksp<BattleView>(state);
		battle->revealWholeMap = true;
		battle->setUpdateSpeed(BattleUpdateSpeed::Speed1);
		return battle;
	}
	auto city = mksp<CityView>(state);
	// The view returns to the human city by itself when no craft of ours is here.
	city->DEBUG_FORCE_ALIEN_DIMENSION = state->current_city.id == "CITYMAP_ALIEN";
	return city;
}

sp<Stage> load(size_t index)
{
	tour->index = index;
	tour->used = 0;
	tour->stops.clear();
	tour->squad.clear();
	tour->targets.clear();
	tour->failure = "";
	auto state = mksp<sp<GameState>>();
	auto task = fw().threadPoolEnqueue(
	    [state, index]()
	    {
		    const auto &shot = tour->shots[index];
		    *state = newGame(shot.difficulty);
		    auto &game = **state;
		    switch (shot.kind)
		    {
			    case Shot::Kind::Dimension:
				    game.current_city = {&game, "CITYMAP_ALIEN"};
				    [[fallthrough]];
			    case Shot::Kind::City:
				    tour->stops = route(*game.current_city, shot.kind == Shot::Kind::City ? 6 : 10);
				    break;
			    case Shot::Kind::Map:
			    case Shot::Kind::Arsenal:
				    loadBattle(game, shot);
				    break;
			    case Shot::Kind::Air:
				    loadAir(game, shot);
				    break;
		    }
	    });
	return mksp<LoadingScreen>(nullptr, std::move(task), [state]() { return view(*state); });
}

void leave()
{
	tour->leaving = true;
	fw().stageQueueCommand({StageCmd::Command::POP});
}

void go(int step)
{
	const auto next = int(tour->index) + step;
	if (next >= int(tour->shots.size()))
		leave();
	else
		fw().stageQueueCommand({StageCmd::Command::REPLACE, load(size_t(std::max(0, next)))});
}

// Everybody waits for their turn, then fires or throws at the place opposite.
void act(GameState &state)
{
	while (tour->used < tour->squad.size() && tour->tick >= tour->used * BEAT_TICKS)
	{
		auto &unit = tour->squad[tour->used];
		const auto target = tour->targets[tour->used++];
		if (!unit || !unit->isConscious())
			continue;
		unit->fire_permission_mode = BattleUnit::FirePermissionMode::AtWill;
		auto held = unit->agent->getFirstItemInSlot(EquipmentSlotType::RightHand);
		if (!held)
			continue;
		if (held->type->type == AEquipmentType::Type::Grenade)
		{
			held->prime(true);
			unit->setMission(state, BattleUnitMission::throwItem(*unit, held, target));
		}
		else
			unit->startAttacking(state, target, WeaponStatus::FiringRightHand, true);
	}
}

double smooth(double u) { return u * u * (3 - 2 * u); }

} // namespace

bool Tour::running() { return tour && !tour->leaving && !tour->shots.empty(); }
bool Tour::paused() { return running() && tour->paused; }

void Tour::start(const UString &shot)
{
	tour = mkup<State>();
	auto task = fw().threadPoolEnqueue(
	    []()
	    {
		    auto rules = newGame(0);
		    tour->shots = plan(*rules);
	    });
	fw().stageQueueCommand({StageCmd::Command::PUSH,
	                        mksp<LoadingScreen>(nullptr, std::move(task),
	                                            [shot]() -> sp<Stage>
	                                            {
		                                            size_t index = 0;
		                                            for (size_t i = 0; i < tour->shots.size(); i++)
			                                            if (tour->shots[i].id == shot)
				                                            index = i;
		                                            return load(index);
	                                            })});
}

Tour::Pose Tour::pose(Vec2<int> window, Vec3<int> map, Vec3<double> tile)
{
	const auto &shot = current();
	const auto &stops = tour->stops;
	const double t = double(tour->tick) / shot.ticks;
	// The whole map, turning slowly.
	const auto whole = [&](double yaw)
	{
		CityCamera camera;
		camera.yaw = yaw;
		camera.center = {0, 0, 0};
		Vec2<double> low{1e9, 1e9}, high{-1e9, -1e9};
		const bool city = shot.kind == Shot::Kind::City || shot.kind == Shot::Kind::Dimension;
		// The ground outside the walls of a city is not part of the picture.
		const Vec3<double> edge = city ? Vec3<double>{20, 20, 0} : Vec3<double>{0, 0, 0};
		for (int i = 0; i < 8; i++)
		{
			const auto far = Vec3<double>(map) - edge;
			const auto at =
			    camera.project(Vec3<double>{i & 1 ? far.x : edge.x, i & 2 ? far.y : edge.y,
			                                i & 4 ? far.z : edge.z} *
			                   tile);
			low = glm::min(low, at);
			high = glm::max(high, at);
		}
		const auto size = high - low;
		return Pose{Vec3<float>(map) / 2.0f, yaw, camera.pitch,
		            std::min(window.x * .94 / size.x, window.y * .86 / size.y)};
	};
	switch (shot.kind)
	{
		case Shot::Kind::City:
		case Shot::Kind::Dimension:
		{
			if (tour->tick < WHOLE_TICKS || stops.empty())
				return whole(35 + 20.0 * tour->tick / WHOLE_TICKS);
			const double along = double(tour->tick - WHOLE_TICKS) / (shot.ticks - WHOLE_TICKS) *
			                     double(stops.size() - 1);
			const auto i = std::min(size_t(along), stops.size() - 1);
			const auto next = std::min(i + 1, stops.size() - 1);
			return {glm::mix(stops[i], stops[next], float(smooth(along - i))), 45 + 40 * (t - .5),
			        30, GAME_SCALE};
		}
		case Shot::Kind::Map:
			if (tour->tick < MAP_PART_TICKS)
				return whole(45);
			return {stops.front(), 45 + 12 * (t - .5), 30,
			        GAME_SCALE * (tour->tick < 2 * MAP_PART_TICKS ? 1 : 2.4)};
		case Shot::Kind::Arsenal:
			return {stops.front(), 45 + 20 * (t - .5), 30,
			        std::min(window.x, window.y * 3 / 2) / 640.0 * GAME_SCALE * 1.3};
		case Shot::Kind::Air:
			return {stops.front(), 45 + 30 * (t - .5), 30, GAME_SCALE * .9};
	}
	return whole(45);
}

int Tour::floor(int floors)
{
	const auto &shot = current();
	if (shot.kind == Shot::Kind::Map && tour->tick < MAP_PART_TICKS)
		return std::min(floors, 1 + int(tour->tick * (floors + 1) / MAP_PART_TICKS));
	return tour->stops.empty() ? floors : std::min(floors, int(tour->stops.front().z) + 1);
}

void Tour::update(GameState &state)
{
	if (!running())
		return;
	tour->tick = state.gameTime.getTicks() - tour->startTick;
	if (state.current_battle)
		act(state);
	if (tour->tick >= current().ticks || !tour->failure.empty())
	{
		if (!tour->failure.empty())
			LogWarning("Tour: {0}: {1}", current().id, tour->failure);
		go(1);
	}
}

bool Tour::eventOccurred(Event *e)
{
	if (!running())
		return false;
	switch (e->type())
	{
		case EVENT_KEY_DOWN:
			switch (e->keyboard().KeyCode)
			{
				case SDLK_SPACE:
					tour->paused = !tour->paused;
					break;
				case SDLK_LEFT:
					go(-1);
					break;
				case SDLK_RIGHT:
					go(1);
					break;
				case SDLK_ESCAPE:
					leave();
					break;
				default:
					break;
			}
			return true;
		case EVENT_WINDOW_ACTIVATE:
		case EVENT_WINDOW_DEACTIVATE:
		case EVENT_WINDOW_RESIZE:
		case EVENT_WINDOW_CLOSED:
			return false;
		default:
			// The player has no hand in the shots, and news would open a dialog over them.
			return true;
	}
}

void Tour::render()
{
	if (!running())
		return;
	const auto &shot = current();
	auto name = shot.name;
	if (shot.kind == Shot::Kind::Arsenal && tour->used)
		name = format("{0}: {1}", name, shot.items[tour->used - 1].name);
	else if (shot.kind == Shot::Kind::Air)
		for (auto &item : shot.items)
			name += format("{0} {1}", &item == &shot.items.front() ? ":" : ",", item.name);
	const auto text =
	    format(tr("{0} of {1}   {2}   Space: {3}   Arrows: other shots   Esc: leave"),
	           tour->index + 1, tour->shots.size(), name, tour->paused ? tr("play") : tr("pause"));
	auto image = ui().getFont("smalfont")->getString(text);
	const Vec2<float> size = Vec2<float>(image->size), window = Vec2<float>(fw().displayGetSize());
	const Vec2<float> at{std::round((window.x - size.x) / 2), window.y - size.y - 14};
	fw().renderer->drawFilledRect(at - Vec2<float>{10, 6}, size + Vec2<float>{20, 12},
	                              Colour{10, 24, 40, 220});
	fw().renderer->draw(image, at);
}

} // namespace OpenApoc
