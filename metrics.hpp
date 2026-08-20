#pragma once

#include <cstddef>

namespace metrics
{
void initialize();
bool enabled();

void event(const char* name, const char* detail = nullptr);
void eventf(const char* name, const char* format, ...);

void frame(double frameMs,
           double logicMs,
           double eventMs,
           double gameMs,
           double renderMs,
           double logicTickMaxMs,
           int logicTicks,
           const char* mode,
           bool paused,
           int activeEnemies,
           int activeMissiles,
           std::size_t activeParticles,
           int score,
           int multiplier);
}
