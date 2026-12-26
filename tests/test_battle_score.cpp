// The battle score as TACP.EXE computes it (ISO non-4, file 0x7DA34; ruling SCORE-C0 in
// docs/superhuman-plan/evidence/adjudications.md), checked in a real battle in a city building.

#include "framework/configfile.h"
#include "framework/framework.h"
#include "game/state/battle/battle.h"
#include "game/state/battle/battleitem.h"
#include "game/state/battle/battleunit.h"
#include "game/state/battle/battleunitmission.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/vehicle.h"
#include "game/state/gamestate.h"
#include "game/state/rules/aequipmenttype.h"
#include "game/state/rules/agenttype.h"
#include "game/state/rules/battle/battlemap.h"
#include "game/state/shared/aequipment.h"
#include "game/state/shared/agent.h"
#include "game/state/shared/organisation.h"
#include "tests/test_helpers.h"
#include <vector>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

static sp<GameState> g_state;

static bool test_leadership_bonus()
{
	BattleScore score;
	score.combatRating = 200;
	score.casualtyPenalty = -10;
	TEST_CHECK(score.getLeadershipBonus() == 140, "one agent lost: {0}, expected 140",
	           score.getLeadershipBonus());
	score.friendlyFire = -50;
	TEST_CHECK(score.getLeadershipBonus() == 140 && score.getTotal() == 280,
	           "wrong kills cost points but leave the bonus: {0}, total {1}",
	           score.getLeadershipBonus(), score.getTotal());
	score.casualtyPenalty = -33;
	TEST_CHECK(score.getLeadershipBonus() == 2, "33 casualty points: {0}, expected 2",
	           score.getLeadershipBonus());
	score.casualtyPenalty = -50;
	TEST_CHECK(score.getLeadershipBonus() == 0, "50 casualty points: {0}, expected 0",
	           score.getLeadershipBonus());
	return true;
}

