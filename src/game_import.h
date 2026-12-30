#ifndef FALLOUT_GAME_IMPORT_H_
#define FALLOUT_GAME_IMPORT_H_

#include <cstdint>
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

enum class GameImportProblem {
    None,

    // There is no Fallout 2 in the folder.
    NotFallout2,

    // The folder of Fallout Et Tu was picked instead of the one it is in.
    EtTuOnly,

    // Fallout 2 is fine, but the files of the first Fallout have not been
    // unpacked into the Et Tu folder yet.
    EtTuNotUnpacked,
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
};

// Works out how to get the game from one folder to another. With `NotFallout2`
// and `EtTuOnly` there is nothing to copy.
GameImportPlan gameImportMakePlan(const std::string& source, const std::string& destination);

// Copies a file. `progress` gets the number of bytes written since the last
// call, and stops the copy by returning `false`. Leaves nothing behind unless
// the whole file made it.
bool gameImportCopyFile(const GameImportFile& file, const std::function<bool(std::uintmax_t)>& progress);

} // namespace fallout

#endif /* FALLOUT_GAME_IMPORT_H_ */
