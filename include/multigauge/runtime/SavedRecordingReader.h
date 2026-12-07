#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mg::io { class File; }

namespace mg {

enum class SavedSamplesResult { Ok, InvalidId, NotFound, Busy, InvalidHeader, Unavailable };

struct SavedSamples {
    struct Channel {
        std::string id;
        std::string unit;
        float minimum;
        float maximum;
    };

    struct Sample {
        std::uint64_t elapsedUs;
        std::uint8_t channelIndex;
        float value;
        bool available;
    };

    static constexpr std::size_t PageSize = 256;
    std::optional<std::int64_t> startedAtUnixSeconds;
    std::vector<Channel> channels;
    std::vector<Sample> samples;
    std::optional<std::uint64_t> durationUs;
    bool finalized = false;
};

// Borrows a v1 file positioned at its start and caller-owned scratch block.
// Page vectors own decoded data and may allocate; allocation failures propagate.
// durationUs is populated on the last page, including a recoverable file prefix.
using SavedRecordingBlock = std::array<std::uint8_t, 508>;

[[nodiscard]] SavedSamplesResult readSavedSamples(io::File& file, std::size_t offset, SavedSamples& page,
                                                SavedRecordingBlock& block);

} // namespace mg
