#ifndef FALLOUT_ET_TU_SETUP_H_
#define FALLOUT_ET_TU_SETUP_H_

#include <functional>
#include <string>
#include <vector>

namespace fallout {

// Sets up the first Fallout without a computer.
//
// The mod Fallout Et Tu runs it with the engine of the second one, and comes
// without the files of the game. Its instructions for a computer are to unpack
// the mod, and then to start a program that gets these files from the player's
// own copy of Fallout. This does the same with a download of the mod.

// Later versions might need a later version of the engine.
constexpr char kEtTuUrl[] = "https://github.com/rotators/Fo1in2/releases/download/v2.0.3911/Fallout1in2.zip";

enum class EtTuSetupResult {
    Ok,
    Stopped,

    // The download is damaged.
    BadMod,

    // This is not a complete copy of the first Fallout.
    BadGame,

    // Usually because there is no space left.
    CannotWrite,
};

struct EtTuSetup {
    // The download, see `kEtTuUrl`.
    std::string modPath;

    // The folder for the mod.
    std::string destination;

    // Reads a file from MASTER.DAT of the first Fallout. Returns `false` if it
    // is not in there.
    std::function<bool(const std::string& path, std::vector<unsigned char>* data)> readGameFile;

    // Gets how much is done, from 0 to 1. Returns `false` to stop.
    std::function<bool(double)> progress;
};

EtTuSetupResult etTuSetUp(const EtTuSetup& setup);

} // namespace fallout

#endif /* FALLOUT_ET_TU_SETUP_H_ */
