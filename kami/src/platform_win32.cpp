#include "platform.hpp"

#include "log.hpp"
#include "resource.hpp"

#include <windows.h>
#include <crtdbg.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <imm.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

constexpr const wchar_t* WINDOW_CLASS = L"KamiWindow";
constexpr const wchar_t* MESSAGE_BOX_TITLE = L"Kami";
constexpr float BASE_DPI = 96.0f;
constexpr const wchar_t* FONT_LOCALE = L"en-us";
// Enough for every size and alignment the app uses; the cache is emptied if it ever fills.
constexpr size_t MAX_TEXT_FORMATS = 64;
// Text layouts for measuring are this big, so a line never wraps or clips.
constexpr float MEASURE_LAYOUT_SIZE = 100000.0f;
constexpr float COLOR_SCALE = 1.0f / 255.0f;
// Keeps the window's own DWM border from painting over the frame when it loses focus.
constexpr LPARAM NC_ACTIVATE_NO_REPAINT = -1;
// Resize border inside the window edge, at 100% scale.
constexpr float RESIZE_BORDER = 6.0f;
// Dashes for platform_draw_dashed_line, in line widths.
constexpr float DASH_LENGTH = 4.0f;
constexpr const wchar_t* TEMP_SUFFIX = L".kami-tmp";
constexpr const wchar_t* RTF_CLIPBOARD_FORMAT = L"Rich Text Format";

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

// A colour over a stretch of a layout's text, in UTF-16 units.
struct ColorRange
{
    UINT32 start;
    UINT32 length;
    uint32_t color;
};

// One paragraph's DirectWrite layout and what's needed to use it with UTF-8 offsets.
// A picture in a layout: its UTF-16 position and how it's drawn.
struct LayoutPicture
{
    UINT32 unit = 0;
    int picture = 0;
    float width = 0.0f;
    float height = 0.0f;
};

// A decoded picture, and its Direct2D copy for the target that last drew it.
struct PictureSlot
{
    IWICBitmap* bitmap = nullptr;
    ID2D1Bitmap* drawn = nullptr;
    uint64_t drawn_generation = 0;
};

struct LayoutSlot
{
    IDWriteTextLayout* layout = nullptr;
    std::vector<LayoutPicture> pictures;
    std::vector<UINT32> unit_of_byte; // UTF-8 byte offset -> UTF-16 unit (size: bytes + 1)
    std::vector<size_t> byte_of_unit; // UTF-16 unit -> UTF-8 byte offset (size: units + 1)
    std::vector<ColorRange> colors;
    std::vector<ColorRange> highlights;
};

// File types for the Open and Save dialogs, in FileKind order.
struct FileTypeInfo
{
    FileKind kind;
    const wchar_t* name;
    const wchar_t* pattern;
    const wchar_t* extension;
};

static const FileTypeInfo FILE_TYPES[] = {
    { FileKind::RTF, L"Rich Text Format (RTF)", L"*.rtf", L"rtf" },
    { FileKind::TEXT, L"Plain text", L"*.txt", L"txt" },
    { FileKind::MARKDOWN, L"Markdown", L"*.md;*.markdown", L"md" },
};
constexpr int FILE_TYPE_COUNT = (int)(sizeof(FILE_TYPES) / sizeof(FILE_TYPES[0]));

static constexpr KeyMap KEY_MAP[] = {
    { VK_RETURN, PlatformKey::ENTER },
    { VK_ESCAPE, PlatformKey::ESCAPE },
    { VK_BACK, PlatformKey::BACKSPACE },
    { VK_DELETE, PlatformKey::DELETE_KEY },
    { VK_TAB, PlatformKey::TAB },
    { VK_SPACE, PlatformKey::SPACE },
    { VK_LEFT, PlatformKey::LEFT },
    { VK_RIGHT, PlatformKey::RIGHT },
    { VK_UP, PlatformKey::UP },
    { VK_DOWN, PlatformKey::DOWN },
    { VK_HOME, PlatformKey::HOME },
    { VK_END, PlatformKey::END },
    { VK_PRIOR, PlatformKey::PAGE_UP },
    { VK_NEXT, PlatformKey::PAGE_DOWN },
    { VK_OEM_PLUS, PlatformKey::PLUS },
    { VK_ADD, PlatformKey::PLUS },
    { VK_OEM_MINUS, PlatformKey::MINUS },
    { VK_SUBTRACT, PlatformKey::MINUS },
    { VK_OEM_4, PlatformKey::LEFT_BRACKET },
    { VK_OEM_6, PlatformKey::RIGHT_BRACKET },
    { VK_OEM_PERIOD, PlatformKey::PERIOD },
    { VK_OEM_COMMA, PlatformKey::COMMA },
    { VK_F3, PlatformKey::F3 },
    { VK_F4, PlatformKey::F4 },
    { VK_F11, PlatformKey::F11 },
    { VK_F12, PlatformKey::F12 },
    { VK_MENU, PlatformKey::ALT },
};

// The one window and everything drawn into it.
static HWND window = nullptr;
static float window_scale = 1.0f;
static int min_width_base = 0;
static int min_height_base = 0;
static bool tracking_mouse = false;
static bool tracking_nonclient = false;
static bool com_started = false;
static int buttons_down = 0;
static wchar_t pending_high_surrogate = 0;
static RECT caption_area = {};
static RECT maximize_button = {};
static HCURSOR current_cursor = nullptr;
static UINT rtf_format = 0;
static std::vector<LayoutSlot> layouts; // index + 1 is the handle; empty slots reused
// The longest word (UTF-16 units, no spaces) laid out with format changes; DirectWrite and
// Direct2D fail past somewhere between 20,000 and 40,000.
constexpr size_t LONGEST_FORMATTED_WORD = 16000;
static std::vector<PictureSlot> pictures; // index + 1 is the handle; empty slots reused
// Counts render targets made, so a picture's Direct2D copy is remade for a new one.
static uint64_t target_generation = 0;
static UINT png_format = 0;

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
static ID2D1StrokeStyle* dash_style = nullptr;

// What the drawing functions draw to: the window's target or the capture target.
static ID2D1RenderTarget* target = nullptr;
static ID2D1SolidColorBrush* brush = nullptr;

static std::wstring font_family = L"Segoe UI";
static std::vector<TextFormat> text_formats;

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
static LRESULT hit_test(LPARAM lparam);
static void on_nc_calc_size(WPARAM wparam, LPARAM lparam);
static void push_event(const PlatformEvent& event);
static void push_mouse_event(PlatformEventType type, LPARAM lparam, MouseButton button,
                             int clicks);
static void push_wheel_event(WPARAM wparam, LPARAM lparam, bool horizontal);
static void push_key_event(PlatformEventType type, WPARAM virtual_key);
static void push_char_event(WPARAM wparam);
static void push_simple_event(PlatformEventType type);
static void set_modifiers(PlatformEvent& event);
static void on_mouse_down(LPARAM lparam, MouseButton button, int clicks);
static void on_mouse_up(LPARAM lparam, MouseButton button);
static void on_dpi_changed(WPARAM wparam, LPARAM lparam);
static void on_drop_files(HDROP drop);
static bool create_window_target();
static void release_window_target();
static void release_capture();
static void release_text_formats();
static void release_object(IUnknown* object);
static bool save_png(IWICBitmap* bitmap, const char* path);
static void size_picture_run(LayoutSlot& slot, const LayoutRun& run, DWRITE_TEXT_RANGE range);
static bool picture_rect(LayoutSlot& slot, const LayoutPicture& picture, float x, float y,
                         Rect& rect);
