#include <multigauge/runtime/SavedRecordingReader.h>

#include <multigauge/io/FileSystem.h>

#include <etl/crc32.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <span>

namespace mg {
namespace {

// Wire layout and limits are specified in core/docs/recording-format.md.
constexpr std::size_t RecordHeaderBytes = 9;
constexpr std::size_t SampleBytes = 9;
constexpr std::size_t ChecksumBytes = 4;
constexpr std::size_t MaxBlockSamples = 55;

template <typename UInt>
UInt littleEndian(const std::uint8_t* bytes) {
    UInt value = 0;
    for (std::size_t i = 0; i < sizeof(UInt); ++i) {
        value |= static_cast<UInt>(bytes[i]) << (i * 8);
    }
    return value;
}

bool readHeader(io::File& file, SavedSamples& page, bool& ioOk) {
    etl::crc32_t16 crc;
    const auto read = [&](std::span<std::uint8_t> bytes, bool addToCrc = true) {
        std::size_t count = 0;
        ioOk = file.read(bytes.data(), bytes.size(), count);
        if (!ioOk || count != bytes.size()) return false;
        if (addToCrc) crc.add(bytes.begin(), bytes.end());
        return true;
    };
    std::array<std::uint8_t, 7> header{};
    constexpr std::array<std::uint8_t, 5> Signature{'M', 'G', 'R', 'F', 1};
    if (!read(header) || !std::equal(Signature.begin(), Signature.end(), header.begin()) ||
        header[5] > 1 || header[6] == 0) return false;

    if (header[5] == 1) {
        std::array<std::uint8_t, 8> timestamp{};
        if (!read(timestamp)) return false;
        page.startedAtUnixSeconds = std::bit_cast<std::int64_t>(littleEndian<std::uint64_t>(timestamp.data()));
    }

    page.channels.reserve(header[6]);
    for (std::size_t i = 0; i < header[6]; ++i) {
        std::array<std::uint8_t, 12> metadata{};
        if (!read(metadata)) return false;
        const auto idBytes = littleEndian<std::uint16_t>(metadata.data());
        const auto unitBytes = littleEndian<std::uint16_t>(metadata.data() + 2);
        if (idBytes == 0 || idBytes > 128 || unitBytes > 32) return false;
        const auto minimum = std::bit_cast<float>(littleEndian<std::uint32_t>(metadata.data() + 4));
        const auto maximum = std::bit_cast<float>(littleEndian<std::uint32_t>(metadata.data() + 8));
        if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum > maximum) return false;
        auto& channel = page.channels.emplace_back();
        channel.minimum = minimum;
        channel.maximum = maximum;
        channel.id.resize(idBytes);
        channel.unit.resize(unitBytes);
        if (!read({reinterpret_cast<std::uint8_t*>(channel.id.data()), idBytes}) ||
            !read({reinterpret_cast<std::uint8_t*>(channel.unit.data()), unitBytes})) return false;
        if (std::any_of(page.channels.begin(), page.channels.end() - 1,
                        [&](const auto& earlier) { return earlier.id == channel.id; })) return false;
    }
    std::array<std::uint8_t, ChecksumBytes> checksum{};
    return read(checksum, false) && littleEndian<std::uint32_t>(checksum.data()) == crc.value();
}

SavedSamples::Sample decodeSample(const std::uint8_t* bytes, std::uint64_t firstUs) {
    const auto bits = littleEndian<std::uint32_t>(bytes + 5);
    constexpr std::uint32_t UnavailableSampleBits = 0x7fc00000;
    const bool available = bits != UnavailableSampleBits;
    return {firstUs + littleEndian<std::uint32_t>(bytes), bytes[4],
            available ? std::bit_cast<float>(bits) : 0.0F, available};
}

} // namespace

SavedSamplesResult readSavedSamples(io::File& file, std::size_t offset, SavedSamples& page,
                                  SavedRecordingBlock& block) {
    page = {};
    bool ioOk = true;
    if (!readHeader(file, page, ioOk)) {
        return ioOk ? SavedSamplesResult::InvalidHeader : SavedSamplesResult::Unavailable;
    }
    page.samples.reserve(SavedSamples::PageSize);

    static_assert(std::tuple_size_v<SavedRecordingBlock> ==
                  RecordHeaderBytes + MaxBlockSamples * SampleBytes + ChecksumBytes);
    std::uint64_t lastUs = 0;
    for (;;) {
        std::size_t bytesRead = 0;
        if (!file.read(block.data(), 1, bytesRead)) return SavedSamplesResult::Unavailable;
        const auto count = block[0];
        if (bytesRead == 0 || count > MaxBlockSamples) break;

        const auto payloadBytes = RecordHeaderBytes + count * SampleBytes;
        const auto remaining = payloadBytes + ChecksumBytes - 1;
        if (!file.read(block.data() + 1, remaining, bytesRead)) return SavedSamplesResult::Unavailable;
        if (bytesRead != remaining) break;
        const etl::crc32_t16 crc(block.data(), block.data() + payloadBytes);
        if (crc.value() != littleEndian<std::uint32_t>(block.data() + payloadBytes)) break;

        const auto firstUs = littleEndian<std::uint64_t>(block.data() + 1);
        if (count == 0) {
            page.finalized = firstUs >= lastUs;
            if (page.finalized) lastUs = firstUs;
            break;
        }

        const auto* samples = block.data() + RecordHeaderBytes;
        if (littleEndian<std::uint32_t>(samples) != 0) break;

        // Validate the whole block before returning any of its samples.
        auto blockLastUs = lastUs;
        bool valid = true;
        for (std::size_t i = 0; i < count; ++i) {
            const auto sample = decodeSample(samples + i * SampleBytes, firstUs);
            if (sample.elapsedUs < firstUs || sample.elapsedUs < blockLastUs ||
                sample.channelIndex >= page.channels.size() || !std::isfinite(sample.value)) {
                valid = false;
                break;
            }
            blockLastUs = sample.elapsedUs;
        }
        if (!valid) break;

        for (std::size_t i = 0; i < count; ++i) {
            if (offset > 0) {
                --offset;
            } else {
                if (page.samples.size() == SavedSamples::PageSize) return SavedSamplesResult::Ok;
                page.samples.push_back(decodeSample(samples + i * SampleBytes, firstUs));
            }
        }
        lastUs = blockLastUs;
    }
    page.durationUs = lastUs;
    return SavedSamplesResult::Ok;
}

} // namespace mg
