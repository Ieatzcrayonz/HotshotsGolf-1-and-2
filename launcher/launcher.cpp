// The front end of the two ports: the splash picture and a button for each
// game. A game runs as its own program from game1/ or game2/; the launcher
// hides while it runs and comes back when it ends.
//
// Mouse, keyboard (1, 2, arrows, Enter, Esc) and gamepad. The gamepad is read
// through the SDL3.dll the first game ships, loaded at run time, so the
// launcher itself needs nothing but Windows.
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>

namespace {

using namespace Gdiplus;

constexpr float kArtWidth = 1792.0f;
constexpr float kArtHeight = 1008.0f;
constexpr UINT_PTR kPadTimer = 1;
constexpr UINT kGameEnded = WM_APP + 1;

struct Game {
    const wchar_t *path;
    const wchar_t *number;
    const wchar_t *title;
    RectF area; // in the picture's pixels
    Color top, bottom;
};

const Game kGames[] = {
    {L"game1\\MulliganNative.exe", L"1", L"Open Tee", {478, 868, 370, 104}, {255, 255, 196, 30}, {255, 240, 122, 10}},
    {L"game2\\FairwayNative.exe", L"2", L"Open Tee 2", {866, 868, 370, 104}, {255, 150, 214, 40}, {255, 60, 146, 24}},
};
constexpr int kGameCount = 2;
const RectF kClose{1722, 18, 52, 52};

HWND window;
std::unique_ptr<Bitmap> art;     // the picture as shipped
std::unique_ptr<Bitmap> backdrop; // scaled to the window once
int selected = 0;
bool close_hot = false;
bool running = false;

// --- Gamepad -------------------------------------------------------------
// The few SDL3 functions used, by their documented signatures.
struct Pad {
    HMODULE library{};
    bool(__cdecl *init)(std::uint32_t){};
    void(__cdecl *update)(){};
    std::uint32_t *(__cdecl *list)(int *){};
    void *(__cdecl *open)(std::uint32_t){};
    void(__cdecl *close)(void *){};
    bool(__cdecl *button)(void *, int){};
    std::int16_t(__cdecl *axis)(void *, int){};
    bool(__cdecl *hint)(const char *, const char *){};
    void(__cdecl *release)(void *){};
    void(__cdecl *quit)(){};
    unsigned held{~0u}; // nothing counts as a press until it has been let go
    bool started{};
} pad;

constexpr unsigned kLeft = 1, kRight = 2, kConfirm = 4;

std::filesystem::path folder() {
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    return std::filesystem::path(name).parent_path();
}

void pad_start() {
    if (pad.library == nullptr) {
        pad.library = LoadLibraryW((folder() / L"game1" / L"SDL3.dll").c_str());
        if (pad.library == nullptr) return;
        const auto get = [](auto &function, const char *name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(GetProcAddress(pad.library, name));
            return function != nullptr;
        };
        if (!(get(pad.init, "SDL_Init") && get(pad.update, "SDL_UpdateGamepads") && get(pad.list, "SDL_GetGamepads") &&
              get(pad.open, "SDL_OpenGamepad") && get(pad.close, "SDL_CloseGamepad") &&
              get(pad.button, "SDL_GetGamepadButton") && get(pad.axis, "SDL_GetGamepadAxis") &&
              get(pad.hint, "SDL_SetHint") && get(pad.release, "SDL_free") && get(pad.quit, "SDL_Quit"))) {
            pad.init = nullptr;
            return;
        }
        pad.hint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
    }
    if (pad.init == nullptr) return;
    pad.started = pad.init(0x2000u); // SDL_INIT_GAMEPAD
    pad.held = ~0u;
}

void pad_stop() {
    if (pad.started) pad.quit();
    pad.started = false;
}

// Buttons pressed since the last call, on any gamepad.
unsigned pad_pressed() {
    if (!pad.started) return 0;
    pad.update();
    unsigned now = 0;
    int count = 0;
    if (std::uint32_t *ids = pad.list(&count); ids != nullptr) {
        for (int i = 0; i < count; ++i) {
            // Opening one that is open only counts the reference.
            void *gamepad = pad.open(ids[i]);
            if (gamepad == nullptr) continue;
            const int x = pad.axis(gamepad, 0);
            if (pad.button(gamepad, 13) || x < -16000) now |= kLeft;
            if (pad.button(gamepad, 14) || x > 16000) now |= kRight;
            if (pad.button(gamepad, 0) || pad.button(gamepad, 6)) now |= kConfirm; // south, start
        }
        pad.release(ids);
    }
    const unsigned pressed = now & ~pad.held;
    pad.held = now;
    return pressed;
}

// --- Drawing -------------------------------------------------------------
float scale() {
    RECT area;
    GetClientRect(window, &area);
    return static_cast<float>(area.right) / kArtWidth;
}

void rounded(GraphicsPath &path, const RectF &r, float radius) {
    const float d = radius * 2;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
}

void text(Graphics &g, const wchar_t *string, const RectF &area, float size, StringAlignment align, float outline) {
    const FontFamily family(L"Segoe UI");
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    GraphicsPath path;
    path.AddString(string, -1, &family, FontStyleBold, size, area, &format);
    Pen edge(Color(255, 22, 16, 52), outline);
    edge.SetLineJoin(LineJoinRound);
    g.DrawPath(&edge, &path);
    const SolidBrush fill(Color(255, 255, 255, 255));
    g.FillPath(&fill, &path);
}

void paint(HDC target) {
    RECT client;
    GetClientRect(window, &client);
    if (client.right <= 0 || client.bottom <= 0) return;
    if (!backdrop || static_cast<LONG>(backdrop->GetWidth()) != client.right) {
        backdrop = std::make_unique<Bitmap>(client.right, client.bottom, PixelFormat32bppPARGB);
        Graphics g(backdrop.get());
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        if (art) g.DrawImage(art.get(), Rect(0, 0, client.right, client.bottom));
    }
    Bitmap frame(client.right, client.bottom, PixelFormat32bppPARGB);
    {
        Graphics g(&frame);
        g.DrawImage(backdrop.get(), 0, 0, client.right, client.bottom);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.ScaleTransform(scale(), scale());
        for (int i = 0; i < kGameCount; ++i) {
            const Game &game = kGames[i];
            RectF r = game.area;
            const bool lit = i == selected;
            if (lit) r.Inflate(7, 5);
            RectF drop = r;
            drop.Offset(0, 8);
            GraphicsPath shadow, body;
            rounded(shadow, drop, 24);
            rounded(body, r, 24);
            const SolidBrush dark(Color(255, 22, 16, 52));
            g.FillPath(&dark, &shadow);
            const LinearGradientBrush fill(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), game.top, game.bottom);
            g.FillPath(&fill, &body);
            Pen edge(lit ? Color(255, 255, 255, 255) : Color(255, 22, 16, 52), lit ? 7.0f : 5.0f);
            g.DrawPath(&edge, &body);
            text(g, game.number, RectF(r.X + 14, r.Y, 70, r.Height), 66, StringAlignmentCenter, 10);
            text(g, game.title, RectF(r.X + 84, r.Y, r.Width - 96, r.Height), 44, StringAlignmentCenter, 8);
        }
        const SolidBrush disc(close_hot ? Color(255, 214, 48, 48) : Color(170, 22, 16, 52));
        g.FillEllipse(&disc, kClose);
        Pen cross(Color(255, 255, 255, 255), 5);
        g.DrawLine(&cross, kClose.X + 17, kClose.Y + 17, kClose.GetRight() - 17, kClose.GetBottom() - 17);
        g.DrawLine(&cross, kClose.GetRight() - 17, kClose.Y + 17, kClose.X + 17, kClose.GetBottom() - 17);
    }
    Graphics(target).DrawImage(&frame, 0, 0, client.right, client.bottom);
}

