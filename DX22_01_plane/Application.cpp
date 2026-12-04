#include <chrono>
#include <thread>
#include <algorithm>
#include <stdio.h>
#include <filesystem>
#include <fstream>
#include <dwmapi.h>
#include "json/json.hpp"
#pragma comment(lib, "dwmapi.lib")
#include "Application.h"
#include "ApplicationLifecycle.h"
#include "WindowWorkAreaLayout.h"

#pragma execution_character_set("utf-8")
#include "GameRuntime.h"
#include "imgui/imgui.h"
#include "imgui/imgui_impl_win32.h"   // ← 追加
#include "imgui/imgui_impl_dx11.h"    // ← 追加
#include "Renderer.h"                  // ← 追加（Device取得のため）

// Win32 の ANSI/MBCS 設定に影響されないよう、ウィンドウ関連は Unicode API を使う。
constexpr wchar_t ClassName[] = L"DX22_01_plane_WindowClass"; // ウィンドウクラス名
constexpr wchar_t WindowName[] = L"CAROMINO";

HINSTANCE  Application::m_hInst;   // インスタンスハンドル
HWND       Application::m_hWnd;    // ウィンドウハンドル
uint32_t   Application::m_Width;   // ウィンドウの横幅
uint32_t   Application::m_Height;  // ウィンドウの縦幅
uint32_t   Application::m_WindowedWidth;
uint32_t   Application::m_WindowedHeight;
bool       Application::m_IsFullscreen = false;
bool       Application::m_TestHiddenWindow = false;

namespace
{
    struct WindowPlacementTrace
    {
        MONITORINFO monitor{sizeof(MONITORINFO)};
        RECT workLogical{}, requestedFrame{}, windowBefore{}, proposed{}, physicalWindowBefore{};
        DPI_AWARENESS_CONTEXT threadBefore{}, windowContext{}, queryContext{}, restoredContext{};
        UINT windowDpi = 0;
        BOOL contextRestored = FALSE, monitorFound = FALSE;
        BOOL topLeftConverted = FALSE, bottomRightConverted = FALSE, frameAdjusted = FALSE;
        BOOL physicalWindowFound = FALSE, stableWindowSample = FALSE;
        DWORD topLeftError = 0, bottomRightError = 0;
        const char* failedStage = "none";
        const char* conversionMethod = "none";
    };

