#include "input.h"
#include "Application.h"
#include "ShotDragInputPolicy.h"
#include "test_checks.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <string_view>

namespace
{
    bool poisonAllocation{};
    bool keyboardAvailable = true;
    bool controllerAvailable{};
    BYTE keyboard[256]{};
    XINPUT_STATE controller{};
    POINT cursor{10, 20};

    BOOL ReadKeyboard(PBYTE output)
    {
        if (!keyboardAvailable) return FALSE;
        std::memcpy(output, keyboard, sizeof(keyboard));
        return TRUE;
    }
    DWORD ReadController(DWORD, XINPUT_STATE* output)
    {
        if (!controllerAvailable) return ERROR_DEVICE_NOT_CONNECTED;
        *output = controller;
        return ERROR_SUCCESS;
    }
    DWORD WriteController(DWORD, XINPUT_VIBRATION*) { return ERROR_SUCCESS; }
    BOOL ReadCursor(POINT* output) { *output = cursor; return TRUE; }
    BOOL CursorToClient(HWND, POINT*) { return TRUE; }
}

// 実際の入力を使わず、未初期化のヒープ状態を決定的に再現する。
void* operator new(std::size_t size)
{
    void* result = std::malloc((std::max)(size, std::size_t{1}));
    if (!result) throw std::bad_alloc();
    if (poisonAllocation) std::memset(result, 0xcc, size);
    return result;
}
void operator delete(void* value) noexcept { std::free(value); }
void operator delete(void* value, std::size_t) noexcept { std::free(value); }

#define GetKeyboardState ReadKeyboard
#define XInputGetState ReadController
#define XInputSetState WriteController
#define GetCursorPos ReadCursor
#define ScreenToClient CursorToClient
#include "../input.cpp"
#undef GetKeyboardState
#undef XInputGetState
#undef XInputSetState
#undef GetCursorPos
#undef ScreenToClient

HWND Application::m_hWnd{};

namespace
{
    void CheckShotDragFlow()
    {
        using Action = ShotDragInputPolicy::Action;
        bool dragging = false;
        keyboardAvailable = true;
        std::memset(keyboard, 0, sizeof(keyboard));
        Input::Update();
        Input::Update();

        // Drive the product policy with actual Input edge/hold detection. This
        // catches a release being lost while outside, rather than just testing
        // isolated combinations of booleans.
        const auto frame = [&](POINT position, bool leftHeld, bool ui = false,
            bool popup = false, bool focused = true, bool allowed = true,
            bool right = false)
        {
            cursor = position;
            keyboard[VK_LBUTTON] = leftHeld ? 0x80 : 0;
            keyboard[VK_RBUTTON] = right ? 0x80 : 0;
            Input::Update();
            const auto mouse = Input::GetMousePosition();
            const auto action = ShotDragInputPolicy::Evaluate({
                dragging, allowed, focused,
                mouse.x >= 0 && mouse.y >= 0 && mouse.x < 1280 && mouse.y < 720,
                ui, popup, Input::GetKeyTrigger(VK_LBUTTON),
                Input::GetKeyPress(VK_LBUTTON), Input::GetKeyRelease(VK_LBUTTON),
                Input::GetKeyTrigger(VK_RBUTTON) });
            dragging = action == Action::Begin || action == Action::Continue;
            return action;
        };
        const POINT inside{640, 360};
        assert(frame(inside, true, true) == Action::None); // UI cannot start a drag.
        frame(inside, false);
        assert(frame({1280, 360}, true) == Action::None); // Right edge is outside.
        frame(inside, false);
        assert(frame(inside, true, false, true) == Action::None);
        frame(inside, false);

        assert(frame(inside, true) == Action::Begin);
        for (POINT outside : {POINT{-1, 360}, POINT{1280, 360}, POINT{640, -1}, POINT{640, 720}})
            assert(frame(outside, true) == Action::Continue);
        assert(frame(inside, true, true) == Action::Continue); // HUD crossing keeps ownership.
        assert(frame(inside, false, true) == Action::Fire); // Inside release fires once.
        assert(frame(inside, false) == Action::None);

        assert(frame(inside, true) == Action::Begin);
        assert(frame({-20, 360}, true) == Action::Continue);
        assert(frame({-20, 360}, false) == Action::Cancel);
        assert(frame(inside, false) == Action::None); // Returning cannot fire a stale drag.

        assert(frame(inside, true) == Action::Begin);
        assert(frame(inside, true, false, false, false) == Action::Cancel);
        assert(frame(inside, true) == Action::None); // Focus restoration needs a new press.
        frame(inside, false);
        assert(frame(inside, true) == Action::Begin);
        assert(frame(inside, true, false, true) == Action::Cancel);
        frame(inside, false);
        assert(frame(inside, true) == Action::Begin);
        assert(frame(inside, true, false, false, true, false) == Action::Cancel);
        frame(inside, false);
        assert(frame(inside, true) == Action::Begin);
        assert(frame(inside, true, true, false, true, true, true) == Action::Cancel);
        frame(inside, false);
        assert(frame(inside, true) == Action::Begin);
        keyboardAvailable = false;
        assert(frame(inside, true) == Action::Cancel); // Failed read cannot invent a shot.
        keyboardAvailable = true;
        frame(inside, false);
    }
}

