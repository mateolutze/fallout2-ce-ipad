// c++ -std=c++17 -Isrc tests/game_import_test.cc src/game_import.cc -o /tmp/game_import_test && /tmp/game_import_test
#include "../src/game_import.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace fallout;
namespace fs = std::filesystem;

namespace {

int checks = 0;

void check(bool condition, const char* text, int line)
{
    ++checks;
    if (!condition) {
        printf("%s:%d: check failed: %s\n", __FILE__, line, text);
        exit(1);
    }
}

#define CHECK(condition) check(condition, #condition, __LINE__)

const fs::path root = fs::temp_directory_path() / "game_import_test";
const fs::path computer = root / "Fallout 2";
const fs::path ipad = root / "Documents";

void put(const fs::path& path, const std::string& content)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

std::string get(const fs::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    std::stringstream content;
    content << stream.rdbuf();
    return content.str();
}

void reset()
{
    fs::remove_all(root);
    fs::create_directories(ipad);
}

void putFallout2()
{
    put(computer / "MASTER.DAT", "master");
    put(computer / "critter.dat", "critter");
    put(computer / "patch000.dat", "patch");
    put(computer / "f2_res.dat", "hires");
    put(computer / "ce.dat", "not ours");
    put(computer / "fallout2.exe", "program");
    put(computer / "fallout2.cfg", "windowed=1");
    put(computer / "goggame-1440151285.info", "store");
    put(computer / "DATA" / "Sound" / "Music" / "01HUB.ACM", "music");
    put(computer / "data" / "SAVEGAME" / "SLOT01" / "SAVE.DAT", "computer save");
    put(computer / "Extras" / "Manual.pdf", "manual");
    put(computer / "mods" / "mods_order.txt", "order");
    put(computer / ".DS_Store", "junk");
}

void putEtTu(bool unpacked)
{
    const fs::path etTu = computer / "Fallout1in2";
    put(etTu / "Fallout2.exe", "program");
    put(etTu / "ddraw.dll", "library");
    put(etTu / "ddraw.ini", "settings");
    put(etTu / "Fallout2.cfg", "master_dat=..\\master.dat");
    put(etTu / "ce.dat", "not ours");
    put(etTu / "config" / "fo1_settings.ini", "settings");
    put(etTu / "mods" / "fo1_base" / "maps" / "V13ENT.MAP", "map");
    put(etTu / "Mapper" / "mapper2.exe", "program");
    put(etTu / "Appearance" / "HMR00S00.dat", "look");
    if (unpacked) {
        put(etTu / "data" / "ART" / "TILES" / "EDG5000.FRM", "tile");
    }
}

std::set<std::string> planned(const GameImportPlan& plan)
{
    std::set<std::string> names;
    for (const GameImportFile& file : plan.files) {
        names.insert(fs::path(file.destination).lexically_relative(ipad).generic_string());
    }
    return names;
}

bool copyAll(const GameImportPlan& plan)
{
    std::uintmax_t total = 0;
    for (const GameImportFile& file : plan.files) {
        if (!gameImportCopyFile(file, [&](std::uintmax_t count) { total += count; return true; })) {
            return false;
        }
    }
    return total == plan.totalSize;
}

void testFallout2()
{
    reset();
    CHECK(!gameImportCheckInstalled(ipad.string()).hasFallout2);
    putFallout2();

    const GameImportPlan plan = gameImportMakePlan(computer.string(), ipad.string());
    CHECK(plan.problem == GameImportProblem::None);
    CHECK((planned(plan) == std::set<std::string> { "master.dat", "critter.dat", "patch000.dat", "f2_res.dat", "data/sound/music/01hub.acm", "data/savegame/slot01/save.dat", "mods/mods_order.txt" }));
    CHECK((plan.newFolders == std::vector<std::string> { ipad.string() }));
    CHECK(copyAll(plan));
    CHECK(get(ipad / "master.dat") == "master");
    CHECK(get(ipad / "data" / "sound" / "music" / "01hub.acm") == "music");

    const GameFolder installed = gameImportCheckInstalled(ipad.string());
    CHECK(installed.hasFallout2 && !installed.hasFallout);

    // There is nothing left to do the second time.
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).files.empty());

    // Changed files are replaced, saves are not.
    put(ipad / "data" / "savegame" / "slot01" / "save.dat", "iPad save, further in the game");
    put(computer / "patch000.dat", "a newer patch");
    const GameImportPlan update = gameImportMakePlan(computer.string(), ipad.string());
    CHECK((planned(update) == std::set<std::string> { "patch000.dat" }));
    CHECK(update.newFolders.empty());
    CHECK(copyAll(update));
    CHECK(get(ipad / "patch000.dat") == "a newer patch");
    CHECK(get(ipad / "data" / "savegame" / "slot01" / "save.dat") == "iPad save, further in the game");
}

