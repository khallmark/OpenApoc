#include "game/state/rules/battle/battlesupport.h"

namespace OpenApoc
{

namespace
{

using Type = BattleMapPartType::Type;

class SupportRules
{
	const Vec3<int> size;
	const BattleSupportLookup &lookup;

	const BattleMapPartType *at(Vec3<int> p, Type kind) const
	{
		if (p.x < 0 || p.y < 0 || p.z < 0 || p.x >= size.x || p.y >= size.y || p.z >= size.z)
			return nullptr;
		return lookup(p, kind);
	}
	const BattleMapPartType *floorAt(Vec3<int> p) const
	{
		const auto *ground = at(p, Type::Ground);
		return ground && ground->floor ? ground : nullptr;
	}
	// 0xE1734 and 0xE176C. A wall carries what rests on it unless it hangs from something itself.
	bool wallCarries(Vec3<int> p, Type kind) const
	{
		const auto *wall = at(p, kind);
		return wall &&
		       (wall->provides_support || (!wall->gravlift && !wall->independent_structure &&
		                                   !wall->getVanillaSupportedById()));
	}
	bool featureCarries(Vec3<int> p) const
	{
		const auto *feature = at(p, Type::Feature);
		return feature && feature->provides_support;
	}
	bool onEdge(Vec3<int> p) const
	{
		return p.x == 0 || p.y == 0 || p.x == size.x - 1 || p.y == size.y - 1;
	}

	// 0xE18A0. "Gets support from" as the map data stores it.
	bool byCode(int code, Vec3<int> p) const
	{
		const Vec3<int> north{0, -1, 0}, east{1, 0, 0}, south{0, 1, 0}, west{-1, 0, 0};
		const Vec3<int> up{0, 0, 1}, down{0, 0, -1};
		switch (code)
		{
			case 1:
				return p.y == 0 || wallCarries(p, Type::RightWall) || at(p + north, Type::Feature);
			case 2:
				return p.x == size.x - 1 || wallCarries(p + east, Type::LeftWall) ||
				       at(p + east, Type::Feature);
			case 3:
				// The original looks for the southern wall on the northern tile.
				return p.y == size.y - 1 || wallCarries(p + north, Type::RightWall) ||
				       at(p + south, Type::Feature);
			case 4:
				return p.x == 0 || wallCarries(p, Type::LeftWall) || at(p + west, Type::Feature);
			case 5:
				return p.z == size.z - 1 || floorAt(p + up) || at(p + up, Type::Feature);
			case 11:
				return p.y == 0 || floorAt(p + north);
			case 12:
				return p.x == size.x - 1 || floorAt(p + east);
			case 13:
				return p.y == size.y - 1 || floorAt(p + south);
			case 14:
				return p.x == 0 || floorAt(p + west);
			case 20:
				return byCode(1, p) + byCode(2, p) + byCode(3, p) + byCode(4, p) >= 3;
			case 21:
				return p.z == 0 || at(p + north + down, Type::Feature);
			case 22:
				return p.z == 0 || at(p + east + down, Type::Feature);
			case 23:
				return p.z == 0 || at(p + south + down, Type::Feature);
			case 24:
				return p.z == 0 || at(p + west + down, Type::Feature);
			case 36:
				return wallCarries(p + north, Type::LeftWall) ||
				       wallCarries(p + west, Type::RightWall);
			case 41:
				return wallCarries(p + north, Type::LeftWall);
			case 42:
				return wallCarries(p + east, Type::RightWall);
			case 43:
				return wallCarries(p + south, Type::LeftWall);
			case 44:
				return wallCarries(p + west, Type::RightWall);
			case 51:
			case 52:
			case 53:
			case 54:
				return byCode(code - 40, p) || byCode(code - 30, p);
			default:
				return false;
		}
	}

	// 0xE211C. Support a ground has without help from other grounds.
	bool groundRests(Vec3<int> p) const
	{
		const Vec3<int> below = p - Vec3<int>{0, 0, 1};
		const auto *ground = at(p, Type::Ground);
		return p.z == 0 || onEdge(p) || (ground && ground->floating) ||
		       wallCarries(below, Type::LeftWall) || wallCarries(below, Type::RightWall) ||
		       wallCarries(below + Vec3<int>{1, 0, 0}, Type::LeftWall) ||
		       wallCarries(below + Vec3<int>{0, 1, 0}, Type::RightWall) || featureCarries(below);
	}