static void draw_picture(int picture, Rect rect);
static bool decode_picture(const std::string& bytes, IWICBitmap** bitmap);
static bool encode_png(IWICBitmap* bitmap, std::string& png);
static IDWriteTextFormat* get_text_format(float size, TextAlign align);
static HGLOBAL make_global(const void* data, size_t size);
static D2D1_COLOR_F to_d2d_color(Color color);
static D2D1_RECT_F to_d2d_rect(Rect rect);
static RECT to_rect(Rect rect);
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

    float dashes[2] = { DASH_LENGTH, DASH_LENGTH };
    D2D1_STROKE_STYLE_PROPERTIES dash_properties = {};
    dash_properties.startCap = D2D1_CAP_STYLE_FLAT;
    dash_properties.endCap = D2D1_CAP_STYLE_FLAT;
    dash_properties.dashCap = D2D1_CAP_STYLE_FLAT;
    dash_properties.lineJoin = D2D1_LINE_JOIN_MITER;
    dash_properties.miterLimit = 10.0f;
    dash_properties.dashStyle = D2D1_DASH_STYLE_CUSTOM;
    hr = d2d_factory->CreateStrokeStyle(&dash_properties, dashes, 2, &dash_style);
    if (FAILED(hr))
    {
        log_error("CreateStrokeStyle failed: 0x%08lx", (unsigned long)hr);
        return false;
    }

    rtf_format = RegisterClipboardFormatW(RTF_CLIPBOARD_FORMAT);
    png_format = RegisterClipboardFormatW(L"PNG");
    current_cursor = LoadCursorW(nullptr, IDC_ARROW);
    return true;
}

