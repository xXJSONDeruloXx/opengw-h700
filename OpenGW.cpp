#include "controls.hpp"
#include "game.hpp"
#include "scene.hpp"
#include "settings.hpp"
#include "blur.hpp"
#include "enemies.hpp"
#include "entity.hpp"
#include "metrics.hpp"
#include "particle.hpp"
#include "player.hpp"
#include "sincos.hpp"

#include <SDL2/SDL_opengl.h>

#include <SDL2/SDL.h>

#if defined(GW_USE_GL4ES)
#include <gl4esinit.h>
#endif

#include <cstdlib>
#include <cstdio>
#include <memory>

// declare image buffers
#ifdef __amigaos4__
// MiniGL / Warp3D requires power of two size
static constexpr int blurBufferWidth = 256;
static constexpr int blurBufferHeight = 256;
#else
static constexpr int blurBufferWidth = 500;
static constexpr int blurBufferHeight = 250;
#endif

static std::vector<ColorRGB> blurBuffer(blurBufferWidth * blurBufferHeight);

static SDL_Window* window;
static SDL_GLContext context;

static bool OGLCreate();
static void OGLDestroy();
static void OGLSize(int cx, int cy);

std::unique_ptr<scene> oglScene;

static bool oglInited = false;

// our OpenGL texture handles
static unsigned int texOffscreen;

static void createOffscreens();
static void drawOffscreens();
static void run();

#define CONTEXT_PRIMARY 0
#define CONTEXT_GLOW    1

static Uint32 lastTime;
static Uint32 fpsTime;
static int frameCount;
static int fps;

const Uint8* keyboardState;

// PortMaster's standard force-quit chord is Start + Back/Select. Track the
// instance ID as well as the button so a pair of controllers cannot
// accidentally form an exit chord together.
static constexpr SDL_JoystickID noExitButtonDevice = -1;
static SDL_JoystickID exitBackDevice = noExitButtonDevice;
static SDL_JoystickID exitStartDevice = noExitButtonDevice;

static double counterToMilliseconds(Uint64 counter)
{
    return 1000.0 * static_cast<double>(counter) /
           static_cast<double>(SDL_GetPerformanceFrequency());
}

static const char* gameModeName(game::GameMode mode)
{
    switch (mode) {
    case game::GAMEMODE_ATTRACT: return "attract";
    case game::GAMEMODE_CREDITED: return "credited";
    case game::GAMEMODE_CHOOSE_GAMETYPE: return "choose_gametype";
    case game::GAMEMODE_PLAYING: return "playing";
    case game::GAMEMODE_HIGHSCORES_CHECK: return "highscores_check";
    case game::GAMEMODE_HIGHSCORES: return "highscores";
    case game::GAMEMODE_GAMEOVER_TRANSITION: return "gameover_transition";
    case game::GAMEMODE_GAMEOVER: return "gameover";
    default: return "unknown";
    }
}

static int activeEnemyCount()
{
    if (!theGame || !theGame->mEnemies) {
        return 0;
    }

    int count = 0;
    for (int i = 0; i < NUM_ENEMIES; ++i) {
        if (theGame->mEnemies->mEnemies[i]->getState() != entity::ENTITY_STATE_INACTIVE) {
            ++count;
        }
    }
    return count;
}

static std::size_t activeParticleCount()
{
    std::size_t count = 0;
    for (const particle::PARTICLE& current: particle::mParticles) {
        if (current.timeToLive > 0) {
            ++count;
        }
    }
    return count;
}

static int activeMissileCount()
{
    if (!theGame) {
        return 0;
    }

    const player* currentPlayers[] = {
        theGame->getPlayer1(),
        theGame->getPlayer2(),
        theGame->getPlayer3(),
        theGame->getPlayer4()
    };

    int count = 0;
    for (const player* currentPlayer: currentPlayers) {
        if (!currentPlayer) {
            continue;
        }
        for (const entityPlayerMissile& missile: currentPlayer->missiles) {
            if (missile.getEnabled()) {
                ++count;
            }
        }
    }
    return count;
}

