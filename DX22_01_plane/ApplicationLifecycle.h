#pragma once

#include <Windows.h>

// ウィンドウやメッセージの処理には関与せず、いくつかのアプリイベントを監視する。
// ファイル処理の失敗は無視し、呼び出し側の最終エラー値を保持する。
namespace ApplicationLifecycle
{
    void SetHiddenWindowMode(bool hidden) noexcept;

    void Record(
        const char* event,
        HWND window,
        UINT message = 0,
        WPARAM wParam = 0,
        LPARAM lParam = 0,
        LRESULT result = 0) noexcept;

    void RecordDisplayMode(
        const char* event,
        HWND window,
        UINT width,
        UINT height,
        bool fullscreen) noexcept;
}
