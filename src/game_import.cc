#include "game_import.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <system_error>

namespace fallout {

namespace {

    namespace fs = std::filesystem;

    constexpr char kUnfinishedFileName[] = ".unfinished";

    struct FileCloser {
        void operator()(std::FILE* stream) const { std::fclose(stream); }
    };
    using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

    bool startsWith(const std::string& string, const std::string& prefix)
    {
        return string.compare(0, prefix.size(), prefix) == 0;
    }

    bool endsWith(const std::string& string, const std::string& suffix)
    {
        return string.size() >= suffix.size() && string.compare(string.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    // Finds something in a folder no matter how its name is capitalized.
    fs::path find(const fs::path& folder, const std::string& name)
    {
        std::error_code error;
        for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            if (gameImportToLower(it->path().filename().string()) == name) {
                return it->path();
            }
        }
        return {};
    }

    bool hasFile(const fs::path& folder, const std::string& name)
    {
        std::error_code error;
        const fs::path path = find(folder, name);
        return !path.empty() && fs::is_regular_file(path, error) && fs::file_size(path, error) > 0 && !error;
    }

    bool hasFolder(const fs::path& folder, const std::string& name)
    {
        std::error_code error;
        const fs::path path = find(folder, name);
        return !path.empty() && fs::is_directory(path, error);
    }

    bool isFallout2(const fs::path& folder)
    {
        return hasFile(folder, "master.dat") && hasFile(folder, "critter.dat");
    }

    // The first Fallout has files of the same names, but its archives are not
    // the same. They start with the number of folders in them, and with a zero
    // that is eight bytes further.
    bool isFallout1(const fs::path& folder)
    {
        std::error_code error;
        for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            // Saves reading the archive, which can take time if it is in iCloud.
            const std::string name = gameImportToLower(it->path().filename().string());
            if (startsWith(name, "fallout2") || startsWith(name, "patch")) {
                return false;
            }
        }

        const FilePtr stream(std::fopen(find(folder, "master.dat").string().c_str(), "rb"));
        std::array<unsigned char, 12> header;
        if (stream == nullptr || std::fread(header.data(), 1, header.size(), stream.get()) != header.size()) {
            return false;
        }

        const auto isZero = [](unsigned char byte) { return byte == 0; };
        return std::all_of(header.begin(), header.begin() + 2, isZero)
            && !std::all_of(header.begin(), header.begin() + 4, isZero)
            && std::all_of(header.begin() + 8, header.end(), isZero);
    }

    bool isEtTu(const fs::path& folder)
    {
        const fs::path mods = find(folder, "mods");
        return !mods.empty() && hasFolder(mods, "fo1_base");
    }

    // The mod comes without the pictures of the first Fallout. Its installer
    // unpacks them from the player's own copy.
    bool etTuIsUnpacked(const fs::path& folder)
    {
        const fs::path data = find(folder, "data");
        const fs::path art = data.empty() ? data : find(data, "art");
        return !art.empty() && hasFolder(art, "tiles");
    }

    using Rule = GameFileRule;

    bool hasFileInCloud(const fs::path& folder, const std::string& name)
    {
        std::error_code error;
        for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            if (gameImportToLower(gameImportGetNameInCloud(it->path().filename().string())) == name) {
                return true;
            }
        }
        return false;
    }

    // Decides what to do with a file. `path` is relative to a folder with a
    // game in it, in lower case, with forward slashes.
    Rule ruleFor(const std::string& path, bool etTu)
    {
        const std::string name = path.substr(path.rfind('/') + 1);

        // Nothing should end up outside of the folder.
        if (startsWith(path, "/") || ("/" + path + "/").find("/../") != std::string::npos || path.find_first_of("\\:") != std::string::npos) {
            return Rule::Skip;
        }

        // Leftovers of macOS and Windows.
        if (startsWith(name, ".") || name == "thumbs.db" || name == "desktop.ini") {
            return Rule::Skip;
        }

        // Progress made on the iPad is worth more than what is on the computer.
        if (startsWith(path, "data/savegame/")) {
            return Rule::CopyOnce;
        }

        if (startsWith(path, "data/") || startsWith(path, "mods/") || startsWith(path, "config/")) {
            return Rule::Copy;
        }

        if (path.find('/') != std::string::npos) {
            // The mod can change how characters look.
            return etTu && startsWith(path, "appearance/") ? Rule::Copy : Rule::Skip;
        }

        // The app comes with a `ce.dat` of its own, which has to match it.
        if (endsWith(name, ".dat")) {
            return name == "master.dat" || name == "critter.dat" || name == "f2_res.dat" || startsWith(name, "patch") ? Rule::Copy : Rule::Skip;
        }

        if (endsWith(name, ".ini")) {
            return Rule::CopyOnce;
        }

        // Fallout 2 does fine without the config of a computer, but the mod
        // keeps its paths there.
        if (name == "fallout2.cfg") {
            return etTu ? Rule::CopyOnce : Rule::Skip;
        }

        return Rule::Skip;
    }