static void recordFrameMetrics(Uint64 frameMsStart,
                               Uint64 logicMsStart,
                               Uint64 renderMsStart,
                               Uint64 finished,
                               double eventMs,
                               double gameMs,
                               double logicTickMaxMs,
                               int logicTicks)
{
    if (!metrics::enabled()) {
        return;
    }

    const player* playerOne = theGame ? theGame->getPlayer1() : nullptr;
    metrics::frame(counterToMilliseconds(finished - frameMsStart),
                   counterToMilliseconds(renderMsStart - logicMsStart),
                   eventMs,
                   gameMs,
                   counterToMilliseconds(finished - renderMsStart),
                   logicTickMaxMs,
                   logicTicks,
                   theGame ? gameModeName(game::mGameMode) : "none",
                   theGame && game::mPaused,
                   activeEnemyCount(),
                   activeMissileCount(),
                   activeParticleCount(),
                   playerOne ? playerOne->mScore : 0,
                   playerOne ? playerOne->mMultiplier : 0);
}

static void clearExitChordDevice(SDL_JoystickID device)
{
    if (exitBackDevice == device) {
        exitBackDevice = noExitButtonDevice;
    }
    if (exitStartDevice == device) {
        exitStartDevice = noExitButtonDevice;
    }
}

static bool updateExitChord(const SDL_ControllerButtonEvent& button)
{
    if (button.button == SDL_CONTROLLER_BUTTON_BACK) {
        exitBackDevice = button.which;
    } else if (button.button == SDL_CONTROLLER_BUTTON_START) {
        exitStartDevice = button.which;
    } else {
        return false;
    }

    if (exitBackDevice != noExitButtonDevice && exitBackDevice == exitStartDevice) {
        printf("Exit requested by controller Start+Back (device %d)\n",
               static_cast<int>(button.which));
        return true;
    }
    return false;
}

static void recordControllerButton(const SDL_ControllerButtonEvent& button, const char* phase)
{
    if (!metrics::enabled()) {
        return;
    }

    const char* name = SDL_GameControllerGetStringForButton(
        static_cast<SDL_GameControllerButton>(button.button));
    metrics::eventf("controller_button", "phase=%s device=%d button=%s",
                    phase,
                    static_cast<int>(button.which),
                    name ? name : "unknown");
}

static bool handleEvents()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            printf("Quit\n");
            metrics::event("quit_event");
            return false;
        case SDL_KEYDOWN:
            if (e.key.keysym.sym == SDLK_ESCAPE) {
                printf("Exit requested by keyboard\n");
                metrics::event("exit_keyboard");
                return false;
            }
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_RESIZED) {
                OGLSize(e.window.data1, e.window.data2);
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            recordControllerButton(e.cbutton, "down");
            // PortMaster maps the handheld's select button to SDL back. Keep
            // it available to gameplay and use the standard Start+Back
            // force-quit chord instead. Face-button B remains available for
            // the game-type menu.
            if (updateExitChord(e.cbutton)) {
                return false;
            }
            break;
        case SDL_CONTROLLERBUTTONUP:
            recordControllerButton(e.cbutton, "up");
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK &&
                exitBackDevice == e.cbutton.which) {
                exitBackDevice = noExitButtonDevice;
            } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_START &&
                       exitStartDevice == e.cbutton.which) {
                exitStartDevice = noExitButtonDevice;
            }
            break;
        case SDL_CONTROLLERDEVICEADDED:
            theGame->mControls->handleGamepadAdded(e.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            clearExitChordDevice(e.cdevice.which);
            theGame->mControls->handleGamepadRemoved(e.cdevice.which);
            break;
        }
    }

    // Some muOS input paths can update the controller state without delivering
    // both button-down events in the same SDL event batch. Polling the held
    // state makes the chord reliable even when a button-down event is missed.
    if (theGame->mControls->isExitChordHeld()) {
        printf("Exit requested by held controller Start+Back chord\n");
        metrics::event("exit_controller_held", "chord=start+back");
        return false;
    }

    keyboardState = SDL_GetKeyboardState(nullptr);
    return true;
}

