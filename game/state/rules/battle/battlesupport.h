#pragma once

#include "game/state/rules/battle/battlemapparttype.h"
#include "library/vec.h"
#include <functional>

namespace OpenApoc
{

// The part of the given kind that stands in a cell, or null. Never called outside the map.
using BattleSupportLookup =
    std::function<const BattleMapPartType *(Vec3<int> position, BattleMapPartType::Type kind)>;

// Whether the original game would leave this part standing.
// TACP.EXE (ISO, non-4) file offsets: grounds 0xE2280, left walls 0xE27E0, right walls 0xE25E4,
// features 0xE2818, "gets support from" codes 0xE18A0.
// The answer depends only on the map as it is now, so parts can hold each other up in a ring.
bool isBattleMapPartSupported(Vec3<int> size, const BattleSupportLookup &lookup, Vec3<int> position,
                              BattleMapPartType::Type kind);

} // namespace OpenApoc