    void planFolder(const fs::path& source, const fs::path& destination, bool etTu, GameImportPlan* plan)
    {
        std::error_code error;
        fs::recursive_directory_iterator it(source, fs::directory_options::skip_permission_denied, error);
        for (const fs::recursive_directory_iterator end; !error && it != end; it.increment(error)) {
            const std::string relative = gameImportToLower(it->path().lexically_relative(source).generic_string());

            std::error_code fileError;
            if (it->is_directory(fileError)) {
                // The mod is planned on its own, and looking through whatever
                // else people keep in there takes time.
                const std::string top = relative.substr(0, relative.find('/'));
                if (top != "data" && top != "mods" && top != "config" && !(etTu && top == "appearance")) {
                    it.disable_recursion_pending();
                }
                continue;
            }

            const std::string nameInCloud = gameImportGetNameInCloud(relative.substr(relative.rfind('/') + 1));
            if (!nameInCloud.empty() && ruleFor(relative.substr(0, relative.rfind('/') + 1) + nameInCloud, etTu) != Rule::Skip) {
                plan->problem = GameImportProblem::NotDownloaded;
                return;
            }

            const Rule rule = ruleFor(relative, etTu);
            if (rule == Rule::Skip || !it->is_regular_file(fileError)) {
                continue;
            }

            const std::uintmax_t size = it->file_size(fileError);
            if (fileError) {
                continue;
            }

            const fs::path target = destination / fs::path(relative);
            const std::uintmax_t targetSize = fs::file_size(target, fileError);
            if (!fileError && (rule == Rule::CopyOnce || targetSize == size)) {
                continue;
            }

            plan->files.push_back({ it->path().string(), target.string(), size });
            plan->totalSize += size;
        }
    }

} // namespace

std::string gameImportToLower(std::string string)
{
    std::transform(string.begin(), string.end(), string.begin(), [](char ch) {
        return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
    });
    return string;
}

std::string gameImportGetNameInCloud(const std::string& name)
{
    constexpr char kSuffix[] = ".icloud";
    if (name.size() <= sizeof(kSuffix) || name[0] != '.' || !endsWith(name, kSuffix)) {
        return {};
    }
    return name.substr(1, name.size() - sizeof(kSuffix));
}

GameFolder gameImportCheckInstalled(const std::string& folder)
{
    GameFolder result;
    result.hasFallout2 = isFallout2(folder) && !gameImportIsUnfinished(folder);
    if (result.hasFallout2) {
        const fs::path etTu = find(folder, kEtTuFolderName);
        result.hasFallout = !etTu.empty() && isEtTu(etTu) && etTuIsUnpacked(etTu) && !gameImportIsUnfinished(etTu.string());
    }
    return result;
}

void gameImportSetUnfinished(const std::string& folder, bool unfinished)
{
    if (unfinished) {
        gameImportWriteFile((fs::path(folder) / kUnfinishedFileName).string(), [](std::FILE*) { return true; });
    } else {
        std::error_code error;
        fs::remove(fs::path(folder) / kUnfinishedFileName, error);
    }
}

bool gameImportIsUnfinished(const std::string& folder)
{
    std::error_code error;
    return fs::exists(fs::path(folder) / kUnfinishedFileName, error);
}

GameFileRule gameImportRuleForEtTu(const std::string& path)
{
    return ruleFor(path, true);
}

GameImportPlan gameImportMakePlan(const std::string& source, const std::string& destination)
{
    GameImportPlan plan;

    if (!isFallout2(source)) {
        if (hasFileInCloud(source, "master.dat") || hasFileInCloud(source, "critter.dat")) {
            plan.problem = GameImportProblem::NotDownloaded;
        } else {
            plan.problem = isEtTu(source) ? GameImportProblem::EtTuOnly : GameImportProblem::NotFallout2;
        }
        return plan;
    }

    if (isFallout1(source)) {
        plan.problem = GameImportProblem::Fallout1;
        return plan;
    }

    const GameFolder installed = gameImportCheckInstalled(destination);
    planFolder(source, destination, false, &plan);
    if (!installed.hasFallout2) {
        plan.newFolders.push_back(destination);
    }

    // The mod is of no use without the files of the first Fallout.
    const fs::path etTu = find(source, kEtTuFolderName);
    if (!etTu.empty() && isEtTu(etTu) && etTuIsUnpacked(etTu)) {
        const fs::path etTuDestination = fs::path(destination) / kEtTuFolderName;
        planFolder(etTu, etTuDestination, true, &plan);
        if (!installed.hasFallout) {
            plan.newFolders.push_back(etTuDestination.string());
        }
    }

    return plan;
}

void gameImportBegin(const GameImportPlan& plan)
{
    for (const std::string& folder : plan.newFolders) {
        gameImportSetUnfinished(folder, true);
    }
}

void gameImportFinish(const GameImportPlan& plan)
{
    for (const std::string& folder : plan.newFolders) {
        gameImportSetUnfinished(folder, false);
    }
}

bool gameImportWriteFile(const std::string& path, const std::function<bool(std::FILE*)>& write)
{
    std::error_code error;
    const fs::path destination = path;
    fs::create_directories(destination.parent_path(), error);

    // The size tells which files are complete, so a partial one must not go by
    // the real name.
    const fs::path partial = path + ".partial";

    bool ok = false;
    {
        const FilePtr output(std::fopen(partial.string().c_str(), "wb"));
        ok = output != nullptr && write(output.get()) && std::fflush(output.get()) == 0;
    }

    if (ok) {
        fs::rename(partial, destination, error);
        ok = !error;
    }

    if (!ok) {
        fs::remove(partial, error);
    }

    return ok;
}

bool gameImportCopyFile(const GameImportFile& file, const std::function<bool(std::uintmax_t)>& progress)
{
    const FilePtr input(std::fopen(file.source.c_str(), "rb"));
    if (input == nullptr) {
        return false;
    }

    return gameImportWriteFile(file.destination, [&](std::FILE* output) {
        const auto buffer = std::make_unique<std::array<char, 1024 * 1024>>();
        std::uintmax_t copied = 0;
        for (;;) {
            const std::size_t count = std::fread(buffer->data(), 1, buffer->size(), input.get());
            if (count == 0) {
                return std::ferror(input.get()) == 0 && copied == file.size;
            }

            if (std::fwrite(buffer->data(), 1, count, output) != count || !progress(count)) {
                return false;
            }
            copied += count;
        }
    });
}

} // namespace fallout