    void RecordWindowPlacement(const char* phase, HWND window, UINT width, UINT height,
        bool fullscreen, const WindowPlacementTrace& trace, bool fitted, bool applied) noexcept
    {
        const DWORD previousError = GetLastError();
        try
        {
            using Json = nlohmann::json;
            const auto rect = [](const RECT& r) { return Json::array({r.left,r.top,r.right,r.bottom}); };
            const auto context = [](DPI_AWARENESS_CONTEXT value)
            {
                return Json{{"value",reinterpret_cast<UINT_PTR>(value)},
                    {"awareness",value ? static_cast<int>(GetAwarenessFromDpiAwarenessContext(value)) : -1}};
            };
            RECT logicalWindow{}, client{}, visible{}, physicalWindow{};
            const BOOL hasWindow = GetWindowRect(window, &logicalWindow);
            const BOOL hasClient = GetClientRect(window, &client);
            const HRESULT visibleResult = DwmGetWindowAttribute(window,
                DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible));
            MONITORINFO monitorAfter{sizeof(MONITORINFO)};
            const auto beforeQuery = GetThreadDpiAwarenessContext();
            const auto previous = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
            BOOL hasPhysical = FALSE, hasMonitor = FALSE, queryRestored = FALSE;
            UINT systemDpi = 0;
            if (previous != nullptr)
            {
                hasPhysical = GetWindowRect(window, &physicalWindow);
                hasMonitor = GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitorAfter);
                systemDpi = GetDpiForSystem();
                queryRestored = SetThreadDpiAwarenessContext(previous) != nullptr;
            }
            Json row{{"event","window_placement"},{"phase",phase},
                {"pid",GetCurrentProcessId()},{"uptime_ms",GetTickCount64()},
                {"hwnd",reinterpret_cast<UINT_PTR>(window)},
                {"requested_client",Json::array({width,height})},{"fullscreen",fullscreen},
                {"fit_success",fitted},{"set_window_pos_success",applied},
                {"failed_stage",trace.failedStage},{"window_dpi",GetDpiForWindow(window)},
                {"system_dpi_physical_query",systemDpi},
                {"contexts",{{"fit_thread",context(trace.threadBefore)},
                    {"window",context(GetWindowDpiAwarenessContext(window))},
                    {"fit_query",context(trace.queryContext)},
                    {"fit_restored",context(trace.restoredContext)},
                    {"log_before",context(beforeQuery)},
                    {"log_after",context(GetThreadDpiAwarenessContext())}}},
                {"context_restored",trace.contextRestored!=FALSE},
                {"log_context_restored",queryRestored!=FALSE},
                {"monitor_found",trace.monitorFound!=FALSE},
                {"monitor_physical_used",rect(trace.monitor.rcMonitor)},
                {"work_physical_used",rect(trace.monitor.rcWork)},
                {"work_logical",rect(trace.workLogical)},
                {"conversion",{{"method",trace.conversionMethod},
                    {"top_left",trace.topLeftConverted!=FALSE},
                    {"bottom_right",trace.bottomRightConverted!=FALSE},
                    {"top_left_error",trace.topLeftError},{"bottom_right_error",trace.bottomRightError}}},
                {"sample_window_physical_valid",trace.physicalWindowFound!=FALSE},
                {"sample_window_physical",rect(trace.physicalWindowBefore)},
                {"sample_window_stable",trace.stableWindowSample!=FALSE},
                {"frame_adjusted",trace.frameAdjusted!=FALSE},
                {"requested_frame",rect(trace.requestedFrame)},
                {"window_before_logical",rect(trace.windowBefore)},
                {"proposed_logical",rect(trace.proposed)},
                {"window_logical_valid",hasWindow!=FALSE},{"window_logical",rect(logicalWindow)},
                {"client_valid",hasClient!=FALSE},{"client",rect(client)},
                {"window_physical_valid",hasPhysical!=FALSE},{"window_physical",rect(physicalWindow)},
                {"visible_rect_hresult",visibleResult},{"visible_rect_physical",rect(visible)},
                {"monitor_after_valid",hasMonitor!=FALSE},{"monitor_physical_after",rect(monitorAfter.rcMonitor)},
                {"work_physical_after",rect(monitorAfter.rcWork)}};
            const auto contained = [](const RECT& inner, const RECT& outer) {
                return inner.left >= outer.left && inner.top >= outer.top &&
                    inner.right <= outer.right && inner.bottom <= outer.bottom;
            };
            row["window_physical_inside_work"] = hasPhysical && hasMonitor &&
                contained(physicalWindow,monitorAfter.rcWork);
            row["visible_physical_inside_work"] = SUCCEEDED(visibleResult) && hasMonitor &&
                contained(visible,monitorAfter.rcWork);
            std::error_code error;
            std::filesystem::create_directories("logs",error);
            std::ofstream file("logs/window_placement.jsonl",std::ios::binary|std::ios::app);
            if (file) file << row.dump() << '\n';
        }
        catch (...) {} // Diagnostics must not change launch or display behavior.
        SetLastError(previousError);
    }

    bool TryWindowedPlacement(HWND window, UINT width, UINT height, DWORD style,
        RECT& placement, WindowPlacementTrace& trace)
    {
        trace.threadBefore = GetThreadDpiAwarenessContext();
        trace.windowContext = GetWindowDpiAwarenessContext(window);
        trace.windowDpi = GetDpiForWindow(window);
        trace.failedStage = "window_rect";
        if (!GetWindowRect(window, &trace.windowBefore)) return false;
        const HMONITOR monitorBefore = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
        trace.failedStage = "query_context";
        // The same HWND supplies a logical/physical rect pair. Work-area
        // corners can be outside that HWND, where the point API may fail.
        const auto previous = SetThreadDpiAwarenessContext(
            DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
        if (previous == nullptr) return false;
        trace.queryContext = GetThreadDpiAwarenessContext();
        trace.physicalWindowFound = GetWindowRect(window, &trace.physicalWindowBefore);
        const HMONITOR monitorDuring = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
        trace.monitorFound = GetMonitorInfoW(
            monitorDuring, &trace.monitor);
        trace.contextRestored = SetThreadDpiAwarenessContext(previous) != nullptr;
        trace.restoredContext = GetThreadDpiAwarenessContext();
        trace.failedStage = "restore_context";
        if (!trace.contextRestored || !AreDpiAwarenessContextsEqual(trace.threadBefore,trace.restoredContext)) return false;
        trace.failedStage = "physical_sample";
        if (!trace.monitorFound || !trace.physicalWindowFound) return false;
        RECT current{};
        trace.stableWindowSample = GetWindowRect(window,&current) &&
            EqualRect(&current,&trace.windowBefore) && monitorBefore == monitorDuring &&
            monitorBefore == MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST) &&
            trace.windowDpi == GetDpiForWindow(window);
        trace.failedStage = "window_changed_during_query";
        if (!trace.stableWindowSample) return false;
        const auto bounds = [](const RECT& rect) {
            return WindowWorkAreaLayout::Rectangle{rect.left,rect.top,rect.right,rect.bottom};
        };
        WindowWorkAreaLayout::Rectangle workLogical{};
        trace.conversionMethod = "stable_window_rect_affine";
        const bool converted = WindowWorkAreaLayout::TryPhysicalWorkToLogical(
            bounds(trace.monitor.rcWork),bounds(trace.windowBefore),bounds(trace.physicalWindowBefore),workLogical);
        trace.topLeftConverted = trace.bottomRightConverted = converted;
        trace.failedStage = "convert_work_affine";
        if (!converted) return false;
        trace.workLogical = {workLogical.left,workLogical.top,workLogical.right,workLogical.bottom};

        RECT requested{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        const UINT dpi = GetDpiForWindow(window);
        trace.frameAdjusted = AdjustWindowRectExForDpi(&requested, style, FALSE,
            static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)), dpi ? dpi : 96);
        trace.requestedFrame = requested;
        trace.failedStage = "adjust_frame";
        if (!trace.frameAdjusted) return false;
        const auto fitted = WindowWorkAreaLayout::Fit(
            workLogical,
            static_cast<int>(width), static_cast<int>(height),
            requested.right - requested.left - static_cast<int>(width),
            requested.bottom - requested.top - static_cast<int>(height), current.left, current.top);
        placement = {fitted.left, fitted.top, fitted.right, fitted.bottom};
        trace.proposed = placement;
        trace.failedStage = "none";
        return true;
    }
}

