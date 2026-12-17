// SPDX-License-Identifier: GPL-3.0-or-later
// The zip format's local headers, central directory and end record
// (PKWARE's APPNOTE), each file deflated by zlib without its own wrapper.
#include <zip_writer.hh>

#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <zlib.h>

namespace wh::crash {

namespace {

constexpr std::uint32_t LOCAL_HEADER = 0x04034b50;
constexpr std::uint32_t CENTRAL_HEADER = 0x02014b50;
constexpr std::uint32_t END_RECORD = 0x06054b50;
// Version 2.0, which has deflate.
constexpr std::uint16_t ZIP_VERSION = 20;
constexpr std::uint16_t DEFLATED = 8;
// zlib's raw deflate: no header or check of its own, which a zip keeps.
constexpr int RAW_WINDOW_BITS = -15;
constexpr int MEMORY_LEVEL = 8;
// DOS dates count years from 1980, and seconds in twos.
constexpr std::int32_t DOS_FIRST_YEAR = 1980;
constexpr int DOS_YEAR_SHIFT = 9;
constexpr int DOS_MONTH_SHIFT = 5;
constexpr int DOS_HOUR_SHIFT = 11;
constexpr int DOS_MINUTE_SHIFT = 5;
constexpr std::int32_t DOS_SECOND_STEP = 2;
constexpr std::uint32_t BYTE_MASK = 0xff;
constexpr int BYTE_BITS = 8;

class Bytes {
public:
    void u16(std::uint16_t value) { put(value, 2); }

    void u32(std::uint32_t value) { put(value, 4); }

    void add(std::span<const std::uint8_t> bytes) { bytes_.insert(bytes_.end(), bytes.begin(), bytes.end()); }

    void add(std::string_view text) {
        for (const char each : text) {
            bytes_.push_back(static_cast<std::uint8_t>(each));
        }
    }

    [[nodiscard]] std::uint32_t size() const { return static_cast<std::uint32_t>(bytes_.size()); }

    [[nodiscard]] std::vector<std::uint8_t> take() { return std::move(bytes_); }

private:
    void put(std::uint32_t value, int count) {
        for (int index = 0; index < count; ++index) {
            bytes_.push_back(static_cast<std::uint8_t>((value >> (index * BYTE_BITS)) & BYTE_MASK));
        }
    }

    std::vector<std::uint8_t> bytes_;
};

// `bytes` deflated at zlib's best.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> deflated(std::span<const std::uint8_t> bytes) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, RAW_WINDOW_BITS, MEMORY_LEVEL, Z_DEFAULT_STRATEGY) !=
        Z_OK) {
        return std::unexpected("zlib couldn't start");
    }

    // uLong is size_t on 64-bit Linux and narrower on Windows: name the size
    // first, so GCC sees no useless cast and MSVC no narrowing.
    const std::size_t size = bytes.size();
    std::vector<std::uint8_t> packed(deflateBound(&stream, static_cast<uLong>(size)));
    // zlib reads the input through a pointer to non-const bytes it never writes.
    stream.next_in = const_cast<Bytef*>(bytes.data());  // NOLINT(cppcoreguidelines-pro-type-const-cast): see above
    stream.avail_in = static_cast<uInt>(bytes.size());
    stream.next_out = packed.data();
    stream.avail_out = static_cast<uInt>(packed.size());
    const int ended = deflate(&stream, Z_FINISH);
    packed.resize(static_cast<std::size_t>(stream.total_out));
    deflateEnd(&stream);
    if (ended != Z_STREAM_END) {
        return std::unexpected("zlib couldn't finish");
    }

    return packed;
}

}  // namespace

std::expected<std::vector<std::uint8_t>, std::string> zip_bytes(std::span<const ZipEntry> entries,
                                                                const LocalTime& when) {
    const auto dos_time = static_cast<std::uint16_t>((when.hour << DOS_HOUR_SHIFT) | (when.minute << DOS_MINUTE_SHIFT) |
                                                     (when.second / DOS_SECOND_STEP));
    const auto dos_date = static_cast<std::uint16_t>(((when.year - DOS_FIRST_YEAR) << DOS_YEAR_SHIFT) |
                                                     (when.month << DOS_MONTH_SHIFT) | when.day);
    Bytes zip;
    Bytes central;
    for (const ZipEntry& entry : entries) {
        if (entry.bytes.size() > std::numeric_limits<std::uint32_t>::max()) {
            return std::unexpected(std::format("{} is too large for a zip", entry.name));
        }

        const auto packed = deflated(entry.bytes);
        if (!packed) {
            return std::unexpected(std::format("{} isn't compressed: {}", entry.name, packed.error()));
        }

        const auto check =
            static_cast<std::uint32_t>(crc32(0L, entry.bytes.data(), static_cast<uInt>(entry.bytes.size())));
        const std::uint32_t offset = zip.size();
        const auto packed_size = static_cast<std::uint32_t>(packed->size());
        const auto size = static_cast<std::uint32_t>(entry.bytes.size());
        const auto name_size = static_cast<std::uint16_t>(entry.name.size());

        zip.u32(LOCAL_HEADER);
        zip.u16(ZIP_VERSION);
        zip.u16(0);  // flags
        zip.u16(DEFLATED);
        zip.u16(dos_time);
        zip.u16(dos_date);
        zip.u32(check);
        zip.u32(packed_size);
        zip.u32(size);
        zip.u16(name_size);
        zip.u16(0);  // extra field
        zip.add(entry.name);
        zip.add(*packed);

        central.u32(CENTRAL_HEADER);
        central.u16(ZIP_VERSION);  // made by
        central.u16(ZIP_VERSION);  // needed
        central.u16(0);            // flags
        central.u16(DEFLATED);
        central.u16(dos_time);
        central.u16(dos_date);
        central.u32(check);
        central.u32(packed_size);
        central.u32(size);
        central.u16(name_size);
        central.u16(0);  // extra field
        central.u16(0);  // comment
        central.u16(0);  // disk
        central.u16(0);  // internal attributes
        central.u32(0);  // external attributes
        central.u32(offset);
        central.add(entry.name);
    }

    const std::uint32_t central_at = zip.size();
    const std::uint32_t central_size = central.size();
    zip.add(central.take());
    const auto count = static_cast<std::uint16_t>(entries.size());
    zip.u32(END_RECORD);
    zip.u16(0);  // this disk
    zip.u16(0);  // the central directory's disk
    zip.u16(count);
    zip.u16(count);
    zip.u32(central_size);
    zip.u32(central_at);
    zip.u16(0);  // comment
    return zip.take();
}

}  // namespace wh::crash
