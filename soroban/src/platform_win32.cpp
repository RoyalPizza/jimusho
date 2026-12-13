#include "platform.hpp"

#include "log.hpp"
#include "resource.hpp"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include <cstring>
#include <string>
#include <vector>

constexpr const wchar_t* WINDOW_CLASS = L"SorobanWindow";
constexpr const wchar_t* MESSAGE_BOX_TITLE = L"Soroban";
constexpr float BASE_DPI = 96.0f;
constexpr const wchar_t* FONT_LOCALE = L"en-us";
// Enough for every size and alignment the app uses; the cache is emptied if it ever fills.
constexpr size_t MAX_TEXT_FORMATS = 64;
// Text layouts for measuring are this big, so a line never wraps or clips.
constexpr float MEASURE_LAYOUT_SIZE = 100000.0f;
constexpr float COLOR_SCALE = 1.0f / 255.0f;
// Keeps the window's own DWM border from painting over the frame when it loses focus.
constexpr LPARAM NC_ACTIVATE_NO_REPAINT = -1;

struct TextFormat
{
    float size = 0.0f;
    TextAlign align = TextAlign::LEFT;
    IDWriteTextFormat* format = nullptr;
};

struct KeyMap
{
    WPARAM virtual_key;
    PlatformKey key;
};

static constexpr KeyMap KEY_MAP[] = {
    { VK_RETURN, PlatformKey::ENTER },
    { VK_ESCAPE, PlatformKey::ESCAPE },
    { VK_BACK, PlatformKey::BACKSPACE },
    { 'C', PlatformKey::C },
    { 'V', PlatformKey::V },
};

// The one window and everything drawn into it.
static HWND window = nullptr;
static int base_width = 0;
static int base_height = 0;
static float window_scale = 1.0f;
static bool tracking_mouse = false;
static bool com_started = false;

// Events from window_proc, read by platform_wait_event / platform_poll_event.
static std::vector<PlatformEvent> events;
static size_t next_event = 0;

static ID2D1Factory* d2d_factory = nullptr;
static IDWriteFactory* dwrite_factory = nullptr;
static IWICImagingFactory* wic_factory = nullptr;

static ID2D1HwndRenderTarget* window_target = nullptr;
static ID2D1SolidColorBrush* window_brush = nullptr;
static IWICBitmap* capture_bitmap = nullptr;
static ID2D1RenderTarget* capture_target = nullptr;
static ID2D1SolidColorBrush* capture_brush = nullptr;

// What the drawing functions draw to: the window's target or the capture target.
static ID2D1RenderTarget* target = nullptr;
static ID2D1SolidColorBrush* brush = nullptr;

static std::wstring font_family = L"Segoe UI";
static std::vector<TextFormat> text_formats;

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
static void push_event(const PlatformEvent& event);
static void push_mouse_event(PlatformEventType type, LPARAM lparam);
static void push_key_event(WPARAM virtual_key);
static void on_dpi_changed(WPARAM wparam, LPARAM lparam);
static void set_scaled_window_size(int left, int top);
static bool create_window_target();
static void release_window_target();
static void release_capture();
static void release_text_formats();
static void release_object(IUnknown* object);
static bool save_png(IWICBitmap* bitmap, const char* path);
static IDWriteTextFormat* get_text_format(float size, TextAlign align);
static D2D1_COLOR_F to_d2d_color(Color color);
static D2D1_RECT_F to_d2d_rect(Rect rect);
static std::wstring to_wide(const char* text);
static void to_utf8(const wchar_t* text, std::string& utf8);