void testEtTu()
{
    reset();
    putFallout2();
    putEtTu(false);
    const GameImportPlan withoutGame = gameImportMakePlan(computer.string(), ipad.string());
    CHECK(withoutGame.problem == GameImportProblem::None);
    CHECK(planned(withoutGame).count("master.dat") == 1);
    CHECK((withoutGame.newFolders == std::vector<std::string> { ipad.string() }));
    for (const std::string& name : planned(withoutGame)) {
        CHECK(name.find("fallout1in2") == std::string::npos);
    }

    putEtTu(true);
    const GameImportPlan plan = gameImportMakePlan(computer.string(), ipad.string());
    CHECK(plan.problem == GameImportProblem::None);
    std::set<std::string> names = planned(plan);
    const std::set<std::string> expected {
        "fallout1in2/ddraw.ini",
        "fallout1in2/fallout2.cfg",
        "fallout1in2/config/fo1_settings.ini",
        "fallout1in2/mods/fo1_base/maps/v13ent.map",
        "fallout1in2/appearance/hmr00s00.dat",
        "fallout1in2/data/art/tiles/edg5000.frm",
    };
    for (const std::string& name : expected) {
        CHECK(names.count(name) == 1);
        names.erase(name);
    }
    for (const std::string& name : names) {
        CHECK(name.find("fallout1in2") == std::string::npos);
    }

    CHECK(copyAll(plan));
    const GameFolder installed = gameImportCheckInstalled(ipad.string());
    CHECK(installed.hasFallout2 && installed.hasFallout);

    // The mod's own folder is an easy mistake to make.
    CHECK(gameImportMakePlan((computer / "Fallout1in2").string(), ipad.string()).problem == GameImportProblem::EtTuOnly);
}

void testUnfinished()
{
    // Nothing can be played until everything is there.
    reset();
    putFallout2();
    GameImportPlan plan = gameImportMakePlan(computer.string(), ipad.string());
    gameImportBegin(plan);
    CHECK(copyAll(plan));
    CHECK(gameImportIsUnfinished(ipad.string()));
    CHECK(!gameImportCheckInstalled(ipad.string()).hasFallout2);

    // It was interrupted at the very end. The next time there is nothing left
    // to copy, and that is fine.
    plan = gameImportMakePlan(computer.string(), ipad.string());
    CHECK(plan.files.empty());
    gameImportBegin(plan);
    gameImportFinish(plan);
    CHECK(!gameImportIsUnfinished(ipad.string()));
    CHECK(gameImportCheckInstalled(ipad.string()).hasFallout2);

    // Fallout 2 can still be played while the first one is on its way.
    putEtTu(true);
    plan = gameImportMakePlan(computer.string(), ipad.string());
    CHECK((plan.newFolders == std::vector<std::string> { (ipad / "fallout1in2").string() }));
    gameImportBegin(plan);
    CHECK(copyAll(plan));
    GameFolder installed = gameImportCheckInstalled(ipad.string());
    CHECK(installed.hasFallout2 && !installed.hasFallout);
    gameImportFinish(plan);
    installed = gameImportCheckInstalled(ipad.string());
    CHECK(installed.hasFallout2 && installed.hasFallout);

    // An update that is interrupted leaves a game that worked before.
    put(computer / "patch000.dat", "a newer patch");
    plan = gameImportMakePlan(computer.string(), ipad.string());
    CHECK(plan.files.size() == 1);
    gameImportBegin(plan);
    installed = gameImportCheckInstalled(ipad.string());
    CHECK(installed.hasFallout2 && installed.hasFallout);
}

void testFallout1()
{
    // It has files of the same names.
    reset();
    put(computer / "MASTER.DAT", std::string("\0\0\0\x5C\0\0\0\x5C\0\0\0\0\0\0\0\0\x01.", 18));
    put(computer / "CRITTER.DAT", std::string("\0\0\0\x01\0\0\0\x0A\0\0\0\0\0\0\0\0\x01.", 18));
    put(computer / "falloutw.exe", "program");
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::Fallout1);
    put(computer / "patch000.dat", "patch");
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::Fallout1);

    // Fallout 2 on its own, starting with a compressed file or with a picture.
    for (const std::string& start : { std::string("\x78\xDA 0123456789"), std::string("\0\0\0\4\0\x0A\0\0\0\1\0\0", 12), std::string("tiny") }) {
        put(computer / "MASTER.DAT", start);
        CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::None);
    }
}

