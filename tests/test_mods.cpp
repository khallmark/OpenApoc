#include "framework/data.h"
#include "framework/filesystem.h"
#include "framework/framework.h"
#include "framework/mods.h"
#include "framework/options.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/savemanager.h"
#include "library/strings_format.h"
#include "test_helpers.h"
#include <algorithm>
#include <fstream>

using namespace OpenApoc;

// The mod folder of these tests
static fs::path root;

static void write(const fs::path &path, const UString &text)
{
	fs::create_directories((root / path).parent_path());
	std::ofstream(root / path, std::ios::binary) << text;
}

static void writeMod(const UString &folder, const UString &extra)
{
	write(folder + "/modinfo.xml", "<openapoc_modinfo><name>" + folder + "</name><id>test." +
	                                   folder + "</id>" + extra + "</openapoc_modinfo>");
}

static UString read(const UString &path)
{
	auto file = fw().data->fs.open(path);
	return file ? UString(file.readAll().get(), file.size()) : "";
}

static UString problems(const UString &modList, const UString &folder)
{
	const auto mods = findMods(modList);
	UString text;
	for (size_t i = 0; i < mods.size(); i++)
	{
		if (mods[i].folder == folder)
		{
			for (const auto &problem : modProblems(mods, i))
			{
				text += problem + "|";
			}
		}
	}
	return text;
}

static bool testProblems()
{
	writeMod("library", "");
	writeMod("needy", "<requires><entry>test.library</entry></requires>");
	writeMod("orphan", "<requires><entry>test.nowhere</entry></requires>");
	writeMod("enemy", "<conflicts><entry>test.library</entry></conflicts>");
	write("broken/modinfo.xml", "<openapoc_modinfo><name>Broken");
	write("loud/data/Picture.png", "");
	writeMod("loud", "<datapath>data</datapath>");

	TEST_CHECK(problems("library:needy", "needy").empty(), "a met requirement is fine");
	TEST_CHECK(problems("needy:library", "needy").find("after library") != UString::npos,
	           "a requirement must load first");
	TEST_CHECK(problems("needy", "needy").find("off") != UString::npos, "requirement is off");
	TEST_CHECK(problems("orphan", "orphan").find("test.nowhere") != UString::npos,
	           "requirement is not installed");
	TEST_CHECK(!problems("enemy:library", "enemy").empty(), "conflict");
	TEST_CHECK(!problems("enemy:library", "library").empty(), "conflict seen from the other mod");
	TEST_CHECK(problems("enemy", "enemy").empty(), "no conflict with a mod that is off");
	TEST_CHECK(!problems("broken", "broken").empty(), "damaged modinfo.xml");
	TEST_CHECK(!problems("absent", "absent").empty(), "missing folder");
	TEST_CHECK(problems("loud", "loud").find("Picture.png") != UString::npos, "capital letters");
	TEST_CHECK(findModPath("../" + root.filename().string()).empty(), "stay in the mod folder");
	return true;
}

static void mount(const UString &modList)
{
	Options::modList.set(modList);
	fw().setupModDataPaths();
	takeProblems();
}

static bool testFiles()
{
	for (const UString name : {"one", "two"})
	{
		writeMod(name, "<datapath>data</datapath>");
		write(name + "/data/test/file.txt", name);
		write(name + "/data/text/strings.po",
		      "msgid \"Test \\\"text\\\" \"\n\"here\"\nmsgstr \"" + name + "\"\n");
	}
	const UString text = "Test \"text\" here";
	mount("one:two");
	TEST_CHECK(read("test/file.txt") == "two", "the later mod wins");
	TEST_CHECK(tr(text) == "two", "the later text wins");
	mount("two:one");
	TEST_CHECK(read("test/file.txt") == "one", "the new order counts at once");
	TEST_CHECK(tr(text) == "one", "the new order counts for text");
	mount("");
	TEST_CHECK(read("test/file.txt").empty(), "a mod that is off leaves nothing");
	TEST_CHECK(tr(text) == text, "text of a mod that is off is gone");
	return true;
}

static bool testAliases()
{
	const auto picture = fs::path(Options::dataPathOption.get()) / "ui/loading.png";
	writeMod("alias", "<datapath>data</datapath>");
	write("alias/data/aliases/a.alias",
	      "<openapoc><alias type=\"image\" id=\"ui/logo.png\">test/mine.png</alias></openapoc>");
	fs::create_directories(root / "alias/data/test");
	fs::copy_file(picture, root / "alias/data/test/mine.png");
	const auto width = [] { return fw().data->loadImage("ui/logo.png")->size.x; };
	mount("");
	const auto before = width();
	mount("alias");
	TEST_CHECK(width() == 48 && before != 48, "the alias replaces the picture");
	mount("");
	TEST_CHECK(width() == before, "and goes away with the mod");
	return true;
}

// Load a mod with these rules after one that sets up a list and a vehicle
static std::pair<sp<GameState>, UString> load(const UString &rules, const UString &vehicles = "")
{
	writeMod("first", "<statepath>rules</statepath>");
	write("first/rules/gamestate.xml",
	      "<gamestate><fireHazardPowerTable><entry>5</entry><entry>5</entry><entry>7</entry>"
	      "</fireHazardPowerTable></gamestate>");
	write("first/rules/gamestate/vehicle_types.xml",
	      "<vehicle_types><entry><key>VEHICLETYPE_A</key><value><name>A</name><health>9</health>"
	      "</value></entry></vehicle_types>");
	fs::remove_all(root / "second");
	writeMod("second", "<statepath>rules</statepath>");
	write("second/rules/gamestate.xml", "<gamestate>" + rules + "</gamestate>");
	if (!vehicles.empty())
	{
		write("second/rules/gamestate/vehicle_types.xml", vehicles);
	}
	Options::modList.set("first:second");
	auto state = mksp<GameState>();
	state->loadMods();
	UString text;
	for (const auto &problem : takeProblems())
	{
		text += problem + "|";
	}
	return {state, text};
}