bool platform_init()
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(hr))
    {
        log_error("CoInitializeEx failed: 0x%08lx", (unsigned long)hr);
        return false;
    }
    com_started = true;

    hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr,
                           (void**)&d2d_factory);
    if (FAILED(hr))
    {
        log_error("D2D1CreateFactory failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                             (IUnknown**)&dwrite_factory);
    if (FAILED(hr))
    {
        log_error("DWriteCreateFactory failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                          __uuidof(IWICImagingFactory), (void**)&wic_factory);
    if (FAILED(hr))
    {
        log_error("WIC imaging factory failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    return true;
}

void platform_shutdown()
{
    release_capture();
    release_window_target();
    release_text_formats();

    if (window != nullptr)
    {
        DestroyWindow(window);
        window = nullptr;
    }

    release_object(wic_factory);
    wic_factory = nullptr;
    release_object(dwrite_factory);
    dwrite_factory = nullptr;
    release_object(d2d_factory);
    d2d_factory = nullptr;

    if (com_started)
    {
        CoUninitialize();
        com_started = false;
    }
}

void platform_get_arguments(std::vector<std::string>& args)
{
    args.clear();

    int count = 0;
    wchar_t** wide_args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wide_args == nullptr)
    {
        return;
    }

    for (int i = 0; i < count; i++)
    {
        std::string arg;
        to_utf8(wide_args[i], arg);
        args.push_back(arg);
    }
    LocalFree(wide_args);
}

bool platform_create_window(const char* title, int width, int height, bool visible)
{
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW window_class = {};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(RESOURCE_APP_ICON));
    window_class.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(RESOURCE_APP_ICON),
                                             IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                             GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = WINDOW_CLASS;
    if (RegisterClassExW(&window_class) == 0)
    {
        log_error("RegisterClassExW failed: %lu", GetLastError());
        return false;
    }

    base_width = width;
    base_height = height;

    // Open on the monitor the mouse is on. The window is created there at 100% first, so
    // GetDpiForWindow reports that monitor's DPI.
    POINT cursor = {};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO monitor_info = {};
    monitor_info.cbSize = sizeof(monitor_info);
    GetMonitorInfoW(monitor, &monitor_info);
    RECT work = monitor_info.rcWork;

    // A caption style keeps the DWM shadow, rounded corners and minimize animation;
    // WM_NCCALCSIZE then hands the whole window to the client area, so we draw the title bar.
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    std::wstring wide_title = to_wide(title);
    window = CreateWindowExW(0, WINDOW_CLASS, wide_title.c_str(), style, work.left, work.top,
                             width, height, nullptr, nullptr, instance, nullptr);
    if (window == nullptr)
    {
        log_error("CreateWindowExW failed: %lu", GetLastError());
        return false;
    }

    window_scale = (float)GetDpiForWindow(window) / BASE_DPI;
    int scaled_width = (int)((float)width * window_scale + 0.5f);
    int scaled_height = (int)((float)height * window_scale + 0.5f);
    int left = work.left + ((work.right - work.left) - scaled_width) / 2;
    int top = work.top + ((work.bottom - work.top) - scaled_height) / 2;
    set_scaled_window_size(left, top);

    RECT window_rect = {};
    RECT client_rect = {};
    GetWindowRect(window, &window_rect);
    GetClientRect(window, &client_rect);
    log_info("window %ldx%ld, client %ldx%ld, scale %.2f", window_rect.right - window_rect.left,
             window_rect.bottom - window_rect.top, client_rect.right, client_rect.bottom,
             window_scale);

    DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));

    if (!create_window_target())
    {
        return false;
    }

    if (visible)
    {
        ShowWindow(window, SW_SHOW);
        UpdateWindow(window);
    }
    return true;
}

float platform_window_scale()
{
    return window_scale;
}

void platform_wait_event(PlatformEvent& event)
{
    while (next_event >= events.size())
    {
        events.clear();
        next_event = 0;

        MSG msg = {};
        BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result <= 0)
        {
            PlatformEvent close;
            close.type = PlatformEventType::CLOSE;
            push_event(close);
            break;
        }

        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    event = events[next_event];
    next_event++;
}

bool platform_poll_event(PlatformEvent& event)
{
    if (next_event >= events.size())
    {
        events.clear();
        next_event = 0;

        MSG msg = {};
        while (events.empty() && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                PlatformEvent close;
                close.type = PlatformEventType::CLOSE;
                push_event(close);
                break;
            }

            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (events.empty())
        {
            return false;
        }
    }

    event = events[next_event];
    next_event++;
    return true;
}

void platform_begin_window_drag()
{
    // Hands the drag to Windows' own move loop, as if the title bar were a real caption.
    ReleaseCapture();
    SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, 0);
}

void platform_minimize_window()
{
    ShowWindow(window, SW_MINIMIZE);
}

