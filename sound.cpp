#include "sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

sound::sound()
{
    mTracks.resize(NUM_TRACKS);

    if (const char* disabled = std::getenv("GW_AUDIO"); disabled && disabled[0] == '0') {
        fprintf(stderr, "SDL2 audio disabled by GW_AUDIO=0\n");
        return;
    }

    SDL_AudioSpec desired {};
    desired.freq = OUTPUT_RATE;
    desired.format = AUDIO_S16SYS;
    desired.channels = OUTPUT_CHANNELS;
    desired.samples = 1024;
    desired.callback = &sound::audioCallback;
    desired.userdata = this;

    SDL_AudioSpec obtained {};
    mDevice = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (!mDevice) {
        fprintf(stderr, "SDL_OpenAudioDevice() failed: %s\n", SDL_GetError());
    } else if (obtained.freq != OUTPUT_RATE || obtained.format != AUDIO_S16SYS || obtained.channels != OUTPUT_CHANNELS) {
        fprintf(stderr, "Unexpected audio format: %d Hz, 0x%x, %u channels\n",
                obtained.freq, obtained.format, obtained.channels);
        SDL_CloseAudioDevice(mDevice);
        mDevice = 0;
    } else {
        fprintf(stderr, "SDL2 audio ready: %d Hz, %u channels\n", obtained.freq, obtained.channels);
    }
}

sound::~sound()
{
    stopSound();
    stopAllTracks();
    if (mDevice) {
        SDL_CloseAudioDevice(mDevice);
        mDevice = 0;
    }
}

void sound::audioCallback(void* userdata, Uint8* stream, int len)
{
    static_cast<sound*>(userdata)->fillBuffer(stream, len);
}

void sound::fillBuffer(Uint8* stream, int len)
{
    auto* output = reinterpret_cast<Sint16*>(stream);
    const std::size_t frames = static_cast<std::size_t>(len) / (sizeof(Sint16) * OUTPUT_CHANNELS);
    if (frames > mLeftSamples.size()) {
        mLeftSamples.resize(frames);
        mRightSamples.resize(frames);
    }
    std::fill_n(mLeftSamples.begin(), static_cast<std::ptrdiff_t>(frames), 0.0f);
    std::fill_n(mRightSamples.begin(), static_cast<std::ptrdiff_t>(frames), 0.0f);

    for (TRACK& track: mTracks) {
        if (!track.playing || track.paused || track.data.size() < OUTPUT_CHANNELS) {
            continue;
        }

        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (track.pos < 0.0) {
                track.pos = 0.0;
            }
            std::size_t sample = static_cast<std::size_t>(track.pos);
            if (sample + 1 >= track.data.size()) {
                if (track.loop) {
                    track.pos = 0.0;
                    sample = 0;
                } else {
                    track.pos = 0.0;
                    track.playing = false;
                    break;
                }
            }

            mLeftSamples[frame] += static_cast<float>(track.data[sample]) * track.vol;
            mRightSamples[frame] += static_cast<float>(track.data[sample + 1]) * track.vol;
            track.pos += static_cast<double>(OUTPUT_CHANNELS) * track.speed;
        }
    }

    for (std::size_t frame = 0, sample = 0; frame < frames; ++frame) {
        const auto clamp = [](float value) {
            return std::max(-32768.0f, std::min(32767.0f, value));
        };
        output[sample++] = static_cast<Sint16>(clamp(mLeftSamples[frame]));
        output[sample++] = static_cast<Sint16>(clamp(mRightSamples[frame]));
    }
}

