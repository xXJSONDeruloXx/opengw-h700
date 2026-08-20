#include "settings.hpp"

#include <cstdlib>
#include <memory>

static std::unique_ptr<settings> instance;

const settings& settings::get()
{
    if (!instance) {
        instance = std::make_unique<settings>();
    }

    return *instance;
}

settings::settings()
{
    mCreditsPerGame = false; // false = Freeplay

    // H700 baseline: keep the expensive readback/CPU blur opt-in until the
    // native renderer has proven its frame time on the actual device.
    mEnableGlow = false;

    mGridSmoothing = false;
    mParticleSmoothing = false;
    mEnemySmoothing = false;
    mPlayerSmoothing = true;
    mStarSmoothing = true;

    mAttractors = 32;
    mParticles = 1200;

    mGridPasses = 2;

    displayWidth = 640;
    displayHeight = 480;

    if (const char* value = std::getenv("GW_GLOW")) {
        mEnableGlow = value[0] == '1';
    }
    if (const char* value = std::getenv("GW_PARTICLES")) {
        const long requested = std::strtol(value, nullptr, 10);
        if (requested > 0 && requested <= 10000) {
            mParticles = static_cast<int>(requested);
        }
    }
}
