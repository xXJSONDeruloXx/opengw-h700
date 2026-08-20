#include "baf.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{
std::uint16_t readU16(const std::vector<std::uint8_t>& data, std::size_t offset)
{
    return static_cast<std::uint16_t>(data[offset]) |
           (static_cast<std::uint16_t>(data[offset + 1]) << 8);
}

std::uint32_t readU32(const std::vector<std::uint8_t>& data, std::size_t offset)
{
    return static_cast<std::uint32_t>(data[offset]) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}

float readFloat(const std::vector<std::uint8_t>& data, std::size_t offset)
{
    const std::uint32_t bits = readU32(data, offset);
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(bits));
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::string readName(const std::vector<std::uint8_t>& data, std::size_t offset)
{
    const auto end = std::find(data.begin() + static_cast<std::ptrdiff_t>(offset),
                               data.begin() + static_cast<std::ptrdiff_t>(offset + 32),
                               static_cast<std::uint8_t>(0));
    return std::string(data.begin() + static_cast<std::ptrdiff_t>(offset), end);
}
} // namespace

bool BafBank::fail(const std::string& message)
{
    mEntries.clear();
    mData.clear();
    mError = message;
    return false;
}

bool BafBank::load(const std::string& path)
{
    mEntries.clear();
    mData.clear();
    mError.clear();

    std::FILE* input = std::fopen(path.c_str(), "rb");
    if (!input) {
        return fail("could not open " + path);
    }

    if (std::fseek(input, 0, SEEK_END) != 0) {
        std::fclose(input);
        return fail("could not determine size of " + path);
    }
    const long length = std::ftell(input);
    if (length < 0) {
        std::fclose(input);
        return fail("could not determine size of " + path);
    }
    mData.resize(static_cast<std::size_t>(length));
    std::rewind(input);
    const std::size_t bytesRead = std::fread(mData.data(), 1, mData.size(), input);
    std::fclose(input);
    if (bytesRead != mData.size()) {
        return fail("could not read " + path);
    }

    if (mData.size() < 0x34 || std::memcmp(mData.data(), "BANK4", 5) != 0) {
        return fail(path + " is not a BANK4 file");
    }

    constexpr std::size_t recordSize = 0x48;
    constexpr std::size_t firstRecord = 0x34;
    constexpr std::size_t nameOffset = 0x0c;
    constexpr std::size_t dataOffsetOffset = 0x2c;
    constexpr std::size_t dataSizeOffset = 0x30;
    constexpr std::size_t gainOffset = 0x34;
    constexpr std::size_t sampleRateOffset = 0x38;
    constexpr std::size_t bitsOffset = 0x3c;
    constexpr std::size_t channelsOffset = 0x40;

    std::size_t record = firstRecord;
    while (record + recordSize <= mData.size() && std::memcmp(mData.data() + record, "WAVEH", 5) == 0) {
        const std::string name = readName(mData, record + nameOffset);
        if (name.empty()) {
            return fail(path + " contains an unnamed WAVEH record");
        }

        Entry entry;
        entry.dataOffset = readU32(mData, record + dataOffsetOffset);
        entry.dataSize = readU32(mData, record + dataSizeOffset);
        entry.gain = readFloat(mData, record + gainOffset);
        entry.sampleRate = readU32(mData, record + sampleRateOffset);
        entry.bitsPerSample = static_cast<std::uint16_t>(readU32(mData, record + bitsOffset));
        entry.channels = static_cast<std::uint16_t>(readU32(mData, record + channelsOffset));

        if (entry.dataOffset >= mData.size() || entry.dataSize > mData.size() - entry.dataOffset) {
            return fail(path + " contains an out-of-range DATA record for " + name);
        }

        const std::size_t blockEnd = entry.dataOffset + entry.dataSize;
        // Each successive bank block carries another eight bytes of alignment
        // metadata before DATA. Keep the scan bounded so random PCM bytes are
        // never searched as a whole-file signature.
        const std::size_t markerEnd = std::min(blockEnd, entry.dataOffset + 1024);
        auto marker = std::search(mData.begin() + static_cast<std::ptrdiff_t>(entry.dataOffset),
                                  mData.begin() + static_cast<std::ptrdiff_t>(markerEnd),
                                  "DATA", "DATA" + 4);
        if (marker == mData.begin() + static_cast<std::ptrdiff_t>(markerEnd)) {
            return fail(path + " has no DATA marker for " + name);
        }

        entry.payloadOffset = static_cast<std::size_t>(std::distance(mData.begin(), marker)) + 4;
        if (entry.payloadOffset >= blockEnd) {
            return fail(path + " has an empty DATA payload for " + name);
        }
        entry.payloadSize = blockEnd - entry.payloadOffset;
        mEntries[name] = entry;
        record += recordSize;
    }

    if (mEntries.empty()) {
        return fail(path + " contains no WAVEH records");
    }

    return true;
}

bool BafBank::readWave(std::string_view name, BafWave& wave) const
{
    const auto found = mEntries.find(std::string(name));
    if (found == mEntries.end()) {
        return false;
    }

    const Entry& entry = found->second;
    if (entry.bitsPerSample != 16 || (entry.channels != 1 && entry.channels != 2) || entry.sampleRate == 0) {
        return false;
    }

    std::size_t sampleBytes = entry.payloadSize & ~static_cast<std::size_t>(1);
    sampleBytes -= sampleBytes % (sizeof(std::int16_t) * entry.channels);
    if (sampleBytes == 0) {
        return false;
    }

    wave.sampleRate = entry.sampleRate;
    wave.bitsPerSample = entry.bitsPerSample;
    wave.channels = entry.channels;
    wave.gain = entry.gain;
    wave.samples.resize(sampleBytes / sizeof(std::int16_t));

    for (std::size_t i = 0; i < wave.samples.size(); ++i) {
        wave.samples[i] = static_cast<std::int16_t>(readU16(mData, entry.payloadOffset + i * sizeof(std::int16_t)));
    }
    return true;
}