// ImGuiのWin32プロシージャハンドラ(マウス対応)
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/// <summary>
/// 初期の画面寸法とウィンドウ表示時の寸法を保持し、システムタイマーの分解能を1ミリ秒に設定する。
/// </summary>
Application::Application(uint32_t width, uint32_t height)
{ 
    m_Height = height;
    m_Width = width;
    m_WindowedWidth = width;
    m_WindowedHeight = height;

    timeBeginPeriod(1); //タイマー精度を1ミリ秒に設定
}

/// <summary>
/// ウィンドウ表示時の寸法を設定し、現在のモニターでフルスクリーンとウィンドウ表示を切り替える。
/// </summary>
void Application::SetDisplayMode(
    uint32_t width,
    uint32_t height,
    bool fullscreen)
{
    ApplicationLifecycle::RecordDisplayMode(
        "display_mode_requested", m_hWnd, width, height, fullscreen);
    if (m_hWnd == nullptr)
    {
        return;
    }

    m_WindowedWidth = (std::max)(640u, width);
    m_WindowedHeight = (std::max)(360u, height);
    m_IsFullscreen = fullscreen;
    const UINT positioningFlags = SWP_FRAMECHANGED |
        (m_TestHiddenWindow ? (SWP_NOACTIVATE | SWP_NOZORDER) : SWP_SHOWWINDOW);

    if (fullscreen)
    {
        MONITORINFO monitorInfo{ sizeof(MONITORINFO) };
        GetMonitorInfoW(
            MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST),
            &monitorInfo);
        SetWindowLongPtrW(m_hWnd, GWL_STYLE, WS_POPUP | WS_MINIMIZEBOX);
        const BOOL applied = SetWindowPos(
            m_hWnd,
            HWND_TOP,
            monitorInfo.rcMonitor.left,
            monitorInfo.rcMonitor.top,
            monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
            monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
            positioningFlags);
        RecordWindowPlacement("fullscreen",m_hWnd,width,height,true,{},false,applied!=FALSE);
        ApplicationLifecycle::RecordDisplayMode(
            "display_mode_applied", m_hWnd, m_WindowedWidth, m_WindowedHeight, fullscreen);
        return;
    }

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
        WS_MINIMIZEBOX;
    RECT rectangle{
        0,
        0,
        static_cast<LONG>(m_WindowedWidth),
        static_cast<LONG>(m_WindowedHeight),
    };
    AdjustWindowRect(&rectangle, style, FALSE);
    SetWindowLongPtrW(m_hWnd, GWL_STYLE, style);
    RECT placement{100, 100, 100 + rectangle.right - rectangle.left,
        100 + rectangle.bottom - rectangle.top};
    WindowPlacementTrace trace;
    const bool fitted = TryWindowedPlacement(m_hWnd, m_WindowedWidth, m_WindowedHeight, style, placement, trace);
    const BOOL applied = SetWindowPos(
        m_hWnd,
        HWND_NOTOPMOST,
        placement.left,
        placement.top,
        placement.right - placement.left,
        placement.bottom - placement.top,
        positioningFlags);
    RecordWindowPlacement("windowed",m_hWnd,width,height,false,trace,fitted,applied!=FALSE);
    ApplicationLifecycle::RecordDisplayMode(
        "display_mode_applied", m_hWnd, m_WindowedWidth, m_WindowedHeight, fullscreen);
}