static bool testLists()
{
	const auto list = [](const UString &attribute, const std::vector<int> &entries)
	{
		UString text = "<fireHazardPowerTable" + attribute + ">";
		for (int entry : entries)
		{
			text += "<entry>" + std::to_string(entry) + "</entry>";
		}
		return load(text + "</fireHazardPowerTable>").first->fireHazardPowerTable;
	};
	using List = std::vector<int>;
	TEST_CHECK(list("", {8}) == List({5, 5, 7, 8}), "new entries are added");
	TEST_CHECK(list(" op=\"delete\"", {1}) == List({1}), "replace");
	return true;
}

static bool testRules()
{
	const auto vehicle = [](const UString &value)
	{
		return "<vehicle_types><entry><key>VEHICLETYPE_A</key><value>" + value +
		       "</value></entry></vehicle_types>";
	};
	auto [state, text] = load("", vehicle("<health>12</health>"));
	TEST_CHECK(text.empty(), "no problem, got {0}", text);
	TEST_CHECK(state->vehicle_types["VEHICLETYPE_A"]->health == 12, "changed");
	TEST_CHECK(state->vehicle_types["VEHICLETYPE_A"]->name == "A", "kept");

	text = load("", "<vehicle_types>\n<entry>\n</vehicle_types>").second;
	TEST_CHECK(text.find("vehicle_types.xml, line 3") != UString::npos, "damaged XML: {0}", text);
	text = load("", vehicle("<type>Submarine</type>")).second;
	TEST_CHECK(text.find("Submarine") != UString::npos, "unknown value: {0}", text);
	text = load("", vehicle("<icon>nothing/here.png</icon>")).second;
	TEST_CHECK(text.find("nothing/here.png") != UString::npos, "missing picture: {0}", text);
	text =
	    load("<vehicleParkSpawnTable><entry>VEHICLETYPE_B</entry></vehicleParkSpawnTable>").second;
	TEST_CHECK(text.find("VEHICLETYPE_B") != UString::npos, "unknown vehicle: {0}", text);
	write("second/rules/gamestate/vehicle_type.xml", "<vehicle_type/>");
	mksp<GameState>()->loadMods();
	const auto found = takeProblems();
	TEST_CHECK(std::any_of(found.begin(), found.end(), [](const UString &problem)
	                       { return problem.find("vehicle_type.xml") != UString::npos; }),
	           "misspelt file name");
	return true;
}

static bool testSaves()
{
	writeMod("saved", "<datapath>data</datapath>");
	write("saved/data/readme.txt", "");
	writeMod("plain", "");
	Options::modList.set("saved:plain");
	const SaveManager manager;
	TEST_REQUIRE(manager.newSaveGame("test", mksp<GameState>()), "save");
	auto save = manager.getSaveGameIfExists("test");
	TEST_REQUIRE(save, "find the save");
	TEST_CHECK(save->getMods().size() == 1 && save->getMods()[0].first == "test.saved",
	           "the save names the mods that can matter to it");

	// A save without its game, as a full disk leaves it
	fs::create_directories(root / "saves/damaged.save");
	write("saves/damaged.save/save_manifest.xml",
	      "<save_manifest><name>damaged</name></save_manifest>");
	save = manager.getSaveGameIfExists("damaged");
	TEST_REQUIRE(save && save->getMods().empty(), "a save from before mods were recorded");
	takeProblems();
	auto failed = mksp<bool>(false);
	manager.loadGame(*save, mksp<GameState>(), failed).wait();
	TEST_CHECK(*failed && takeProblems().size() == 1, "a damaged save tells and does not crash");
	return true;
}

// The examples in the repository work as they say
static bool testExamples()
{
	Options::modPath.set(Options::dataPathOption.get() + "/mods");
	mount("example_look:example_text");
	TEST_CHECK(fw().data->loadImage("xcom3/ufodata/titles.pcx")->size == Vec2<unsigned>(640, 480),
	           "picture");
	TEST_CHECK(fw().data->loadSample("RAWSOUND:xcom3/rawsound/strategc/intrface/button1.raw:22050")
	                   ->path.find("click.wav") != UString::npos,
	           "sound");
	TEST_CHECK(tr("OK") == "Aye!", "text");
	Options::modList.set("example_rules");
	GameState state;
	state.loadMods();
	TEST_CHECK(state.vehicle_types.at("VEHICLETYPE_PHOENIX_HOVERCAR")->health == 140, "rules");
	for (const auto &mod : findMods("base"))
	{
		TEST_CHECK(mod.error.empty(), "{0}: {1}", mod.folder, mod.error);
	}
	TEST_CHECK(takeProblems().empty(), "no problems");
	return true;
}

int main(int argc, char **argv)
{
	if (config().parseOptions(argc, argv))
	{
		return EXIT_FAILURE;
	}
	config().set("Config.Save", false);
	root = fs::temp_directory_path() / "openapoc-mods-test";
	fs::remove_all(root);
	fs::create_directories(root);
	Framework framework("OpenApoc", false);
	Options::modPath.set(root.string());
	Options::saveDirOption.set((root / "saves").string());
	const int result = TestHelpers::runTestSuite({
	    {"problems", testProblems},
	    {"files", testFiles},
	    {"aliases", testAliases},
	    {"lists", testLists},
	    {"rules", testRules},
	    {"saves", testSaves},
	    {"examples", testExamples},
	});
	fs::remove_all(root);
	return result;
}
