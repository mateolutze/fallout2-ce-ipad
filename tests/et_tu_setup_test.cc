// c++ -std=c++17 -Isrc tests/et_tu_setup_test.cc src/et_tu_setup.cc src/game_import.cc src/zip_reader.cc -lz -o /tmp/et_tu_setup_test && /tmp/et_tu_setup_test
#include "../src/et_tu_setup.h"
#include "../src/game_import.h"
#include "../src/zip_reader.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include <zlib.h>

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

const fs::path root = fs::temp_directory_path() / "et_tu_setup_test";
const fs::path ipad = root / "Documents";
const fs::path modFolder = ipad / "fallout1in2";
const std::string zipPath = (root / "Fallout1in2.zip").string();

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

// Writes .zip files.
class Zip {
public:
    void add(const std::string& name, const std::string& content, bool deflated = true)
    {
        std::string stored = content;
        if (deflated) {
            z_stream stream {};
            deflateInit2(&stream, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            stored.resize(deflateBound(&stream, static_cast<uLong>(content.size())));
            stream.next_in = reinterpret_cast<unsigned char*>(const_cast<char*>(content.data()));
            stream.avail_in = static_cast<uInt>(content.size());
            stream.next_out = reinterpret_cast<unsigned char*>(stored.data());
            stream.avail_out = static_cast<uInt>(stored.size());
            deflate(&stream, Z_FINISH);
            stored.resize(stream.total_out);
            deflateEnd(&stream);
        }

        const uLong checksum = crc32(0, reinterpret_cast<const unsigned char*>(content.data()), static_cast<uInt>(content.size()));
        std::string common;
        put16(common, 20);
        put16(common, 0);
        put16(common, deflated ? 8 : 0);
        put32(common, 0);
        put32(common, static_cast<unsigned int>(checksum));
        put32(common, static_cast<unsigned int>(stored.size()));
        put32(common, static_cast<unsigned int>(content.size()));
        put16(common, static_cast<unsigned int>(name.size()));

        const std::size_t offset = data_.size();
        put32(data_, 0x04034B50);
        data_ += common;
        // An extra field that is only here, which is allowed.
        put16(data_, 4);
        data_ += name + "xtra" + stored;

        put32(directory_, 0x02014B50);
        put16(directory_, 20);
        directory_ += common;
        put16(directory_, 0);
        put16(directory_, 0);
        put16(directory_, 0);
        put16(directory_, 0);
        put32(directory_, 0);
        put32(directory_, static_cast<unsigned int>(offset));
        directory_ += name;
        ++count_;
    }

    std::string finish(const std::string& comment = "") const
    {
        std::string result = data_ + directory_;
        put32(result, 0x06054B50);
        put16(result, 0);
        put16(result, 0);
        put16(result, count_);
        put16(result, count_);
        put32(result, static_cast<unsigned int>(directory_.size()));
        put32(result, static_cast<unsigned int>(data_.size()));
        put16(result, static_cast<unsigned int>(comment.size()));
        return result + comment;
    }

private:
    static void put16(std::string& data, unsigned int value)
    {
        data += static_cast<char>(value & 0xFF);
        data += static_cast<char>(value >> 8 & 0xFF);
    }

    static void put32(std::string& data, unsigned int value)
    {
        put16(data, value & 0xFFFF);
        put16(data, value >> 16);
    }

    std::string data_;
    std::string directory_;
    unsigned int count_ = 0;
};

std::string unzip(ZipReader& zip, const std::string& name, bool* ok)
{
    std::string content;
    *ok = false;
    for (const ZipEntry& entry : zip.entries()) {
        if (entry.name == name) {
            *ok = zip.extract(entry, [&](const unsigned char* data, std::size_t size) {
                content.append(reinterpret_cast<const char*>(data), size);
                return true;
            });
        }
    }
    return content;
}

void testZip()
{
    // Larger than any buffer, and nothing like itself.
    std::string large;
    unsigned int random = 1;
    for (int index = 0; index < 300000; ++index) {
        random = random * 1103515245 + 12345;
        large += static_cast<char>(random >> 16);
    }
    const std::string repetitive(500000, 'x');

    Zip zip;
    zip.add("stored.txt", "Hello", false);
    zip.add("folder/deflated.txt", "Hello again");
    zip.add("folder/large", large);
    zip.add("folder/repetitive", repetitive);
    zip.add("empty", "", false);
    zip.add("empty deflated", "");

    for (const std::string& comment : { std::string(), std::string("PK\5\6 is how a directory ends"), std::string(60000, 'c') }) {
        put(zipPath, zip.finish(comment));
        ZipReader reader;
        CHECK(reader.open(zipPath));
        CHECK(reader.entries().size() == 6);
        bool ok;
        CHECK(unzip(reader, "stored.txt", &ok) == "Hello" && ok);
        CHECK(unzip(reader, "folder/deflated.txt", &ok) == "Hello again" && ok);
        CHECK(unzip(reader, "folder/large", &ok) == large && ok);
        CHECK(unzip(reader, "folder/repetitive", &ok) == repetitive && ok);
        CHECK(unzip(reader, "empty", &ok).empty() && ok);
        CHECK(unzip(reader, "empty deflated", &ok).empty() && ok);

        // Stopping halfway.
        int pieces = 0;
        CHECK(!reader.extract(reader.entries()[3], [&](const unsigned char*, std::size_t) { return ++pieces < 2; }));
        CHECK(pieces == 2);
    }

    // Damaged in every possible place. It does not have to notice, as not every
    // byte matters, but it must not hand out the wrong content or crash.
    Zip small;
    small.add("a.txt", "Some text, some more text", true);
    small.add("b.txt", "Stored text", false);
    const std::string good = small.finish();
    int noticed = 0;
    for (std::size_t position = 0; position < good.size(); ++position) {
        for (const int change : { 0x01, 0x80, 0xFF }) {
            std::string bad = good;
            bad[position] = static_cast<char>(bad[position] ^ change);
            put(zipPath, bad);
            ZipReader reader;
            if (!reader.open(zipPath)) {
                ++noticed;
                continue;
            }
            bool ok;
            const std::string a = unzip(reader, "a.txt", &ok);
            noticed += !ok;
            CHECK(!ok || a == "Some text, some more text");
            const std::string b = unzip(reader, "b.txt", &ok);
            CHECK(!ok || b == "Stored text");
        }
    }
    CHECK(noticed > 100);

    // Cut off, or not a .zip file at all.
    for (std::size_t size = 0; size < good.size(); ++size) {
        put(zipPath, good.substr(0, size));
        ZipReader reader;
        CHECK(!reader.open(zipPath));
    }
    ZipReader reader;
    CHECK(!reader.open((root / "missing.zip").string()));
}

Zip makeMod()
{
    Zip mod;
    mod.add("Fallout1in2/", "", false);
    mod.add("Fallout1in2/Fallout2.exe", "program");
    mod.add("Fallout1in2/ddraw.dll", "library");
    mod.add("Fallout1in2/ce.dat", "not ours");
    mod.add("Fallout1in2/Fallout2.cfg", "config");
    mod.add("Fallout1in2/ddraw.ini", "settings");
    mod.add("Fallout1in2/config/fo1_settings.ini", "mod settings");
    mod.add("Fallout1in2/mods/fo1_base/Maps/V13ENT.MAP", "map");
    mod.add("Fallout1in2/mods/mods_order.txt", "fo1_base");
    mod.add("Fallout1in2/data/config/game.cfg", "game");
    mod.add("Fallout1in2/undat_files.txt", "ART\\TILES\\EDG5000.FRM\r\nart\\cuts\\intro.cfg\nSOUND\\SPEECH\\BUTCH\\BUTCH1.ACM\r\n\r\n");
    // Nothing should end up anywhere else.
    mod.add("Fallout1in2/data/../../../evil1", "evil");
    mod.add("Fallout1in2/../../evil2", "evil");
    mod.add("/evil3", "evil");
    mod.add("Fallout1in2/data/c:evil4", "evil");
    mod.add("Fallout1in2/data\\..\\..\\..\\evil5", "evil");
    mod.add("evil6", "evil");
    return mod;
}

std::map<std::string, std::string> game;

EtTuSetupResult setUp(int stopAfter = -1)
{
    int steps = 0;
    double last = 0;
    EtTuSetup setup;
    setup.modPath = zipPath;
    setup.destination = modFolder.string();
    setup.readGameFile = [](const std::string& path, std::vector<unsigned char>* data) {
        const auto it = game.find(path);
        if (it == game.end()) {
            return false;
        }
        data->assign(it->second.begin(), it->second.end());
        return true;
    };
    setup.progress = [&](double done) {
        CHECK(done > last && done <= 1);
        last = done;
        return ++steps != stopAfter;
    };
    const EtTuSetupResult result = etTuSetUp(setup);
    CHECK(result != EtTuSetupResult::Ok || last == 1);
    return result;
}

void reset()
{
    fs::remove_all(root);
    fs::create_directories(ipad);
    put(ipad / "master.dat", "master");
    put(ipad / "critter.dat", "critter");
    game = {
        { "ART\\TILES\\EDG5000.FRM", "tile" },
        { "art\\cuts\\intro.cfg", "cut" },
        { "SOUND\\SPEECH\\BUTCH\\BUTCH1.ACM", "speech" },
    };
}

void testSetup()
{
    reset();
    put(zipPath, makeMod().finish());
    CHECK(!gameImportCheckInstalled(ipad.string()).hasFallout);
    CHECK(setUp() == EtTuSetupResult::Ok);

    const GameFolder installed = gameImportCheckInstalled(ipad.string());
    CHECK(installed.hasFallout && installed.hasFallout2);
    CHECK(get(modFolder / "fallout2.cfg") == "config");
    CHECK(get(modFolder / "ddraw.ini") == "settings");
    CHECK(get(modFolder / "config" / "fo1_settings.ini") == "mod settings");
    CHECK(get(modFolder / "mods" / "fo1_base" / "maps" / "v13ent.map") == "map");
    CHECK(get(modFolder / "mods" / "mods_order.txt") == "fo1_base");
    CHECK(get(modFolder / "data" / "config" / "game.cfg") == "game");
    CHECK(get(modFolder / "data" / "art" / "tiles" / "edg5000.frm") == "tile");
    CHECK(get(modFolder / "data" / "art" / "cuts" / "intro.cfg") == "cut");
    CHECK(get(modFolder / "data" / "sound" / "speech" / "butch" / "butch1.acm") == "speech");

    // And nothing else.
    int files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        files += entry.is_regular_file();
    }
    CHECK(files == 9 + 2 + 1);

