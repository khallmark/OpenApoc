#pragma once

#include "library/strings.h"
#include <map>
#include <vector>

namespace OpenApoc
{

// Set while GameState::loadMods() reads a mod, which can hold mistakes that a save cannot
struct ModCheck
{
	std::vector<UString> problems;
	// Every object that the mod refers to, and the prefix of its kind
	std::map<UString, UString> references;
};
extern thread_local ModCheck *modCheck;

} // namespace OpenApoc