// --- Starting a game -----------------------------------------------------
DWORD WINAPI wait_for_game(void *process) {
    WaitForSingleObject(process, INFINITE);
    CloseHandle(process);
    PostMessageW(window, kGameEnded, 0, 0);
    return 0;
}

void start(int index) {
    if (running) return;
    const std::filesystem::path program = folder() / kGames[index].path;
    std::wstring command = L"\"" + program.wstring() + L"\"";
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION process{};
    // Without a console window for the game's log.
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        program.parent_path().c_str(), &startup, &process)) {
        const std::wstring message = L"Could not start\n" + program.wstring() +
                                     L"\n\nUnpack the whole zip into a folder and start HotshotsGolf.exe from there.";
        MessageBoxW(window, message.c_str(), L"Hotshots Golf 1 and 2", MB_ICONERROR);
        return;
    }
    running = true;
    KillTimer(window, kPadTimer);
    pad_stop(); // the game gets the gamepad to itself
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    ShowWindow(window, SW_HIDE);
    if (HANDLE thread = CreateThread(nullptr, 0, wait_for_game, process.hProcess, 0, nullptr); thread != nullptr)
        CloseHandle(thread);
}

void select(int index) {
    if (index == selected) return;
    selected = index;
    InvalidateRect(window, nullptr, FALSE);
}

