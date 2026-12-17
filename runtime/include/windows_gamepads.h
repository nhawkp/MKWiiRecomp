#pragma once

#if defined(_WIN32)
#include <windows.h>
#include <xinput.h>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_timer.h>

#include <array>
#include <cstdint>

namespace WindowsGamepads {

// Windows can put the only connected pad in any XInput slot. Aurora follows
// SDL's player index, so correct it for this session without writing a port
// preference. Run only on arrival, never when another player disconnects.
inline bool AssignSinglePad(bool playerOneReserved) {
    if (playerOneReserved) return false;
    // During a handoff Aurora can still hold a detached fallback until the
    // next pump. Only count the gamepads SDL still reports as connected.
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    SDL_Gamepad* pad = ids && count == 1 ? SDL_GetGamepadFromID(ids[0]) : nullptr;
    SDL_free(ids);
    if (!pad || SDL_GetGamepadPlayerIndex(pad) == 0) return false;
    return SDL_SetGamepadPlayerIndex(pad, 0);
}

// A handheld can expose a working Windows XInput slot even when SDL's
// capability/device checks didn't produce a gamepad. Feed it through SDL so
// Aurora, ImGui, the mapping UI and trick bindings all see the same device.
class XInputFallback {
    struct Slot {
        DWORD index = 0;
        SDL_JoystickID id = 0;
        bool disconnected = false;
        bool vibrating = false;
    };
    std::array<Slot, XUSER_MAX_COUNT> slots{};
    Uint64 nextProbe = 0;

    // Dense virtual button order, with the unavailable Guide button omitted.
    static constexpr std::array<WORD, 14> buttons{
        XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y,
        XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB,
        XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER,
        XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT
    };

    static void SDLCALL Update(void* data) {
        auto& slot = *static_cast<Slot*>(data);
        SDL_Joystick* joystick = SDL_GetJoystickFromID(slot.id);
        if (!joystick) return;
        XINPUT_STATE state{};
        if (XInputGetState(slot.index, &state) != ERROR_SUCCESS) {
            // SDL owns the joystick lock here. Release controls now and detach
            // outside the callback, after the event pump has finished.
            slot.disconnected = true;
            state = {};
        }
        const auto& pad = state.Gamepad;
        for (int i = 0; i < static_cast<int>(buttons.size()); ++i) {
            SDL_SetJoystickVirtualButton(joystick, i, (pad.wButtons & buttons[i]) != 0);
        }
        // SDL's vertical axes have the opposite sign. Complementing handles
        // the full signed range, including -32768. Triggers use the full axis.
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, pad.sThumbLX);
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, static_cast<Sint16>(~pad.sThumbLY));
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, pad.sThumbRX);
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTY, static_cast<Sint16>(~pad.sThumbRY));
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, pad.bLeftTrigger * 257 - 32768);
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, pad.bRightTrigger * 257 - 32768);
    }

    static bool SDLCALL Rumble(void* data, Uint16 low, Uint16 high) {
        auto& slot = *static_cast<Slot*>(data);
        XINPUT_VIBRATION motors{low, high};
        if (XInputSetState(slot.index, &motors) != ERROR_SUCCESS) return false;
        slot.vibrating = low || high;
        return true;
    }

    static void Attach(Slot& slot, DWORD index) {
        static constexpr const char* names[] = {
            "Windows XInput 1", "Windows XInput 2", "Windows XInput 3", "Windows XInput 4"
        };
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name = names[index];
        desc.nbuttons = buttons.size();
        desc.button_mask = ((1u << (SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1)) - 1u) & ~(1u << SDL_GAMEPAD_BUTTON_GUIDE);
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.userdata = &slot;
        desc.Update = Update;
        desc.Rumble = Rumble;
        slot.index = index;
        slot.disconnected = false;
        slot.id = SDL_AttachVirtualJoystick(&desc);
    }

    static void Detach(Slot& slot) {
        if (!slot.id) return;
        if (slot.vibrating) Rumble(&slot, 0, 0);
        SDL_DetachVirtualJoystick(slot.id);
        slot = {};
    }

public:
    // SDL retains pointers to the slots until their devices are detached.
    XInputFallback() = default;
    XInputFallback(const XInputFallback&) = delete;
    XInputFallback& operator=(const XInputFallback&) = delete;

    // Called after Aurora drains SDL events. A normal SDL pad always wins.
    // XInput doesn't expose a reliable device identity across every driver,
    // so never mirror slots alongside independently discovered gamepads.
    void Refresh(bool devicesChanged) {
        for (auto& slot : slots) {
            if (slot.disconnected) Detach(slot);
        }
        const auto now = SDL_GetTicks();
        if (!devicesChanged && now < nextProbe) return;
        nextProbe = now + 1000;
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        if (!ids) return;
        bool native = false;
        for (int i = 0; i < count; ++i) {
            if (!Owns(ids[i])) native = true;
        }
        SDL_free(ids);
        if (native || !SDL_GetHintBoolean(SDL_HINT_XINPUT_ENABLED, true)) {
            Shutdown();
            return;
        }
        for (DWORD index = 0; index < slots.size(); ++index) {
            XINPUT_STATE state{};
            if (!slots[index].id && XInputGetState(index, &state) == ERROR_SUCCESS) {
                Attach(slots[index], index);
            }
        }
    }

    bool Owns(SDL_JoystickID id) const {
        for (const auto& slot : slots) {
            if (slot.id && slot.id == id) return true;
        }
        return false;
    }

    void Shutdown() {
        for (auto& slot : slots) Detach(slot);
    }
};

} // namespace WindowsGamepads
#endif
