#include "controls.hpp"

#include <SDL2/SDL_gamecontroller.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

extern const Uint8* keyboardState;

constexpr float AXIS_MAX = 32768.0f;
constexpr float CLAMPVALUE = 0.3f;

namespace
{
bool isControllerOpen(SDL_GameController* const* controllers, int count, SDL_JoystickID instanceId)
{
    for (int i = 0; i < count; ++i) {
        if (controllers[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controllers[i])) == instanceId) {
            return true;
        }
    }
    return false;
}

Point3d applyRadialDeadzone(float x, float y)
{
    const float magnitude = std::sqrt((x * x) + (y * y));
    if (magnitude <= CLAMPVALUE) {
        return Point3d(0, 0, 0);
    }

    // Rescale the usable range so the controller still reaches full speed
    // after the deadzone. This matches the normalized two-stick input model
    // exposed by the original XInput path more closely than per-axis clipping.
    const float scaledMagnitude = std::min(1.0f,
                                           (magnitude - CLAMPVALUE) / (1.0f - CLAMPVALUE));
    const float scale = scaledMagnitude / magnitude;
    return Point3d(x * scale, y * scale, 0);
}

float readAxisOrButtons(SDL_GameController* controller,
                        SDL_GameControllerAxis axis,
                        SDL_GameControllerButton positiveButton,
                        SDL_GameControllerButton negativeButton,
                        float axisSign)
{
    if (SDL_GameControllerHasAxis(controller, axis)) {
        return axisSign * SDL_GameControllerGetAxis(controller, axis) / AXIS_MAX;
    }

    const float positive = SDL_GameControllerGetButton(controller, positiveButton) ? 1.0f : 0.0f;
    const float negative = SDL_GameControllerGetButton(controller, negativeButton) ? 1.0f : 0.0f;
    return positive - negative;
}

float readAxisAndButtons(SDL_GameController* controller,
                         SDL_GameControllerAxis axis,
                         SDL_GameControllerButton positiveButton,
                         SDL_GameControllerButton negativeButton,
                         float axisSign)
{
    const float axisValue = SDL_GameControllerHasAxis(controller, axis)
                                ? axisSign * SDL_GameControllerGetAxis(controller, axis) / AXIS_MAX
                                : 0.0f;
    const float positive = SDL_GameControllerGetButton(controller, positiveButton) ? 1.0f : 0.0f;
    const float negative = SDL_GameControllerGetButton(controller, negativeButton) ? 1.0f : 0.0f;
    return std::clamp(axisValue + positive - negative, -1.0f, 1.0f);
}
} // namespace

controls::controls()
{
    scanForGamepads();
}

controls::~controls()
{
    for (auto& pad: mGamepads) {
        if (pad) {
            SDL_GameControllerClose(pad);
            pad = nullptr;
        }
    }
    mNumGamepads = 0;
}

void controls::scanForGamepads()
{
    const int count = SDL_NumJoysticks();
    if (count < 0) {
        printf("SDL_NumJoysticks() failed: %s\n", SDL_GetError());
        return;
    }

    fprintf(stderr, "SDL2 input: %d joystick(s) detected\n", count);
    for (int device = 0; device < count && mNumGamepads < MAX_GAMEPADS; ++device) {
        if (!SDL_IsGameController(device)) {
            continue;
        }

        const SDL_JoystickID instanceId = SDL_JoystickGetDeviceInstanceID(device);
        if (isControllerOpen(mGamepads, MAX_GAMEPADS, instanceId)) {
            continue;
        }

        for (int slot = 0; slot < MAX_GAMEPADS; ++slot) {
            if (!mGamepads[slot]) {
                mGamepads[slot] = SDL_GameControllerOpen(device);
                if (mGamepads[slot]) {
                    ++mNumGamepads;
                    const char* name = SDL_GameControllerName(mGamepads[slot]);
                    fprintf(stderr, "SDL2 input: controller %d opened (%s)\n", slot,
                            name ? name : "unnamed");
                    fprintf(stderr,
                            "SDL2 input: controller %d axes left=%d/%d right=%d/%d\n",
                            slot,
                            SDL_GameControllerHasAxis(mGamepads[slot], SDL_CONTROLLER_AXIS_LEFTX),
                            SDL_GameControllerHasAxis(mGamepads[slot], SDL_CONTROLLER_AXIS_LEFTY),
                            SDL_GameControllerHasAxis(mGamepads[slot], SDL_CONTROLLER_AXIS_RIGHTX),
                            SDL_GameControllerHasAxis(mGamepads[slot], SDL_CONTROLLER_AXIS_RIGHTY));
                } else {
                    printf("Failed to open gamepad %d: %s\n", device, SDL_GetError());
                }
                break;
            }
        }
    }
    fprintf(stderr, "SDL2 input: %d controller(s) opened\n", mNumGamepads);
}