/// <summary>
/// アプリケーションの生成時に設定したタイマー分解能を解除する。
/// </summary>
Application::~Application()
{ 
    timeEndPeriod(1); // タイマー精度を元に戻す
}

/// <summary>
/// ウィンドウを初期化し、成功した場合はゲームループを実行して、最後に終了処理を行う。
/// </summary>
void Application::Run()
{
    //初期化
    bool okfg = InitApp();
    ApplicationLifecycle::Record("application_init_result", m_hWnd, 0, 0, 0, okfg ? 1 : 0);
    if (okfg) { MainLoop(); }

    UninitApp(); // 終了処理
    ApplicationLifecycle::Record("application_completed", m_hWnd);
}

/// <summary>
/// ウィンドウクラスを登録してウィンドウを作成し、非表示テスト時を除いて表示してから初期化の成否を返す。
/// </summary>
bool Application::InitApp()
{
    m_TestHiddenWindow = false;
#if defined(_DEBUG)
    wchar_t hiddenWindowValue[2]{};
    m_TestHiddenWindow =
        GetEnvironmentVariableW(L"DX22_TEST_HIDDEN_WINDOW", hiddenWindowValue, 2) == 1 &&
        hiddenWindowValue[0] == L'1' && hiddenWindowValue[1] == L'\0';
#endif
    ApplicationLifecycle::SetHiddenWindowMode(m_TestHiddenWindow);
    ApplicationLifecycle::Record("application_start", m_hWnd);

    // インスタンスハンドルを取得
    auto hInst = GetModuleHandle(nullptr);
    if (hInst == nullptr)
    {
        return false;
    }

    // ウィンドウの設定
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIcon(hInst, IDI_APPLICATION);
    wc.hCursor = LoadCursor(hInst, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BACKGROUND);
    wc.lpszMenuName = nullptr;
    wc.lpszClassName = ClassName;
    wc.hIconSm = LoadIcon(hInst, IDI_APPLICATION);

    // ウィンドウの登録
    if (!RegisterClassExW(&wc))
    {
        return false;
    }

    // インスタンスハンドル設定
    m_hInst = hInst;

    // ウィンドウのサイズを設定
    RECT rc = {};
    rc.right = static_cast<LONG>(m_Width);
    rc.bottom = static_cast<LONG>(m_Height);

    // ウィンドウサイズを調整
    auto style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&rc, style, FALSE);

    // ウィンドウを生成
    m_hWnd = CreateWindowExW(
        0,
        ClassName,
        WindowName,
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        nullptr,
        nullptr,
        m_hInst,
        nullptr);
    ApplicationLifecycle::Record("window_created", m_hWnd);

    if (m_hWnd == nullptr)
    {
        return false;
    }

    RECT placement{};
    WindowPlacementTrace trace;
    const bool fitted = TryWindowedPlacement(m_hWnd, m_Width, m_Height, style, placement, trace);
    const BOOL applied = fitted && SetWindowPos(m_hWnd, nullptr, placement.left, placement.top,
            placement.right - placement.left, placement.bottom - placement.top,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    RecordWindowPlacement("startup",m_hWnd,m_Width,m_Height,false,trace,fitted,applied!=FALSE);

    // ウィンドウを表示
    if (!m_TestHiddenWindow)
        ShowWindow(m_hWnd, SW_SHOWNORMAL);

    // ウィンドウを更新
    UpdateWindow(m_hWnd);

    // ウィンドウにフォーカスを設定
    if (!m_TestHiddenWindow)
        SetFocus(m_hWnd);

    // 正常終了
    return true;

}

