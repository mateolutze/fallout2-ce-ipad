#ifndef FALLOUT_ZIP_READER_H_
#define FALLOUT_ZIP_READER_H_

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fallout {

struct ZipEntry {
    // With forward slashes. Folders end with one.
    std::string name;

    std::uint32_t size = 0;
    std::uint32_t storedSize = 0;
    std::uint32_t checksum = 0;
    std::uint32_t offset = 0;
    std::uint16_t method = 0;
};

// Reads .zip files, as far as that is needed for the download of a mod: in one
// piece, not encrypted, and smaller than 4 GB.
class ZipReader {
public:
    bool open(const std::string& path);

    const std::vector<ZipEntry>& entries() const { return entries_; }

    // Unpacks a file. `write` gets one piece of it after the other, and stops
    // by returning `false`. Returns `false` in that case, and when the file
    // turns out to be damaged.
    bool extract(const ZipEntry& entry, const std::function<bool(const unsigned char*, std::size_t)>& write);

private:
    struct FileCloser {
        void operator()(std::FILE* stream) const { std::fclose(stream); }
    };

    std::unique_ptr<std::FILE, FileCloser> stream_;
    std::vector<ZipEntry> entries_;
};

} // namespace fallout

#endif /* FALLOUT_ZIP_READER_H_ */