void platform_shutdown()
{
    for (LayoutSlot& slot : layouts)
    {
        release_object(slot.layout);
    }
    layouts.clear();
    for (PictureSlot& slot : pictures)
    {
        release_object(slot.drawn);
        release_object(slot.bitmap);
    }
    pictures.clear();
    release_capture();
    release_window_target();
    release_text_formats();

    if (window != nullptr)
    {
        DestroyWindow(window);
        window = nullptr;
    }

    release_object(dash_style);
    dash_style = nullptr;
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

bool platform_create_window(const char* title, int width, int height, int min_width,
                            int min_height, bool visible)
{
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW window_class = {};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(RESOURCE_APP_ICON));
    window_class.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(RESOURCE_APP_ICON),
                                             IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                             GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    window_class.hCursor = nullptr;
    window_class.lpszClassName = WINDOW_CLASS;
    if (RegisterClassExW(&window_class) == 0)
    {
        log_error("RegisterClassExW failed: %lu", GetLastError());
        return false;
    }

    min_width_base = min_width;
    min_height_base = min_height;

    // Open on the monitor the mouse is on. The window is created there at 100% first, so
    // GetDpiForWindow reports that monitor's DPI.
    POINT cursor = {};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO monitor_info = {};
    monitor_info.cbSize = sizeof(monitor_info);
    GetMonitorInfoW(monitor, &monitor_info);
    RECT work = monitor_info.rcWork;

    // A caption style keeps the DWM shadow, rounded corners, snapping and the minimize and
    // maximize animations; WM_NCCALCSIZE then hands the whole window to the client area, so we
    // draw the title bar.
    DWORD style = WS_OVERLAPPEDWINDOW;
    std::wstring wide_title = to_wide(title);
    window = CreateWindowExW(0, WINDOW_CLASS, wide_title.c_str(), style, work.left, work.top,
                             width, height, nullptr, nullptr, instance, nullptr);
    if (window == nullptr)
    {
        log_error("CreateWindowExW failed: %lu", GetLastError());
        return false;
    }

    window_scale = (float)GetDpiForWindow(window) / BASE_DPI;
    int work_width = work.right - work.left;
    int work_height = work.bottom - work.top;
    int scaled_width = std::min((int)((float)width * window_scale + 0.5f), work_width);
    int scaled_height = std::min((int)((float)height * window_scale + 0.5f), work_height);
    int left = work.left + (work_width - scaled_width) / 2;
    int top = work.top + (work_height - scaled_height) / 2;
    SetWindowPos(window, nullptr, left, top, scaled_width, scaled_height,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    RECT client_rect = {};
    GetClientRect(window, &client_rect);
    log_info("client %ldx%ld, scale %.2f", client_rect.right, client_rect.bottom, window_scale);

    DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    DragAcceptFiles(window, TRUE);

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

void platform_set_window_title(const char* title)
{
    std::wstring wide = to_wide(title);
    SetWindowTextW(window, wide.c_str());
}

void platform_window_size(int& width, int& height)
{
    RECT client = {};
    GetClientRect(window, &client);
    width = client.right - client.left;
    height = client.bottom - client.top;
}

float platform_window_scale()
{
    return window_scale;
}

bool platform_is_maximized()
{
    return IsZoomed(window) != FALSE;
}

void platform_toggle_maximize()
{
    ShowWindow(window, IsZoomed(window) ? SW_RESTORE : SW_MAXIMIZE);
}

void platform_minimize_window()
{
    ShowWindow(window, SW_MINIMIZE);
}

void platform_set_caption_area(Rect rect)
{
    caption_area = to_rect(rect);
}

void platform_set_maximize_button(Rect rect)
{
    maximize_button = to_rect(rect);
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
            push_simple_event(PlatformEventType::CLOSE);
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
                push_simple_event(PlatformEventType::CLOSE);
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

void platform_set_cursor(PlatformCursor cursor)
{
    const wchar_t* name = IDC_ARROW;
    switch (cursor)
    {
        case PlatformCursor::ARROW:
            name = IDC_ARROW;
            break;
        case PlatformCursor::CROSS:
            name = IDC_CROSS;
            break;
        case PlatformCursor::TEXT:
            name = IDC_IBEAM;
            break;
        case PlatformCursor::MOVE:
            name = IDC_SIZEALL;
            break;
        case PlatformCursor::SIZE_WE:
            name = IDC_SIZEWE;
            break;
        case PlatformCursor::SIZE_NS:
            name = IDC_SIZENS;
            break;
        case PlatformCursor::SIZE_NWSE:
            name = IDC_SIZENWSE;
            break;
        case PlatformCursor::SIZE_NESW:
            name = IDC_SIZENESW;
            break;
        case PlatformCursor::HAND:
            name = IDC_HAND;
            break;
        case PlatformCursor::NONE:
            name = nullptr;
            break;
    }

    HCURSOR next = name == nullptr ? nullptr : LoadCursorW(nullptr, name);
    if (next != current_cursor)
    {
        current_cursor = next;
        SetCursor(current_cursor);
    }
}

void platform_start_timer(int id, int interval_ms)
{
    SetTimer(window, (UINT_PTR)id, (UINT)interval_ms, nullptr);
}

void platform_stop_timer(int id)
{
    KillTimer(window, (UINT_PTR)id);
}

void platform_set_ime_position(float x, float y)
{
    HIMC context = ImmGetContext(window);
    if (context == nullptr)
    {
        return;
    }
    COMPOSITIONFORM form = {};
    form.dwStyle = CFS_POINT;
    form.ptCurrentPos.x = (LONG)x;
    form.ptCurrentPos.y = (LONG)y;
    ImmSetCompositionWindow(context, &form);
    ImmReleaseContext(window, context);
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

    // The device was lost: make a new target and draw again.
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
    target_generation++;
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

void platform_draw_dashed_line(float x1, float y1, float x2, float y2, float line_width,
                               Color color)
{
    if (target == nullptr)
    {
        return;
    }

    D2D1_COLOR_F d2d_color = to_d2d_color(color);
    brush->SetColor(&d2d_color);
    target->DrawLine({ x1, y1 }, { x2, y2 }, brush, line_width, dash_style);
}

void platform_fill_polygon(const Point* points, int count, Color color)
{
    if (target == nullptr || count < 3)
    {
        return;
    }

    ID2D1PathGeometry* path = nullptr;
    ID2D1GeometrySink* sink = nullptr;
    if (FAILED(d2d_factory->CreatePathGeometry(&path)))
    {
        return;
    }
    if (SUCCEEDED(path->Open(&sink)))
    {
        sink->BeginFigure({ points[0].x, points[0].y }, D2D1_FIGURE_BEGIN_FILLED);
        for (int i = 1; i < count; i++)
        {
            sink->AddLine({ points[i].x, points[i].y });
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        sink->Release();

        D2D1_COLOR_F d2d_color = to_d2d_color(color);
        brush->SetColor(&d2d_color);
        target->FillGeometry(path, brush, nullptr);
    }
    path->Release();
}

void platform_draw_polyline(const Point* points, int count, float line_width, bool closed,
                            Color color)
{
    if (target == nullptr || count < 2)
    {
        return;
    }

    ID2D1PathGeometry* path = nullptr;
    ID2D1GeometrySink* sink = nullptr;
    if (FAILED(d2d_factory->CreatePathGeometry(&path)))
    {
        return;
    }
    if (SUCCEEDED(path->Open(&sink)))
    {
        sink->BeginFigure({ points[0].x, points[0].y }, D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < count; i++)
        {
            sink->AddLine({ points[i].x, points[i].y });
        }
        sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        sink->Close();
        sink->Release();

        D2D1_COLOR_F d2d_color = to_d2d_color(color);
        brush->SetColor(&d2d_color);
        target->DrawGeometry(path, brush, line_width, nullptr);
    }
    path->Release();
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

void platform_list_fonts(std::vector<std::string>& fonts)
{
    fonts.clear();
    IDWriteFontCollection* collection = nullptr;
    if (FAILED(dwrite_factory->GetSystemFontCollection(&collection, FALSE)))
    {
        return;
    }

    UINT32 count = collection->GetFontFamilyCount();
    for (UINT32 i = 0; i < count; i++)
    {
        IDWriteFontFamily* family = nullptr;
        IDWriteLocalizedStrings* names = nullptr;
        if (FAILED(collection->GetFontFamily(i, &family)))
        {
            continue;
        }
        if (SUCCEEDED(family->GetFamilyNames(&names)))
        {
            UINT32 index = 0;
            BOOL exists = FALSE;
            names->FindLocaleName(FONT_LOCALE, &index, &exists);
            if (!exists)
            {
                index = 0;
            }
            UINT32 length = 0;
            names->GetStringLength(index, &length);
            std::wstring name((size_t)length + 1, L'\0');
            names->GetString(index, name.data(), length + 1);
            name.resize(length);
            std::string utf8;
            to_utf8(name.c_str(), utf8);
            fonts.push_back(utf8);
            names->Release();
        }
        family->Release();
    }
    collection->Release();

    std::sort(fonts.begin(), fonts.end());
    fonts.erase(std::unique(fonts.begin(), fonts.end()), fonts.end());
}

bool platform_file_is_read_only(const std::string& path)
{
    std::wstring wide_path = to_wide(path.c_str());
    DWORD attributes = GetFileAttributesW(wide_path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0;
}

int platform_layout_create(const LayoutRequest& request, float& height)
{
    height = 0.0f;
    std::wstring text = to_wide(request.text.c_str());

    // UTF-8 bytes and UTF-16 units, both ways, for hit testing and ranges.
    LayoutSlot slot;
    slot.unit_of_byte.assign(request.text.size() + 1, 0);
    slot.byte_of_unit.assign(text.size() + 1, request.text.size());
    UINT32 unit = 0;
    for (size_t i = 0; i < request.text.size();)
    {
        unsigned char c = (unsigned char)request.text[i];
        size_t length = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        length = std::min(length, request.text.size() - i);
        UINT32 units = length == 4 ? 2 : 1;
        for (size_t k = 0; k < length; k++)
        {
            slot.unit_of_byte[i + k] = unit;
        }
        for (UINT32 k = 0; k < units && unit + k < slot.byte_of_unit.size(); k++)
        {
            slot.byte_of_unit[unit + k] = i;
        }
        unit += units;
        i += length;
    }
    unit = std::min(unit, (UINT32)text.size());
    slot.unit_of_byte[request.text.size()] = unit;

    // A picture's character is laid out as a no-break space sized to the picture.
    for (wchar_t& c : text)
    {
        if (c == 0xFFFC)
        {
            c = 0x00A0;
        }
    }

    const LayoutRun* first = request.runs.empty() ? nullptr : &request.runs[0];
    std::wstring family = to_wide(first != nullptr ? first->font.c_str() : "Calibri");
    float size = first != nullptr ? std::max(first->size, 1.0f) : 14.0f;
    IDWriteTextFormat* format = nullptr;
    HRESULT hr = dwrite_factory->CreateTextFormat(
        family.c_str(), nullptr,
        first != nullptr && first->bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
        first != nullptr && first->italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, FONT_LOCALE, &format);
    if (FAILED(hr))
    {
        log_error("CreateTextFormat failed: 0x%08lx", (unsigned long)hr);
        return 0;
    }
    DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
    switch (request.align)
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
        case TextAlign::JUSTIFY:
            alignment = DWRITE_TEXT_ALIGNMENT_JUSTIFIED;
            break;
    }
    format->SetTextAlignment(alignment);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    format->SetIncrementalTabStop(std::max(request.tab_width, 1.0f));

    hr = dwrite_factory->CreateTextLayout(text.c_str(), (UINT32)text.size(), format,
                                          std::max(request.width, 1.0f), MEASURE_LAYOUT_SIZE,
                                          &slot.layout);
    // Kept for a plain layout if this one fails.
    IDWriteTextFormat* format_copy = format;
    if (FAILED(hr))
    {
        format->Release();
        log_error("CreateTextLayout failed: 0x%08lx", (unsigned long)hr);
        return 0;
    }

    // A word longer than this can't take format changes (see below).
    size_t word = 0;
    size_t longest = 0;
    for (wchar_t c : text)
    {
        word = c == L' ' || c == L'\t' || c == 0x2028 ? 0 : word + 1;
        longest = std::max(longest, word);
    }
    bool plain = longest > LONGEST_FORMATTED_WORD;

    for (const LayoutRun& run : request.runs)
    {
        if (plain)
        {
            break;
        }
        size_t end = std::min(run.start + run.length, request.text.size());
        if (run.start >= end)
        {
            continue;
        }
        UINT32 start_unit = slot.unit_of_byte[run.start];
        DWRITE_TEXT_RANGE range = { start_unit, slot.unit_of_byte[end] - start_unit };
        std::wstring run_family = to_wide(run.font.c_str());
        slot.layout->SetFontFamilyName(run_family.c_str(), range);
        slot.layout->SetFontSize(std::max(run.size, 1.0f), range);
        slot.layout->SetFontWeight(run.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                   range);
        slot.layout->SetFontStyle(run.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                                  range);
        slot.layout->SetUnderline(run.underline ? TRUE : FALSE, range);
        slot.layout->SetStrikethrough(run.strikethrough ? TRUE : FALSE, range);
        slot.colors.push_back(ColorRange{ range.startPosition, range.length, run.color });
        if (run.highlight != 0)
        {
            slot.highlights.push_back(
                ColorRange{ range.startPosition, range.length, run.highlight });
        }
        if (run.is_picture)
        {
            size_picture_run(slot, run, range);
        }
    }

    // Line spacing as a multiple of each line's natural height (DirectWrite 3, Windows 10).
    if (request.line_spacing != 1.0f)
    {
        IDWriteTextLayout3* layout3 = nullptr;
        if (SUCCEEDED(slot.layout->QueryInterface(IID_PPV_ARGS(&layout3))))
        {
            DWRITE_LINE_SPACING spacing = {};
            spacing.method = DWRITE_LINE_SPACING_METHOD_PROPORTIONAL;
            spacing.height = request.line_spacing;
            spacing.baseline = request.line_spacing;
            spacing.leadingBefore = 0.0f;
            spacing.fontLineGapUsage = DWRITE_FONT_LINE_GAP_USAGE_DEFAULT;
            layout3->SetLineSpacing(&spacing);
            layout3->Release();
        }
    }

    DWRITE_TEXT_METRICS metrics = {};
    slot.layout->GetMetrics(&metrics);
    if (plain || (!text.empty() && metrics.lineCount == 0))
    {
        // DirectWrite (and Direct2D drawing it) gives up on format changes around an
        // enormous unbreakable word (a pasted hex or base64 dump): lay it out in one format
        // rather than not at all.
        log_warning("a paragraph of %d characters is shown without its formatting",
                    (int)text.size());
        slot.layout->Release();
        slot.layout = nullptr;
        hr = dwrite_factory->CreateTextLayout(text.c_str(), (UINT32)text.size(), format_copy,
                                              std::max(request.width, 1.0f), MEASURE_LAYOUT_SIZE,
                                              &slot.layout);
        if (FAILED(hr))
        {
            format_copy->Release();
            return 0;
        }
        slot.colors.clear();
        slot.highlights.clear();
        slot.pictures.clear();
        if (first != nullptr)
        {
            slot.colors.push_back(ColorRange{ 0, (UINT32)text.size(), first->color });
        }
        slot.layout->GetMetrics(&metrics);
    }
    format_copy->Release();
    height = metrics.height;

    for (size_t i = 0; i < layouts.size(); i++)
    {
        if (layouts[i].layout == nullptr)
        {
            layouts[i] = slot;
            return (int)i + 1;
        }
    }
    layouts.push_back(slot);
    return (int)layouts.size();
}

bool platform_layout_picture_rect(int layout, size_t offset, Rect& rect)
{
    if (layout <= 0 || layout > (int)layouts.size())
    {
        return false;
    }
    LayoutSlot& slot = layouts[(size_t)layout - 1];
    if (slot.layout == nullptr || offset >= slot.unit_of_byte.size())
    {
        return false;
    }
    UINT32 unit = slot.unit_of_byte[offset];
    for (const LayoutPicture& picture : slot.pictures)
    {
        if (picture.unit == unit)
        {
            return picture_rect(slot, picture, 0.0f, 0.0f, rect);
        }
    }
    return false;
}

int platform_picture_create(const std::string& bytes, int& width, int& height)
{
    width = 0;
    height = 0;
    IWICBitmap* bitmap = nullptr;
    if (!decode_picture(bytes, &bitmap))
    {
        return 0;
    }
    UINT w = 0;
    UINT h = 0;
    bitmap->GetSize(&w, &h);
    width = (int)w;
    height = (int)h;
    PictureSlot slot;
    slot.bitmap = bitmap;
    for (size_t i = 0; i < pictures.size(); i++)
    {
        if (pictures[i].bitmap == nullptr)
        {
            pictures[i] = slot;
            return (int)i + 1;
        }
    }
    pictures.push_back(slot);
    return (int)pictures.size();
}

void platform_picture_destroy(int picture)
{
    if (picture <= 0 || picture > (int)pictures.size())
    {
        return;
    }
    PictureSlot& slot = pictures[(size_t)picture - 1];
    release_object(slot.drawn);
    release_object(slot.bitmap);
    slot = PictureSlot{};
}

bool platform_picture_to_png(const std::string& bytes, std::string& png)
{
    IWICBitmap* bitmap = nullptr;
    if (!decode_picture(bytes, &bitmap))
    {
        return false;
    }
    bool ok = encode_png(bitmap, png);
    bitmap->Release();
    return ok;
}

void platform_layout_destroy(int layout)
{
    if (layout <= 0 || layout > (int)layouts.size())
    {
        return;
    }
    LayoutSlot& slot = layouts[(size_t)layout - 1];
    release_object(slot.layout);
    slot = LayoutSlot{};
}

void platform_layout_draw(int layout, float x, float y)
{
    if (target == nullptr || layout <= 0 || layout > (int)layouts.size())
    {
        return;
    }
    LayoutSlot& slot = layouts[(size_t)layout - 1];
    if (slot.layout == nullptr)
    {
        return;
    }

    // Highlights behind the text.
    for (const ColorRange& highlight : slot.highlights)
    {
        UINT32 count = 0;
        slot.layout->HitTestTextRange(highlight.start, highlight.length, x, y, nullptr, 0, &count);
        std::vector<DWRITE_HIT_TEST_METRICS> metrics(count);
        if (count == 0 ||
            FAILED(slot.layout->HitTestTextRange(highlight.start, highlight.length, x, y,
                                                 metrics.data(), count, &count)))
        {
            continue;
        }
        uint32_t c = highlight.color;
        Color color = { (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255 };
        for (const DWRITE_HIT_TEST_METRICS& m : metrics)
        {
            platform_fill_rect(Rect{ m.left, m.top, m.width, m.height }, color);
        }
    }

    // Colours as brushes for this target, set just for this draw so a layout works on the
    // window and on a screenshot alike.
    std::vector<ID2D1SolidColorBrush*> brushes;
    for (const ColorRange& range : slot.colors)
    {
        uint32_t c = range.color;
        D2D1_COLOR_F color =
            to_d2d_color(Color{ (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255 });
        ID2D1SolidColorBrush* run_brush = nullptr;
        if (SUCCEEDED(target->CreateSolidColorBrush(&color, nullptr, &run_brush)))
        {
            slot.layout->SetDrawingEffect(run_brush,
                                          DWRITE_TEXT_RANGE{ range.start, range.length });
            brushes.push_back(run_brush);
        }
    }

    D2D1_COLOR_F black = { 0.0f, 0.0f, 0.0f, 1.0f };
    brush->SetColor(&black);
    target->DrawTextLayout({ x, y }, slot.layout, brush, D2D1_DRAW_TEXT_OPTIONS_NONE);

    for (const ColorRange& range : slot.colors)
    {
        slot.layout->SetDrawingEffect(nullptr, DWRITE_TEXT_RANGE{ range.start, range.length });
    }
    for (ID2D1SolidColorBrush* run_brush : brushes)
    {
        run_brush->Release();
    }

    for (const LayoutPicture& picture : slot.pictures)
    {
        Rect rect;
        if (picture_rect(slot, picture, x, y, rect))
        {
            draw_picture(picture.picture, rect);
        }
    }
}

size_t platform_layout_hit(int layout, float x, float y)
{
    if (layout <= 0 || layout > (int)layouts.size() ||
        layouts[(size_t)layout - 1].layout == nullptr)
    {
        return 0;
    }
    LayoutSlot& slot = layouts[(size_t)layout - 1];
    BOOL trailing = FALSE;
    BOOL inside = FALSE;
    DWRITE_HIT_TEST_METRICS metrics = {};
    if (FAILED(slot.layout->HitTestPoint(x, y, &trailing, &inside, &metrics)))
    {
        return 0;
    }
    size_t unit = metrics.textPosition + (trailing ? metrics.length : 0);
    unit = std::min(unit, slot.byte_of_unit.size() - 1);
    return slot.byte_of_unit[unit];
}

bool platform_layout_caret(int layout, size_t offset, float& x, float& y, float& height)
{
    if (layout <= 0 || layout > (int)layouts.size() ||
        layouts[(size_t)layout - 1].layout == nullptr)
    {
        return false;
    }
    LayoutSlot& slot = layouts[(size_t)layout - 1];
    offset = std::min(offset, slot.unit_of_byte.size() - 1);
    DWRITE_HIT_TEST_METRICS metrics = {};
    if (FAILED(
            slot.layout->HitTestTextPosition(slot.unit_of_byte[offset], FALSE, &x, &y, &metrics)))
    {
        return false;
    }
    y = metrics.top;
    height = metrics.height;
    return true;
}

void platform_layout_ranges(int layout, size_t start, size_t end, std::vector<Rect>& rects)
{
    rects.clear();
    if (layout <= 0 || layout > (int)layouts.size() ||
        layouts[(size_t)layout - 1].layout == nullptr)
    {
        return;
    }
    LayoutSlot& slot = layouts[(size_t)layout - 1];
    start = std::min(start, slot.unit_of_byte.size() - 1);
    end = std::min(end, slot.unit_of_byte.size() - 1);
    UINT32 first = slot.unit_of_byte[start];
    UINT32 last = slot.unit_of_byte[end];
    if (last <= first)
    {
        return;
    }
    UINT32 count = 0;
    slot.layout->HitTestTextRange(first, last - first, 0.0f, 0.0f, nullptr, 0, &count);
    std::vector<DWRITE_HIT_TEST_METRICS> metrics(count);
    if (count == 0 || FAILED(slot.layout->HitTestTextRange(first, last - first, 0.0f, 0.0f,
                                                           metrics.data(), count, &count)))
    {
        return;
    }
    // Never past the layout's width (a picture's spacing can reach beyond it).
    float limit = slot.layout->GetMaxWidth();
    for (const DWRITE_HIT_TEST_METRICS& m : metrics)
    {
        float left = std::max(m.left, 0.0f);
        float right = std::min(m.left + m.width, limit);
        if (right > left)
        {
            rects.push_back(Rect{ left, m.top, right - left, m.height });
        }
    }
}

bool platform_read_file(const std::string& path, std::string& bytes, std::string& error)
{
    std::wstring wide_path = to_wide(path.c_str());
    DWORD attributes = GetFileAttributesW(wide_path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        error = "The file doesn't exist or can't be opened.";
        return false;
    }
    FILE* file = nullptr;
    if (_wfopen_s(&file, wide_path.c_str(), L"rb") != 0 || file == nullptr)
    {
        error = "The file can't be opened. It may be in use.";
        return false;
    }
    bytes.clear();
    char buffer[65536];
    size_t count = 0;
    while ((count = fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
        bytes.append(buffer, count);
    }
    bool ok = ferror(file) == 0;
    fclose(file);
    if (!ok)
    {
        error = "The file couldn't be read.";
    }
    return ok;
}

bool platform_write_file(const std::string& path, const std::string& bytes, std::string& error)
{
    std::wstring wide_path = to_wide(path.c_str());
    std::wstring temp_path = wide_path + TEMP_SUFFIX;
    FILE* file = nullptr;
    if (_wfopen_s(&file, temp_path.c_str(), L"wb") != 0 || file == nullptr)
    {
        error = "Kami can't write in that folder.";
        return false;
    }
    bool ok = fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    ok = fclose(file) == 0 && ok;
    if (ok)
    {
        ok = MoveFileExW(temp_path.c_str(), wide_path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        if (!ok)
        {
            error = "The file couldn't be replaced. It may be read-only or open in another app.";
        }
    }
    else
    {
        error = "Saving failed. The disk may be full.";
    }
    if (!ok)
    {
        DeleteFileW(temp_path.c_str());
    }
    return ok;
}

bool platform_open_file_dialog(std::string& path)
{
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr))
    {
        return false;
    }

    COMDLG_FILTERSPEC types[] = { { L"Documents (*.rtf, *.txt, *.md)",
                                    L"*.rtf;*.txt;*.md;*.markdown" },
                                  { L"Rich Text Format (RTF)", L"*.rtf" },
                                  { L"Plain text", L"*.txt" },
                                  { L"Markdown", L"*.md;*.markdown" },
                                  { L"All files", L"*.*" } };
    dialog->SetFileTypes(5, types);
    dialog->SetFileTypeIndex(1);

    bool ok = false;
    hr = dialog->Show(window);
    IShellItem* item = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&item)))
    {
        wchar_t* name = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)))
        {
            to_utf8(name, path);
            CoTaskMemFree(name);
            ok = true;
        }
        item->Release();
    }
    dialog->Release();
    return ok;
}

bool platform_save_file_dialog(const std::string& current_path, FileKind& kind, std::string& path)
{
    IFileSaveDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr))
    {
        return false;
    }

    COMDLG_FILTERSPEC types[FILE_TYPE_COUNT] = {};
    for (int i = 0; i < FILE_TYPE_COUNT; i++)
    {
        types[i].pszName = FILE_TYPES[i].name;
        types[i].pszSpec = FILE_TYPES[i].pattern;
    }
    dialog->SetFileTypes(FILE_TYPE_COUNT, types);
    dialog->SetFileTypeIndex((UINT)kind + 1);
    dialog->SetDefaultExtension(FILE_TYPES[(int)kind].extension);

    std::wstring wide_current = to_wide(current_path.c_str());
    if (!wide_current.empty())
    {
        size_t slash = wide_current.find_last_of(L"\\/");
        std::wstring folder = slash == std::wstring::npos ? L"" : wide_current.substr(0, slash);
        std::wstring name =
            slash == std::wstring::npos ? wide_current : wide_current.substr(slash + 1);
        dialog->SetFileName(name.c_str());
        IShellItem* folder_item = nullptr;
        if (!folder.empty() && SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr,
                                                                     IID_PPV_ARGS(&folder_item))))
        {
            dialog->SetFolder(folder_item);
            folder_item->Release();
        }
    }
    else
    {
        dialog->SetFileName(L"Document");
    }

    bool ok = false;
    hr = dialog->Show(window);
    IShellItem* item = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&item)))
    {
        wchar_t* name = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)))
        {
            std::wstring chosen = name;
            CoTaskMemFree(name);
            UINT index = 1;
            dialog->GetFileTypeIndex(&index);
            kind = FILE_TYPES[std::clamp((int)index - 1, 0, FILE_TYPE_COUNT - 1)].kind;

            // The extension decides, if it's one Kami knows.
            size_t dot = chosen.find_last_of(L'.');
            if (dot != std::wstring::npos)
            {
                std::wstring extension = chosen.substr(dot + 1);
                for (wchar_t& c : extension)
                {
                    c = (wchar_t)towlower(c);
                }
                for (const FileTypeInfo& type : FILE_TYPES)
                {
                    if (extension == type.extension)
                    {
                        kind = type.kind;
                    }
                }
            }
            to_utf8(chosen.c_str(), path);
            ok = true;
        }
        item->Release();
    }
    dialog->Release();
    return ok;
}