    // Settings and the config survive another setup.
    put(modFolder / "fallout2.cfg", "changed");
    put(modFolder / "mods" / "mods_order.txt", "older");
    CHECK(setUp() == EtTuSetupResult::Ok);
    CHECK(get(modFolder / "fallout2.cfg") == "changed");
    CHECK(get(modFolder / "mods" / "mods_order.txt") == "fo1_base");
}

void testProblems()
{
    // Whenever it is stopped, there is nothing to play until it is done again.
    for (int step = 1; step <= 9; ++step) {
        reset();
        put(zipPath, makeMod().finish());
        const EtTuSetupResult result = setUp(step);
        CHECK(result == EtTuSetupResult::Stopped);
        CHECK(!gameImportCheckInstalled(ipad.string()).hasFallout);
        CHECK(gameImportCheckInstalled(ipad.string()).hasFallout2);
        CHECK(setUp() == EtTuSetupResult::Ok);
        CHECK(gameImportCheckInstalled(ipad.string()).hasFallout);
    }

    // Not the mod.
    reset();
    CHECK(setUp() == EtTuSetupResult::BadMod);
    put(zipPath, "<html>Not found</html>");
    CHECK(setUp() == EtTuSetupResult::BadMod);
    Zip other;
    other.add("readme.txt", "something else");
    put(zipPath, other.finish());
    CHECK(setUp() == EtTuSetupResult::BadMod);
    CHECK(!fs::exists(modFolder));

    // Damaged on the way.
    std::string damaged = makeMod().finish();
    const std::size_t position = damaged.find("V13ENT.MAP") + 16;
    damaged[position] = static_cast<char>(damaged[position] ^ 0x10);
    put(zipPath, damaged);
    CHECK(setUp() == EtTuSetupResult::BadMod);
    CHECK(!gameImportCheckInstalled(ipad.string()).hasFallout);

    // A copy of the game with hardly anything in it.
    reset();
    put(zipPath, makeMod().finish());
    game.erase("ART\\TILES\\EDG5000.FRM");
    CHECK(setUp() == EtTuSetupResult::BadGame);
    CHECK(!gameImportCheckInstalled(ipad.string()).hasFallout);

    // Something is in the way.
    reset();
    put(zipPath, makeMod().finish());
    fs::create_directories(modFolder / "ddraw.ini.partial" / "x");
    CHECK(setUp() == EtTuSetupResult::CannotWrite);
}

} // namespace

int main()
{
    reset();
    testZip();
    testSetup();
    testProblems();
    fs::remove_all(root);
    printf("et_tu_setup_test: %d checks passed\n", checks);
}
