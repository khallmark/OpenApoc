#include "framework/mods.h"
#include "framework/filesystem.h"
#include "framework/logger.h"
#include "framework/options.h"
#include "framework/os/app_paths.h"
#include "library/strings_format.h"
#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>
#include <utility>

namespace OpenApoc
{
namespace
{
std::mutex problemLock;
std::vector<UString> problems;

Mod readMod(const UString &folder)
{
	Mod mod;
	mod.folder = folder;
	mod.path = findModPath(folder);
	std::error_code error;
	if (mod.path.empty())
	{
		mod.error = tr("The folder of this mod is missing.");
	}
	else if (!fs::exists(fs::path(mod.path) / "modinfo.xml", error))
	{
		mod.error = tr("This folder has no modinfo.xml. If it holds another folder that does, "
		               "move that one here.");
	}
	else if (auto info = ModInfo::getInfo(mod.path))
	{
		mod.info = *info;
	}
	else
	{
		mod.error = tr("The modinfo.xml of this mod is damaged. See log.txt for the place.");
	}
	return mod;
}

// PhysFS tells upper case from lower case on every system, and the game asks for lower case.
UString findUpperCase(const fs::path &dir)
{
	std::error_code error;
	for (fs::recursive_directory_iterator it(dir, error), end; !error && it != end;
	     it.increment(error))
	{
		const UString name = it->path().filename().string();
		if (name != to_lower(name) && name[0] != '.')
		{
			return fs::relative(it->path(), dir, error).generic_string();
		}
	}
	return "";
}

// The text between the quotes of a line in a .po file
UString unquote(const UString &line)
{
	const auto from = line.find('"'), to = line.rfind('"');
	UString text;
	if (from == UString::npos || to <= from)
	{
		return text;
	}
	for (auto i = from + 1; i < to; i++)
	{
		if (line[i] == '\\' && i + 1 < to)
		{
			i++;
			text += line[i] == 'n' ? '\n' : line[i] == 't' ? '\t' : line[i];
		}
		else
		{
			text += line[i];
		}
	}
	return text;
}

std::vector<Mod> readMods(const UString &modList)
{
	std::vector<Mod> mods;
	for (const auto &folder : split(modList, ":"))
	{
		if (folder.empty() || std::any_of(mods.begin(), mods.end(),
		                                  [&](const Mod &mod) { return mod.folder == folder; }))
		{
			continue;
		}
		mods.push_back(readMod(folder));
		mods.back().enabled = true;
	}
	return mods;
}
} // namespace

UString playerModDir() { return isPortableMode() ? "./mods" : joinDir(physfsPrefDir(), "mods"); }

UString findModPath(const UString &folder)
{
	// Never leave the mod folders
	if (folder.empty() || folder == "." || folder == ".." ||
	    folder.find_first_of("/\\") != UString::npos)
	{
		return "";
	}
	std::error_code error;
	for (const auto &dir : {Options::modPath.get(), playerModDir()})
	{
		const auto path = dir + "/" + folder;
		if (fs::is_directory(path, error))
		{
			return path;
		}
	}
	return "";
}

std::vector<Mod> enabledMods() { return readMods(Options::modList.get()); }

std::vector<Mod> findMods(const UString &modList)
{
	auto mods = readMods(modList);
	std::set<UString> others;
	for (const auto &dir : {Options::modPath.get(), playerModDir()})
	{
		std::error_code error;
		for (fs::directory_iterator it(dir, error), end; !error && it != end; it.increment(error))
		{
			std::error_code ignored;
			const UString name = it->path().filename().string();
			// Game.Mods separates its entries with a colon
			if (it->is_directory(ignored) && name[0] != '.' && name.find(':') == UString::npos)
			{
				others.insert(name);
			}
		}
	}
	for (const auto &mod : mods)
	{
		others.erase(mod.folder);
	}
	for (const auto &folder : others)
	{
		mods.push_back(readMod(folder));
	}
	return mods;
}

std::vector<UString> modProblems(const std::vector<Mod> &mods, size_t index)
{
	const auto &mod = mods[index];
	if (!mod.error.empty())
	{
		return {mod.error};
	}
	std::vector<UString> found;
	const auto &info = mod.info;
	std::error_code error;
	if (info.getID().empty())
	{
		found.push_back(tr("Its modinfo.xml gives no id."));
	}
	if (!info.getStatePath().empty() && !fs::exists(mod.path + "/" + info.getStatePath(), error))
	{
		found.push_back(format(tr("Its rules are missing: {0}"), info.getStatePath()));
	}
	if (!info.getDataPath().empty())
	{
		if (!fs::exists(mod.path + "/" + info.getDataPath(), error))
		{
			found.push_back(format(tr("Its files are missing: {0}"), info.getDataPath()));
		}
		else if (auto name = findUpperCase(mod.path + "/" + info.getDataPath()); !name.empty())
		{
			found.push_back(
			    format(tr("The game cannot find files with capital letters: {0}"), name));
		}
	}
	const auto find = [&](const UString &id)
	{
		return std::find_if(mods.begin(), mods.end(), [&](const Mod &other)
		                    { return other.error.empty() && other.info.getID() == id; });
	};
	const auto name = [&](const UString &id)
	{
		auto other = find(id);
		return other == mods.end() ? id : other->title();
	};
	for (const auto &id : info.requirements())
	{
		auto other = find(id);
		if (other == mods.end())
		{
			found.push_back(format(tr("It needs a mod that is not installed: {0}"), id));
		}
		else if (!other->enabled)
		{
			found.push_back(format(tr("It needs {0}, which is off."), other->title()));
		}
		else if (mod.enabled && other > mods.begin() + index)
		{
			found.push_back(format(tr("It must load after {0}."), other->title()));
		}
	}
	// Either side may declare the conflict
	std::set<UString> conflicts(info.conflicts().begin(), info.conflicts().end());
	for (const auto &other : mods)
	{
		const auto &theirs = other.info.conflicts();
		if (&other != &mod && !info.getID().empty() &&
		    std::find(theirs.begin(), theirs.end(), info.getID()) != theirs.end())
		{
			conflicts.insert(other.info.getID());
		}
	}
	for (const auto &id : conflicts)
	{
		auto other = find(id);
		if (other != mods.end() && other->enabled && &*other != &mod)
		{
			found.push_back(format(tr("It does not work together with {0}."), name(id)));
		}
	}
	for (size_t i = 0; i < mods.size(); i++)
	{
		if (i != index && mods[i].enabled && !info.getID().empty() &&
		    mods[i].info.getID() == info.getID())
		{
			found.push_back(format(tr("Another copy is on, in the folder {0}."), mods[i].folder));
		}
	}
	return found;
}

void loadModText(const UString &path)
{
	std::ifstream file(path);
	UString line, id, text;
	UString *part = nullptr;
	const auto finish = [&]
	{
		if (!id.empty() && !text.empty())
		{
			setTextOverride(id, text);
		}
		id.clear();
		text.clear();
	};
	while (std::getline(file, line))
	{
		if (line.rfind("msgid ", 0) == 0)
		{
			finish();
			part = &id;
		}
		else if (line.rfind("msgstr ", 0) == 0)
		{
			part = &text;
		}
		else if (line.rfind("\"", 0) != 0)
		{
			// A comment, or something this game does not use
			part = nullptr;
		}
		if (part)
		{
			*part += unquote(line);
		}
	}
	finish();
}

void reportProblem(const UString &text)
{
	LogWarning("{0}", text);
	std::lock_guard<std::mutex> l(problemLock);
	if (std::find(problems.begin(), problems.end(), text) == problems.end())
	{
		problems.push_back(text);
	}
}

std::vector<UString> takeProblems()
{
	std::lock_guard<std::mutex> l(problemLock);
	return std::exchange(problems, {});
}

} // namespace OpenApoc