bool platform_open_picture_dialog(std::string& path)
{
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr))
    {
        return false;
    }
    COMDLG_FILTERSPEC types[] = { { L"Pictures (*.png, *.jpg, *.gif, *.bmp)",
                                    L"*.png;*.jpg;*.jpeg;*.gif;*.bmp" },
                                  { L"All files", L"*.*" } };
    dialog->SetFileTypes(2, types);
    dialog->SetFileTypeIndex(1);

    bool ok = false;
    hr = dialog->Show(window);
    IShellItem* item = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&item)))
    {
        wchar_t* name = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)))
        {
            to_utf8(name, path);
            CoTaskMemFree(name);
            ok = true;
        }
        item->Release();
    }
    dialog->Release();
    return ok;
}

bool platform_open_url(const std::string& url)
{
    std::wstring wide = to_wide(url.c_str());
    HINSTANCE result = ShellExecuteW(window, L"open", wide.c_str(), nullptr, nullptr, SW_SHOW);
    return (INT_PTR)result > 32;
}

bool platform_get_clipboard_picture(std::string& png)
{
    if (!platform_clipboard_has_picture() || !OpenClipboard(window))
    {
        return false;
    }
    bool ok = false;
    // A PNG as browsers and Office put it, else a device-independent bitmap.
    HANDLE memory = png_format != 0 ? GetClipboardData(png_format) : nullptr;
    if (memory != nullptr)
    {
        const char* data = (const char*)GlobalLock(memory);
        if (data != nullptr)
        {
            png.assign(data, GlobalSize(memory));
            GlobalUnlock(memory);
            std::string clean;
            ok = platform_picture_to_png(png, clean);
            png.swap(clean);
        }
    }
    memory = ok ? nullptr : GetClipboardData(CF_DIB);
    if (memory != nullptr)
    {
        const BITMAPINFOHEADER* header = (const BITMAPINFOHEADER*)GlobalLock(memory);
        size_t size = GlobalSize(memory);
        if (header != nullptr && size >= sizeof(BITMAPINFOHEADER))
        {
            // As a .bmp file: a file header in front of the bitmap.
            DWORD colors = header->biClrUsed;
            if (colors == 0 && header->biBitCount <= 8)
            {
                colors = 1u << header->biBitCount;
            }
            DWORD masks = header->biCompression == BI_BITFIELDS ? 12 : 0;
            BITMAPFILEHEADER file = {};
            file.bfType = 0x4D42;
            file.bfSize = (DWORD)(sizeof(file) + size);
            file.bfOffBits =
                (DWORD)(sizeof(file) + header->biSize + masks + colors * sizeof(RGBQUAD));
            std::string bmp((const char*)&file, sizeof(file));
            bmp.append((const char*)header, size);
            ok = platform_picture_to_png(bmp, png);
        }
        if (header != nullptr)
        {
            GlobalUnlock(memory);
        }
    }
    CloseClipboard();
    return ok;
}

