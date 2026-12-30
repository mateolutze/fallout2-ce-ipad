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

    std::string toLower(std::string string)
    {
        std::transform(string.begin(), string.end(), string.begin(), [](char ch) {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        });
        return string;
    }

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
            if (toLower(it->path().filename().string()) == name) {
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

    enum class Rule {
        Skip,
        Copy,

        // Never replaces what is already there.
        CopyOnce,
    };

    // Decides what to do with a file. `path` is relative to a folder with a
    // game in it, in lower case, with forward slashes.
    Rule ruleFor(const std::string& path, bool etTu)
    {
        const std::string name = path.substr(path.rfind('/') + 1);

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
            const std::string relative = toLower(it->path().lexically_relative(source).generic_string());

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

    struct FileCloser {
        void operator()(std::FILE* stream) const { std::fclose(stream); }
    };
    using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

} // namespace

GameFolder gameImportCheckInstalled(const std::string& folder)
{
    GameFolder result;
    result.hasFallout2 = isFallout2(folder);
    if (result.hasFallout2) {
        const fs::path etTu = find(folder, kEtTuFolderName);
        result.hasFallout = !etTu.empty() && isEtTu(etTu) && etTuIsUnpacked(etTu);
    }
    return result;
}

GameImportPlan gameImportMakePlan(const std::string& source, const std::string& destination)
{
    GameImportPlan plan;

    if (!isFallout2(source)) {
        plan.problem = isEtTu(source) ? GameImportProblem::EtTuOnly : GameImportProblem::NotFallout2;
        return plan;
    }

    planFolder(source, destination, false, &plan);

    const fs::path etTu = find(source, kEtTuFolderName);
    if (!etTu.empty() && isEtTu(etTu)) {
        if (etTuIsUnpacked(etTu)) {
            planFolder(etTu, fs::path(destination) / kEtTuFolderName, true, &plan);
        } else {
            plan.problem = GameImportProblem::EtTuNotUnpacked;
        }
    }

    return plan;
}

bool gameImportCopyFile(const GameImportFile& file, const std::function<bool(std::uintmax_t)>& progress)
{
    std::error_code error;
    const fs::path destination = file.destination;
    fs::create_directories(destination.parent_path(), error);

    // The size tells which files are complete, so a partial one must not go by
    // the real name.
    const fs::path partial = file.destination + ".partial";

    bool ok = false;
    {
        const FilePtr input(std::fopen(file.source.c_str(), "rb"));
        const FilePtr output(input != nullptr ? std::fopen(partial.string().c_str(), "wb") : nullptr);
        if (output != nullptr) {
            const auto buffer = std::make_unique<std::array<char, 1024 * 1024>>();
            std::uintmax_t copied = 0;
            ok = true;
            for (;;) {
                const std::size_t count = std::fread(buffer->data(), 1, buffer->size(), input.get());
                if (count == 0) {
                    ok = std::ferror(input.get()) == 0 && copied == file.size;
                    break;
                }

                if (std::fwrite(buffer->data(), 1, count, output.get()) != count || !progress(count)) {
                    ok = false;
                    break;
                }
                copied += count;
            }
            ok = std::fflush(output.get()) == 0 && ok;
        }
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

} // namespace fallout