int game_at(float x, float y) {
    for (int i = 0; i < kGameCount; ++i)
        if (kGames[i].area.Contains(x, y)) return i;
    return -1;
}

LRESULT CALLBACK procedure(HWND handle, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(handle, &ps);
        paint(dc);
        EndPaint(handle, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const float x = GET_X_LPARAM(lparam) / scale(), y = GET_Y_LPARAM(lparam) / scale();
        const int over = game_at(x, y);
        if (over >= 0) select(over);
        const bool hot = kClose.Contains(x, y) != FALSE;
        if (hot != close_hot) {
            close_hot = hot;
            InvalidateRect(handle, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, over >= 0 || hot ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        const float x = GET_X_LPARAM(lparam) / scale(), y = GET_Y_LPARAM(lparam) / scale();
        if (game_at(x, y) < 0 && !kClose.Contains(x, y)) { // drag the window by its picture
            ReleaseCapture();
            SendMessageW(handle, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const float x = GET_X_LPARAM(lparam) / scale(), y = GET_Y_LPARAM(lparam) / scale();
        if (const int over = game_at(x, y); over >= 0) start(over);
        else if (kClose.Contains(x, y)) DestroyWindow(handle);
        return 0;
    }
    case WM_KEYDOWN:
        if (lparam & (1 << 30)) return 0; // held
        switch (wparam) {
        case '1': case VK_NUMPAD1: select(0); start(0); break;
        case '2': case VK_NUMPAD2: select(1); start(1); break;
        case VK_LEFT: select(0); break;
        case VK_RIGHT: select(1); break;
        case VK_TAB: select(1 - selected); break;
        case VK_RETURN: case VK_SPACE: start(selected); break;
        case VK_ESCAPE: DestroyWindow(handle); break;
        }
        return 0;
    case WM_TIMER:
        if (wparam == kPadTimer) {
            const unsigned pressed = pad_pressed();
            if (GetForegroundWindow() != handle) return 0;
            if (pressed & kLeft) select(0);
            if (pressed & kRight) select(1);
            if (pressed & kConfirm) start(selected);
        }
        return 0;
    case kGameEnded:
        running = false;
        ShowWindow(handle, SW_SHOW);
        SetForegroundWindow(handle);
        pad_start();
        SetTimer(handle, kPadTimer, 16, nullptr);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(handle, message, wparam, lparam);
}

std::unique_ptr<Bitmap> load_art(HINSTANCE instance) {
    HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (resource == nullptr) return {};
    const DWORD size = SizeofResource(instance, resource);
    const void *data = LockResource(LoadResource(instance, resource));
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (memory == nullptr) return {};
    memcpy(GlobalLock(memory), data, size);
    GlobalUnlock(memory);
    IStream *stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(memory, TRUE, &stream))) return {};
    // GDI+ reads from the stream for the picture's whole life, so it stays.
    return std::make_unique<Bitmap>(stream);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    GdiplusStartupInput input;
    ULONG_PTR token{};
    GdiplusStartup(&token, &input, nullptr);
    art = load_art(instance);

    WNDCLASSEXW type{sizeof type};
    type.lpfnWndProc = procedure;
    type.hInstance = instance;
    type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    type.lpszClassName = L"HotshotsGolfLauncher";
    RegisterClassExW(&type);

    // Three quarters of the screen, in the picture's own shape.
    const POINT origin{0, 0};
    MONITORINFO monitor{sizeof monitor};
    GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const RECT &work = monitor.rcWork;
    const float fit = std::min((work.right - work.left) * 0.75f / kArtWidth, (work.bottom - work.top) * 0.85f / kArtHeight);
    const int width = static_cast<int>(kArtWidth * fit), height = static_cast<int>(kArtHeight * fit);
    window = CreateWindowExW(WS_EX_APPWINDOW, type.lpszClassName, L"Hotshots Golf 1 and 2", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
                             (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2, width, height,
                             nullptr, nullptr, instance, nullptr);
    if (window == nullptr) return 1;
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    pad_start();
    SetTimer(window, kPadTimer, 16, nullptr);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    pad_stop();
    backdrop.reset();
    art.reset();
    GdiplusShutdown(token);
    return 0;
}