bool platform_set_font_family(const char* family)
{
    std::wstring wide_family = to_wide(family);

    IDWriteFontCollection* fonts = nullptr;
    HRESULT hr = dwrite_factory->GetSystemFontCollection(&fonts, FALSE);
    if (FAILED(hr))
    {
        log_error("GetSystemFontCollection failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    UINT32 index = 0;
    BOOL exists = FALSE;
    hr = fonts->FindFamilyName(wide_family.c_str(), &index, &exists);
    fonts->Release();
    if (FAILED(hr) || !exists)
    {
        return false;
    }

    font_family = wide_family;
    release_text_formats();
    return true;
}

void platform_begin_frame(Color color)
{
    if (window_target == nullptr && !create_window_target())
    {
        target = nullptr;
        brush = nullptr;
        return;
    }

    target = window_target;
    brush = window_brush;
    target->BeginDraw();
    D2D1_COLOR_F clear = to_d2d_color(color);
    target->Clear(&clear);
}

bool platform_end_frame()
{
    if (target == nullptr)
    {
        return false;
    }

    HRESULT hr = window_target->EndDraw();
    target = nullptr;
    brush = nullptr;

    // The GPU device was lost: make a new target and draw again.
    if (hr == D2DERR_RECREATE_TARGET)
    {
        release_window_target();
        InvalidateRect(window, nullptr, FALSE);
        return false;
    }

    if (FAILED(hr))
    {
        log_error("EndDraw failed: 0x%08lx", (unsigned long)hr);
        return false;
    }
    return true;
}

bool platform_begin_capture(Color color)
{
    RECT client = {};
    GetClientRect(window, &client);
    UINT width = (UINT)(client.right - client.left);
    UINT height = (UINT)(client.bottom - client.top);

    HRESULT hr = wic_factory->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA,
                                           WICBitmapCacheOnLoad, &capture_bitmap);
    if (FAILED(hr))
    {
        log_error("CreateBitmap failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    D2D1_RENDER_TARGET_PROPERTIES properties = {};
    properties.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    properties.dpiX = BASE_DPI;
    properties.dpiY = BASE_DPI;
    hr = d2d_factory->CreateWicBitmapRenderTarget(capture_bitmap, &properties, &capture_target);
    if (FAILED(hr))
    {
        log_error("CreateWicBitmapRenderTarget failed: 0x%08lx", (unsigned long)hr);
        release_capture();
        return false;
    }

    D2D1_COLOR_F white = { 1.0f, 1.0f, 1.0f, 1.0f };
    hr = capture_target->CreateSolidColorBrush(&white, nullptr, &capture_brush);
    if (FAILED(hr))
    {
        log_error("CreateSolidColorBrush failed: 0x%08lx", (unsigned long)hr);
        release_capture();
        return false;
    }

    target = capture_target;
    brush = capture_brush;
    target->BeginDraw();
    D2D1_COLOR_F clear = to_d2d_color(color);
    target->Clear(&clear);
    return true;
}

bool platform_end_capture(const char* path)
{
    HRESULT hr = capture_target->EndDraw();
    target = nullptr;
    brush = nullptr;

    bool ok = SUCCEEDED(hr);
    if (!ok)
    {
        log_error("EndDraw failed: 0x%08lx", (unsigned long)hr);
    }
    else
    {
        ok = save_png(capture_bitmap, path);
    }

    release_capture();
    return ok;
}

void platform_fill_rect(Rect rect, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    D2D1_RECT_F d2d_rect = to_d2d_rect(rect);
    target->FillRectangle(&d2d_rect, brush);
}

void platform_fill_round_rect(Rect rect, float radius, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    D2D1_ROUNDED_RECT rounded = { to_d2d_rect(rect), radius, radius };
    target->FillRoundedRectangle(&rounded, brush);
}

void platform_draw_round_rect(Rect rect, float radius, float line_width, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    D2D1_ROUNDED_RECT rounded = { to_d2d_rect(rect), radius, radius };
    target->DrawRoundedRectangle(&rounded, brush, line_width, nullptr);
}

void platform_fill_circle(float x, float y, float radius, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    D2D1_ELLIPSE ellipse = { { x, y }, radius, radius };
    target->FillEllipse(&ellipse, brush);
}

void platform_draw_circle(float x, float y, float radius, float line_width, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    D2D1_ELLIPSE ellipse = { { x, y }, radius, radius };
    target->DrawEllipse(&ellipse, brush, line_width, nullptr);
}

void platform_draw_line(float x1, float y1, float x2, float y2, float line_width, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    target->DrawLine({ x1, y1 }, { x2, y2 }, brush, line_width, nullptr);
}

void platform_draw_text(const char* text, Rect rect, float size, TextAlign align, Color color)
{
    if (target == nullptr)
    {
        return;
    }

    IDWriteTextFormat* format = get_text_format(size, align);
    if (format == nullptr)
    {
        return;
    }

    std::wstring wide = to_wide(text);
    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    D2D1_RECT_F d2d_rect = to_d2d_rect(rect);
    target->DrawText(wide.c_str(), (UINT32)wide.size(), format, &d2d_rect, brush,
                     D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
}

float platform_measure_text(const char* text, float size)
{
    IDWriteTextFormat* format = get_text_format(size, TextAlign::LEFT);
    if (format == nullptr)
    {
        return 0.0f;
    }

    std::wstring wide = to_wide(text);
    IDWriteTextLayout* layout = nullptr;
    HRESULT hr =
        dwrite_factory->CreateTextLayout(wide.c_str(), (UINT32)wide.size(), format,
                                         MEASURE_LAYOUT_SIZE, MEASURE_LAYOUT_SIZE, &layout);
    if (FAILED(hr))
    {
        return 0.0f;
    }

    DWRITE_TEXT_METRICS metrics = {};
    hr = layout->GetMetrics(&metrics);
    layout->Release();
    if (FAILED(hr))
    {
        return 0.0f;
    }
    return metrics.widthIncludingTrailingWhitespace;
}

void platform_push_clip(Rect rect)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_RECT_F d2d_rect = to_d2d_rect(rect);
    target->PushAxisAlignedClip(&d2d_rect, D2D1_ANTIALIAS_MODE_ALIASED);
}

void platform_pop_clip()
{
    if (target == nullptr)
    {
        return;
    }

    target->PopAxisAlignedClip();
}

bool platform_set_clipboard_text(const std::string& text)
{
    std::wstring wide = to_wide(text.c_str());
    size_t bytes = (wide.size() + 1) * sizeof(wchar_t);

    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory == nullptr)
    {
        return false;
    }

    void* data = GlobalLock(memory);
    if (data == nullptr)
    {
        GlobalFree(memory);
        return false;
    }
    memcpy(data, wide.c_str(), bytes);
    GlobalUnlock(memory);

    if (!OpenClipboard(window))
    {
        GlobalFree(memory);
        return false;
    }

    EmptyClipboard();
    // On success the clipboard owns the memory.
    bool ok = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
    if (!ok)
    {
        GlobalFree(memory);
    }
    CloseClipboard();
    return ok;
}

bool platform_get_clipboard_text(std::string& text)
{
    if (!OpenClipboard(window))
    {
        return false;
    }

    bool ok = false;
    HANDLE memory = GetClipboardData(CF_UNICODETEXT);
    if (memory != nullptr)
    {
        const wchar_t* data = (const wchar_t*)GlobalLock(memory);
        if (data != nullptr)
        {
            to_utf8(data, text);
            GlobalUnlock(memory);
            ok = true;
        }
    }

    CloseClipboard();
    return ok;
}

void platform_show_error(const char* message)
{
    log_error("%s", message);
    std::wstring wide = to_wide(message);
    MessageBoxW(window, wide.c_str(), MESSAGE_BOX_TITLE, MB_OK | MB_ICONERROR);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg)
    {
        case WM_NCCALCSIZE:
            // The whole window is client area: no system title bar or border. Returning 0
            // leaves the proposed rectangle as the client rectangle, for both forms of the
            // message (wparam FALSE at creation, TRUE on later size changes).
            return 0;

        case WM_NCHITTEST:
            return HTCLIENT;

        case WM_NCACTIVATE:
            return DefWindowProcW(hwnd, msg, wparam, NC_ACTIVATE_NO_REPAINT);

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            ValidateRect(hwnd, nullptr);
            PlatformEvent event;
            event.type = PlatformEventType::PAINT;
            push_event(event);
            return 0;
        }

        case WM_SIZE:
            if (window_target != nullptr)
            {
                D2D1_SIZE_U size = { (UINT32)LOWORD(lparam), (UINT32)HIWORD(lparam) };
                window_target->Resize(&size);
            }
            return 0;

        case WM_DPICHANGED:
            on_dpi_changed(wparam, lparam);
            return 0;

        case WM_MOUSEMOVE:
            if (!tracking_mouse)
            {
                TRACKMOUSEEVENT track = {};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd;
                tracking_mouse = TrackMouseEvent(&track) != FALSE;
            }
            push_mouse_event(PlatformEventType::MOUSE_MOVE, lparam);
            return 0;

        case WM_MOUSELEAVE:
        {
            tracking_mouse = false;
            PlatformEvent event;
            event.type = PlatformEventType::MOUSE_LEAVE;
            push_event(event);
            return 0;
        }

        case WM_LBUTTONDOWN:
            SetCapture(hwnd);
            push_mouse_event(PlatformEventType::MOUSE_DOWN, lparam);
            return 0;

        case WM_LBUTTONUP:
            ReleaseCapture();
            push_mouse_event(PlatformEventType::MOUSE_UP, lparam);
            return 0;

        case WM_KEYDOWN:
            push_key_event(wparam);
            return 0;

        case WM_CHAR:
        {
            // Control characters (Enter, Backspace, Ctrl+C) arrive as WM_KEYDOWN instead, and
            // the app types nothing outside the Basic Multilingual Plane.
            bool control = wparam < 0x20 || wparam == 0x7F;
            bool surrogate = wparam >= 0xD800 && wparam <= 0xDFFF;
            if (!control && !surrogate)
            {
                PlatformEvent event;
                event.type = PlatformEventType::CHAR;
                event.codepoint = (uint32_t)wparam;
                push_event(event);
            }
            return 0;
        }

        case WM_CLOSE:
        {
            // The app decides when to close (Alt+F4, taskbar Close).
            PlatformEvent event;
            event.type = PlatformEventType::CLOSE;
            push_event(event);
            return 0;
        }
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static void push_event(const PlatformEvent& event)
{
    events.push_back(event);
}

static void push_mouse_event(PlatformEventType type, LPARAM lparam)
{
    PlatformEvent event;
    event.type = type;
    event.x = (float)GET_X_LPARAM(lparam);
    event.y = (float)GET_Y_LPARAM(lparam);
    push_event(event);
}

static void push_key_event(WPARAM virtual_key)
{
    for (const KeyMap& map : KEY_MAP)
    {
        if (map.virtual_key == virtual_key)
        {
            PlatformEvent event;
            event.type = PlatformEventType::KEY_DOWN;
            event.key = map.key;
            event.ctrl = GetKeyState(VK_CONTROL) < 0;
            push_event(event);
            return;
        }
    }
}

static void on_dpi_changed(WPARAM wparam, LPARAM lparam)
{
    // Moved to a monitor with another scale. Keep the position Windows suggests but size the
    // window from its 100% size, so rounding never drifts.
    window_scale = (float)HIWORD(wparam) / BASE_DPI;
    const RECT* suggested = (const RECT*)lparam;
    set_scaled_window_size(suggested->left, suggested->top);

    PlatformEvent event;
    event.type = PlatformEventType::SCALE_CHANGED;
    event.scale = window_scale;
    push_event(event);
}

static void set_scaled_window_size(int left, int top)
{
    int width = (int)((float)base_width * window_scale + 0.5f);
    int height = (int)((float)base_height * window_scale + 0.5f);
    SetWindowPos(window, nullptr, left, top, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static bool create_window_target()
{
    RECT client = {};
    GetClientRect(window, &client);

    // Software rendering: a frame is a few hundred shapes drawn only on input, and skipping the
    // GPU driver cuts private memory from about 39 MB to 10 MB. 96 DPI, so one Direct2D unit
    // is one pixel; the app does its own scaling.
    D2D1_RENDER_TARGET_PROPERTIES properties = {};
    properties.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    properties.dpiX = BASE_DPI;
    properties.dpiY = BASE_DPI;

    D2D1_HWND_RENDER_TARGET_PROPERTIES hwnd_properties = {};
    hwnd_properties.hwnd = window;
    hwnd_properties.pixelSize = { (UINT32)(client.right - client.left),
                                  (UINT32)(client.bottom - client.top) };
    hwnd_properties.presentOptions = D2D1_PRESENT_OPTIONS_NONE;

    HRESULT hr =
        d2d_factory->CreateHwndRenderTarget(&properties, &hwnd_properties, &window_target);
    if (FAILED(hr))
    {
        log_error("CreateHwndRenderTarget failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    D2D1_COLOR_F white = { 1.0f, 1.0f, 1.0f, 1.0f };
    hr = window_target->CreateSolidColorBrush(&white, nullptr, &window_brush);
    if (FAILED(hr))
    {
        log_error("CreateSolidColorBrush failed: 0x%08lx", (unsigned long)hr);
        release_window_target();
        return false;
    }
    return true;
}

static void release_window_target()
{
    release_object(window_brush);
    window_brush = nullptr;
    release_object(window_target);
    window_target = nullptr;
}

static void release_capture()
{
    release_object(capture_brush);
    capture_brush = nullptr;
    release_object(capture_target);
    capture_target = nullptr;
    release_object(capture_bitmap);
    capture_bitmap = nullptr;
}

static void release_text_formats()
{
    for (TextFormat& text_format : text_formats)
    {
        release_object(text_format.format);
    }
    text_formats.clear();
}

static void release_object(IUnknown* object)
{
    if (object != nullptr)
    {
        object->Release();
    }
}

static bool save_png(IWICBitmap* bitmap, const char* path)
{
    std::wstring wide_path = to_wide(path);
    UINT width = 0;
    UINT height = 0;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;

    // Each step runs only if every step before it succeeded.
    HRESULT hr = bitmap->GetSize(&width, &height);
    if (SUCCEEDED(hr))
    {
        hr = wic_factory->CreateStream(&stream);
    }
    if (SUCCEEDED(hr))
    {
        hr = stream->InitializeFromFilename(wide_path.c_str(), GENERIC_WRITE);
    }
    if (SUCCEEDED(hr))
    {
        hr = wic_factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    }
    if (SUCCEEDED(hr))
    {
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    }
    if (SUCCEEDED(hr))
    {
        hr = encoder->CreateNewFrame(&frame, nullptr);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->Initialize(nullptr);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->SetSize(width, height);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->SetPixelFormat(&format);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->WriteSource(bitmap, nullptr);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->Commit();
    }
    if (SUCCEEDED(hr))
    {
        hr = encoder->Commit();
    }

    release_object(frame);
    release_object(encoder);
    release_object(stream);

    if (FAILED(hr))
    {
        log_error("saving PNG failed: 0x%08lx", (unsigned long)hr);
        return false;
    }
    return true;
}

static IDWriteTextFormat* get_text_format(float size, TextAlign align)
{
    for (const TextFormat& text_format : text_formats)
    {
        if (text_format.size == size && text_format.align == align)
        {
            return text_format.format;
        }
    }

    if (text_formats.size() >= MAX_TEXT_FORMATS)
    {
        release_text_formats();
    }

    IDWriteTextFormat* format = nullptr;
    HRESULT hr = dwrite_factory->CreateTextFormat(
        font_family.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, FONT_LOCALE, &format);
    if (FAILED(hr))
    {
        log_error("CreateTextFormat failed: 0x%08lx", (unsigned long)hr);
        return nullptr;
    }

    DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
    switch (align)
    {
        case TextAlign::LEFT:
            alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
            break;
        case TextAlign::CENTER:
            alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
            break;
        case TextAlign::RIGHT:
            alignment = DWRITE_TEXT_ALIGNMENT_TRAILING;
            break;
    }
    format->SetTextAlignment(alignment);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    TextFormat text_format;
    text_format.size = size;
    text_format.align = align;
    text_format.format = format;
    text_formats.push_back(text_format);
    return format;
}

static D2D1_COLOR_F to_d2d_color(Color color)
{
    return D2D1_COLOR_F{ (float)color.r * COLOR_SCALE, (float)color.g * COLOR_SCALE,
                         (float)color.b * COLOR_SCALE, (float)color.a * COLOR_SCALE };
}

static D2D1_RECT_F to_d2d_rect(Rect rect)
{
    return D2D1_RECT_F{ rect.x, rect.y, rect.x + rect.width, rect.y + rect.height };
}

static std::wstring to_wide(const char* text)
{
    int len = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (len <= 1)
    {
        return std::wstring();
    }

    std::wstring wide((size_t)len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wide.data(), len);
    wide.resize((size_t)len - 1);
    return wide;
}

static void to_utf8(const wchar_t* text, std::string& utf8)
{
    utf8.clear();
    int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
    {
        return;
    }

    utf8.resize((size_t)len);
    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8.data(), len, nullptr, nullptr);
    utf8.resize((size_t)len - 1);
}
