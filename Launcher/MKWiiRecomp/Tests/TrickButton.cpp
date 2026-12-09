#include "motion_trick.h"
#include "input_bindings.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
std::array<SDL_Gamepad*, PAD_CHANMAX> pads{};
bool keyboard = false;
bool blocked = false;
bool focused = true;
constexpr auto kTrigger = PADEncodeAxisButton(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, false);

void Check(bool passed, const char* message) {
    if (passed) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
}

SDL_Gamepad* Connect(const char* name) {
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.name = name;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    SDL_Gamepad* pad = SDL_OpenGamepad(id);
    Check(pad != nullptr, "open virtual SDL gamepad");
    return pad;
}

void Button(SDL_Gamepad* pad, SDL_GamepadButton button, bool down) {
    Check(SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad), button, down), "set virtual button");
    SDL_UpdateGamepads();
}

void Trigger(SDL_Gamepad* pad, Sint16 value) {
    // Virtual joystick triggers travel from -32768 to 32767. SDL gamepad triggers start at 0.
    Check(SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(pad), SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, value),
          "set virtual trigger");
    SDL_UpdateGamepads();
}

bool Poll(unsigned port = 0, bool connected = true) {
    std::array<PADStatus, PAD_CHANMAX> status{};
    for (unsigned i = 0; i < status.size(); ++i) {
        status[i].err = pads[i] && (i != port || connected) ? PAD_ERR_NONE : PAD_ERR_NO_CONTROLLER;
        status[i].button = PAD_BUTTON_A | PAD_BUTTON_LEFT;
    }
    MotionTrick::Apply(status.data());
    for (const auto& pad : status)
        Check((pad.button & (PAD_BUTTON_A | PAD_BUTTON_LEFT)) == (PAD_BUTTON_A | PAD_BUTTON_LEFT),
              "ordinary input survives the trick");
    return (status[port].button & PAD_BUTTON_UP) != 0;
}
} // namespace

// Supply Aurora's port assignments and the host window/menu states. Button and
// axis values, device identity and sensor capabilities come from the real SDL DLL.
s32 PADGetIndexForPort(u32 port) { return pads.at(port) ? static_cast<s32>(port) : -1; }
SDL_Gamepad* PADGetSDLGamepadForIndex(u32 index) { return pads.at(index); }
PADKeyButtonBinding* PADGetKeyButtonBindings(u32 port, u32* count) {
    static PADKeyButtonBinding key{};
    *count = port == 0 && keyboard ? 1 : 0;
    return *count ? &key : nullptr;
}
namespace InputBindings { bool InputBlocked() noexcept { return blocked; } }
extern "C" SDL_Window* SDLCALL SDL_GetKeyboardFocus() {
    static int window;
    return focused ? reinterpret_cast<SDL_Window*>(&window) : nullptr;
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--reload") {
        Check(MotionTrick::TrickButton(0) == kTrigger, "player one's trigger survived a restart");
        Check(MotionTrick::TrickButton(1) == PAD_NATIVE_BUTTON_DISABLED, "cleared binding survived a restart");
        std::puts("Trick button bindings survived a fresh process.");
        return 0;
    }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    Check(SDL_Init(SDL_INIT_GAMEPAD), "initialize SDL gamepads");
    pads[0] = Connect("Player 1 virtual pad");
    pads[1] = Connect("Player 2 virtual pad");
    Check(!MotionTrick::PortHasMotion(0) && !MotionTrick::Enabled(), "sensorless pad with motion disabled");
    Check(MotionTrick::TrickButton(0) == PAD_NATIVE_BUTTON_DISABLED, "old profile starts unassigned");
    Check(MotionTrick::TrickButton(2) == PAD_NATIVE_BUTTON_DISABLED, "unknown binding is ignored");
    Check(!MotionTrick::SetTrickButton(PAD_CHANMAX, SDL_GAMEPAD_BUTTON_NORTH), "invalid port");
    Check(!MotionTrick::SetTrickButton(0, PADEncodeAxisButton(SDL_GAMEPAD_AXIS_LEFTX, false)), "steering is not a trigger");
    Check(MotionTrick::SetTrickButton(0, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), "assign player one");
    Check(MotionTrick::SetTrickButton(1, SDL_GAMEPAD_BUTTON_NORTH), "assign player two");
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    Check(!Poll(), "capture or attach while held cannot fire");
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
    Poll();
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    for (int poll = 0; poll < 12; ++poll)
        Check(Poll() == (poll < 4), "one four-read pulse per press, even while held");
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
    Poll();
    Button(pads[1], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    Check(!Poll(1) && !Poll(0), "other player's bumper does not trick either player");
    Button(pads[1], SDL_GAMEPAD_BUTTON_NORTH, true);
    Check(Poll(1) && !Poll(0), "player two can trick independently");
    blocked = true;
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    Check(!Poll(0) && !Poll(1), "overlay cancels pulses and suppresses new presses");
    blocked = false;
    Check(!Poll(), "held through Resume stays suppressed");
    focused = false;
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
    Poll();
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    Check(!Poll(), "unfocused press");
    focused = true;
    Check(!Poll(), "focus return while held");
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
    Poll();
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    Check(Poll(), "release rearms");
    Check(!Poll(0, false) && !Poll(), "disconnect and reconnect while held");
    keyboard = true;
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
    Poll();
    Button(pads[0], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    Check(!Poll(), "keyboard player ignores assigned gamepad");
    keyboard = false;
    Check(!Poll(), "switching back while held");
    Check(MotionTrick::SetTrickButton(0, kTrigger), "remap to trigger");
    Trigger(pads[0], -32768);
    Poll();
    Trigger(pads[0], 32767);
    Check(Poll(), "trigger crosses press threshold");
    for (int i = 0; i < 4; ++i) Poll();
    Trigger(pads[0], -10000);
    Check(!Poll(), "partial release above the lower threshold");
    Trigger(pads[0], 32767);
    Check(!Poll(), "trigger jitter does not repeat");
    Trigger(pads[0], -32768);
    Poll();
    Trigger(pads[0], 32767);
    Check(Poll(), "trigger rearms after release");
    Check(MotionTrick::SetTrickButton(1, PAD_NATIVE_BUTTON_DISABLED), "clear player two");
    Button(pads[1], SDL_GAMEPAD_BUTTON_NORTH, false);
    Poll(1);
    Button(pads[1], SDL_GAMEPAD_BUTTON_NORTH, true);
    Check(!Poll(1), "cleared button no longer fires");
    SDL_Quit();
    std::puts("Sensorless controller trick tests passed.");
}
