#include "et_tu_setup.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <filesystem>

#include "game_import.h"
#include "zip_reader.h"

namespace fallout {

namespace {

    // Has the names of all files the mod needs from the game.
    constexpr char kGameFileListName[] = "undat_files.txt";

    // The mod is in a folder inside the download. Returns an empty string for
    // everything else.
    std::string pathInMod(const std::string& name)
    {
        const std::string path = gameImportToLower(name);
        const std::string folder = std::string(kEtTuFolderName) + "/";
        return path.compare(0, folder.size(), folder) == 0 ? path.substr(folder.size()) : std::string();
    }

    std::vector<std::string> splitLines(const std::string& text)
    {
        std::vector<std::string> lines;
        std::size_t start = 0;
        while (start < text.size()) {
            const std::size_t end = std::min(text.find_first_of("\r\n", start), text.size());
            if (end != start) {
                lines.push_back(text.substr(start, end - start));
            }
            start = end + 1;
        }
        return lines;
    }

} // namespace

EtTuSetupResult etTuSetUp(const EtTuSetup& setup)
{
    ZipReader mod;
    if (!mod.open(setup.modPath)) {
        return EtTuSetupResult::BadMod;
    }

    struct ModFile {
        const ZipEntry* entry;
        std::string path;
    };
    std::vector<ModFile> modFiles;
    std::vector<std::string> gameFiles;
    for (const ZipEntry& entry : mod.entries()) {
        const std::string path = pathInMod(entry.name);
        if (path.empty() || path.back() == '/') {
            continue;
        }

        if (path == kGameFileListName) {
            std::string list;
            if (!mod.extract(entry, [&](const unsigned char* data, std::size_t size) {
                    list.append(reinterpret_cast<const char*>(data), size);
                    return true;
                })) {
                return EtTuSetupResult::BadMod;
            }
            gameFiles = splitLines(list);
        }

        const GameFileRule rule = gameImportRuleForEtTu(path);
        std::error_code error;
        if (rule == GameFileRule::Copy
            || (rule == GameFileRule::CopyOnce && !std::filesystem::exists(std::filesystem::path(setup.destination) / path, error))) {
            modFiles.push_back({ &entry, path });
        }
    }

    if (modFiles.empty() || gameFiles.empty()) {
        return EtTuSetupResult::BadMod;
    }

    gameImportSetUnfinished(setup.destination, true);

    const double total = static_cast<double>(modFiles.size() + gameFiles.size());
    std::size_t done = 0;
    const auto advance = [&]() { return setup.progress(static_cast<double>(++done) / total); };

    for (const ModFile& file : modFiles) {
        EtTuSetupResult problem = EtTuSetupResult::CannotWrite;
        const auto unpack = [&](std::FILE* output) {
            bool written = true;
            const bool ok = mod.extract(*file.entry, [&](const unsigned char* data, std::size_t size) {
                written = std::fwrite(data, 1, size, output) == size;
                return written;
            });
            if (!ok && written) {
                problem = EtTuSetupResult::BadMod;
            }
            return ok;
        };
        if (!gameImportWriteFile((std::filesystem::path(setup.destination) / file.path).string(), unpack)) {
            return problem;
        }
        if (!advance()) {
            return EtTuSetupResult::Stopped;
        }
    }

    std::size_t missing = 0;
    std::vector<unsigned char> data;
    for (const std::string& name : gameFiles) {
        std::string path = "data/" + gameImportToLower(name);
        std::replace(path.begin(), path.end(), '\\', '/');

        // Not every translation of the game has the same files.
        if (gameImportRuleForEtTu(path) == GameFileRule::Skip || !setup.readGameFile(name, &data)) {
            ++missing;
        } else if (!gameImportWriteFile((std::filesystem::path(setup.destination) / path).string(), [&](std::FILE* output) {
                       return std::fwrite(data.data(), 1, data.size(), output) == data.size();
                   })) {
            return EtTuSetupResult::CannotWrite;
        }
        if (!advance()) {
            return EtTuSetupResult::Stopped;
        }
    }

    if (missing > gameFiles.size() / 10) {
        return EtTuSetupResult::BadGame;
    }

    gameImportSetUnfinished(setup.destination, false);
    return EtTuSetupResult::Ok;
}

} // namespace fallout
