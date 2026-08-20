#pragma once

#include "baf.hpp"

#include <SDL2/SDL.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

class sound
{
  public:
    sound();
    ~sound();

    bool loadBankTrack(const BafBank& bank, std::string_view name, std::size_t track, float volume, bool loop = false);
    void playTrack(std::size_t track);
    void stopTrack(std::size_t track);
    void stopAllTracks();
    void stopAllTracksBut(std::size_t track);
    int playTrackGroup(std::size_t trackFirst, std::size_t trackLast);
    void pauseTrack(std::size_t track);
    void unpauseTrack(std::size_t track);
    void pauseAllTracks();
    void unpauseAllTracks();
    void pauseAllTracksBut(std::size_t track);
    bool isTrackPlaying(std::size_t track);

    void startSound();
    void stopSound();

    void setTrackSpeed(std::size_t track, double speed);

  private:
    static void audioCallback(void* userdata, Uint8* stream, int len);
    void fillBuffer(Uint8* stream, int len);
    static std::vector<Sint16> convertToOutput(const BafWave& wave);

    struct TRACK
    {
        std::vector<Sint16> data;
        bool loop = false;
        bool playing = false;
        bool paused = false;
        float vol = 0.0f;
        double speed = 1.0;
        double pos = 0.0;
    };

    static constexpr int OUTPUT_RATE = 44100;
    static constexpr int OUTPUT_CHANNELS = 2;
    static constexpr std::size_t NUM_TRACKS = 200;

    std::vector<TRACK> mTracks;
    std::vector<float> mLeftSamples;
    std::vector<float> mRightSamples;
    SDL_AudioDeviceID mDevice { 0 };
};