bool platform_clipboard_has_picture()
{
    return (png_format != 0 && IsClipboardFormatAvailable(png_format)) ||
           IsClipboardFormatAvailable(CF_DIB);
}

bool platform_set_clipboard(const std::string& text, const std::string& rtf)
{
    std::wstring wide = to_wide(text.c_str());
    HGLOBAL text_memory = make_global(wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
    HGLOBAL rtf_memory = rtf.empty() ? nullptr : make_global(rtf.c_str(), rtf.size() + 1);
    if (text_memory == nullptr)
    {
        GlobalFree(rtf_memory);
        return false;
    }
    if (!OpenClipboard(window))
    {
        GlobalFree(text_memory);
        GlobalFree(rtf_memory);
        return false;
    }

    EmptyClipboard();
    // On success the clipboard owns the memory.
    bool ok = SetClipboardData(CF_UNICODETEXT, text_memory) != nullptr;
    if (!ok)
    {
        GlobalFree(text_memory);
    }
    if (rtf_memory != nullptr && SetClipboardData(rtf_format, rtf_memory) == nullptr)
    {
        GlobalFree(rtf_memory);
    }
    CloseClipboard();
    return ok;
}

bool platform_get_clipboard_rtf(std::string& rtf)
{
    if (!IsClipboardFormatAvailable(rtf_format) || !OpenClipboard(window))
    {
        return false;
    }
    bool ok = false;
    HANDLE memory = GetClipboardData(rtf_format);
    const char* data = memory != nullptr ? (const char*)GlobalLock(memory) : nullptr;
    if (data != nullptr)
    {
        size_t size = GlobalSize(memory);
        rtf.assign(data, strnlen(data, size));
        GlobalUnlock(memory);
        ok = !rtf.empty();
    }
    CloseClipboard();
    return ok;
}

bool platform_get_clipboard_text(std::string& text)
{
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(window))
    {
        return false;
    }
    bool ok = false;
    HANDLE memory = GetClipboardData(CF_UNICODETEXT);
    const wchar_t* data = memory != nullptr ? (const wchar_t*)GlobalLock(memory) : nullptr;
    if (data != nullptr)
    {
        to_utf8(data, text);
        GlobalUnlock(memory);
        ok = true;
    }
    CloseClipboard();
    return ok;
}

