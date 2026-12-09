#pragma once

#include <SDL3/SDL_events.h>
#include <unordered_map>

namespace MKWiiMenu {

// The two triggers are axes in SDL. Negative values distinguish them from buttons.
inline constexpr int StickChord = -1, LeftTrigger = -2, RightTrigger = -3;
enum class Capture { None, Key, Pad };
enum class ShortcutEvent { None, Consumed, Toggle, KeyChanged, PadChanged, Canceled };

struct Shortcuts {
    SDL_Scancode key = SDL_SCANCODE_F10;
    int pad = StickChord;
    Capture capture = Capture::None;

    static bool ValidKey(int value) {
        return value > SDL_SCANCODE_UNKNOWN && value < SDL_SCANCODE_COUNT && value != SDL_SCANCODE_ESCAPE;
    }
    static bool ValidPad(int value) { return value >= RightTrigger && value < SDL_GAMEPAD_BUTTON_COUNT; }
    // When a shortcut shares a navigation control, retain that control's ordinary
    // meaning inside the open menu. Resume and the mouse remain available.
    bool UsesMenuNavigation(const SDL_Event& e) const {
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == pad)
            return pad == SDL_GAMEPAD_BUTTON_SOUTH || pad == SDL_GAMEPAD_BUTTON_EAST ||
                   (pad >= SDL_GAMEPAD_BUTTON_DPAD_UP && pad <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        if (e.type != SDL_EVENT_KEY_DOWN || e.key.scancode != key) return false;
        return key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER ||
               key == SDL_SCANCODE_SPACE || (key >= SDL_SCANCODE_RIGHT && key <= SDL_SCANCODE_UP);
    }
    void Load(int storedKey, int storedPad) {
        key = ValidKey(storedKey) ? static_cast<SDL_Scancode>(storedKey) : SDL_SCANCODE_F10;
        pad = ValidPad(storedPad) ? storedPad : StickChord;
    }

    // Keep a toggle or capture from also reaching game controls or ImGui's
    // queued navigation on its press/release frames.
    bool Guarded() const { return heldKey != SDL_SCANCODE_UNKNOWN || heldDevice || quietFrames > 0; }
    void EndFrame() { if (quietFrames > 0) --quietFrames; }

    ShortcutEvent Handle(const SDL_Event& e, bool focused, bool canToggle) {
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            devices.clear();
            heldKey = SDL_SCANCODE_UNKNOWN;
            heldDevice = 0;
            const bool cancel = capture != Capture::None;
            capture = Capture::None;
            return cancel ? ShortcutEvent::Canceled : ShortcutEvent::None;
        }
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
            devices.erase(e.gdevice.which);
            if (heldDevice == e.gdevice.which) heldDevice = 0;
            return ShortcutEvent::None;
        }
        if (!focused) return ShortcutEvent::None;
        if (e.type == SDL_EVENT_KEY_UP && heldKey != SDL_SCANCODE_UNKNOWN && e.key.scancode == heldKey) {
            heldKey = SDL_SCANCODE_UNKNOWN;
            quietFrames = 2;
            return ShortcutEvent::Consumed;
        }
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            const auto sc = e.key.scancode;
            if (capture != Capture::None && sc == SDL_SCANCODE_ESCAPE) {
                capture = Capture::None;
                heldKey = sc;
                return ShortcutEvent::Canceled;
            }
            if (capture == Capture::Key && ValidKey(sc)) {
                key = heldKey = sc;
                capture = Capture::None;
                return ShortcutEvent::KeyChanged;
            }
            if (capture != Capture::None) return ShortcutEvent::Consumed;
            if (canToggle && sc == key && sc != heldKey) {
                heldKey = sc;
                return ShortcutEvent::Toggle;
            }
            return ShortcutEvent::None;
        }

        SDL_JoystickID device;
        int button;
        bool down;
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            device = e.gbutton.which;
            button = e.gbutton.button;
            down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            if (!ValidPad(button)) return ShortcutEvent::None;
        } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
                   (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
            device = e.gaxis.which;
            button = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? LeftTrigger : RightTrigger;
            const unsigned bit = button == LeftTrigger ? 4u : 8u;
            auto& state = devices[device];
            down = e.gaxis.value > 18000;
            if ((down && (state & bit)) || (!down && (!(state & bit) || e.gaxis.value > 8000)))
                return ShortcutEvent::None;
            if (down) state |= bit; else state &= ~bit;
        } else {
            return ShortcutEvent::None;
        }

        auto& state = devices[device];
        const unsigned stick = button == SDL_GAMEPAD_BUTTON_LEFT_STICK ? 1u :
                               button == SDL_GAMEPAD_BUTTON_RIGHT_STICK ? 2u : 0u;
        const bool wasChord = (state & 3u) == 3u;
        if (down) state |= stick; else state &= ~stick;
        const bool chord = !wasChord && (state & 3u) == 3u;
        if (heldDevice == device && (heldButton == button || (heldButton == StickChord && stick))) {
            if (!down && (heldButton != StickChord || !(state & 3u))) {
                heldDevice = 0;
                quietFrames = 2;
            }
            return ShortcutEvent::Consumed;
        }
        if (!down) return ShortcutEvent::None;
        if (capture == Capture::Pad) {
            pad = heldButton = button;
            heldDevice = device;
            capture = Capture::None;
            return ShortcutEvent::PadChanged;
        }
        if (capture != Capture::None) return ShortcutEvent::Consumed;
        if (canToggle && (pad == button || (pad == StickChord && chord))) {
            heldButton = pad;
            heldDevice = device;
            return ShortcutEvent::Toggle;
        }
        return ShortcutEvent::None;
    }

private:
    std::unordered_map<SDL_JoystickID, unsigned> devices;
    SDL_Scancode heldKey = SDL_SCANCODE_UNKNOWN;
    SDL_JoystickID heldDevice = 0;
    int heldButton = StickChord;
    int quietFrames = 0;
};

} // namespace MKWiiMenu
