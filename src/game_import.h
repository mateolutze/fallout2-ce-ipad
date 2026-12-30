#ifndef FALLOUT_GAME_IMPORT_H_
#define FALLOUT_GAME_IMPORT_H_

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace fallout {

// Brings the game over from a computer.
//
// The player picks the Fallout 2 folder as it is on a computer, and this finds
// out what there is to play and which files are needed for that. Everything
// ends up in one folder: Fallout 2 itself, and Fallout Et Tu, which is the
// first Fallout for the engine of the second one, in a folder inside of it.

constexpr char kEtTuFolderName[] = "fallout1in2";

struct GameFolder {
    bool hasFallout = false;
    bool hasFallout2 = false;
};

// What can be played from the folder where imported files go.
GameFolder gameImportCheckInstalled(const std::string& folder);

// Marks a folder as one that does not have all files of its game yet, so there
// is nothing to play no matter what it looks like.
void gameImportSetUnfinished(const std::string& folder, bool unfinished);
bool gameImportIsUnfinished(const std::string& folder);

enum class GameFileRule {
    Skip,
    Copy,

    // Never replaces what is already there.
    CopyOnce,
};

// Decides what to do with a file of Fallout Et Tu. `path` is relative to its
// folder, in lower case, with forward slashes.
GameFileRule gameImportRuleForEtTu(const std::string& path);

// Writes a file, along with the folders it is in. Leaves nothing behind unless
// `write` succeeds.
bool gameImportWriteFile(const std::string& path, const std::function<bool(std::FILE*)>& write);

std::string gameImportToLower(std::string string);

// Files that are still in iCloud can leave a placeholder behind. Returns the
// name of the file if `name` is the one of a placeholder, or an empty string.
std::string gameImportGetNameInCloud(const std::string& name);

enum class GameImportProblem {
    None,

    // There is no Fallout 2 in the folder.
    NotFallout2,

    // This is the first Fallout.
    Fallout1,

    // The folder of Fallout Et Tu was picked instead of the one it is in.
    EtTuOnly,

    // Some of the files are still in iCloud.
    NotDownloaded,

};

struct GameImportFile {
    std::string source;
    std::string destination;
    std::uintmax_t size = 0;
};

struct GameImportPlan {
    GameImportProblem problem = GameImportProblem::None;

    // What has to be copied. Files that are already there are left out, so an
    // interrupted import picks up where it stopped.
    std::vector<GameImportFile> files;
    std::uintmax_t totalSize = 0;

    // Folders with a game that cannot be played until everything is copied.
    std::vector<std::string> newFolders;
};

// Works out how to get the game from one folder to another. There is nothing to
// copy if there is a problem.
GameImportPlan gameImportMakePlan(const std::string& source, const std::string& destination);

// These belong before the first and after the last file of a plan.
void gameImportBegin(const GameImportPlan& plan);
void gameImportFinish(const GameImportPlan& plan);

// Copies a file. `progress` gets the number of bytes written since the last
// call, and stops the copy by returning `false`.
bool gameImportCopyFile(const GameImportFile& file, const std::function<bool(std::uintmax_t)>& progress);

} // namespace fallout

#endif /* FALLOUT_GAME_IMPORT_H_ */