std::vector<Sint16> sound::convertToOutput(const BafWave& wave)
{
    const std::size_t sourceChannels = wave.channels;
    const std::size_t sourceFrames = wave.samples.size() / sourceChannels;
    const std::size_t outputFrames = static_cast<std::size_t>(
        std::ceil(static_cast<double>(sourceFrames) * OUTPUT_RATE / wave.sampleRate));
    std::vector<Sint16> output(outputFrames * OUTPUT_CHANNELS);

    for (std::size_t frame = 0; frame < outputFrames; ++frame) {
        const double sourcePosition = static_cast<double>(frame) * wave.sampleRate / OUTPUT_RATE;
        const std::size_t sourceFrame = std::min(static_cast<std::size_t>(sourcePosition), sourceFrames - 1);
        const double fraction = sourcePosition - sourceFrame;
        const std::size_t nextFrame = std::min(sourceFrame + 1, sourceFrames - 1);

        for (std::size_t channel = 0; channel < OUTPUT_CHANNELS; ++channel) {
            const std::size_t sourceChannel = sourceChannels == 1 ? 0 : channel;
            const auto first = wave.samples[sourceFrame * sourceChannels + sourceChannel];
            const auto second = wave.samples[nextFrame * sourceChannels + sourceChannel];
            const double value = static_cast<double>(first) + (static_cast<double>(second) - first) * fraction;
            output[frame * OUTPUT_CHANNELS + channel] = static_cast<Sint16>(
                std::max(-32768.0, std::min(32767.0, value)));
        }
    }
    return output;
}

bool sound::loadBankTrack(const BafBank& bank, std::string_view name, std::size_t track, float volume, bool loop)
{
    if (track >= mTracks.size()) {
        fprintf(stderr, "Audio track index out of range: %zu\n", track);
        return false;
    }

    BafWave wave;
    if (!bank.readWave(name, wave)) {
        fprintf(stderr, "Missing or unsupported BAF wave: %.*s\n", static_cast<int>(name.size()), name.data());
        return false;
    }

    TRACK& destination = mTracks[track];
    destination.data = convertToOutput(wave);
    destination.loop = loop;
    destination.vol = volume * wave.gain;
    destination.pos = 0.0;
    destination.playing = false;
    destination.paused = false;
    return true;
}

void sound::startSound()
{
    if (mDevice) {
        SDL_PauseAudioDevice(mDevice, 0);
    }
}

void sound::stopSound()
{
    if (mDevice) {
        SDL_PauseAudioDevice(mDevice, 1);
    }
}

void sound::playTrack(std::size_t track)
{
    if (track < mTracks.size() && !mTracks[track].data.empty()) {
        mTracks[track].pos = 0.0;
        mTracks[track].playing = true;
    }
}

void sound::stopTrack(std::size_t track)
{
    if (track < mTracks.size()) {
        mTracks[track].pos = 0.0;
        mTracks[track].playing = false;
    }
}

void sound::stopAllTracks()
{
    for (TRACK& track: mTracks) {
        track.pos = 0.0;
        track.playing = false;
    }
}

void sound::stopAllTracksBut(std::size_t track)
{
    for (std::size_t i = 0; i < mTracks.size(); ++i) {
        if (i != track) {
            stopTrack(i);
        }
    }
}

int sound::playTrackGroup(std::size_t trackFirst, std::size_t trackLast)
{
    if (trackFirst >= mTracks.size()) {
        return static_cast<int>(trackFirst);
    }
    trackLast = std::min(trackLast, mTracks.size() - 1);
    for (std::size_t i = trackFirst; i <= trackLast; ++i) {
        if (!isTrackPlaying(i)) {
            playTrack(i);
            return static_cast<int>(i);
        }
    }
    playTrack(trackFirst);
    return static_cast<int>(trackFirst);
}

void sound::pauseTrack(std::size_t track)
{
    if (track < mTracks.size()) {
        mTracks[track].paused = true;
    }
}

void sound::unpauseTrack(std::size_t track)
{
    if (track < mTracks.size()) {
        mTracks[track].paused = false;
    }
}

void sound::pauseAllTracks()
{
    for (TRACK& track: mTracks) {
        track.paused = true;
    }
}

void sound::unpauseAllTracks()
{
    for (TRACK& track: mTracks) {
        track.paused = false;
    }
}

void sound::pauseAllTracksBut(std::size_t track)
{
    for (std::size_t i = 0; i < mTracks.size(); ++i) {
        if (i != track) {
            mTracks[i].paused = true;
        }
    }
}

bool sound::isTrackPlaying(std::size_t track)
{
    return track < mTracks.size() && mTracks[track].playing;
}

void sound::setTrackSpeed(std::size_t track, double speed)
{
    if (track < mTracks.size()) {
        mTracks[track].speed = std::max(0.01, speed);
    }
}