int main(int /*argc*/, char** /*argv*/)
{
    printf("SDL2_Init\n");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    metrics::initialize();

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);

    Uint32 flags = SDL_WINDOW_OPENGL;
    const char* fullscreen = std::getenv("GW_FULLSCREEN");
    if (fullscreen && fullscreen[0] == '1') {
        flags |= SDL_WINDOW_FULLSCREEN;
    }

    window = SDL_CreateWindow("Geometry Wars: OpenGW",
                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              settings::get().displayWidth, settings::get().displayHeight, flags);

    if (window) {
        srand(SDL_GetTicks());
        make_sin_cos_tables();
        oglScene = std::make_unique<scene>();

        if (OGLCreate()) {
            run();
        }
        OGLDestroy();

        oglScene.reset();

        SDL_DestroyWindow(window);
    } else {
        printf("Failed to create window: %s\n", SDL_GetError());
    }

    printf("SDL2_Quit\n");
    SDL_Quit();

    return 0;
}

static bool OGLCreate()
{
    context = SDL_GL_CreateContext(window);

    if (context == nullptr) {
        printf("SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        return false;
    }

    if (SDL_GL_MakeCurrent(window, context) != 0) {
        printf("SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
        return false;
    }

#if defined(GW_USE_GL4ES)
    // muOS's SDL2 Mali driver owns the GLES context. Bind GL4ES to its
    // context after creation instead of using the system shared object, whose
    // constructor runs before SDL and caches null GLES entry points.
    set_getprocaddress(SDL_GL_GetProcAddress);
    initialize_gl4es();
    fprintf(stderr, "GL4ES fixed-function context initialized\n");
#endif

    OGLSize(settings::get().displayWidth, settings::get().displayHeight);

    // GL4ES does not need the readback texture when glow is disabled. Avoid
    // allocating it on the baseline H700 path; the optional glow A/B path
    // creates it only when it will actually be drawn.
    if (settings::get().mEnableGlow) {
        createOffscreens();
    }

    if (SDL_GL_SetSwapInterval(0) != 0) {
        printf("SDL_GL_SetSwapInterval failed: %s\n", SDL_GetError());
    }

    fprintf(stderr, "OpenGW GL context active (%dx%d, glow=%s)\n",
            settings::get().displayWidth, settings::get().displayHeight,
            settings::get().mEnableGlow ? "on" : "off");

    oglInited = true;
    return true;
}

static void OGLDestroy()
{
    oglInited = false;

    SDL_GL_MakeCurrent(nullptr, nullptr);
    if (context) {
        SDL_GL_DeleteContext(context);
        context = nullptr;
    }
}

static void OGLSize(int cx, int cy)
{
    if (cy == 0) {
        return;
    }
    oglScene->size(cx, cy);
}

static void createOffscreens()
{
    std::vector<char> colorBits(blurBufferWidth * blurBufferHeight * 3);

    // texture creation..
    glGenTextures(1, &texOffscreen);
    glBindTexture(GL_TEXTURE_2D, texOffscreen);

    glTexImage2D(GL_TEXTURE_2D, 0, 3, blurBufferWidth, blurBufferHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, colorBits.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindTexture(GL_TEXTURE_2D, 0);
}

static void drawOffscreens()
{
    if (settings::get().mEnableGlow) {
        // Draw to the blur texture
        {
            glViewport(0, 0, blurBufferWidth, blurBufferHeight);

            oglScene->draw(scene::RENDERPASS_BLUR);

            // Transfer image to the blur texture
            glBindTexture(GL_TEXTURE_2D, texOffscreen);
            glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, blurBufferWidth, blurBufferHeight, 0);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    }

    // Draw the scene normally
    oglScene->draw(scene::RENDERPASS_PRIMARY);

    if (settings::get().mEnableGlow) {
        ////////////////////////////////////////////////
        // Do blur

        // Bind the blur texture and copy the screen bits to it
        glBindTexture(GL_TEXTURE_2D, texOffscreen);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, blurBuffer.data());

        const int blurRadius = (game::mGameMode == game::GAMEMODE_ATTRACT || game::mGameMode == game::GAMEMODE_CREDITED) ? 8 : 4;

        superFastBlur(blurBuffer.data(), blurBufferWidth, blurBufferHeight, blurRadius);
        superFastBlur(blurBuffer.data(), blurBufferWidth, blurBufferHeight, blurRadius);

        // Bind the blur result back to our texture
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, blurBufferWidth, blurBufferHeight, GL_RGB, GL_UNSIGNED_BYTE, blurBuffer.data());

        ////////////////////////////////////////////////
        // Draw the blur texture on top of the existing scene

        // Glowy blending effect
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);

        glEnable(GL_TEXTURE_2D);
        glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

        if (game::mGameMode == game::GAMEMODE_ATTRACT || game::mGameMode == game::GAMEMODE_CREDITED)
            glColor4f(1, 1, 1, 1);
        else
            glColor4f(1, 1, 1, 1);

        // Draw it on the screen
        glBegin(GL_QUADS);
        glTexCoord2d(0.0, 0.0);
        glVertex2d(-1.0, -1.0);
        glTexCoord2d(1.0, 0.0);
        glVertex2d(1.0, -1.0);
        glTexCoord2d(1.0, 1.0);
        glVertex2d(1.0, 1.0);
        glTexCoord2d(0.0, 1.0);
        glVertex2d(-1.0, 1.0);
        if (game::mGameMode == game::GAMEMODE_ATTRACT || game::mGameMode == game::GAMEMODE_CREDITED) {
            glTexCoord2d(0.0, 0.0);
            glVertex2d(-1.0, -1.0);
            glTexCoord2d(1.0, 0.0);
            glVertex2d(1.0, -1.0);
            glTexCoord2d(1.0, 1.0);
            glVertex2d(1.0, 1.0);
            glTexCoord2d(0.0, 1.0);
            glVertex2d(-1.0, 1.0);
        }
        glEnd();

        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
    }
}