void controls::handleGamepadAdded(SDL_JoystickID /*instanceId*/)
{
    // SDL2's added event carries an instance ID rather than a device index.
    // Rescanning keeps the same path correct for the built-in controller and
    // any later USB/Bluetooth controller.
    scanForGamepads();
}

void controls::handleGamepadRemoved(SDL_JoystickID instanceId)
{
    for (int slot = 0; slot < MAX_GAMEPADS; ++slot) {
        SDL_GameController* pad = mGamepads[slot];
        if (pad && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) == instanceId) {
            fprintf(stderr, "SDL2 input: controller %d disconnected\n", slot);
            SDL_GameControllerClose(pad);
            mGamepads[slot] = nullptr;
            --mNumGamepads;
            break;
        }
    }
}

Point3d controls::getLeftStick(int player)
{
    return readKeyboardLeftStick(player) + readGamepadLeftStick(player);
}

Point3d controls::getRightStick(int player)
{
    return readKeyboardRightStick(player) + readGamepadRightStick(player);
}

bool controls::getTriggerButton(int player)
{
    return readKeyboardTrigger(player) || readGamepadTrigger(player);
}

bool controls::getStartButton(int player)
{
    return readKeyboardStart(player) || readGamepadStart(player);
}

bool controls::getBackButton(int player)
{
    return readKeyboardBack(player) || readGamepadBack(player);
}

bool controls::getPauseButton(int player)
{
    return readKeyboardPause(player) || readGamepadPause(player);
}

bool controls::isExitChordHeld() const
{
    for (SDL_GameController* controller: mGamepads) {
        if (controller &&
            SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_START) &&
            SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_BACK)) {
            return true;
        }
    }
    return false;
}

Point3d controls::readKeyboardLeftStick(int /*player*/)
{
    if (!keyboardState) {
        return Point3d(0, 0, 0);
    }
    const int x = (keyboardState[SDL_SCANCODE_W] ? 1 : 0) - (keyboardState[SDL_SCANCODE_S] ? 1 : 0);
    const int y = (keyboardState[SDL_SCANCODE_A] ? 1 : 0) - (keyboardState[SDL_SCANCODE_D] ? 1 : 0);
    return Point3d(x, y, 0);
}

Point3d controls::readKeyboardRightStick(int /*player*/)
{
    if (!keyboardState) {
        return Point3d(0, 0, 0);
    }
    const int x = (keyboardState[SDL_SCANCODE_UP] ? 1 : 0) - (keyboardState[SDL_SCANCODE_DOWN] ? 1 : 0);
    const int y = (keyboardState[SDL_SCANCODE_LEFT] ? 1 : 0) - (keyboardState[SDL_SCANCODE_RIGHT] ? 1 : 0);
    return Point3d(x, y, 0);
}

bool controls::readKeyboardTrigger(int /*player*/)
{
    return keyboardState && keyboardState[SDL_SCANCODE_SPACE];
}

