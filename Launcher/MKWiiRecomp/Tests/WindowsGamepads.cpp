#include "windows_gamepads.h"
#include "runtime_config.h"
#include "mkwii_shortcuts.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
std::array<XINPUT_STATE, XUSER_MAX_COUNT> states{};
std::array<bool, XUSER_MAX_COUNT> connected{};
std::array<XINPUT_VIBRATION, XUSER_MAX_COUNT> motors{};
unsigned reads = 0;

void Check(bool passed, const char* message) {
    if (passed) return;
    std::fprintf(stderr, "FAIL: %s (%s)\n", message, SDL_GetError());
    std::exit(1);
}

SDL_JoystickID OnlyPad() {
    int count = 0;
    auto* ids = SDL_GetGamepads(&count);
    Check(ids && count == 1, "exactly one visible controller");
    const auto id = ids[0];
    SDL_free(ids);
    return id;
}

SDL_JoystickID ConnectNative() {
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.name = "SDL-discovered handheld";
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    return SDL_AttachVirtualJoystick(&desc);
}
}

// Stand in only for the Windows API boundary. Enumeration, virtual device
// callbacks, the mapping and the input events use the shipped SDL DLL.
extern "C" DWORD WINAPI XInputGetState(DWORD index, XINPUT_STATE* state) {
    ++reads;
    if (!connected.at(index)) return ERROR_DEVICE_NOT_CONNECTED;
    *state = states.at(index);
    return ERROR_SUCCESS;
}

extern "C" DWORD WINAPI XInputSetState(DWORD index, XINPUT_VIBRATION* vibration) {
    motors.at(index) = *vibration;
    return ERROR_SUCCESS;
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--reload") {
        Check(RuntimeConfigFile::Get().windowsRawInput.value_or(false), "raw input persisted");
        Check(RuntimeConfigFile::SetWindowsRawInput(false), "restore automatic mode");
        std::puts("Windows gamepad mode survived a fresh process.");
        return 0;
    }
    Check(!RuntimeConfigFile::Get().windowsRawInput.value_or(false), "old profiles keep default input");
    Check(RuntimeConfigFile::SetWindowsRawInput(true), "save alternate backend");
    // Isolate this process from any real controllers plugged into the test PC.
    for (const auto* hint : {SDL_HINT_XINPUT_ENABLED, SDL_HINT_JOYSTICK_HIDAPI,
                             SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_JOYSTICK_RAWINPUT,
                             SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_GAMEINPUT}) {
        SDL_SetHintWithPriority(hint, "0", SDL_HINT_OVERRIDE);
    }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    Check(SDL_Init(SDL_INIT_GAMEPAD), "initialize SDL");
    WindowsGamepads::XInputFallback fallback;
    connected[3] = true;
    fallback.Refresh(true);
    Check(!SDL_HasGamepad() && reads == 0, "respect disabled XInput");
    SDL_SetHintWithPriority(SDL_HINT_XINPUT_ENABLED, "1", SDL_HINT_OVERRIDE);
    fallback.Refresh(true);
    auto id = OnlyPad();
    Check(fallback.Owns(id), "discover XInput slot four without a native pad");
    auto* pad = SDL_OpenGamepad(id);
    Check(pad && SDL_GetGamepadPlayerIndex(pad) == 0, "nonzero Windows slot reaches Player 1");
    SDL_UpdateGamepads();
    Check(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) == 0, "neutral trigger");
    auto& input = states[3].Gamepad;
    input.wButtons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_DPAD_UP |
                     XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER |
                     XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    input.sThumbLX = -21000;
    input.sThumbLY = 32767;
    input.sThumbRX = 14000;
    input.sThumbRY = -32768;
    input.bLeftTrigger = 255;
    input.bRightTrigger = 64;
    SDL_UpdateGamepads();
    for (auto button : {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_DPAD_UP,
                        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}) {
        Check(SDL_GetGamepadButton(pad, button), "acceleration, pause, D-pad and shoulders");
    }
    Check(!SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST), "brake stays released");
    Check(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) == -21000 &&
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) == -32768 &&
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) == 14000 &&
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY) == 32767, "stick directions and endpoints");
    Check(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) == 32767 &&
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000 &&
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < 8300, "independent analog triggers");
    MKWiiMenu::Shortcuts shortcuts;
    SDL_Event event;
    int toggles = 0;
    while (SDL_PollEvent(&event)) {
        if (shortcuts.Handle(event, true, true) == MKWiiMenu::ShortcutEvent::Toggle) ++toggles;
    }
    Check(toggles == 1, "L3 + R3 reaches the menu exactly once");
    Check(SDL_RumbleGamepad(pad, 111, 222, 500) && motors[3].wLeftMotorSpeed == 111 &&
          motors[3].wRightMotorSpeed == 222, "rumble follows the Windows slot");
    input = {};
    SDL_UpdateGamepads();
    Check(!SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) &&
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) == 0, "release without a packet counter change");
    connected[3] = false;
    SDL_UpdateGamepads();
    fallback.Refresh(false);
    Check(!SDL_HasGamepad() && !SDL_GamepadConnected(pad), "disconnect removes fallback");
    Check(motors[3].wLeftMotorSpeed == 0 && motors[3].wRightMotorSpeed == 0, "stop rumble on detach");
    SDL_CloseGamepad(pad);
    connected[1] = true;
    fallback.Refresh(true);
    pad = SDL_OpenGamepad(OnlyPad());
    Check(pad && SDL_GetGamepadID(pad) != id, "reconnect on a different slot");
    const auto nativeId = ConnectNative();
    auto* native = SDL_OpenGamepad(nativeId);
    Check(native && SDL_SetGamepadPlayerIndex(native, 2), "native controller on Player 3");
    const auto beforeNative = reads;
    fallback.Refresh(true);
    Check(OnlyPad() == nativeId && reads == beforeNative, "native takeover without duplicate input");
    SDL_CloseGamepad(pad);
    Check(!WindowsGamepads::AssignSinglePad(true) && SDL_GetGamepadPlayerIndex(native) == 2,
          "reserved Player 1 is preserved");
    Check(WindowsGamepads::AssignSinglePad(false) && SDL_GetGamepadPlayerIndex(native) == 0,
          "promote lone native pad without saving a preference");
    auto otherId = ConnectNative();
    auto* other = SDL_OpenGamepad(otherId);
    Check(other && SDL_SetGamepadPlayerIndex(native, 2), "place two pads outside Player 1");
    Check(!WindowsGamepads::AssignSinglePad(false) && SDL_GetGamepadPlayerIndex(native) == 2,
          "multiplayer assignments stay intact");
    SDL_CloseGamepad(native);
    SDL_CloseGamepad(other);
    SDL_DetachVirtualJoystick(nativeId);
    SDL_DetachVirtualJoystick(otherId);
    connected[0] = true;
    fallback.Refresh(true);
    int count = 0;
    auto* ids = SDL_GetGamepads(&count);
    Check(count == 2 && ids && ids[0] != ids[1], "two missing XInput devices recover separately");
    SDL_free(ids);
    fallback.Shutdown();
    Check(!SDL_HasGamepad(), "clean shutdown");
    SDL_Quit();
    std::puts("Windows gamepad fallback and player assignment tests passed.");
}