static void updateFps(Uint32 now)
{
    ++frameCount;

    lastTime = now;

    if ((now - fpsTime) > 1000) {
        fpsTime = now;
        fps = (fps + frameCount) / 2;
        frameCount = 0;

        char buf[32];
        snprintf(buf, sizeof(buf), "OpenGW SDL2 - FPS %d", fps);
        SDL_SetWindowTitle(window, buf);
    }
}

static void run()
{
    if (!oglInited)
        return;

    constexpr Uint32 logicRate = 60;
    constexpr Uint32 logicPeriod = 1000 / logicRate;

    Uint32 lastLogicUpdate = SDL_GetTicks();

    bool running = true;

    while (running) {
        const Uint64 frameMsStart = SDL_GetPerformanceCounter();
        const Uint32 now = SDL_GetTicks();
        const Uint64 logicMsStart = SDL_GetPerformanceCounter();
        double eventMs = 0.0;
        double gameMs = 0.0;
        double logicTickMaxMs = 0.0;
        int logicTicks = 0;

        while ((now - lastLogicUpdate) > logicPeriod) {
            lastLogicUpdate += logicPeriod;
            const Uint64 logicTickStart = SDL_GetPerformanceCounter();
            const Uint64 eventStart = logicTickStart;
            if (!handleEvents()) {
                running = false;
            }
            const Uint64 gameStart = SDL_GetPerformanceCounter();
            eventMs += counterToMilliseconds(gameStart - eventStart);

            oglScene->run();
            const Uint64 logicTickFinished = SDL_GetPerformanceCounter();
            gameMs += counterToMilliseconds(logicTickFinished - gameStart);
            const double logicTickMs = counterToMilliseconds(logicTickFinished - logicTickStart);
            if (logicTickMs > logicTickMaxMs) {
                logicTickMaxMs = logicTickMs;
            }
            ++logicTicks;
        }

        const Uint64 renderMsStart = SDL_GetPerformanceCounter();
        drawOffscreens();

        SDL_GL_SwapWindow(window);
        const Uint64 finished = SDL_GetPerformanceCounter();
        updateFps(now);
        recordFrameMetrics(frameMsStart,
                           logicMsStart,
                           renderMsStart,
                           finished,
                           eventMs,
                           gameMs,
                           logicTickMaxMs,
                           logicTicks);
    }
}