/// <summary>
/// ウィンドウクラスの登録を解除し、保存しているハンドルをクリアする。
/// </summary>
void Application::UninitApp()
{
    if (m_hWnd != nullptr && IsWindow(m_hWnd))
    {
        DestroyWindow(m_hWnd);
    }
    // ウィンドウの登録を解除
    if (m_hInst != nullptr)
    {
        UnregisterClassW(ClassName, m_hInst);
    }

    m_hInst = nullptr;
    m_hWnd = nullptr;
}

/// <summary>
/// ウィンドウのメッセージを処理し、設定した頻度でゲームとImGuiを更新・描画して、FPSをタイトルバーに表示する。
/// </summary>
void Application::MainLoop()
{
    MSG msg = {};

    // ゲーム初期化処理
    if (!GameRuntime::Initialize()) return;

    // ImGui初期化
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    (void)io;

    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    if (!m_TestHiddenWindow)
        io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

    // プレイヤー向けImGui表示に必要な日本語グリフを読み込む。
    // 対応するWindows環境に同梱されるフォントを使い、
    // UIがデバッグ用のASCIIフォントへ依存しないようにする。
    ImFont* japaneseFont = io.Fonts->AddFontFromFileTTF(
        "assets/fonts/BIZUDPGothic-Regular.ttf",
        18.0f,
        nullptr,
        io.Fonts->GetGlyphRangesJapanese());

    if (japaneseFont != nullptr)
    {
        io.FontDefault = japaneseFont;
    }
    else
    {
        io.Fonts->AddFontDefault();
    }

    ImGui_ImplWin32_Init(m_hWnd);
    ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetDeviceContext());
    ImGui::StyleColorsDark(); // テーマ（お好みで）
    
    // FPS計測用変数
   int fpsCounter = 0;
   int currentFps;
   long long oldTick = GetTickCount64(); // 前回計測時の時間
   long long nowTick = oldTick; // 今回計測時の時間

   // FPS固定用変数
   LARGE_INTEGER liWork; // workがつく変数は作業用変数
   long long frequency;// どれくらい細かく時間をカウントできるか
   QueryPerformanceFrequency(&liWork);
   frequency = liWork.QuadPart;
   // 時間（単位：カウント）取得
   QueryPerformanceCounter(&liWork);
   long long oldCount = liWork.QuadPart;// 前回計測時の時間
   long long nowCount = oldCount;// 今回計測時の時間

   int renderHz = 60;