int main(int argc, char** argv)
{
    const auto mode = argc > 1 ? std::string_view(argv[1]) : std::string_view{};
    poisonAllocation = true;
    Input::Create();
    poisonAllocation = false;
    if (mode.empty() || mode == "--startup")
    {
        assert(!Input::GetKeyPress(VK_A));
        assert(!Input::GetKeyTrigger(VK_A));
        assert(!Input::GetKeyRelease(VK_A));
        assert(!Input::GetButtonPress(XINPUT_A));
        assert(!Input::GetButtonTrigger(XINPUT_A));
        assert(Input::GetLeftAnalogStick().x == 0.0f);
        assert(Input::GetMouseMove().x == 0.0f);
    }
    keyboard[VK_A] = 0x80;
    controllerAvailable = true;
    controller.Gamepad.wButtons = XINPUT_A;
    controller.Gamepad.sThumbLX = 32767;
    controller.Gamepad.bLeftTrigger = 255;
    Input::Update();
    Input::Update();
    assert(Input::GetKeyPress(VK_A));
    assert(Input::GetButtonPress(XINPUT_A));
    if (mode.empty() || mode == "--disconnect")
    {
        controllerAvailable = false;
        Input::Update();
        assert(!Input::GetButtonPress(XINPUT_A));
        assert(!Input::GetButtonRelease(XINPUT_A));
        assert(Input::GetLeftAnalogStick().x == 0.0f);
        assert(Input::GetLeftTrigger() == 0.0f);
        Input::Update();
        assert(!Input::GetButtonRelease(XINPUT_A));
        controllerAvailable = true;
        Input::Update();
        assert(Input::GetButtonTrigger(XINPUT_A));
    }
    if (mode.empty() || mode == "--keyboard-failure")
    {
        keyboardAvailable = false;
        Input::Update();
        assert(!Input::GetKeyPress(VK_A));
        assert(!Input::GetKeyRelease(VK_A));
        Input::Update();
        assert(!Input::GetKeyRelease(VK_A));
        keyboardAvailable = true;
        Input::Update();
        assert(Input::GetKeyTrigger(VK_A));
        // キーボード・マウスの取得失敗時に、PlayerBallAimが使用する左ボタンの
        // 解放を捏造して、溜めショットを発射してはならない。
        keyboard[VK_LBUTTON] = 0x80;
        Input::Update();
        assert(Input::GetKeyPress(VK_LBUTTON));
        keyboardAvailable = false;
        Input::Update();
        assert(!Input::GetKeyPress(VK_LBUTTON));
        assert(!Input::GetKeyRelease(VK_LBUTTON));
    }
    if (mode.empty() || mode == "--shot-drag") CheckShotDragFlow();
    Input::Release();
    Input::Release();
    std::cout << "Input startup, failed reads, disconnect, reconnect, and shot drag flow passed.\n";
}