static bool test_battle_events()
{
	auto &state = *g_state;
	auto player = state.getPlayer();
	auto aliens = state.getAliens();
	StateRef<Building> building;
	for (const auto &b : state.cities["CITYMAP_HUMAN"]->buildings)
	{
		if (b->owner != player && b->owner != aliens && !b->base && b->battle_map)
		{
			building = b;
			break;
		}
	}
	TEST_REQUIRE(building, "no building to fight in");
	std::list<StateRef<Agent>> squad;
	for (const auto &a : state.agents)
	{
		if (a.second->owner == player && a.second->type->role == AgentType::Role::Soldier &&
		    squad.size() < 4)
		{
			squad.emplace_back(&state, a.first);
		}
	}
	TEST_REQUIRE(squad.size() == 4, "only {0} soldiers", squad.size());
	const StateRef<AgentType> eggType = {&state, "AGENTTYPE_MULTIWORM_EGG"};
	const std::map<StateRef<AgentType>, int> crew = {{{&state, "AGENTTYPE_ANTHROPOD"}, 8},
	                                                 {eggType, 1}};
	const int civilians = 4;
	Battle::beginBattle(state, false, aliens, squad, &crew, nullptr, &civilians, nullptr, building);
	TEST_REQUIRE(state.current_battle, "no battle");
	Battle::enterBattle(state);
	auto &battle = *state.current_battle;

	StateRef<BattleUnit> egg;
	std::vector<StateRef<BattleUnit>> soldiers, enemies, bystanders;
	for (const auto &u : battle.units)
	{
		if (u.second->agent->type == eggType)
		{
			egg = {&state, u.first};
			continue;
		}
		auto &list = u.second->owner == player ? soldiers
		                                       : (u.second->owner == aliens ? enemies : bystanders);
		list.emplace_back(&state, u.first);
	}
	TEST_REQUIRE(egg && soldiers.size() == 4 && enemies.size() == 8 && bystanders.size() > 1,
	             "{0} soldiers, {1} aliens, {2} civilians", soldiers.size(), enemies.size(),
	             bystanders.size());
	const int alien = enemies[0]->agent->type->score;
	const int soldier = soldiers[0]->agent->type->score;
	const int civilian = bystanders[0]->agent->type->score;
	TEST_REQUIRE(alien > 0 && soldier > 0 && civilian > 0, "scores {0}, {1}, {2}", alien, soldier,
	             civilian);
	// {rating with wrong kills, casualties}, relative to the last call
	BattleScore last;
	const auto changed = [&](const char *what, int rating, int casualties)
	{
		const auto &now = battle.score;
		const int r = now.combatRating + now.friendlyFire - last.combatRating - last.friendlyFire;
		const int c = now.casualtyPenalty - last.casualtyPenalty;
		TEST_CHECK(r == rating && c == casualties,
		           "{0}: rating {1}, casualties {2}, expected {3} and {4}", what, r, c, rating,
		           casualties);
		last = now;
		return true;
	};

	enemies[0]->die(state, soldiers[0], false);
	changed("alien killed", alien, 0);
	bystanders[0]->die(state, soldiers[0], false);
	changed("civilian killed", -civilian, 0);
	soldiers[1]->die(state, enemies[1], false);
	changed("agent killed", 0, -soldier);
	soldiers[2]->changeOwner(state, aliens);
	soldiers[2]->die(state, soldiers[0], false);
	changed("turned agent killed", soldier, 0);

	// What others think of the killer's organisation (TACP.EXE file 0xBB413)
	auto killers = state.getCivilian();
	StateRef<Organisation> marsec = {&state, "ORG_MARSEC"}, diablo = {&state, "ORG_DIABLO"},
	                       osiron = {&state, "ORG_OSIRON"};
	for (const int before : {-49, -50})
	{
		for (auto org : {aliens, marsec, diablo, osiron})
		{
			org->current_relations[killers] = org == aliens ? before : 0;
		}
		marsec->current_relations[aliens] = 75;
		diablo->current_relations[aliens] = -50;
		osiron->current_relations[aliens] = 74;
		enemies.back()->die(state, bystanders[1], false);
		enemies.pop_back();
		const int own = std::max(-100, before - (before == -50 ? alien / 2 : alien * 3));
		TEST_CHECK(aliens->getRelationTo(killers) == own &&
		               marsec->getRelationTo(killers) == -(alien / 2) &&
		               diablo->getRelationTo(killers) == alien / 4 &&
		               osiron->getRelationTo(killers) == 0,
		           "from {0}, worth {1}: owner {2}, ally {3}, enemy {4}, friend {5}", before, alien,
		           aliens->getRelationTo(killers), marsec->getRelationTo(killers),
		           diablo->getRelationTo(killers), osiron->getRelationTo(killers));
	}

	while (soldiers[3]->owner == player)
	{
		StateRef<BattleUnit> sucker = {&state, enemies[1]->id};
		up<BattleUnitMission> suck(BattleUnitMission::brainsuck(*sucker, soldiers[3], 0));
		const int hatched = battle.score.combatRating;
		suck->update(state, *sucker, TICKS_TO_BRAINSUCK, false);
		TEST_REQUIRE(soldiers[3]->owner != player || battle.score.combatRating == hatched,
		             "a failed attempt scored");
		if (soldiers[3]->owner == player)
		{
			enemies.erase(enemies.begin() + 1);
			TEST_REQUIRE(enemies.size() > 2, "no attempt to brainsuck succeeded");
		}
	}
	changed("agent brainsucked", -2 * soldier, -soldier);

	auto item = mksp<AEquipment>();
	item->type = soldiers[0]->agent->equipment.front()->type;
	item->ownerOrganisation = player;
	battle.placeItem(state, item, soldiers[0]->position)->die(state, false);
	TEST_CHECK(battle.score.equipmentLost == 0, "equipment destroyed during the battle cost {0}",
	           battle.score.equipmentLost);

	// Nobody has alien containment here, but a stunned alien scores anyway, and so does an egg.
	const int captured = alien + eggType->score;
	for (auto &u : enemies)
	{
		if (!u->isDead())
		{
			u->agent->modified_stats.health = 0;
		}
	}
	enemies.back()->agent->modified_stats.health = 10;
	enemies.back()->stunDamage = 10;
	battle.playerWon = true;
	Battle::finishBattle(state);
	const auto &score = state.current_battle->score;
	TEST_CHECK(score.combatRating + score.friendlyFire + score.liveAlienCaptured ==
	               last.combatRating + last.friendlyFire + captured,
	           "a stunned alien and an egg brought {0}, expected {1}",
	           score.combatRating + score.friendlyFire + score.liveAlienCaptured -
	               last.combatRating - last.friendlyFire,
	           captured);
	TEST_CHECK(score.casualtyPenalty == last.casualtyPenalty,
	           "a brainsucked agent was charged again after the battle: {0}",
	           score.casualtyPenalty - last.casualtyPenalty);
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
	Framework fw("OpenApoc", false);
	g_state = mksp<GameState>();
	if (!loadStartedGameState(*g_state, config().getString("common"),
	                          config().getString("gamestate")))
	{
		return EXIT_FAILURE;
	}
	const int rc = runTestSuite({
	    {"leadership_bonus", test_leadership_bonus},
	    {"battle_events", test_battle_events},
	});
	g_state->current_battle = nullptr;
	g_state.reset();
	return rc;
}