#if defined(_DEBUG)
   // 回帰テスト用に環境変数でFPSを指定できるようにする
   wchar_t testRenderHz[16] = {};
   if (GetEnvironmentVariableW(L"DX22_TEST_RENDER_HZ", testRenderHz, 16) > 0)
   {
       const int requestedHz = _wtoi(testRenderHz);
       if (requestedHz == 30 || requestedHz == 60 || requestedHz == 144)
           renderHz = requestedHz;
   }
#endif


   // ゲームループ
   while (1)
   {
       // 新たにメッセージがあれば
       if (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
       {
           // ウィンドウプロシージャにメッセージを送る
           TranslateMessage(&msg);
           DispatchMessageW(&msg);

           // 「WM_QUIT」メッセージを受け取ったらループを抜ける
           if (msg.message == WM_QUIT) {
               ApplicationLifecycle::Record(
                   "wm_quit_received", msg.hwnd, msg.message, msg.wParam, msg.lParam);
               break;
           }
       }
        else
       {
           QueryPerformanceCounter(&liWork);// 現在時間を取得
           nowCount = liWork.QuadPart;
           // 1/60秒が経過したか？
           if (nowCount >= oldCount + frequency / renderHz) {
			   const double frameMilliseconds =
				   static_cast<double>(nowCount - oldCount) * 1000.0 /
				   static_cast<double>(frequency);

               // ImGuiフレーム開始（Game::Draw()より前に必ず呼ぶ）
               ImGui_ImplDX11_NewFrame();
               ImGui_ImplWin32_NewFrame();
               ImGui::NewFrame();

			   const auto updateStarted = std::chrono::steady_clock::now();
               GameRuntime::Update(frameMilliseconds / 1000.0);
			   const auto updateFinished = std::chrono::steady_clock::now();

               // ゲーム描画
			   const auto drawStarted = std::chrono::steady_clock::now();
               GameRuntime::Draw();

               
               // ImGui描画（Game::Draw()より後に呼ぶ）
               ImGui::Render();
               ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

               ImGuiIO& io = ImGui::GetIO();
               if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
               {
                   ImGui::UpdatePlatformWindows();
                   ImGui::RenderPlatformWindowsDefault();
               }
			   const auto drawFinished = std::chrono::steady_clock::now();

			   const auto presentStarted = std::chrono::steady_clock::now();
               Renderer::DrawEnd();
			   const auto presentFinished = std::chrono::steady_clock::now();
			   const auto milliseconds = [](const auto& start, const auto& end)
			   {
				   return std::chrono::duration<double, std::milli>(end - start).count();
			   };
			   GameRuntime::RecordFrameTiming(
				   frameMilliseconds,
				   milliseconds(updateStarted, updateFinished),
				   milliseconds(drawStarted, drawFinished),
				   milliseconds(presentStarted, presentFinished));

               fpsCounter++; // ゲーム処理を実行したら＋１する
               oldCount = nowCount;
           }

           nowTick = GetTickCount64();

           // 1秒(1000ms)が経過したかチェック
           if (nowTick >= oldTick + 1000)
           {
               // FPSを計算し、変数に保存
               currentFps = fpsCounter;

               // タイトルバーに表示するための文字列を作成
               wchar_t titleBuffer[256];

               // 現在のウィンドウ名とFPSを組み合わせた文字列を作成
               swprintf_s(
                   titleBuffer,
                   256,
                   L"%ls [FPS: %d]",
                   WindowName, // 元のタイトル名
                   currentFps
               );

               // ウィンドウのタイトルバーを更新
               SetWindowTextW(m_hWnd, titleBuffer);

               // カウンタと時間をリセット
               fpsCounter = 0;
               oldTick = nowTick;
           }
        }
    }

   // ImGui終了処理
   ImGui_ImplDX11_Shutdown();
   ImGui_ImplWin32_Shutdown();
   ImGui::DestroyContext();

   // ゲーム終了処理
   ApplicationLifecycle::Record("shutdown_begin", m_hWnd);
   GameRuntime::Shutdown();
   ApplicationLifecycle::Record("shutdown_completed", m_hWnd);
}

