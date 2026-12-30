#include "zip_reader.h"

#include <algorithm>

#include <zlib.h>

namespace fallout {

namespace {

    constexpr std::uint32_t kEndSignature = 0x06054B50;
    constexpr std::uint32_t kDirectorySignature = 0x02014B50;
    constexpr std::uint32_t kFileSignature = 0x04034B50;

    constexpr std::size_t kEndSize = 22;
    constexpr std::size_t kDirectoryEntrySize = 46;
    constexpr std::size_t kFileHeaderSize = 30;
    constexpr std::size_t kMaxCommentSize = 0xFFFF;

    constexpr std::uint16_t kFlagEncrypted = 0x0001;
    constexpr std::uint16_t kMethodStored = 0;
    constexpr std::uint16_t kMethodDeflated = 8;

    constexpr std::size_t kBufferSize = 64 * 1024;

    std::uint16_t read16(const unsigned char* data)
    {
        return static_cast<std::uint16_t>(data[0] | data[1] << 8);
    }

    std::uint32_t read32(const unsigned char* data)
    {
        return static_cast<std::uint32_t>(read16(data)) | static_cast<std::uint32_t>(read16(data + 2)) << 16;
    }

    bool readAt(std::FILE* stream, std::size_t offset, unsigned char* data, std::size_t size)
    {
        return std::fseek(stream, static_cast<long>(offset), SEEK_SET) == 0
            && std::fread(data, 1, size, stream) == size;
    }

    struct Inflater {
        z_stream stream {};
        bool ready = inflateInit2(&stream, -MAX_WBITS) == Z_OK;

        Inflater() = default;
        Inflater(const Inflater&) = delete;
        Inflater& operator=(const Inflater&) = delete;

        ~Inflater()
        {
            if (ready) {
                inflateEnd(&stream);
            }
        }
    };

} // namespace

bool ZipReader::open(const std::string& path)
{
    entries_.clear();
    stream_.reset(std::fopen(path.c_str(), "rb"));
    if (stream_ == nullptr || std::fseek(stream_.get(), 0, SEEK_END) != 0) {
        return false;
    }

    const long length = std::ftell(stream_.get());
    if (length < static_cast<long>(kEndSize)) {
        return false;
    }

    // The directory is at the end, and followed by a comment of any length.
    const std::size_t fileSize = static_cast<std::size_t>(length);
    std::vector<unsigned char> tail(std::min(fileSize, kEndSize + kMaxCommentSize));
    if (!readAt(stream_.get(), fileSize - tail.size(), tail.data(), tail.size())) {
        return false;
    }

    const unsigned char* end = nullptr;
    for (std::size_t position = tail.size() - kEndSize + 1; position-- > 0;) {
        if (read32(&tail[position]) == kEndSignature && position + kEndSize + read16(&tail[position + 20]) == tail.size()) {
            end = &tail[position];
            break;
        }
    }
    if (end == nullptr) {
        return false;
    }

    const std::size_t count = read16(end + 10);
    const std::size_t directorySize = read32(end + 12);
    const std::size_t directoryOffset = read32(end + 16);
    if (directoryOffset > fileSize || directorySize > fileSize - directoryOffset) {
        return false;
    }

    std::vector<unsigned char> directory(directorySize);
    if (!readAt(stream_.get(), directoryOffset, directory.data(), directory.size())) {
        return false;
    }

    std::size_t position = 0;
    for (std::size_t index = 0; index < count; ++index) {
        if (directory.size() - position < kDirectoryEntrySize || read32(&directory[position]) != kDirectorySignature) {
            entries_.clear();
            return false;
        }

        const unsigned char* data = &directory[position];
        const std::size_t nameSize = read16(data + 28);
        const std::size_t entrySize = kDirectoryEntrySize + nameSize + read16(data + 30) + read16(data + 32);
        if (directory.size() - position < entrySize || (read16(data + 8) & kFlagEncrypted) != 0) {
            entries_.clear();
            return false;
        }

        ZipEntry entry;
        entry.method = read16(data + 10);
        entry.checksum = read32(data + 16);
        entry.storedSize = read32(data + 20);
        entry.size = read32(data + 24);
        entry.offset = read32(data + 42);
        entry.name.assign(reinterpret_cast<const char*>(data + kDirectoryEntrySize), nameSize);
        std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
        entries_.push_back(std::move(entry));

        position += entrySize;
    }

    return true;
}

bool ZipReader::extract(const ZipEntry& entry, const std::function<bool(const unsigned char*, std::size_t)>& write)
{
    unsigned char header[kFileHeaderSize];
    if (stream_ == nullptr
        || !readAt(stream_.get(), entry.offset, header, sizeof(header))
        || read32(header) != kFileSignature
        || std::fseek(stream_.get(), read16(header + 26) + read16(header + 28), SEEK_CUR) != 0) {
        return false;
    }

    std::uint32_t remaining = entry.storedSize;
    std::uint32_t size = 0;
    uLong checksum = crc32(0, nullptr, 0);

    const auto passOn = [&](const unsigned char* data, std::size_t count) {
        if (count > entry.size - size) {
            return false;
        }
        size += static_cast<std::uint32_t>(count);
        checksum = crc32(checksum, data, static_cast<uInt>(count));
        return count == 0 || write(data, count);
    };

    std::vector<unsigned char> input(kBufferSize);
    const auto readMore = [&]() {
        const std::size_t count = std::fread(input.data(), 1, std::min<std::size_t>(remaining, input.size()), stream_.get());
        remaining -= static_cast<std::uint32_t>(count);
        return count;
    };

    if (entry.method == kMethodStored) {
        while (remaining > 0) {
            const std::size_t count = readMore();
            if (count == 0 || !passOn(input.data(), count)) {
                return false;
            }
        }
    } else if (entry.method == kMethodDeflated) {
        Inflater inflater;
        if (!inflater.ready) {
            return false;
        }

        std::vector<unsigned char> output(kBufferSize);
        int rc = Z_OK;
        while (rc != Z_STREAM_END) {
            if (inflater.stream.avail_in == 0 && remaining > 0) {
                inflater.stream.next_in = input.data();
                inflater.stream.avail_in = static_cast<uInt>(readMore());
            }

            inflater.stream.next_out = output.data();
            inflater.stream.avail_out = static_cast<uInt>(output.size());
            rc = inflate(&inflater.stream, Z_NO_FLUSH);
            if ((rc != Z_OK && rc != Z_STREAM_END) || !passOn(output.data(), output.size() - inflater.stream.avail_out)) {
                return false;
            }
        }
    } else {
        return false;
    }

    return size == entry.size && checksum == entry.checksum;
}

} // namespace fallout