	// 0xE1F7C. Whether an unbroken line of floors leads to one that rests on something.
	bool floorLineRests(Vec3<int> p, Vec3<int> step) const
	{
		while (floorAt(p))
		{
			if (groundRests(p))
				return true;
			p += step;
			// The original counts the first row and column without looking for a floor there.
			if (p.x == 0 || p.y == 0)
				return true;
		}
		return false;
	}

	bool ground(Vec3<int> p, const BattleMapPartType &type) const
	{
		if (groundRests(p))
			return true;
		if (type.floor)
		{
			int neighbours = 0;
			// A floor that hangs from this one doesn't hold it.
			for (const auto &[step, hangsFromHere] : {std::pair<Vec3<int>, int>{{1, 0, 0}, 14},
			                                          {{-1, 0, 0}, 12},
			                                          {{0, 1, 0}, 11},
			                                          {{0, -1, 0}, 13}})
			{
				const auto *floor = floorAt(p + step);
				neighbours += floor && floor->getVanillaSupportedById() != hangsFromHere;
			}
			if (neighbours > 2)
				return true;
			if (neighbours < 2)
				return false;
			if (floorLineRests(p, {0, -1, 0}) + floorLineRests(p, {0, 1, 0}) +
			        floorLineRests(p, {-1, 0, 0}) + floorLineRests(p, {1, 0, 0}) >=
			    2)
				return true;
		}
		return byCode(type.getVanillaSupportedById(), p);
	}

	// 0xE261C and 0xE2430. Support a wall has without help from walls beside it.
	bool wallRests(Vec3<int> p, Type kind) const
	{
		const Vec3<int> below = p - Vec3<int>{0, 0, 1};
		const Vec3<int> behind = kind == Type::LeftWall ? Vec3<int>{-1, 0, 0} : Vec3<int>{0, -1, 0};
		return floorAt(p) || wallCarries(below, kind) || floorAt(p + behind) ||
		       featureCarries(below) || byCode(at(p, kind)->getVanillaSupportedById(), p);
	}

	// 0xE2700 and 0xE2520. A wall also stands between two walls of its line that rest on something.
	bool wall(Vec3<int> p, Type kind) const
	{
		if (wallRests(p, kind))
			return true;
		const bool alongY = kind == Type::LeftWall;
		const int position = alongY ? p.y : p.x, length = alongY ? size.y : size.x;
		if (position == 0 || position == length - 1)
			return true;
		const Vec3<int> step = alongY ? Vec3<int>{0, 1, 0} : Vec3<int>{1, 0, 0};
		// Both directions share one allowance of steps.
		int allowance = 12;
		for (const auto &direction : {-step, step})
		{
			bool rests = false;
			for (auto q = p; !rests && allowance > 0; allowance--)
			{
				q += direction;
				if (!wallCarries(q, kind))
				{
					allowance--;
					break;
				}
				rests = wallRests(q, kind);
			}
			if (!rests)
				return false;
		}
		return true;
	}

  public:
	SupportRules(Vec3<int> size, const BattleSupportLookup &lookup) : size(size), lookup(lookup) {}

	bool supported(Vec3<int> p, Type kind) const
	{
		const auto *type = at(p, kind);
		if (!type || type->floating)
			return true;
		switch (kind)
		{
			case Type::Ground:
				return ground(p, *type);
			case Type::LeftWall:
			case Type::RightWall:
				return wall(p, kind);
			case Type::Feature:
				return floorAt(p) || featureCarries(p - Vec3<int>{0, 0, 1}) ||
				       byCode(type->getVanillaSupportedById(), p);
		}
		return true;
	}
};

} // namespace

bool isBattleMapPartSupported(Vec3<int> size, const BattleSupportLookup &lookup, Vec3<int> position,
                              BattleMapPartType::Type kind)
{
	return SupportRules(size, lookup).supported(position, kind);
}

} // namespace OpenApoc