bool controls::readKeyboardStart(int player)
{
    if (!keyboardState) {
        return false;
    }
    switch (player) {
    case 0: return keyboardState[SDL_SCANCODE_1];
    case 1: return keyboardState[SDL_SCANCODE_2];
    case 2: return keyboardState[SDL_SCANCODE_3];
    case 3: return keyboardState[SDL_SCANCODE_4];
    default: return false;
    }
}

bool controls::readKeyboardBack(int /*player*/)
{
    return keyboardState && keyboardState[SDL_SCANCODE_BACKSPACE];
}

bool controls::readKeyboardPause(int /*player*/)
{
    return keyboardState && keyboardState[SDL_SCANCODE_P];
}

Point3d controls::readGamepadLeftStick(int player)
{
    if (player < 0 || player >= MAX_GAMEPADS || !mGamepads[player]) {
        return Point3d(0, 0, 0);
    }
    // muOS exposes the RG28XX analog stick and D-pad as separate controls on
    // the same SDL controller. Combine them instead of treating the D-pad as
    // a fallback that is ignored whenever the analog axis is present.
    const float x = readAxisAndButtons(mGamepads[player], SDL_CONTROLLER_AXIS_LEFTY,
                                       SDL_CONTROLLER_BUTTON_DPAD_UP,
                                       SDL_CONTROLLER_BUTTON_DPAD_DOWN, -1.0f);
    const float y = readAxisAndButtons(mGamepads[player], SDL_CONTROLLER_AXIS_LEFTX,
                                       SDL_CONTROLLER_BUTTON_DPAD_LEFT,
                                       SDL_CONTROLLER_BUTTON_DPAD_RIGHT, -1.0f);
    return applyRadialDeadzone(x, y);
}

Point3d controls::readGamepadRightStick(int player)
{
    if (player < 0 || player >= MAX_GAMEPADS || !mGamepads[player]) {
        return Point3d(0, 0, 0);
    }
    // Handhelds without a second analog stick can still play the twin-stick
    // game: use the Nintendo-layout face buttons as a digital firing stick
    // only when the controller mapping does not provide right-stick axes.
    // A/B retain their menu meanings because this path is sampled only during
    // gameplay: X is north, A east, B south, and Y west.
    const float x = readAxisOrButtons(mGamepads[player], SDL_CONTROLLER_AXIS_RIGHTY,
                                      SDL_CONTROLLER_BUTTON_X,
                                      SDL_CONTROLLER_BUTTON_B, -1.0f);
    const float y = readAxisOrButtons(mGamepads[player], SDL_CONTROLLER_AXIS_RIGHTX,
                                      SDL_CONTROLLER_BUTTON_Y,
                                      SDL_CONTROLLER_BUTTON_A, -1.0f);
    return applyRadialDeadzone(x, y);
}

bool controls::readGamepadTrigger(int player)
{
    if (player < 0 || player >= MAX_GAMEPADS || !mGamepads[player]) {
        return false;
    }
    return SDL_GameControllerGetAxis(mGamepads[player], SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > AXIS_MAX * CLAMPVALUE;
}

bool controls::readGamepadStart(int player)
{
    return player >= 0 && player < MAX_GAMEPADS && mGamepads[player] &&
           SDL_GameControllerGetButton(mGamepads[player], SDL_CONTROLLER_BUTTON_A);
}

bool controls::readGamepadBack(int player)
{
    return player >= 0 && player < MAX_GAMEPADS && mGamepads[player] &&
           SDL_GameControllerGetButton(mGamepads[player], SDL_CONTROLLER_BUTTON_B);
}

bool controls::readGamepadPause(int player)
{
    return player >= 0 && player < MAX_GAMEPADS && mGamepads[player] &&
           SDL_GameControllerGetButton(mGamepads[player], SDL_CONTROLLER_BUTTON_START);
}
