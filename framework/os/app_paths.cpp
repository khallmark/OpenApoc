#include "framework/os/app_paths.h"
#include "framework/configfile.h"
#include "framework/filesystem.h"
#include "framework/fs.h"
#include "framework/logger.h"
#include "framework/options.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <physfs.h>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

namespace OpenApoc
{

bool isPortableMode()
{
	std::ifstream portableFile("./portable.txt");
	return static_cast<bool>(portableFile);
}

bool pathLooksLikeAppBundle(const UString &path)
{
	if (path.find(".app/Contents/") != UString::npos)
	{
		return true;
	}
	if (path.find(".app/") != UString::npos)
	{
		return true;
	}
	return path.size() >= 4 && ends_with(path, ".app");
}

bool runningFromAppBundle(const UString &programPath)
{
#ifdef __APPLE__
#if TARGET_OS_IPHONE
	(void)programPath;
	return true;
#else
	if (pathLooksLikeAppBundle(programPath))
	{
		return true;
	}
	const UString base = sdlBasePath();
	return pathLooksLikeAppBundle(base) || base.find("/Contents/Resources") != UString::npos;
#endif
#else
	(void)programPath;
	return false;
#endif
}

UString sdlBasePath()
{
	char *base = SDL_GetBasePath();
	if (!base)
	{
		return "";
	}
	UString path(base);
	SDL_free(base);
	return path;
}

UString physfsPrefDir()
{
	if (!PHYSFS_isInit())
	{
		PHYSFS_init(PROGRAM_NAME);
	}
	const char *pref = PHYSFS_getPrefDir(PROGRAM_ORGANISATION, PROGRAM_NAME);
	if (!pref)
	{
		return "";
	}
	return pref;
}

UString joinDir(const UString &dir, const UString &name)
{
	if (dir.empty())
	{
		return name;
	}
	fs::path p(dir);
	p /= name;
	return p.string();
}

bool isRelativeDefaultPath(const UString &value, const char *defaultValue)
{
	return value == defaultValue;
}

namespace
{

// Where the 2048 bytes of user data sit inside each sector of a disc image.
struct SectorLayout
{
	std::streamoff size;
	std::streamoff dataOffset;
};
constexpr SectorLayout kIsoSectors{2048, 0};
constexpr std::array<SectorLayout, 4> kBinSectors{{{2048, 0}, {2352, 16}, {2352, 24}, {2336, 8}}};

// True if the ISO 9660 root directory lists XCOM3, the directory every version of the disc keeps
// the game in. Only a few sectors are read, so this is cheap enough to run on every launch.
bool imageHoldsGame(const fs::path &image, const SectorLayout &layout)
{
	constexpr size_t kSectorData = 2048;
	constexpr uint32_t kMaxRootSectors = 32;
	std::ifstream in(image, std::ios::binary);
	std::array<unsigned char, kSectorData> sector;
	auto readSector = [&](uint32_t index)
	{
		in.seekg(static_cast<std::streamoff>(index) * layout.size + layout.dataOffset);
		in.read(reinterpret_cast<char *>(sector.data()), sector.size());
		return static_cast<bool>(in);
	};
	auto readU32 = [&](size_t offset)
	{
		return static_cast<uint32_t>(sector[offset]) |
		       static_cast<uint32_t>(sector[offset + 1]) << 8 |
		       static_cast<uint32_t>(sector[offset + 2]) << 16 |
		       static_cast<uint32_t>(sector[offset + 3]) << 24;
	};

	// The primary volume descriptor is sector 16, with the root directory's record at byte 156.
	if (!readSector(16) || sector[0] != 1 || std::string(&sector[1], &sector[6]) != "CD001")
	{
		return false;
	}
	const uint32_t rootSector = readU32(158);
	const uint32_t rootSectors =
	    std::min<uint32_t>(readU32(166) / static_cast<uint32_t>(kSectorData), kMaxRootSectors);
	for (uint32_t i = 0; i < rootSectors; i++)
	{
		if (!readSector(rootSector + i))
		{
			return false;
		}
		// Records never cross a sector; a zero length means the rest of this one is padding.
		for (size_t record = 0; record + 33 < kSectorData && sector[record] != 0;
		     record += sector[record])
		{
			const size_t nameLength = sector[record + 32];
			if (record + 33 + nameLength > kSectorData)
			{
				break;
			}
			const char *name = reinterpret_cast<const char *>(&sector[record + 33]);
			if (to_lower(UString(name, nameLength)) == "xcom3")
			{
				return true;
			}
		}
	}
	return false;
}

// The image a cue sheet names, matched without regard to case because sheets written on Windows
// often disagree with the file on disk. Empty if it is not beside the sheet.
fs::path cueSheetImage(const fs::path &cue)
{
	std::ifstream in(cue);
	std::string line;
	while (std::getline(in, line))
	{
		const auto keyword = line.find_first_not_of(" \t");
		if (keyword == std::string::npos || to_lower(line.substr(keyword, 5)) != "file ")
		{
			continue;
		}
		const auto open = line.find('"');
		const auto close = line.rfind('"');
		if (open == std::string::npos || close <= open)
		{
			return {};
		}
		const UString wanted = to_lower(line.substr(open + 1, close - open - 1));
		std::error_code ec;
		for (const auto &entry : fs::directory_iterator(cue.parent_path(), ec))
		{
			if (to_lower(entry.path().filename().string()) == wanted)
			{
				return entry.path();
			}
		}
		return {};
	}
	return {};
}

} // namespace

bool cdPathLooksValid(const UString &path)
{
	if (path.empty())
	{
		return false;
	}
	std::error_code ec;
	fs::path p(path);
	if (fs::is_regular_file(p, ec))
	{
		if (to_lower(p.extension().string()) != ".cue")
		{
			return imageHoldsGame(p, kIsoSectors);
		}
		const fs::path image = cueSheetImage(p);
		return !image.empty() &&
		       std::any_of(kBinSectors.begin(), kBinSectors.end(), [&](const SectorLayout &layout)
		                   { return imageHoldsGame(image, layout); });
	}
	if (!fs::is_directory(p, ec))
	{
		return false;
	}
	return fs::exists(p / "music", ec) || fs::exists(p / "MUSIC", ec) ||
	       fs::exists(p / "xcom3", ec) || fs::exists(p / "XCOM3", ec);
}

static bool pathIsInsideAppBundle(const UString &path) { return pathLooksLikeAppBundle(path); }

void applyAppBundlePathDefaults(const UString &programPath)
{
	if (isPortableMode())
	{
		LogInfo("portable.txt present; leaving cwd-relative data paths");
		return;
	}
	if (!runningFromAppBundle(programPath))
	{
		return;
	}

	const UString base = sdlBasePath();
	const UString pref = physfsPrefDir();
	LogInfo("App bundle paths: base \"{0}\" pref \"{1}\"", base, pref);

	if (!base.empty() && isRelativeDefaultPath(Options::dataPathOption.get(), kDefaultDataPath))
	{
		Options::dataPathOption.set(joinDir(base, "data"));
	}
	if (!pref.empty() && isRelativeDefaultPath(Options::saveDirOption.get(), kDefaultSaveDir))
	{
		Options::saveDirOption.set(joinDir(pref, "saves"));
	}
	if (!pref.empty() && isRelativeDefaultPath(Options::cdPathOption.get(), kDefaultCdPath))
	{
		Options::cdPathOption.set(joinDir(pref, "cd.iso"));
	}
}

bool dataPathLooksValid(const UString &path)
{
	if (path.empty())
	{
		return false;
	}
	std::error_code ec;
	fs::path p(path);
	if (!fs::is_directory(p, ec))
	{
		return false;
	}
	// A directory that exists but holds none of these is a leftover, not a data directory.
	return fs::exists(p / "mods", ec) || fs::exists(p / "fonts", ec) ||
	       fs::exists(p / "city", ec) || fs::exists(p / "forms", ec);
}

// settings.conf keeps whatever Framework.Data was last used, and that path can simply stop
// existing -- a deleted checkout or worktree is the common way. Nothing validated it, so the
// game carried on with a dead path: every asset load failed one by one and the first visible
// symptom was an unrelated-looking mod error. Fall back to the data that shipped with the
// binary instead, and say so.
void applyDataPathFallback()
{
	const UString configured = Options::dataPathOption.get();
	if (dataPathLooksValid(configured))
	{
		return;
	}
	const UString base = sdlBasePath();
	const UString bundled = base.empty() ? UString() : joinDir(base, "data");
	if (dataPathLooksValid(bundled))
	{
		LogWarning("Data path \"{0}\" is missing; falling back to \"{1}\"", configured, bundled);
		Options::dataPathOption.set(bundled);
		return;
	}
	if (dataPathLooksValid(kDefaultDataPath))
	{
		LogWarning("Data path \"{0}\" is missing; falling back to \"{1}\"", configured,
		           kDefaultDataPath);
		Options::dataPathOption.set(kDefaultDataPath);
		return;
	}
	LogWarning("Data path \"{0}\" is missing and no fallback was found", configured);
}

UString resolveModPath(const UString &dataPath, const UString &currentModPath)
{
	// Anything other than the untouched default was resolved deliberately -- by the bundle
	// defaults above, by settings.conf, or by the command line -- so leave it alone.
	if (!isRelativeDefaultPath(currentModPath, kDefaultModPath))
	{
		return currentModPath;
	}
	if (dataPath.empty())
	{
		return currentModPath;
	}
	return joinDir(dataPath, "mods");
}

// Mods live inside the data directory, so the mod path has to follow it. It used to be
// derived only from the app bundle's own Resources, which meant that pointing
// --Framework.Data at a data directory elsewhere left ModPath behind at the cwd-relative
// "./data/mods". Portable mode made that the only resolution there is, so mods failed to
// load with a hard error while every other asset came from the directory that was asked for.
void applyDataRelativeModPath()
{
	// Deliberately keyed off the *value* rather than config().optionOverridden(): settings.conf
	// routinely carries a persisted "ModPath=./data/mods", which is the default written back
	// out, not a choice the user made. Treating that as an override is what left the mod path
	// pinned to the working directory while Data pointed somewhere else entirely.
	UString resolved = resolveModPath(Options::dataPathOption.get(), Options::modPath.get());
	// The folder can be gone, as after the game was moved. Without it not even the base game loads.
	std::error_code error;
	const UString shipped = joinDir(Options::dataPathOption.get(), "mods");
	if (!fs::is_directory(resolved, error) && fs::is_directory(shipped, error))
	{
		LogWarning("Mod path \"{0}\" is missing; falling back to \"{1}\"", resolved, shipped);
		resolved = shipped;
	}
	if (resolved != Options::modPath.get())
	{
		LogInfo("Mod path follows data path: \"{0}\"", resolved);
		Options::modPath.set(resolved);
	}
}

void revertBundleInternalPathsForSave()
{
	if (pathIsInsideAppBundle(Options::dataPathOption.get()))
	{
		Options::dataPathOption.set(kDefaultDataPath);
	}
	if (pathIsInsideAppBundle(Options::modPath.get()))
	{
		Options::modPath.set(kDefaultModPath);
	}
	// A mod path this run derived from the data path is not a choice the user made, and
	// persisting it would pin them to whatever data directory they happened to launch with.
	if (Options::modPath.get() == resolveModPath(Options::dataPathOption.get(), kDefaultModPath))
	{
		Options::modPath.set(kDefaultModPath);
	}
}

} // namespace OpenApoc
