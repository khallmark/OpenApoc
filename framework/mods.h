#pragma once

#include "framework/modinfo.h"
#include "library/strings.h"
#include <vector>

namespace OpenApoc
{

// A mod folder, or an entry of Game.Mods that has none.
struct Mod
{
	UString folder; // its name in Game.Mods
	UString path;   // empty when the folder is missing
	ModInfo info;   // empty when error is set
	UString error;  // why the mod cannot be used
	bool enabled = false;

	bool isBase() const { return folder == "base"; }
	// Whether it changes anything that ends up in a save. A renderer does not.
	bool changesGame() const
	{
		return !info.getStatePath().empty() || !info.getDataPath().empty() ||
		       !info.getSupportedLanguages().empty();
	}
	const UString &title() const { return info.getName().empty() ? folder : info.getName(); }
};

// The player's own mods, beside the settings. An update of the game leaves this folder alone.
UString playerModDir();
// The folder of a mod: in Game.ModPath, else in playerModDir(). Empty when neither has it.
UString findModPath(const UString &folder);
// The mods of Game.Mods in load order.
std::vector<Mod> enabledMods();
// The mods of a list like Game.Mods, followed by every other mod folder by name.
std::vector<Mod> findMods(const UString &modList);
// What the player should know about mods[index], given the others in this order.
std::vector<UString> modProblems(const std::vector<Mod> &mods, size_t index);

// Replacements for the game's fixed messages, in the gettext format of data/languages.
void loadModText(const UString &path);

// Things that went wrong while loading and that the player has to read. Any thread may add one.
void reportProblem(const UString &text);
std::vector<UString> takeProblems();

} // namespace OpenApoc
