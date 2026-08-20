#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct BafWave
{
    std::uint32_t sampleRate { 0 };
    std::uint16_t bitsPerSample { 0 };
    std::uint16_t channels { 0 };
    float gain { 1.0f };
    std::vector<std::int16_t> samples;
};

// Minimal reader for the BANK4/WAVEH/DATA files shipped with Geometry Wars.
// The bank stores signed little-endian PCM and keeps a small DATA marker and
// alignment prefix in front of each payload.
class BafBank
{
  public:
    bool load(const std::string& path);
    bool readWave(std::string_view name, BafWave& wave) const;

    std::size_t waveCount() const { return mEntries.size(); }
    const std::string& error() const { return mError; }

  private:
    struct Entry
    {
        std::size_t dataOffset { 0 };
        std::size_t dataSize { 0 };
        std::size_t payloadOffset { 0 };
        std::size_t payloadSize { 0 };
        std::uint32_t sampleRate { 0 };
        std::uint16_t bitsPerSample { 0 };
        std::uint16_t channels { 0 };
        float gain { 1.0f };
    };

    bool fail(const std::string& message);

    std::vector<std::uint8_t> mData;
    std::unordered_map<std::string, Entry> mEntries;
    std::string mError;
};