/// <summary>
/// ImGuiと連携し、ウィンドウの終了、アクティブ状態、サイズ変更などのメッセージを処理する。
/// </summary>
LRESULT CALLBACK Application::WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CLOSE:
        ApplicationLifecycle::Record("wm_close_received", hWnd, uMsg, wParam, lParam);
        break;
    case WM_DESTROY:
        ApplicationLifecycle::Record("wm_destroy_received", hWnd, uMsg, wParam, lParam);
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_CLOSE)
            ApplicationLifecycle::Record("sc_close_received", hWnd, uMsg, wParam, lParam);
        break;
    case WM_QUERYENDSESSION:
        ApplicationLifecycle::Record("wm_queryendsession_received", hWnd, uMsg, wParam, lParam);
        break;
    case WM_ENDSESSION:
        ApplicationLifecycle::Record("wm_endsession_received", hWnd, uMsg, wParam, lParam);
        break;
    default:
        break;
    }

    if (ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam))
        return true;

    switch (uMsg)
    {
    case WM_DESTROY:// ウィンドウ破棄のメッセージ
        ApplicationLifecycle::Record("quit_requested_from_destroy", hWnd, WM_QUIT, 0, 0);
        PostQuitMessage(0);// 「WM_QUIT」メッセージを送る　→　アプリ終了
        break;

    case WM_CLOSE:  // 「x」ボタンが押されたら
    {
        int res = MessageBoxW(NULL, L"終了しますか？", L"確認", MB_OKCANCEL);
        GameRuntime::ResetFrameTiming();
        ApplicationLifecycle::Record("wm_close_result", hWnd, uMsg, wParam, lParam, res);
        if (res == IDOK) {
            ApplicationLifecycle::Record("close_destroy_requested", hWnd, uMsg, wParam, lParam);
            const BOOL destroyed = DestroyWindow(hWnd);  // 「WM_DESTROY」メッセージを送る
            ApplicationLifecycle::Record("close_destroy_result", hWnd, uMsg, wParam, lParam, destroyed);
        }
    }
    break;

    case WM_ACTIVATE:
        if (wParam == WA_INACTIVE) {
            // フルスクリーン表示かつメッセージボックス非表示なら
            if (m_IsFullscreen && !m_TestHiddenWindow &&
                !(lParam != 0 && ImGui::GetCurrentContext() != nullptr &&
                  ImGui::FindViewportByPlatformHandle(reinterpret_cast<void*>(lParam)) != nullptr))
            {
                // 別のアプリへ切り替えた場合のみ、ウインドウを最小化する（タスク切替時に背後に残る問題対策）
                ShowWindow(hWnd, SW_MINIMIZE);
            }
        }
        // 標準挙動を実行
        return DefWindowProcW(hWnd, uMsg, wParam, lParam);

    case WM_SIZE: //ウィンドウサイズに変更があったメッセージ

        GameRuntime::ResetFrameTiming();
        if (wParam != SIZE_MINIMIZED)
        {
            int width = LOWORD(lParam); //横幅
            int height = HIWORD(lParam); //縦幅
            Renderer::ResizeWindow(width, height);
        }
        break;

    case WM_EXITSIZEMOVE:
        GameRuntime::ResetFrameTiming();
        break;

    default:
        // 受け取ったメッセージに対してデフォルトの処理を実行
        return DefWindowProcW(hWnd, uMsg, wParam, lParam);
        break;
    }

    return 0;
}