bool platform_clipboard_has_text()
{
    return IsClipboardFormatAvailable(CF_UNICODETEXT) || IsClipboardFormatAvailable(rtf_format);
}

bool platform_decode_codepage(int codepage, const std::string& bytes, std::string& utf8)
{
    utf8.clear();
    if (bytes.empty())
    {
        return true;
    }
    int length =
        MultiByteToWideChar((UINT)codepage, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    if (length <= 0)
    {
        return false;
    }
    std::wstring wide((size_t)length, L'\0');
    MultiByteToWideChar((UINT)codepage, 0, bytes.data(), (int)bytes.size(), wide.data(), length);
    to_utf8(wide.c_str(), utf8);
    return true;
}

void platform_quiet_failures()
{
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    // The debug library's own checks (vector bounds and the like); nothing in release.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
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
            on_nc_calc_size(wparam, lparam);
            return 0;

        case WM_NCHITTEST:
            return hit_test(lparam);

        case WM_NCACTIVATE:
            return DefWindowProcW(hwnd, msg, wparam, NC_ACTIVATE_NO_REPAINT);

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            push_simple_event(PlatformEventType::PAINT);
            return 0;

        case WM_SIZE:
            if (window_target != nullptr)
            {
                D2D1_SIZE_U size = { (UINT32)LOWORD(lparam), (UINT32)HIWORD(lparam) };
                window_target->Resize(&size);
            }
            push_simple_event(PlatformEventType::RESIZE);
            return 0;

        case WM_GETMINMAXINFO:
        {
            MINMAXINFO* info = (MINMAXINFO*)lparam;
            info->ptMinTrackSize.x = (LONG)((float)min_width_base * window_scale);
            info->ptMinTrackSize.y = (LONG)((float)min_height_base * window_scale);
            return 0;
        }

        case WM_DPICHANGED:
            on_dpi_changed(wparam, lparam);
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lparam) == HTCLIENT)
            {
                SetCursor(current_cursor);
                return TRUE;
            }
            break;

        case WM_MOUSEMOVE:
            if (!tracking_mouse)
            {
                TRACKMOUSEEVENT track = {};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd;
                tracking_mouse = TrackMouseEvent(&track) != FALSE;
            }
            push_mouse_event(PlatformEventType::MOUSE_MOVE, lparam, MouseButton::LEFT, 1);
            return 0;

        case WM_MOUSELEAVE:
            tracking_mouse = false;
            push_simple_event(PlatformEventType::MOUSE_LEAVE);
            return 0;

        // The maximize button reports itself as non-client (for snap layouts): pass its
        // mouse messages on as ordinary ones.
        case WM_NCMOUSEMOVE:
            if (wparam == HTMAXBUTTON)
            {
                if (!tracking_nonclient)
                {
                    TRACKMOUSEEVENT track = {};
                    track.cbSize = sizeof(track);
                    track.dwFlags = TME_LEAVE | TME_NONCLIENT;
                    track.hwndTrack = hwnd;
                    tracking_nonclient = TrackMouseEvent(&track) != FALSE;
                }
                POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
                ScreenToClient(hwnd, &point);
                push_mouse_event(PlatformEventType::MOUSE_MOVE, MAKELPARAM(point.x, point.y),
                                 MouseButton::LEFT, 1);
                return 0;
            }
            break;

        case WM_NCMOUSELEAVE:
            tracking_nonclient = false;
            push_simple_event(PlatformEventType::MOUSE_LEAVE);
            return 0;

        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONUP:
            if (wparam == HTMAXBUTTON)
            {
                POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
                ScreenToClient(hwnd, &point);
                PlatformEventType type = msg == WM_NCLBUTTONDOWN ? PlatformEventType::MOUSE_DOWN
                                                                 : PlatformEventType::MOUSE_UP;
                push_mouse_event(type, MAKELPARAM(point.x, point.y), MouseButton::LEFT, 1);
                return 0;
            }
            break;

        case WM_LBUTTONDOWN:
            on_mouse_down(lparam, MouseButton::LEFT, 1);
            return 0;
        case WM_LBUTTONDBLCLK:
            on_mouse_down(lparam, MouseButton::LEFT, 2);
            return 0;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            on_mouse_down(lparam, MouseButton::RIGHT, 1);
            return 0;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
            on_mouse_down(lparam, MouseButton::MIDDLE, 1);
            return 0;
        case WM_LBUTTONUP:
            on_mouse_up(lparam, MouseButton::LEFT);
            return 0;
        case WM_RBUTTONUP:
            on_mouse_up(lparam, MouseButton::RIGHT);
            return 0;
        case WM_MBUTTONUP:
            on_mouse_up(lparam, MouseButton::MIDDLE);
            return 0;

        case WM_MOUSEWHEEL:
            push_wheel_event(wparam, lparam, false);
            return 0;
        case WM_MOUSEHWHEEL:
            push_wheel_event(wparam, lparam, true);
            return 0;

        case WM_CAPTURECHANGED:
            if (buttons_down != 0 && (HWND)lparam != hwnd)
            {
                buttons_down = 0;
                push_simple_event(PlatformEventType::FOCUS_LOST);
            }
            return 0;

        case WM_KILLFOCUS:
            buttons_down = 0;
            push_simple_event(PlatformEventType::FOCUS_LOST);
            return 0;

        case WM_KEYDOWN:
            push_key_event(PlatformEventType::KEY_DOWN, wparam);
            return 0;

        case WM_KEYUP:
            push_key_event(PlatformEventType::KEY_UP, wparam);
            return 0;

        case WM_SYSKEYDOWN:
            // Alt+F4 and Alt+Space keep their Windows meaning; everything else with Alt goes
            // to the app (Alt opens Fude's menus, Alt+click picks colours).
            if (wparam == VK_F4 || wparam == VK_SPACE)
            {
                break;
            }
            push_key_event(PlatformEventType::KEY_DOWN, wparam);
            return 0;

        case WM_SYSKEYUP:
            push_key_event(PlatformEventType::KEY_UP, wparam);
            return 0;

        case WM_SYSCHAR:
            // Handled as keys; stops the beep for Alt+letter.
            if (wparam == VK_SPACE)
            {
                break;
            }
            return 0;

        case WM_CHAR:
            push_char_event(wparam);
            return 0;

        case WM_TIMER:
        {
            PlatformEvent event;
            event.type = PlatformEventType::TIMER;
            event.timer = (int)wparam;
            push_event(event);
            return 0;
        }

        case WM_DROPFILES:
            on_drop_files((HDROP)wparam);
            return 0;

        case WM_CLOSE:
            // The app decides when to close (Alt+F4, taskbar Close), after asking about
            // unsaved changes.
            push_simple_event(PlatformEventType::CLOSE);
            return 0;
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static LRESULT hit_test(LPARAM lparam)
{
    POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    ScreenToClient(window, &point);
    RECT client = {};
    GetClientRect(window, &client);

    if (!IsZoomed(window))
    {
        LONG border = (LONG)(RESIZE_BORDER * window_scale);
        bool left = point.x < border;
        bool right = point.x >= client.right - border;
        bool top = point.y < border;
        bool bottom = point.y >= client.bottom - border;
        if (top && left)
        {
            return HTTOPLEFT;
        }
        if (top && right)
        {
            return HTTOPRIGHT;
        }
        if (bottom && left)
        {
            return HTBOTTOMLEFT;
        }
        if (bottom && right)
        {
            return HTBOTTOMRIGHT;
        }
        if (left)
        {
            return HTLEFT;
        }
        if (right)
        {
            return HTRIGHT;
        }
        if (top)
        {
            return HTTOP;
        }
        if (bottom)
        {
            return HTBOTTOM;
        }
    }

    if (PtInRect(&maximize_button, point))
    {
        return HTMAXBUTTON;
    }
    if (PtInRect(&caption_area, point))
    {
        return HTCAPTION;
    }
    return HTCLIENT;
}

