#include "game/state/savemanager.h"
#include "framework/configfile.h"
#include "framework/filesystem.h"
#include "framework/framework.h"
#include "framework/mods.h"
#include "framework/options.h"
#include "framework/serialization/serialize.h"
#include "game/state/gamestate.h"
#include "library/strings_format.h"
#include "version.h"
#include <algorithm>
#include <sstream>

// boost uuid for generating temporary identifier for new save
#include <boost/uuid/uuid_generators.hpp> // generators
#include <boost/uuid/uuid_io.hpp>         // conversion to string

namespace uuids = boost::uuids;

namespace OpenApoc
{
const UString saveManifestName = "save_manifest";
const UString saveFileExtension = ".save";

SaveManager::SaveManager() : saveDirectory(Options::saveDirOption.get()) {}

UString SaveManager::createSavePath(const UString &name) const
{
	UString result;
	result += saveDirectory;
	result += "/";
	result += name;
	result += saveFileExtension;
	return result;
}

static std::map<SaveType, UString> saveTypeNames{{SaveType::Manual, "New saved game"},
                                                 {SaveType::Quick, "Quicksave"},
                                                 {SaveType::Auto, "Autosave"}};

std::shared_future<void> SaveManager::loadGame(const SaveMetadata &metadata, sp<GameState> state,
                                               sp<bool> failed) const
{
	return fw().threadPoolEnqueue(
	    [path = metadata.getFile(), name = metadata.getName(), state, failed]() -> void
	    {
		    if (!state->loadGame(path))
		    {
			    // Do not initState() half a state, it would crash
			    *failed = true;
			    reportProblem(
			        format(tr("The saved game \"{0}\" is damaged and cannot be loaded."), name));
			    return;
		    }
		    state->initState();
	    });
}

bool writeArchiveWithBackup(SerializationArchive *archive, const UString &path, bool pack)
{
	// Finish and close the new archive on the same filesystem before touching the live save.
	const fs::path savePath = path;
	const auto staging =
	    savePath.parent_path() / (uuids::to_string(uuids::random_generator()()) + ".tmp");
	const auto pending = staging / "new.save";
	const auto backup = staging / "previous.save";
	std::error_code error;
	if (!fs::create_directories(staging, error))
	{
		LogError("Unable to create save staging directory \"{0}\"", staging.string());
		return false;
	}

	bool backedUp = false;
	bool saved = false;
	try
	{
		// Keep forward slashes for miniz on Windows.
		if (archive->write(pending.generic_string(), pack))
		{
			// Files can replace files directly. Directories and format changes need a backup.
			if (fs::exists(savePath) && (!pack || fs::is_directory(savePath)))
			{
				fs::rename(savePath, backup);
				backedUp = true;
			}
			fs::rename(pending, savePath);
			saved = true;
		}
	}
	catch (const fs::filesystem_error &exception)
	{
		LogError("Unable to save game: \"{0}\"", exception.what());
		if (backedUp)
		{
			fs::rename(backup, savePath, error);
			if (error)
			{
				LogError("Unable to restore save; previous save retained at \"{0}\"",
				         backup.string());
				return false;
			}
		}
	}

	fs::remove_all(staging, error);
	if (error)
	{
		LogWarning("Unable to remove save staging directory \"{0}\": {1}", staging.string(),
		           error.message());
	}
	return saved;
}

bool SaveManager::findFreePath(UString &path, const UString &name) const
{
	path = createSavePath(name);
	const auto pathExists = fs::exists(path);

	return !pathExists;
}

std::optional<SaveMetadata> SaveManager::getSaveGameIfExists(const UString &name) const
{
	const auto saveList = getSaveList();
	const auto it = std::find_if(saveList.begin(), saveList.end(), [&name](const SaveMetadata &obj)
	                             { return obj.getName() == name; });

	if (it != saveList.end())
	{
		return *it;
	}

	return {};
}

bool SaveManager::newSaveGame(const UString &name, const sp<GameState> gameState) const
{
	UString path;
	if (!findFreePath(path, name))
	{
		return false;
	}

	SaveMetadata manifest(name, path, time(nullptr), SaveType::Manual, gameState);
	return saveGame(manifest, gameState);
}

bool SaveManager::overrideGame(const SaveMetadata &metadata, const UString &newName,
                               const sp<GameState> gameState) const
{
	SaveMetadata updatedMetadata(newName, metadata.getFile(), time(nullptr), metadata.getType(),
	                             gameState);
	bool result = saveGame(updatedMetadata, gameState);
	if (result && newName != metadata.getName())
	{
		// if renamed file move to path with new name
		UString newFile;
		if (findFreePath(newFile, newName))
		{
			try
			{
				fs::rename(metadata.getFile(), newFile);
			}
			catch (fs::filesystem_error &error)
			{
				LogWarning("Error while removing renamed save: \"{0}\"", error.what());
			}
		}
	}

	return result;
}

bool SaveManager::saveGame(const SaveMetadata &metadata, const sp<GameState> gameState) const
{
	bool pack = Options::packSaveOption.get();
	const UString path = metadata.getFile();
	auto archive = SerializationArchive::createArchive();
	if (gameState->serialize(archive.get()) && metadata.serializeManifest(archive.get()))
	{
		return writeArchiveWithBackup(archive.get(), path, pack);
	}

	return false;
}

bool SaveManager::specialSaveGame(SaveType type, const sp<GameState> gameState) const
{
	if (type == SaveType::Manual)
	{
		LogError("Cannot create automatic save for type {0}", static_cast<int>(type));
		return false;
	}

	UString saveName;
	try
	{
		saveName = saveTypeNames.at(type);
	}
	catch (std::out_of_range &)
	{
		LogError("Cannot find name of save type {0}", static_cast<int>(type));
		return false;
	}

	SaveMetadata manifest(saveName, createSavePath(saveName), time(nullptr), type, gameState);
	return saveGame(manifest, gameState);
}

std::vector<SaveMetadata> SaveManager::getSaveList() const
{
	auto dirString = Options::saveDirOption.get();
	fs::path saveDirectory = dirString;
	std::vector<SaveMetadata> saveList;
	try
	{
		if (!fs::exists(saveDirectory) && !fs::create_directories(saveDirectory))
		{
			LogWarning("Save directory \"{0}\" not found, and could not be created!",
			           saveDirectory.string());
			return saveList;
		}

		for (auto i = fs::directory_iterator(saveDirectory); i != fs::directory_iterator(); ++i)
		{
			if (i->path().extension().string() != saveFileExtension)
			{
				continue;
			}

			std::string saveFileName = i->path().filename().string();
			// miniz can't read paths not starting with dir or with windows slashes
			UString savePath = saveDirectory.string() + "/" + saveFileName;
			if (auto archive = SerializationArchive::readArchive(savePath))
			{
				SaveMetadata metadata;
				if (metadata.deserializeManifest(archive.get(), savePath))
				{
					saveList.push_back(metadata);
				}
				else // accept saves with missing manifest if extension is correct
				{
					saveList.push_back(SaveMetadata("Unknown(Missing manifest)", savePath, 0,
					                                SaveType::Manual, nullptr));
				}
			}
		}
	}
	catch (fs::filesystem_error &er)
	{
		LogError("Error while enumerating directory: \"{0}\"", er.what());
	}

	sort(saveList.begin(), saveList.end(), [](const SaveMetadata &lhs, const SaveMetadata &rhs)
	     { return lhs.getCreationDate() > rhs.getCreationDate(); });

	return saveList;
}

bool SaveManager::deleteGame(const sp<SaveMetadata> &slot) const
{
	try
	{
		if (!fs::exists(slot->getFile()))
		{
			LogWarning("Attempt to delete not existing file");
			return false;
		}

		fs::remove_all(slot->getFile());
		return true;
	}
	catch (fs::filesystem_error &exception)
	{
		LogError("Unable to delete saved gane: \"{0}\"", exception.what());
		return false;
	}
}

bool SaveMetadata::deserializeManifest(SerializationArchive *archive, const UString &saveFileName)
{
	auto root = archive->getRoot("", saveManifestName.c_str());
	if (!root)
	{
		return false;
	}

	auto nameNode = root->getNodeOpt("name");
	if (!nameNode)
	{
		return false;
	}
	this->name = nameNode->getValue();

	auto difficultyNode = root->getNodeOpt("difficulty");
	if (difficultyNode)
	{
		this->difficulty = difficultyNode->getValue();
	}

	auto saveDateNode = root->getNodeOpt("save_date");
	if (saveDateNode)
	{
		std::istringstream stream(saveDateNode->getValue());
		time_t timestamp;
		stream >> timestamp;
		this->creationDate = timestamp;
	}

	auto gameTicksNode = root->getNodeOpt("game_ticks");
	if (gameTicksNode)
	{
		gameTicks = gameTicksNode->getValueUInt();
	}

	auto typeNode = root->getNodeOpt("type");
	if (typeNode)
	{
		this->type = static_cast<SaveType>(Strings::toInteger(typeNode->getValue()));
	}
	else
	{
		this->type = SaveType::Manual;
	}

	if (auto modsNode = root->getNodeOpt("mods"))
	{
		for (auto entry = modsNode->getNodeOpt("entry"); entry;
		     entry = entry->getNextSiblingOpt("entry"))
		{
			auto id = entry->getNodeOpt("id"), modName = entry->getNodeOpt("name");
			if (id && modName)
			{
				this->mods.emplace_back(id->getValue(), modName->getValue());
			}
		}
	}

	this->file = saveFileName;
	return true;
}

bool SaveMetadata::serializeManifest(SerializationArchive *archive) const
{
	auto root = archive->newRoot("", saveManifestName.c_str());
	if (!root)
	{
		return false;
	}
	auto nameNode = root->addNode("name");
	nameNode->setValue(this->getName());

	auto difficultyNode = root->addNode("difficulty");
	difficultyNode->setValue(this->getDifficulty());

	auto savedateNode = root->addNode("save_date");
	savedateNode->setValue(std::to_string(time(nullptr)));

	auto gameTicksNode = root->addNode("game_ticks");
	gameTicksNode->setValue(std::to_string(getGameTicks()));

	auto versionNode = root->addNode("game_version");
	versionNode->setValue(OPENAPOC_VERSION);

	if (this->type != SaveType::Manual)
	{
		auto typeNode = root->addNode("type");
		typeNode->setValue(Strings::fromInteger(static_cast<unsigned>(this->type)));
	}

	auto modsNode = root->addNode("mods");
	for (const auto &mod : enabledMods())
	{
		if (!mod.isBase() && mod.changesGame())
		{
			auto entry = modsNode->addNode("entry");
			entry->addNode("id", mod.info.getID());
			entry->addNode("name", mod.title());
		}
	}

	return true;
}

time_t SaveMetadata::getCreationDate() const { return creationDate; }

SaveMetadata::SaveMetadata() : creationDate(0), type(), gameTicks(0) {}
SaveMetadata::~SaveMetadata() = default;
;
SaveMetadata::SaveMetadata(UString name, UString file, time_t creationDate, SaveType type,
                           const sp<GameState> gameState)
    : name(name), file(file), creationDate(creationDate), type(type)
{
	if (gameState)
	{
		gameTicks = gameState->gameTime.getTicks();
		// this->difficulty = gameState->difficulty; ?
	}
}
SaveMetadata::SaveMetadata(const SaveMetadata &metdata, time_t creationDate,
                           const sp<GameState> gameState)
    : name(metdata.name), file(metdata.file), creationDate(creationDate), type(metdata.type)
{
	if (gameState)
	{
		gameTicks = gameState->gameTime.getTicks();
		// this->difficulty = gameState->difficulty; ?
	}
}
const UString &SaveMetadata::getName() const { return name; }
const UString &SaveMetadata::getFile() const { return file; }
const UString &SaveMetadata::getDifficulty() const { return difficulty; }
const SaveType &SaveMetadata::getType() const { return type; }
uint64_t SaveMetadata::getGameTicks() const { return gameTicks; }
const std::vector<std::pair<UString, UString>> &SaveMetadata::getMods() const { return mods; }
} // namespace OpenApoc