void testInCloud()
{
    CHECK(gameImportGetNameInCloud(".MASTER.DAT.icloud") == "MASTER.DAT");
    CHECK(gameImportGetNameInCloud(".a.icloud") == "a");
    CHECK(gameImportGetNameInCloud("..icloud").empty());
    CHECK(gameImportGetNameInCloud(".icloud").empty());
    CHECK(gameImportGetNameInCloud("MASTER.DAT.icloud").empty());
    CHECK(gameImportGetNameInCloud(".DS_Store").empty());
    CHECK(gameImportGetNameInCloud("").empty());

    // Any file that matters.
    for (const char* name : { "MASTER.DAT", "critter.dat", "patch000.dat", "DATA/Sound/Music/01HUB.ACM" }) {
        reset();
        putFallout2();
        const fs::path file = computer / name;
        fs::rename(file, file.parent_path() / ("." + file.filename().string() + ".icloud"));
        CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::NotDownloaded);
    }

    // And in the mod.
    reset();
    putFallout2();
    putEtTu(true);
    const fs::path maps = computer / "Fallout1in2" / "mods" / "fo1_base" / "maps";
    fs::rename(maps / "V13ENT.MAP", maps / ".V13ENT.MAP.icloud");
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::NotDownloaded);

    // But not others.
    reset();
    putFallout2();
    fs::rename(computer / "fallout2.exe", computer / ".fallout2.exe.icloud");
    fs::rename(computer / "Extras" / "Manual.pdf", computer / "Extras" / ".Manual.pdf.icloud");
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::None);
}

void testMistakes()
{
    reset();
    CHECK(gameImportMakePlan((root / "nowhere").string(), ipad.string()).problem == GameImportProblem::NotFallout2);
    put(computer / "Holiday" / "photo.jpg", "photo");
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::NotFallout2);

    // An empty file, for example one that is still being uploaded.
    put(computer / "master.dat", "");
    put(computer / "critter.dat", "critter");
    CHECK(gameImportMakePlan(computer.string(), ipad.string()).problem == GameImportProblem::NotFallout2);
}

void testInterruptions()
{
    reset();
    putFallout2();
    put(computer / "master.dat.tmp", "");
    std::string big(5 * 1024 * 1024 + 123, 'x');
    for (std::size_t index = 0; index < big.size(); index += 997) {
        big[index] = static_cast<char>('a' + index % 26);
    }
    fs::remove(computer / "MASTER.DAT");
    put(computer / "master.dat", big);

    const GameImportPlan plan = gameImportMakePlan(computer.string(), ipad.string());
    const auto master = std::find_if(plan.files.begin(), plan.files.end(), [](const GameImportFile& file) { return file.size > 1000; });
    CHECK(master != plan.files.end());

    // Stopped in the middle: nothing is left, and it is still on the list.
    int calls = 0;
    CHECK(!gameImportCopyFile(*master, [&](std::uintmax_t) { return ++calls < 3; }));
    CHECK(calls == 3);
    CHECK(!fs::exists(ipad / "master.dat") && !fs::exists(ipad / "master.dat.partial"));
    CHECK(planned(gameImportMakePlan(computer.string(), ipad.string())).count("master.dat") == 1);

    // The file got shorter in the meantime.
    GameImportFile wrong = *master;
    wrong.size += 1;
    CHECK(!gameImportCopyFile(wrong, [](std::uintmax_t) { return true; }));
    CHECK(!fs::exists(ipad / "master.dat"));

    // The drive was unplugged.
    wrong.source = (root / "gone").string();
    CHECK(!gameImportCopyFile(wrong, [](std::uintmax_t) { return true; }));

    CHECK(gameImportCopyFile(*master, [](std::uintmax_t) { return true; }));
    CHECK(get(ipad / "master.dat") == big);
}

} // namespace

int main()
{
    testFallout2();
    testEtTu();
    testUnfinished();
    testFallout1();
    testInCloud();
    testMistakes();
    testInterruptions();
    fs::remove_all(root);
    printf("game_import_test: %d checks passed\n", checks);
    return 0;
}