static void on_nc_calc_size(WPARAM wparam, LPARAM lparam)
{
    // The whole window is client area: no system title bar or border. A maximized window
    // hangs over the monitor's edges by its frame width, so pull the client area back in.
    if (wparam == TRUE && IsZoomed(window))
    {
        NCCALCSIZE_PARAMS* params = (NCCALCSIZE_PARAMS*)lparam;
        UINT dpi = GetDpiForWindow(window);
        int frame = GetSystemMetricsForDpi(SM_CXFRAME, dpi) +
                    GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
        params->rgrc[0].left += frame;
        params->rgrc[0].top += frame;
        params->rgrc[0].right -= frame;
        params->rgrc[0].bottom -= frame;
    }
}

static void push_event(const PlatformEvent& event)
{
    events.push_back(event);
}

static void push_mouse_event(PlatformEventType type, LPARAM lparam, MouseButton button, int clicks)
{
    PlatformEvent event;
    event.type = type;
    event.x = (float)GET_X_LPARAM(lparam);
    event.y = (float)GET_Y_LPARAM(lparam);
    event.button = button;
    event.clicks = clicks;
    set_modifiers(event);
    push_event(event);
}

static void push_wheel_event(WPARAM wparam, LPARAM lparam, bool horizontal)
{
    // Wheel positions are in screen coordinates.
    POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    ScreenToClient(window, &point);

    PlatformEvent event;
    event.type = PlatformEventType::MOUSE_WHEEL;
    event.x = (float)point.x;
    event.y = (float)point.y;
    event.wheel = (float)GET_WHEEL_DELTA_WPARAM(wparam) / (float)WHEEL_DELTA;
    event.wheel_horizontal = horizontal;
    set_modifiers(event);
    push_event(event);
}

static void push_key_event(PlatformEventType type, WPARAM virtual_key)
{
    PlatformEvent event;
    event.type = type;
    set_modifiers(event);

    if (virtual_key >= 'A' && virtual_key <= 'Z')
    {
        event.key = PlatformKey::LETTER;
        event.letter = (char)virtual_key;
        push_event(event);
        return;
    }
    if (virtual_key >= '0' && virtual_key <= '9')
    {
        event.key = PlatformKey::DIGIT;
        event.digit = (int)(virtual_key - '0');
        push_event(event);
        return;
    }

    for (const KeyMap& map : KEY_MAP)
    {
        if (map.virtual_key == virtual_key)
        {
            event.key = map.key;
            push_event(event);
            return;
        }
    }
}

static void push_char_event(WPARAM wparam)
{
    wchar_t unit = (wchar_t)wparam;
    uint32_t codepoint = unit;

    // Characters outside the Basic Multilingual Plane (emoji) come as two halves.
    if (unit >= 0xD800 && unit <= 0xDBFF)
    {
        pending_high_surrogate = unit;
        return;
    }
    if (unit >= 0xDC00 && unit <= 0xDFFF)
    {
        if (pending_high_surrogate == 0)
        {
            return;
        }
        codepoint = 0x10000 + (((uint32_t)pending_high_surrogate - 0xD800) << 10) +
                    ((uint32_t)unit - 0xDC00);
        pending_high_surrogate = 0;
    }

    // Control characters (Enter, Backspace, Ctrl+letter) arrive as KEY_DOWN instead.
    if (codepoint < 0x20 || codepoint == 0x7F)
    {
        return;
    }

    PlatformEvent event;
    event.type = PlatformEventType::CHAR;
    event.codepoint = codepoint;
    push_event(event);
}

static void push_simple_event(PlatformEventType type)
{
    PlatformEvent event;
    event.type = type;
    push_event(event);
}

static void set_modifiers(PlatformEvent& event)
{
    event.ctrl = GetKeyState(VK_CONTROL) < 0;
    event.shift = GetKeyState(VK_SHIFT) < 0;
    event.alt = GetKeyState(VK_MENU) < 0;
}

static void on_mouse_down(LPARAM lparam, MouseButton button, int clicks)
{
    // Capture so a drag that leaves the window still ends here.
    if (buttons_down == 0)
    {
        SetCapture(window);
    }
    buttons_down |= 1 << (int)button;
    push_mouse_event(PlatformEventType::MOUSE_DOWN, lparam, button, clicks);
}

static void on_mouse_up(LPARAM lparam, MouseButton button)
{
    buttons_down &= ~(1 << (int)button);
    if (buttons_down == 0)
    {
        ReleaseCapture();
    }
    push_mouse_event(PlatformEventType::MOUSE_UP, lparam, button, 1);
}

static void on_dpi_changed(WPARAM wparam, LPARAM lparam)
{
    window_scale = (float)HIWORD(wparam) / BASE_DPI;
    const RECT* suggested = (const RECT*)lparam;
    SetWindowPos(window, nullptr, suggested->left, suggested->top,
                 suggested->right - suggested->left, suggested->bottom - suggested->top,
                 SWP_NOZORDER | SWP_NOACTIVATE);

    PlatformEvent event;
    event.type = PlatformEventType::SCALE_CHANGED;
    event.scale = window_scale;
    push_event(event);
}

