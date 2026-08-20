#include "metrics.hpp"

#include <SDL2/SDL.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
bool initialized = false;
bool active = false;
Uint64 startCounter = 0;
Uint64 reportCounter = 0;
std::vector<double> frameSamples;
std::vector<double> logicSamples;
std::vector<double> eventSamples;
std::vector<double> gameSamples;
std::vector<double> renderSamples;
std::vector<double> logicTickMaxSamples;
std::vector<double> logicTickCountSamples;

double counterToMilliseconds(Uint64 counter)
{
    return 1000.0 * static_cast<double>(counter) /
           static_cast<double>(SDL_GetPerformanceFrequency());
}

double elapsedMilliseconds()
{
    return counterToMilliseconds(SDL_GetPerformanceCounter() - startCounter);
}

double average(const std::vector<double>& samples)
{
    if (samples.empty()) {
        return 0.0;
    }

    double total = 0.0;
    for (const double sample: samples) {
        total += sample;
    }
    return total / static_cast<double>(samples.size());
}

double percentile(const std::vector<double>& samples, double fraction)
{
    if (samples.empty()) {
        return 0.0;
    }

    std::vector<double> sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    const std::size_t index = std::min(sorted.size() - 1,
                                       static_cast<std::size_t>(fraction * sorted.size()));
    return sorted[index];
}

void resetSamples()
{
    frameSamples.clear();
    logicSamples.clear();
    eventSamples.clear();
    gameSamples.clear();
    renderSamples.clear();
    logicTickMaxSamples.clear();
    logicTickCountSamples.clear();
}
} // namespace

namespace metrics
{
void initialize()
{
    if (initialized) {
        return;
    }

    initialized = true;
    const char* setting = std::getenv("GW_METRICS");
    active = setting && setting[0] == '1';
    if (!active) {
        return;
    }

    startCounter = SDL_GetPerformanceCounter();
    reportCounter = startCounter;
    std::fprintf(stderr, "[metrics t=0] enabled interval=1000ms\n");
    std::fflush(stderr);
}

bool enabled()
{
    if (!initialized) {
        initialize();
    }
    return active;
}

void event(const char* name, const char* detail)
{
    if (!enabled()) {
        return;
    }

    if (detail && detail[0] != '\0') {
        std::fprintf(stderr, "[metrics t=%.0f] event=%s %s\n", elapsedMilliseconds(), name, detail);
    } else {
        std::fprintf(stderr, "[metrics t=%.0f] event=%s\n", elapsedMilliseconds(), name);
    }
    std::fflush(stderr);
}

void eventf(const char* name, const char* format, ...)
{
    if (!enabled()) {
        return;
    }

    char detail[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(detail, sizeof(detail), format, args);
    va_end(args);
    event(name, detail);
}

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
           int multiplier)
{
    if (!enabled()) {
        return;
    }

    frameSamples.push_back(frameMs);
    logicSamples.push_back(logicMs);
    eventSamples.push_back(eventMs);
    gameSamples.push_back(gameMs);
    renderSamples.push_back(renderMs);
    logicTickMaxSamples.push_back(logicTickMaxMs);
    logicTickCountSamples.push_back(static_cast<double>(logicTicks));

    const Uint64 now = SDL_GetPerformanceCounter();
    const double intervalMs = counterToMilliseconds(now - reportCounter);
    if (intervalMs < 1000.0 || frameSamples.empty()) {
        return;
    }

    const double fps = 1000.0 * static_cast<double>(frameSamples.size()) / intervalMs;
    std::fprintf(stderr,
                 "[metrics t=%.0f] frame fps=%.2f frame_ms_avg=%.3f frame_ms_p95=%.3f "
                 "frame_ms_max=%.3f logic_ms_avg=%.3f event_ms_avg=%.3f "
                 "game_ms_avg=%.3f render_ms_avg=%.3f logic_ticks_avg=%.2f "
                 "logic_ticks_max=%.0f logic_tick_ms_max=%.3f mode=%s paused=%d "
                 "enemies=%d missiles=%d particles=%zu score=%d multiplier=%d\n",
                 elapsedMilliseconds(),
                 fps,
                 average(frameSamples),
                 percentile(frameSamples, .95),
                 *std::max_element(frameSamples.begin(), frameSamples.end()),
                 average(logicSamples),
                 average(eventSamples),
                 average(gameSamples),
                 average(renderSamples),
                 average(logicTickCountSamples),
                 *std::max_element(logicTickCountSamples.begin(), logicTickCountSamples.end()),
                 *std::max_element(logicTickMaxSamples.begin(), logicTickMaxSamples.end()),
                 mode,
                 paused ? 1 : 0,
                 activeEnemies,
                 activeMissiles,
                 activeParticles,
                 score,
                 multiplier);
    std::fflush(stderr);

    reportCounter = now;
    resetSamples();
}
} // namespace metrics
