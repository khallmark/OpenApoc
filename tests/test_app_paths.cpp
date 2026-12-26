#include "framework/filesystem.h"
#include "framework/options.h"
#include "framework/os/app_paths.h"
#include "test_helpers.h"
#include <algorithm>
#include <fstream>
#include <string>

using namespace OpenApoc;

static bool testRelativeDefaults()
{
	TEST_REQUIRE(isRelativeDefaultPath("./data", kDefaultDataPath), "data default");
	TEST_REQUIRE(isRelativeDefaultPath("./data/cd.iso", kDefaultCdPath), "cd default");
	TEST_REQUIRE(!isRelativeDefaultPath("/tmp/data", kDefaultDataPath), "absolute is not default");
	return true;
}

static bool testResolveModPath()
{
	// The untouched default follows whatever data path was resolved -- this is the case that
	// used to break: mods stayed at "./data/mods" while every other asset came from
	// --Framework.Data.
	const UString followed = resolveModPath("/opt/game/data", kDefaultModPath);
	TEST_REQUIRE(followed.find("/opt/game/data") != UString::npos, "mod path follows data path");
	TEST_REQUIRE(followed.find("mods") != UString::npos, "mod path ends in mods");
	// A path already resolved elsewhere (bundle defaults, settings.conf, command line) is kept.
	TEST_REQUIRE(resolveModPath("/opt/game/data", "/elsewhere/mods") == "/elsewhere/mods",
	             "explicit mod path is untouched");
	// No data path to derive from means no change rather than a bare "mods".
	TEST_REQUIRE(resolveModPath("", kDefaultModPath) == kDefaultModPath, "empty data path");
	// The plain relative case must keep behaving exactly as it did.
	TEST_REQUIRE(resolveModPath(kDefaultDataPath, kDefaultModPath).find("mods") != UString::npos,
	             "relative default still resolves");
	return true;
}

static bool testDeadModPath()
{
	// settings.conf still names the folder from before the game was moved
	const fs::path tmp = fs::temp_directory_path() / "openapoc-moved-test";
	fs::remove_all(tmp);
	fs::create_directories(tmp / "data/mods");
	fs::create_directories(tmp / "mine");
	Options::dataPathOption.set((tmp / "data").string());
	Options::modPath.set((tmp / "gone/data/mods").string());
	applyDataRelativeModPath();
	TEST_CHECK(fs::path(Options::modPath.get()) == tmp / "data/mods", "falls back to the data");
	Options::modPath.set((tmp / "mine").string());
	applyDataRelativeModPath();
	TEST_CHECK(fs::path(Options::modPath.get()) == tmp / "mine", "a folder that exists stays");
	fs::remove_all(tmp);
	return true;
}

static bool testDataPathLooksValid()
{
	const fs::path tmp = fs::temp_directory_path() / "openapoc-data-test";
	fs::remove_all(tmp);
	// The case that used to go unnoticed: settings.conf naming a checkout that has been deleted.
	TEST_REQUIRE(!dataPathLooksValid(tmp.string()), "missing path");
	fs::create_directories(tmp);
	TEST_REQUIRE(!dataPathLooksValid(tmp.string()), "empty directory is not data");
	fs::create_directories(tmp / "mods");
	TEST_REQUIRE(dataPathLooksValid(tmp.string()), "directory holding mods");
	fs::remove_all(tmp);
	TEST_REQUIRE(!dataPathLooksValid(""), "empty string");
	return true;
}

static bool testJoinDir()
{
	const UString joined = joinDir("/tmp/pref/", "saves");
	TEST_REQUIRE(joined.find("saves") != UString::npos, "join keeps name");
	TEST_REQUIRE(joinDir("", "x") == "x", "empty dir");
	return true;
}

static bool testBundlePathDetect()
{
	TEST_REQUIRE(pathLooksLikeAppBundle("/build/bin/OpenApoc.app/Contents/MacOS/OpenApoc"),
	             "mac exe");
	TEST_REQUIRE(pathLooksLikeAppBundle("/var/containers/Bundle/Application/id/OpenApoc.app/"),
	             "ios bundle");
	TEST_REQUIRE(!pathLooksLikeAppBundle("/Users/me/OpenApoc/build/bin/OpenApoc"), "raw exe");
	return true;
}

// The smallest disc image with one directory in its root, laid out in sectors of the given size.
static void writeDisc(const fs::path &path, const std::string &rootEntry, size_t sectorSize,
                      size_t dataOffset)
{
	std::string image(sectorSize * 19, '\0');
	auto at = [&](size_t sector, size_t offset) -> char &
	{ return image[sector * sectorSize + dataOffset + offset]; };
	const std::string magic = "\x01"
	                          "CD001";
	std::copy(magic.begin(), magic.end(), &at(16, 0));
	at(16, 158) = 18;       // root directory sector
	at(16, 166 + 1) = 0x08; // 2048 bytes long
	at(18, 0) = static_cast<char>(34 + rootEntry.size());
	at(18, 32) = static_cast<char>(rootEntry.size());
	std::copy(rootEntry.begin(), rootEntry.end(), &at(18, 33));
	std::ofstream(path, std::ios::binary) << image;
}

static bool testCdPathLooksValid()
{
	const fs::path tmp = fs::temp_directory_path() / "openapoc-cd-test";
	fs::remove_all(tmp);
	TEST_REQUIRE(!cdPathLooksValid(tmp.string()), "missing path");
	fs::create_directories(tmp / "xcom3");
	TEST_REQUIRE(cdPathLooksValid(tmp.string()), "extracted tree");

	const fs::path notes = tmp / "notes.iso";
	std::ofstream(notes) << "x";
	TEST_REQUIRE(!cdPathLooksValid(notes.string()), "a file that is not a disc");
	const fs::path other = tmp / "other.iso";
	writeDisc(other, "UFO2", 2048, 0);
	TEST_REQUIRE(!cdPathLooksValid(other.string()), "a disc that is not the game");
	const fs::path iso = tmp / "game.iso";
	writeDisc(iso, "XCOM3", 2048, 0);
	TEST_REQUIRE(cdPathLooksValid(iso.string()), "game iso");

	const fs::path cue = tmp / "game.cue";
	std::ofstream(cue) << "FILE \"GAME.BIN\" BINARY\r\n  TRACK 01 MODE1/2352\r\n";
	TEST_REQUIRE(!cdPathLooksValid(cue.string()), "cue sheet without its image");
	writeDisc(tmp / "game.bin", "XCOM3", 2352, 16);
	TEST_REQUIRE(cdPathLooksValid(cue.string()), "cue sheet with its image");
	fs::remove_all(tmp);
	return true;
}

int main(int argc, char **argv)
{
	if (config().parseOptions(argc, argv))
	{
		return EXIT_FAILURE;
	}
	return TestHelpers::runTestSuite({
	    {"relative defaults", testRelativeDefaults},
	    {"resolve mod path", testResolveModPath},
	    {"dead mod path", testDeadModPath},
	    {"data path valid", testDataPathLooksValid},
	    {"join dir", testJoinDir},
	    {"bundle path detect", testBundlePathDetect},
	    {"cd path valid", testCdPathLooksValid},
	});
}