static void on_drop_files(HDROP drop)
{
    wchar_t name[MAX_PATH] = {};
    if (DragQueryFileW(drop, 0, name, MAX_PATH) > 0)
    {
        PlatformEvent event;
        event.type = PlatformEventType::FILE_DROPPED;
        to_utf8(name, event.path);
        push_event(event);
    }
    DragFinish(drop);
}

static bool create_window_target()
{
    RECT client = {};
    GetClientRect(window, &client);

    // Software rendering, as in Soroban: the canvas arrives as finished pixels, so Direct2D
    // only copies it and draws the UI, and skipping the GPU driver saves about 30 MB.
    // 96 DPI, so one Direct2D unit is one pixel; the app does its own scaling.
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
    target_generation++;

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
        case TextAlign::JUSTIFY:
            alignment = DWRITE_TEXT_ALIGNMENT_JUSTIFIED;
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

// A layout for the text tool: the request's font and style, wrapped at wrap_width or not at
// all. Returns nullptr on failure; the caller releases it.
// Converts an image with an embedded colour profile to sRGB. Returns nullptr when there's no
// profile or the conversion isn't possible (the pixels are then used as they are).
// EXIF orientation 1-8: how the camera was held. Turns the pixels upright.
// An icon file with one PNG image inside (Windows Vista and later read these).
// A clipboard bitmap is a BMP file without its 14-byte file header: add one and let WIC read
// it, which handles every bit depth and compression.
static HGLOBAL make_global(const void* data, size_t size)
{
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (memory == nullptr)
    {
        return nullptr;
    }
    void* to = GlobalLock(memory);
    if (to == nullptr)
    {
        GlobalFree(memory);
        return nullptr;
    }
    memcpy(to, data, size);
    GlobalUnlock(memory);
    return memory;
}

// 24-bit BGR rows (padded to 4 bytes) with transparency blended onto white.
static D2D1_COLOR_F to_d2d_color(Color color)
{
    return D2D1_COLOR_F{ (float)color.r * COLOR_SCALE, (float)color.g * COLOR_SCALE,
                         (float)color.b * COLOR_SCALE, (float)color.a * COLOR_SCALE };
}

static D2D1_RECT_F to_d2d_rect(Rect rect)
{
    return D2D1_RECT_F{ rect.x, rect.y, rect.x + rect.width, rect.y + rect.height };
}

static RECT to_rect(Rect rect)
{
    return RECT{ (LONG)rect.x, (LONG)rect.y, (LONG)(rect.x + rect.width),
                 (LONG)(rect.y + rect.height) };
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

// Sizes a run of picture characters: each no-break space gets a font size that makes its line
// as tall as the picture and spacing that makes it exactly as wide.
static void size_picture_run(LayoutSlot& slot, const LayoutRun& run, DWRITE_TEXT_RANGE range)
{
    // Arial: a line is 1.149 of the font size, a no-break space 0.278 of it wide.
    constexpr float LINE_SHARE = 1.149f;
    constexpr float SPACE_SHARE = 0.2778f;
    float width = std::max(run.picture_width, 1.0f);
    float height = std::max(run.picture_height, 1.0f);
    float size = height / LINE_SHARE;
    slot.layout->SetFontFamilyName(L"Arial", range);
    slot.layout->SetFontSize(size, range);
    slot.layout->SetUnderline(FALSE, range);
    slot.layout->SetStrikethrough(FALSE, range);
    IDWriteTextLayout1* layout1 = nullptr;
    if (SUCCEEDED(slot.layout->QueryInterface(IID_PPV_ARGS(&layout1))))
    {
        layout1->SetCharacterSpacing(0.0f, width - size * SPACE_SHARE, width, range);
        layout1->Release();
    }
    for (UINT32 unit = range.startPosition; unit < range.startPosition + range.length; unit++)
    {
        slot.pictures.push_back(LayoutPicture{ unit, run.picture, width, height });
    }
}

// Where a picture is drawn: on its character's place, its bottom on the line's bottom.
static bool picture_rect(LayoutSlot& slot, const LayoutPicture& picture, float x, float y,
                         Rect& rect)
{
    float point_x = 0.0f;
    float point_y = 0.0f;
    DWRITE_HIT_TEST_METRICS metrics = {};
    if (FAILED(
            slot.layout->HitTestTextPosition(picture.unit, FALSE, &point_x, &point_y, &metrics)))
    {
        return false;
    }
    rect = Rect{ x + metrics.left, y + metrics.top + metrics.height - picture.height,
                 picture.width, picture.height };
    return true;
}

static void draw_picture(int picture, Rect rect)
{
    PictureSlot* slot = nullptr;
    if (picture > 0 && picture <= (int)pictures.size() &&
        pictures[(size_t)picture - 1].bitmap != nullptr)
    {
        slot = &pictures[(size_t)picture - 1];
    }
    if (slot != nullptr && (slot->drawn == nullptr || slot->drawn_generation != target_generation))
    {
        release_object(slot->drawn);
        slot->drawn = nullptr;
        if (SUCCEEDED(target->CreateBitmapFromWicBitmap(slot->bitmap, nullptr, &slot->drawn)))
        {
            slot->drawn_generation = target_generation;
        }
    }
    if (slot == nullptr || slot->drawn == nullptr)
    {
        // A picture that can't be shown: an empty frame where it would be.
        platform_fill_rect(rect, Color{ 240, 240, 240, 255 });
        platform_draw_round_rect(rect, 0.0f, 1.0f, Color{ 180, 180, 180, 255 });
        platform_draw_line(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height, 1.0f,
                           Color{ 200, 200, 200, 255 });
        return;
    }
    D2D1_RECT_F destination = to_d2d_rect(rect);
    target->DrawBitmap(slot->drawn, &destination, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                       nullptr);
}

// Decodes the first frame of any picture Windows reads, as premultiplied BGRA in memory.
static bool decode_picture(const std::string& bytes, IWICBitmap** bitmap)
{
    *bitmap = nullptr;
    if (bytes.empty() || bytes.size() > 0x7FFFFFFF)
    {
        return false;
    }
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    bool ok =
        SUCCEEDED(wic_factory->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromMemory((BYTE*)bytes.data(), (DWORD)bytes.size())) &&
        SUCCEEDED(wic_factory->CreateDecoderFromStream(stream, nullptr,
                                                       WICDecodeMetadataCacheOnLoad, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(wic_factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                        WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeMedianCut)) &&
        SUCCEEDED(wic_factory->CreateBitmapFromSource(converter, WICBitmapCacheOnLoad, bitmap));
    release_object(converter);
    release_object(frame);
    release_object(decoder);
    release_object(stream);
    if (!ok && *bitmap != nullptr)
    {
        (*bitmap)->Release();
        *bitmap = nullptr;
    }
    return ok;
}

static bool encode_png(IWICBitmap* bitmap, std::string& png)
{
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
    {
        return false;
    }
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    UINT width = 0;
    UINT height = 0;
    bitmap->GetSize(&width, &height);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    bool ok = SUCCEEDED(wic_factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
              SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
              SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
              SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(width, height)) &&
              SUCCEEDED(frame->SetPixelFormat(&format)) &&
              SUCCEEDED(frame->WriteSource(bitmap, nullptr)) && SUCCEEDED(frame->Commit()) &&
              SUCCEEDED(encoder->Commit());
    if (ok)
    {
        HGLOBAL memory = nullptr;
        ok = SUCCEEDED(GetHGlobalFromStream(stream, &memory));
        STATSTG stat = {};
        ok = ok && SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME));
        const char* data = ok ? (const char*)GlobalLock(memory) : nullptr;
        if (data != nullptr)
        {
            png.assign(data, (size_t)stat.cbSize.QuadPart);
            GlobalUnlock(memory);
        }
        ok = data != nullptr;
    }
    release_object(frame);
    release_object(encoder);
    stream->Release();
    return ok;
}
