#pragma once

#include "library/sp.h"
#include "library/strings.h"
#include <cstdint>
#include <future>
#include <optional>
#include <vector>

namespace OpenApoc
{
class SerializationArchive;
class GameState;

enum class SaveType : unsigned
{
	Manual = 0,
	Auto = 1,
	Quick = 2
};

// Write a save beside "path" and move it into place only once it is complete, so that a failed save
// leaves the previous one as it was
bool writeArchiveWithBackup(SerializationArchive *archive, const UString &path, bool pack);

/* Metadata of save archive displayed in savemenu	*/
class SaveMetadata
{
  private:
	UString name;
	UString file;
	UString difficulty;
	time_t creationDate;
	SaveType type;
	uint64_t gameTicks;
	std::vector<std::pair<UString, UString>> mods;

  public:
	SaveMetadata();
	~SaveMetadata();
	SaveMetadata(UString name, UString file, time_t creationDate, SaveType type,
	             const sp<GameState> gameState);
	SaveMetadata(const SaveMetadata &metdata, time_t creationDate, const sp<GameState> gameState);

	/* Deserialize given manifest document	*/
	bool deserializeManifest(SerializationArchive *archive, const UString &saveFileName);

	bool serializeManifest(SerializationArchive *archive) const;

	/* Creation date of save file (unix epoch)	*/
	time_t getCreationDate() const;

	/* Name of save game	*/
	const UString &getName() const;

	/* Path to file containing (or that will contain) save	*/
	const UString &getFile() const;

	/* Name of difficulty	*/
	const UString &getDifficulty() const;

	/* What kind of save is it */
	const SaveType &getType() const;

	uint64_t getGameTicks() const;

	/* ID and name of the mods that were on. Empty for saves from before this was recorded */
	const std::vector<std::pair<UString, UString>> &getMods() const;
};

/* high level api for managing saved games */
class SaveManager
{
  private:
	UString saveDirectory;
	UString createSavePath(const UString &name) const;
	bool findFreePath(UString &path, const UString &name) const;

	bool saveGame(const SaveMetadata &metadata, const sp<GameState> gameState) const;

  public:
	SaveManager();

	/* load game with given metadata */
	/* sets failed, and reports the problem to the player, if that is not possible */
	std::shared_future<void> loadGame(const SaveMetadata &metadata, sp<GameState> state,
	                                  sp<bool> failed) const;

	// create new save file with given name
	// WARNING! Name MUST NOT contain invalid filename characters!
	bool newSaveGame(const UString &name, const sp<GameState> gameState) const;

	// saves game to location pointed by metadata, also updates metadata from gamestate
	bool overrideGame(const SaveMetadata &metadata, const UString &newFile,
	                  const sp<GameState> gameState) const;

	// can be used for autosaves, quicksaves etc.
	bool specialSaveGame(SaveType type, const sp<GameState> gameState) const;

	// list all reachable saved games
	std::vector<SaveMetadata> getSaveList() const;

	bool deleteGame(const sp<SaveMetadata> &slot) const;

	// Search savefile in folder via file name
	std::optional<SaveMetadata> getSaveGameIfExists(const UString &name) const;
};
} // namespace OpenApoc
