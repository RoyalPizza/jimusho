#include "platform.hpp"

#include "log.hpp"
#include "resource.hpp"
#include "transform.hpp"

#include <windows.h>
#include <crtdbg.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <imm.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

constexpr const wchar_t* WINDOW_CLASS = L"FudeWindow";
constexpr const wchar_t* MESSAGE_BOX_TITLE = L"Fude";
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
constexpr int BITMAP_SLOTS = 4;
// Dashes for platform_draw_dashed_line, in line widths.
constexpr float DASH_LENGTH = 4.0f;
constexpr float JPEG_QUALITY_SCALE = 0.01f;
constexpr int DEFAULT_JPEG_QUALITY = 90;
constexpr int MAX_ICON_SIDE = 256;
// Save dialog: the JPEG quality box.
constexpr DWORD QUALITY_LABEL_ID = 1;
constexpr DWORD QUALITY_BOX_ID = 2;
// EXIF orientation tag (1 = upright).
constexpr const wchar_t* ORIENTATION_QUERY = L"/app1/ifd/{ushort=274}";
constexpr const wchar_t* TEMP_SUFFIX = L".fude-tmp";
constexpr const wchar_t* PNG_CLIPBOARD_FORMAT = L"PNG";
constexpr const wchar_t* IMAGE_FILE_TYPES =
    L"*.png;*.jpg;*.jpeg;*.jpe;*.jfif;*.bmp;*.dib;*.gif;*.tif;*.tiff;*.ico;*.heic;*.heif;"
    L"*.webp;*.avif;*.jxr;*.wdp;*.dds";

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

// A Direct2D bitmap kept between frames for platform_draw_pixels.
struct BitmapSlot
{
    ID2D1Bitmap* bitmap = nullptr;
    ID2D1RenderTarget* owner = nullptr;
    int width = 0;
    int height = 0;
};

// Container formats, in ImageFormat order.
struct FormatInfo
{
    ImageFormat format;
    const GUID* container;
    const wchar_t* name;
    const wchar_t* pattern;
    const wchar_t* extension;
};

static const FormatInfo FORMATS[] = {
    { ImageFormat::PNG, &GUID_ContainerFormatPng, L"PNG", L"*.png", L"png" },
    { ImageFormat::JPEG, &GUID_ContainerFormatJpeg, L"JPEG", L"*.jpg;*.jpeg;*.jpe;*.jfif",
      L"jpg" },
    { ImageFormat::BMP, &GUID_ContainerFormatBmp, L"Bitmap", L"*.bmp;*.dib", L"bmp" },
    { ImageFormat::GIF, &GUID_ContainerFormatGif, L"GIF", L"*.gif", L"gif" },
    { ImageFormat::TIFF, &GUID_ContainerFormatTiff, L"TIFF", L"*.tif;*.tiff", L"tif" },
    { ImageFormat::ICO, &GUID_ContainerFormatIco, L"Icon", L"*.ico", L"ico" },
};

constexpr int FORMAT_COUNT = (int)(sizeof(FORMATS) / sizeof(FORMATS[0]));

// File extensions recognized when saving, and the format each means.
struct ExtensionInfo
{
    const wchar_t* extension;
    ImageFormat format;
};

static const ExtensionInfo EXTENSIONS[] = {
    { L".png", ImageFormat::PNG },   { L".jpg", ImageFormat::JPEG },
    { L".jpeg", ImageFormat::JPEG }, { L".jpe", ImageFormat::JPEG },
    { L".jfif", ImageFormat::JPEG }, { L".bmp", ImageFormat::BMP },
    { L".dib", ImageFormat::BMP },   { L".gif", ImageFormat::GIF },
    { L".tif", ImageFormat::TIFF },  { L".tiff", ImageFormat::TIFF },
    { L".ico", ImageFormat::ICO },
};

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
static BitmapSlot bitmap_slots[BITMAP_SLOTS];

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
static void release_bitmaps(ID2D1RenderTarget* owner);
static void release_text_formats();
static void release_object(IUnknown* object);
static bool save_png(IWICBitmap* bitmap, const char* path);
static IDWriteTextFormat* get_text_format(float size, TextAlign align);
static IDWriteTextLayout* create_layout(const TextRequest& request, const std::wstring& text);
static bool decode_frame(IWICBitmapDecoder* decoder, Image& image, ImageInfo& info);
static IWICBitmapSource* to_srgb(IWICBitmapFrameDecode* frame);
static int read_orientation(IWICBitmapFrameDecode* frame);
static void apply_orientation(Image& image, int orientation);
static bool is_high_bit_depth(IWICBitmapSource* source);
static bool copy_source(IWICBitmapSource* source, Image& image);
static bool encode_image(IStream* stream, const Image& image, ImageFormat format, int quality);
static bool encode_frame(IWICBitmapEncoder* encoder, const Image& image, ImageFormat format,
                         int quality);
static bool write_icon(const std::wstring& path, const Image& image, std::string& error);
static bool encode_to_memory(const Image& image, ImageFormat format, std::vector<uint8_t>& bytes);
static bool decode_from_memory(const uint8_t* data, size_t size, Image& image);
static bool read_dib(HANDLE memory, Image& image);
static HGLOBAL make_dib_on_white(const Image& image);
static HGLOBAL make_global(const void* data, size_t size);
static void flatten_on_black(const Image& image, std::vector<uint8_t>& bgr, UINT& stride);
static ImageFormat format_from_container(const GUID& container);
static bool format_from_path(const std::wstring& path, ImageFormat& format);
static D2D1_COLOR_F to_d2d_color(Color color);
static D2D1_RECT_F to_d2d_rect(Rect rect);
static RECT to_rect(Rect rect);
static std::wstring to_wide(const char* text);
static void to_utf8(const wchar_t* text, std::string& utf8);
static size_t utf8_to_utf16_index(const std::string& text, size_t index);
static size_t utf16_to_utf8_index(const std::wstring& text, size_t index);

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

    png_format = RegisterClipboardFormatW(PNG_CLIPBOARD_FORMAT);
    current_cursor = LoadCursorW(nullptr, IDC_ARROW);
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

void platform_draw_pixels(int slot, const uint32_t* pixels, int width, int height,
                          PixelRect changed, float x, float y)
{
    if (target == nullptr || slot < 0 || slot >= BITMAP_SLOTS || width <= 0 || height <= 0)
    {
        return;
    }

    BitmapSlot& entry = bitmap_slots[slot];
    UINT32 pitch = (UINT32)width * sizeof(uint32_t);
    if (entry.bitmap == nullptr || entry.owner != target || entry.width != width ||
        entry.height != height)
    {
        release_object(entry.bitmap);
        entry = BitmapSlot{};
        D2D1_BITMAP_PROPERTIES properties = {};
        properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        properties.dpiX = BASE_DPI;
        properties.dpiY = BASE_DPI;
        HRESULT hr = target->CreateBitmap(D2D1::SizeU((UINT32)width, (UINT32)height), pixels,
                                          pitch, &properties, &entry.bitmap);
        if (FAILED(hr))
        {
            log_error("CreateBitmap failed: 0x%08lx", (unsigned long)hr);
            return;
        }
        entry.owner = target;
        entry.width = width;
        entry.height = height;
    }
    else
    {
        changed = pixel_rect_clip(changed, width, height);
        if (!pixel_rect_is_empty(changed))
        {
            D2D1_RECT_U area = { (UINT32)changed.x, (UINT32)changed.y,
                                 (UINT32)(changed.x + changed.width),
                                 (UINT32)(changed.y + changed.height) };
            const uint32_t* start = pixels + (size_t)changed.y * (size_t)width + (size_t)changed.x;
            entry.bitmap->CopyFromMemory(&area, start, pitch);
        }
    }

    D2D1_RECT_F destination = { x, y, x + (float)width, y + (float)height };
    target->DrawBitmap(entry.bitmap, &destination, 1.0f,
                       D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr);
}

bool platform_render_text(const TextRequest& request, Mask& out, float& width, float& height)
{
    std::wstring wide = to_wide(request.text.c_str());
    IDWriteTextLayout* layout = create_layout(request, wide);
    if (layout == nullptr)
    {
        return false;
    }

    DWRITE_TEXT_METRICS metrics = {};
    layout->GetMetrics(&metrics);
    width =
        request.wrap_width > 0.0f ? request.wrap_width : metrics.widthIncludingTrailingWhitespace;
    height = metrics.height;

    // Room for italic overhang past the layout box.
    DWRITE_OVERHANG_METRICS overhang = {};
    layout->GetOverhangMetrics(&overhang);
    int pixel_width = (int)std::ceil(width + std::max(overhang.right, 0.0f)) + 1;
    int pixel_height = (int)std::ceil(height + std::max(overhang.bottom, 0.0f)) + 1;
    mask_create(out, PixelRect{ 0, 0, pixel_width, pixel_height });

    IWICBitmap* bitmap = nullptr;
    ID2D1RenderTarget* text_target = nullptr;
    ID2D1SolidColorBrush* white = nullptr;
    HRESULT hr =
        wic_factory->CreateBitmap((UINT)pixel_width, (UINT)pixel_height,
                                  GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap);
    if (SUCCEEDED(hr))
    {
        D2D1_RENDER_TARGET_PROPERTIES properties = {};
        properties.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        properties.dpiX = BASE_DPI;
        properties.dpiY = BASE_DPI;
        hr = d2d_factory->CreateWicBitmapRenderTarget(bitmap, &properties, &text_target);
    }
    if (SUCCEEDED(hr))
    {
        D2D1_COLOR_F color = { 1.0f, 1.0f, 1.0f, 1.0f };
        hr = text_target->CreateSolidColorBrush(&color, nullptr, &white);
    }
    if (SUCCEEDED(hr))
    {
        // Grayscale or no anti-aliasing: ClearType's coloured fringes would be baked into the
        // pixels.
        text_target->SetTextAntialiasMode(request.smooth ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE
                                                         : D2D1_TEXT_ANTIALIAS_MODE_ALIASED);
        text_target->BeginDraw();
        D2D1_COLOR_F clear = { 0.0f, 0.0f, 0.0f, 0.0f };
        text_target->Clear(&clear);
        text_target->DrawTextLayout({ 0.0f, 0.0f }, layout, white,
                                    D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        hr = text_target->EndDraw();
    }
    if (SUCCEEDED(hr))
    {
        std::vector<uint32_t> pixels((size_t)pixel_width * (size_t)pixel_height);
        hr = bitmap->CopyPixels(nullptr, (UINT)pixel_width * sizeof(uint32_t),
                                (UINT)(pixels.size() * sizeof(uint32_t)), (BYTE*)pixels.data());
        if (SUCCEEDED(hr))
        {
            for (size_t i = 0; i < pixels.size(); i++)
            {
                out.coverage[i] = pixel_a(pixels[i]);
            }
        }
    }

    release_object(white);
    release_object(text_target);
    release_object(bitmap);
    layout->Release();
    if (FAILED(hr))
    {
        log_error("rendering text failed: 0x%08lx", (unsigned long)hr);
        return false;
    }
    return true;
}

bool platform_text_caret(const TextRequest& request, size_t index, float& x, float& y,
                         float& height)
{
    std::wstring wide = to_wide(request.text.c_str());
    IDWriteTextLayout* layout = create_layout(request, wide);
    if (layout == nullptr)
    {
        return false;
    }

    DWRITE_HIT_TEST_METRICS metrics = {};
    HRESULT hr = layout->HitTestTextPosition((UINT32)utf8_to_utf16_index(request.text, index),
                                             FALSE, &x, &y, &metrics);
    layout->Release();
    if (FAILED(hr))
    {
        return false;
    }
    y = metrics.top;
    height = metrics.height;
    return true;
}

size_t platform_text_hit(const TextRequest& request, float x, float y)
{
    std::wstring wide = to_wide(request.text.c_str());
    IDWriteTextLayout* layout = create_layout(request, wide);
    if (layout == nullptr)
    {
        return 0;
    }

    BOOL trailing = FALSE;
    BOOL inside = FALSE;
    DWRITE_HIT_TEST_METRICS metrics = {};
    HRESULT hr = layout->HitTestPoint(x, y, &trailing, &inside, &metrics);
    layout->Release();
    if (FAILED(hr))
    {
        return 0;
    }

    size_t position = metrics.textPosition + (trailing ? metrics.length : 0);
    return utf16_to_utf8_index(wide, std::min(position, wide.size()));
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

bool platform_load_image(const std::string& path, Image& image, ImageInfo& info,
                         std::string& error)
{
    std::wstring wide_path = to_wide(path.c_str());
    DWORD attributes = GetFileAttributesW(wide_path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        error = "The file doesn't exist or can't be opened.";
        return false;
    }
    WIN32_FILE_ATTRIBUTE_DATA file_data = {};
    if (GetFileAttributesExW(wide_path.c_str(), GetFileExInfoStandard, &file_data) &&
        file_data.nFileSizeHigh == 0 && file_data.nFileSizeLow == 0)
    {
        error = "The file is empty.";
        return false;
    }

    IWICBitmapDecoder* decoder = nullptr;
    HRESULT hr = wic_factory->CreateDecoderFromFilename(wide_path.c_str(), nullptr, GENERIC_READ,
                                                        WICDecodeMetadataCacheOnDemand, &decoder);
    if (FAILED(hr))
    {
        log_error("CreateDecoderFromFilename failed: 0x%08lx", (unsigned long)hr);
        error = hr == WINCODEC_ERR_COMPONENTNOTFOUND
                    ? "Not an image Fude can read. (HEIC, WebP and AVIF need Windows' codecs "
                      "for them.)"
                    : "The file can't be read. It may be damaged or in use.";
        return false;
    }

    bool ok = decode_frame(decoder, image, info);
    decoder->Release();
    if (!ok)
    {
        error = "The file is damaged or too large (the limit is 16384 x 16384 pixels).";
        return false;
    }
    return true;
}

bool platform_save_image(const std::string& path, const Image& image, ImageFormat format,
                         int quality, std::string& error)
{
    std::wstring wide_path = to_wide(path.c_str());
    std::wstring temp_path = wide_path + TEMP_SUFFIX;

    bool ok = false;
    if (format == ImageFormat::ICO)
    {
        ok = write_icon(temp_path, image, error);
        if (!ok)
        {
            return false;
        }
    }
    else
    {
        IStream* stream = nullptr;
        HRESULT hr = SHCreateStreamOnFileEx(temp_path.c_str(),
                                            STGM_CREATE | STGM_WRITE | STGM_SHARE_EXCLUSIVE,
                                            FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &stream);
        if (FAILED(hr))
        {
            error = "Fude can't write in that folder.";
            return false;
        }
        ok = encode_image(stream, image, format, quality);
        stream->Release();
    }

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

bool platform_file_is_read_only(const std::string& path)
{
    std::wstring wide_path = to_wide(path.c_str());
    DWORD attributes = GetFileAttributesW(wide_path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0;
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

    COMDLG_FILTERSPEC types[] = { { L"Images", IMAGE_FILE_TYPES }, { L"All files", L"*.*" } };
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

bool platform_save_file_dialog(const std::string& current_path, ImageFormat& format, int& quality,
                               std::string& path)
{
    IFileSaveDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr))
    {
        return false;
    }

    COMDLG_FILTERSPEC types[FORMAT_COUNT] = {};
    for (int i = 0; i < FORMAT_COUNT; i++)
    {
        types[i].pszName = FORMATS[i].name;
        types[i].pszSpec = FORMATS[i].pattern;
    }
    dialog->SetFileTypes(FORMAT_COUNT, types);
    dialog->SetFileTypeIndex((UINT)format + 1);
    dialog->SetDefaultExtension(FORMATS[(int)format].extension);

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
        dialog->SetFileName(L"Untitled");
    }

    IFileDialogCustomize* customize = nullptr;
    if (SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&customize))))
    {
        std::wstring quality_text = std::to_wstring(quality);
        customize->AddText(QUALITY_LABEL_ID, L"JPEG quality (1-100):");
        customize->AddEditBox(QUALITY_BOX_ID, quality_text.c_str());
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

            UINT type_index = 1;
            dialog->GetFileTypeIndex(&type_index);
            ImageFormat picked =
                FORMATS[std::clamp((int)type_index - 1, 0, FORMAT_COUNT - 1)].format;
            if (!format_from_path(chosen, format))
            {
                format = picked;
                chosen += L".";
                chosen += FORMATS[(int)picked].extension;
            }
            to_utf8(chosen.c_str(), path);
            ok = true;
        }
        item->Release();
    }

    if (customize != nullptr)
    {
        wchar_t* text = nullptr;
        if (ok && SUCCEEDED(customize->GetEditBoxText(QUALITY_BOX_ID, &text)) && text != nullptr)
        {
            int value = _wtoi(text);
            quality = value >= 1 && value <= 100 ? value : quality;
            CoTaskMemFree(text);
        }
        customize->Release();
    }
    dialog->Release();
    return ok;
}

bool platform_set_clipboard_image(const Image& image)
{
    std::vector<uint8_t> png;
    if (!encode_to_memory(image, ImageFormat::PNG, png))
    {
        return false;
    }
    HGLOBAL png_memory = make_global(png.data(), png.size());
    HGLOBAL dib_memory = make_dib_on_white(image);
    if (png_memory == nullptr || dib_memory == nullptr)
    {
        GlobalFree(png_memory);
        GlobalFree(dib_memory);
        return false;
    }

    if (!OpenClipboard(window))
    {
        GlobalFree(png_memory);
        GlobalFree(dib_memory);
        return false;
    }

    EmptyClipboard();
    // On success the clipboard owns the memory.
    bool ok = SetClipboardData(png_format, png_memory) != nullptr;
    if (!ok)
    {
        GlobalFree(png_memory);
    }
    if (SetClipboardData(CF_DIB, dib_memory) == nullptr)
    {
        GlobalFree(dib_memory);
        ok = false;
    }
    CloseClipboard();
    return ok;
}

bool platform_get_clipboard_image(Image& image)
{
    if (!OpenClipboard(window))
    {
        return false;
    }

    bool ok = false;
    std::string file_path;
    if (IsClipboardFormatAvailable(png_format))
    {
        HANDLE memory = GetClipboardData(png_format);
        const uint8_t* data = memory != nullptr ? (const uint8_t*)GlobalLock(memory) : nullptr;
        if (data != nullptr)
        {
            ok = decode_from_memory(data, GlobalSize(memory), image);
            GlobalUnlock(memory);
        }
    }
    if (!ok && (IsClipboardFormatAvailable(CF_DIBV5) || IsClipboardFormatAvailable(CF_DIB)))
    {
        HANDLE memory = GetClipboardData(IsClipboardFormatAvailable(CF_DIBV5) ? CF_DIBV5 : CF_DIB);
        ok = memory != nullptr && read_dib(memory, image);
    }
    if (!ok && IsClipboardFormatAvailable(CF_HDROP))
    {
        HDROP drop = (HDROP)GetClipboardData(CF_HDROP);
        wchar_t name[MAX_PATH] = {};
        if (drop != nullptr && DragQueryFileW(drop, 0, name, MAX_PATH) > 0)
        {
            to_utf8(name, file_path);
        }
    }
    CloseClipboard();

    if (!ok && !file_path.empty())
    {
        ImageInfo info;
        std::string error;
        ok = platform_load_image(file_path, image, info, error);
    }
    return ok;
}

bool platform_clipboard_has_image()
{
    return IsClipboardFormatAvailable(png_format) || IsClipboardFormatAvailable(CF_DIB) ||
           IsClipboardFormatAvailable(CF_DIBV5) || IsClipboardFormatAvailable(CF_HDROP);
}

uint32_t platform_clipboard_sequence()
{
    return (uint32_t)GetClipboardSequenceNumber();
}

uint64_t platform_available_memory()
{
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status))
    {
        return UINT64_MAX;
    }
    return status.ullAvailPageFile;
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
    release_bitmaps(window_target);
    release_object(window_brush);
    window_brush = nullptr;
    release_object(window_target);
    window_target = nullptr;
}

static void release_capture()
{
    release_bitmaps(capture_target);
    release_object(capture_brush);
    capture_brush = nullptr;
    release_object(capture_target);
    capture_target = nullptr;
    release_object(capture_bitmap);
    capture_bitmap = nullptr;
}

static void release_bitmaps(ID2D1RenderTarget* owner)
{
    for (BitmapSlot& slot : bitmap_slots)
    {
        if (slot.owner == owner)
        {
            release_object(slot.bitmap);
            slot = BitmapSlot{};
        }
    }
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

// A layout for the text tool: the request's font and style, wrapped at wrap_width or not at
// all. Returns nullptr on failure; the caller releases it.
static IDWriteTextLayout* create_layout(const TextRequest& request, const std::wstring& text)
{
    std::wstring family = to_wide(request.font.c_str());
    IDWriteTextFormat* format = nullptr;
    HRESULT hr = dwrite_factory->CreateTextFormat(
        family.c_str(), nullptr,
        request.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
        request.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, std::max(request.size, 1.0f), FONT_LOCALE, &format);
    if (FAILED(hr))
    {
        log_error("CreateTextFormat failed: 0x%08lx", (unsigned long)hr);
        return nullptr;
    }

    bool wraps = request.wrap_width > 0.0f;
    format->SetWordWrapping(wraps ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    IDWriteTextLayout* layout = nullptr;
    hr = dwrite_factory->CreateTextLayout(text.c_str(), (UINT32)text.size(), format,
                                          wraps ? request.wrap_width : MEASURE_LAYOUT_SIZE,
                                          MEASURE_LAYOUT_SIZE, &layout);
    format->Release();
    if (FAILED(hr))
    {
        log_error("CreateTextLayout failed: 0x%08lx", (unsigned long)hr);
        return nullptr;
    }

    DWRITE_TEXT_RANGE all = { 0, (UINT32)text.size() };
    if (request.underline)
    {
        layout->SetUnderline(TRUE, all);
    }
    if (request.strikethrough)
    {
        layout->SetStrikethrough(TRUE, all);
    }
    return layout;
}

static bool decode_frame(IWICBitmapDecoder* decoder, Image& image, ImageInfo& info)
{
    GUID container = {};
    decoder->GetContainerFormat(&container);
    info.format = format_from_container(container);

    UINT count = 0;
    decoder->GetFrameCount(&count);
    info.frame_count = (int)std::max(count, 1u);

    // Icons hold several sizes: take the largest. Everything else: the first frame.
    UINT chosen = 0;
    if (info.format == ImageFormat::ICO)
    {
        UINT best = 0;
        for (UINT i = 0; i < count; i++)
        {
            IWICBitmapFrameDecode* frame = nullptr;
            UINT width = 0;
            UINT height = 0;
            if (SUCCEEDED(decoder->GetFrame(i, &frame)))
            {
                frame->GetSize(&width, &height);
                frame->Release();
            }
            if (width * height > best)
            {
                best = width * height;
                chosen = i;
            }
        }
        info.frame_count = 1;
    }

    IWICBitmapFrameDecode* frame = nullptr;
    if (FAILED(decoder->GetFrame(chosen, &frame)))
    {
        return false;
    }

    // Refuse before decoding what can't fit: the image, the screen copies and undo.
    UINT frame_width = 0;
    UINT frame_height = 0;
    frame->GetSize(&frame_width, &frame_height);
    uint64_t needed = (uint64_t)frame_width * frame_height * sizeof(uint32_t) * 3;
    if (needed > platform_available_memory())
    {
        frame->Release();
        return false;
    }

    info.high_bit_depth = is_high_bit_depth(frame);
    IWICBitmapSource* source = to_srgb(frame);
    bool ok = copy_source(source != nullptr ? source : frame, image);
    release_object(source);
    if (ok && info.format == ImageFormat::JPEG)
    {
        apply_orientation(image, read_orientation(frame));
    }
    frame->Release();
    return ok;
}

// Converts an image with an embedded colour profile to sRGB. Returns nullptr when there's no
// profile or the conversion isn't possible (the pixels are then used as they are).
static IWICBitmapSource* to_srgb(IWICBitmapFrameDecode* frame)
{
    UINT count = 0;
    if (FAILED(frame->GetColorContexts(0, nullptr, &count)) || count == 0)
    {
        return nullptr;
    }

    std::vector<IWICColorContext*> contexts(count, nullptr);
    IWICColorContext* srgb = nullptr;
    IWICColorTransform* transform = nullptr;
    bool ok = true;
    for (UINT i = 0; i < count && ok; i++)
    {
        ok = SUCCEEDED(wic_factory->CreateColorContext(&contexts[i]));
    }
    ok = ok && SUCCEEDED(frame->GetColorContexts(count, contexts.data(), &count));
    ok = ok && SUCCEEDED(wic_factory->CreateColorContext(&srgb));
    ok = ok && SUCCEEDED(srgb->InitializeFromExifColorSpace(1));
    ok = ok && SUCCEEDED(wic_factory->CreateColorTransformer(&transform));
    ok = ok &&
         SUCCEEDED(transform->Initialize(frame, contexts[0], srgb, GUID_WICPixelFormat32bppBGRA));

    for (IWICColorContext* context : contexts)
    {
        release_object(context);
    }
    release_object(srgb);
    if (!ok)
    {
        release_object(transform);
        return nullptr;
    }
    return transform;
}

static int read_orientation(IWICBitmapFrameDecode* frame)
{
    IWICMetadataQueryReader* reader = nullptr;
    if (FAILED(frame->GetMetadataQueryReader(&reader)))
    {
        return 1;
    }

    int orientation = 1;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(reader->GetMetadataByName(ORIENTATION_QUERY, &value)) && value.vt == VT_UI2)
    {
        orientation = value.uiVal;
    }
    PropVariantClear(&value);
    reader->Release();
    return orientation;
}

// EXIF orientation 1-8: how the camera was held. Turns the pixels upright.
static void apply_orientation(Image& image, int orientation)
{
    Image turned;
    switch (orientation)
    {
        case 2:
            transform_flip_horizontal(image);
            break;
        case 3:
            transform_rotate_180(image);
            break;
        case 4:
            transform_flip_vertical(image);
            break;
        case 5:
            transform_rotate_90(image, true, turned);
            transform_flip_horizontal(turned);
            std::swap(image, turned);
            break;
        case 6:
            transform_rotate_90(image, true, turned);
            std::swap(image, turned);
            break;
        case 7:
            transform_rotate_90(image, true, turned);
            transform_flip_vertical(turned);
            std::swap(image, turned);
            break;
        case 8:
            transform_rotate_90(image, false, turned);
            std::swap(image, turned);
            break;
        default:
            break;
    }
}

static bool is_high_bit_depth(IWICBitmapSource* source)
{
    WICPixelFormatGUID format = {};
    if (FAILED(source->GetPixelFormat(&format)))
    {
        return false;
    }

    IWICComponentInfo* component = nullptr;
    IWICPixelFormatInfo* pixel_info = nullptr;
    bool high = false;
    if (SUCCEEDED(wic_factory->CreateComponentInfo(format, &component)) &&
        SUCCEEDED(component->QueryInterface(IID_PPV_ARGS(&pixel_info))))
    {
        UINT bits = 0;
        UINT channels = 0;
        pixel_info->GetBitsPerPixel(&bits);
        pixel_info->GetChannelCount(&channels);
        high = channels > 0 && bits / channels > 8;
    }
    release_object(pixel_info);
    release_object(component);
    return high;
}

static bool copy_source(IWICBitmapSource* source, Image& image)
{
    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height)))
    {
        return false;
    }

    IWICFormatConverter* converter = nullptr;
    HRESULT hr = wic_factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr))
    {
        hr = converter->Initialize(source, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                   nullptr, 0.0, WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(hr) && !image_create(image, (int)width, (int)height, PIXEL_TRANSPARENT))
    {
        hr = E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr))
    {
        UINT stride = width * sizeof(uint32_t);
        hr = converter->CopyPixels(nullptr, stride, stride * height, (BYTE*)image.pixels.data());
    }
    release_object(converter);
    if (FAILED(hr))
    {
        log_error("decoding pixels failed: 0x%08lx", (unsigned long)hr);
        return false;
    }
    return true;
}

static bool encode_image(IStream* stream, const Image& image, ImageFormat format, int quality)
{
    IWICBitmapEncoder* encoder = nullptr;
    HRESULT hr = wic_factory->CreateEncoder(*FORMATS[(int)format].container, nullptr, &encoder);
    if (SUCCEEDED(hr))
    {
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    }
    bool ok = SUCCEEDED(hr) && encode_frame(encoder, image, format, quality);
    if (ok)
    {
        ok = SUCCEEDED(encoder->Commit());
    }
    release_object(encoder);
    return ok;
}

static bool encode_frame(IWICBitmapEncoder* encoder, const Image& image, ImageFormat format,
                         int quality)
{
    UINT width = (UINT)image.width;
    UINT height = (UINT)image.height;
    UINT stride = width * sizeof(uint32_t);
    IWICBitmapFrameEncode* frame = nullptr;
    IPropertyBag2* options = nullptr;
    IWICBitmap* bitmap = nullptr;
    IWICBitmapSource* source = nullptr;
    IWICPalette* palette = nullptr;
    IWICFormatConverter* converter = nullptr;
    std::vector<uint8_t> flat;

    HRESULT hr = encoder->CreateNewFrame(&frame, &options);
    if (SUCCEEDED(hr) && format == ImageFormat::JPEG)
    {
        PROPBAG2 option = {};
        option.pstrName = (LPOLESTR)L"ImageQuality";
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_R4;
        value.fltVal = (float)std::clamp(quality, 1, 100) * JPEG_QUALITY_SCALE;
        options->Write(1, &option, &value);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->Initialize(options);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->SetSize(width, height);
    }

    // JPEG and BMP have no transparency: flatten on white (what Paint does). The rest keep it.
    bool flatten = format == ImageFormat::JPEG || format == ImageFormat::BMP;
    if (SUCCEEDED(hr) && flatten)
    {
        UINT flat_stride = 0;
        flatten_on_black(image, flat, flat_stride);
        hr = wic_factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat24bppBGR,
                                                 flat_stride, (UINT)flat.size(), flat.data(),
                                                 &bitmap);
    }
    else if (SUCCEEDED(hr))
    {
        hr = wic_factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppBGRA,
                                                 stride, stride * height,
                                                 (BYTE*)image.pixels.data(), &bitmap);
    }
    source = bitmap;

    // GIF: 256 colours, a palette built from the image, one transparent colour if needed.
    if (SUCCEEDED(hr) && format == ImageFormat::GIF)
    {
        bool transparent = false;
        for (uint32_t pixel : image.pixels)
        {
            transparent = transparent || pixel_a(pixel) < 128;
        }
        hr = wic_factory->CreatePalette(&palette);
        if (SUCCEEDED(hr))
        {
            hr = palette->InitializeFromBitmap(bitmap, 256, transparent ? TRUE : FALSE);
        }
        if (SUCCEEDED(hr))
        {
            hr = frame->SetPalette(palette);
        }
    }

    WICPixelFormatGUID wanted = GUID_WICPixelFormat32bppBGRA;
    if (flatten)
    {
        wanted = GUID_WICPixelFormat24bppBGR;
    }
    if (format == ImageFormat::GIF)
    {
        wanted = GUID_WICPixelFormat8bppIndexed;
    }
    WICPixelFormatGUID agreed = wanted;
    if (SUCCEEDED(hr))
    {
        hr = frame->SetPixelFormat(&agreed);
    }

    // The encoder may pick a different format than asked: convert to what it agreed to.
    if (SUCCEEDED(hr) &&
        !IsEqualGUID(agreed, flatten ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA))
    {
        hr = wic_factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr))
        {
            hr = converter->Initialize(bitmap, agreed, WICBitmapDitherTypeNone, palette, 0.0,
                                       palette != nullptr ? WICBitmapPaletteTypeCustom
                                                          : WICBitmapPaletteTypeMedianCut);
        }
        source = converter;
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->WriteSource(source, nullptr);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->Commit();
    }

    release_object(converter);
    release_object(palette);
    release_object(bitmap);
    release_object(options);
    release_object(frame);
    if (FAILED(hr))
    {
        log_error("encoding failed: 0x%08lx", (unsigned long)hr);
        return false;
    }
    return true;
}

// An icon file with one PNG image inside (Windows Vista and later read these).
static bool write_icon(const std::wstring& path, const Image& image, std::string& error)
{
    if (image.width > MAX_ICON_SIDE || image.height > MAX_ICON_SIDE)
    {
        error = "Icons can be at most 256 x 256 pixels. Resize the image first.";
        return false;
    }

    std::vector<uint8_t> png;
    if (!encode_to_memory(image, ImageFormat::PNG, png))
    {
        error = "Saving failed.";
        return false;
    }

    // ICONDIR (6 bytes) then one ICONDIRENTRY (16 bytes), then the PNG.
    uint8_t header[22] = {};
    header[2] = 1; // type: icon
    header[4] = 1; // one image
    header[6] = (uint8_t)(image.width == MAX_ICON_SIDE ? 0 : image.width);
    header[7] = (uint8_t)(image.height == MAX_ICON_SIDE ? 0 : image.height);
    header[10] = 1;  // colour planes
    header[12] = 32; // bits per pixel
    uint32_t size = (uint32_t)png.size();
    uint32_t offset = sizeof(header);
    memcpy(&header[14], &size, sizeof(size));
    memcpy(&header[18], &offset, sizeof(offset));

    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"wb") != 0 || file == nullptr)
    {
        error = "Fude can't write in that folder.";
        return false;
    }
    bool ok = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
              fwrite(png.data(), 1, png.size(), file) == png.size();
    ok = fclose(file) == 0 && ok;
    if (!ok)
    {
        error = "Saving failed. The disk may be full.";
    }
    return ok;
}

static bool encode_to_memory(const Image& image, ImageFormat format, std::vector<uint8_t>& bytes)
{
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
    {
        return false;
    }

    bool ok = encode_image(stream, image, format, DEFAULT_JPEG_QUALITY);
    HGLOBAL memory = nullptr;
    STATSTG stat = {};
    if (ok && SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME)) &&
        SUCCEEDED(GetHGlobalFromStream(stream, &memory)))
    {
        const uint8_t* data = (const uint8_t*)GlobalLock(memory);
        if (data != nullptr)
        {
            bytes.assign(data, data + stat.cbSize.QuadPart);
            GlobalUnlock(memory);
        }
        ok = data != nullptr;
    }
    stream->Release();
    return ok;
}

static bool decode_from_memory(const uint8_t* data, size_t size, Image& image)
{
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    HRESULT hr = wic_factory->CreateStream(&stream);
    if (SUCCEEDED(hr))
    {
        hr = stream->InitializeFromMemory((BYTE*)data, (DWORD)size);
    }
    if (SUCCEEDED(hr))
    {
        hr = wic_factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand,
                                                  &decoder);
    }
    bool ok = false;
    if (SUCCEEDED(hr))
    {
        ImageInfo info;
        ok = decode_frame(decoder, image, info);
    }
    release_object(decoder);
    release_object(stream);
    return ok;
}

// A clipboard bitmap is a BMP file without its 14-byte file header: add one and let WIC read
// it, which handles every bit depth and compression.
static bool read_dib(HANDLE memory, Image& image)
{
    const uint8_t* data = (const uint8_t*)GlobalLock(memory);
    if (data == nullptr)
    {
        return false;
    }
    size_t size = GlobalSize(memory);
    const BITMAPINFOHEADER* header = (const BITMAPINFOHEADER*)data;
    bool ok = size >= sizeof(BITMAPINFOHEADER);
    std::vector<uint8_t> file;
    if (ok)
    {
        DWORD colors = header->biClrUsed;
        if (colors == 0 && header->biBitCount <= 8)
        {
            colors = 1u << header->biBitCount;
        }
        DWORD masks =
            header->biCompression == BI_BITFIELDS && header->biSize == sizeof(BITMAPINFOHEADER)
                ? 3 * sizeof(DWORD)
                : 0;
        BITMAPFILEHEADER file_header = {};
        file_header.bfType = 0x4D42; // "BM"
        file_header.bfSize = (DWORD)(sizeof(file_header) + size);
        file_header.bfOffBits =
            (DWORD)(sizeof(file_header) + header->biSize + masks + colors * sizeof(RGBQUAD));
        file.resize(sizeof(file_header) + size);
        memcpy(file.data(), &file_header, sizeof(file_header));
        memcpy(file.data() + sizeof(file_header), data, size);
    }
    GlobalUnlock(memory);

    ok = ok && decode_from_memory(file.data(), file.size(), image);
    if (ok)
    {
        // Many apps leave alpha at 0 in 32-bit clipboard bitmaps: then it means opaque.
        bool any_alpha = false;
        for (uint32_t pixel : image.pixels)
        {
            any_alpha = any_alpha || pixel_a(pixel) != 0;
        }
        if (!any_alpha)
        {
            for (uint32_t& pixel : image.pixels)
            {
                pixel |= 0xFF000000;
            }
        }
    }
    return ok;
}

static HGLOBAL make_dib_on_white(const Image& image)
{
    std::vector<uint8_t> bgr;
    UINT stride = 0;
    flatten_on_black(image, bgr, stride);

    BITMAPINFOHEADER header = {};
    header.biSize = sizeof(header);
    header.biWidth = image.width;
    header.biHeight = image.height; // bottom-up
    header.biPlanes = 1;
    header.biBitCount = 24;
    header.biCompression = BI_RGB;
    header.biSizeImage = stride * (UINT)image.height;

    std::vector<uint8_t> dib(sizeof(header) + header.biSizeImage);
    memcpy(dib.data(), &header, sizeof(header));
    for (int y = 0; y < image.height; y++)
    {
        const uint8_t* row = &bgr[(size_t)y * stride];
        uint8_t* to = &dib[sizeof(header) + (size_t)(image.height - 1 - y) * stride];
        memcpy(to, row, stride);
    }
    return make_global(dib.data(), dib.size());
}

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

// 24-bit BGR rows (padded to 4 bytes) with transparency blended onto black, the default
// background (so erased spots on a black image stay black in a JPEG).
static void flatten_on_black(const Image& image, std::vector<uint8_t>& bgr, UINT& stride)
{
    stride = ((UINT)image.width * 3 + 3) & ~3u;
    bgr.assign((size_t)stride * (size_t)image.height, 0);
    for (int y = 0; y < image.height; y++)
    {
        uint8_t* row = &bgr[(size_t)y * stride];
        for (int x = 0; x < image.width; x++)
        {
            uint32_t pixel =
                pixel_over(PIXEL_BLACK, image.pixels[(size_t)y * image.width + x], 255);
            row[x * 3 + 0] = pixel_b(pixel);
            row[x * 3 + 1] = pixel_g(pixel);
            row[x * 3 + 2] = pixel_r(pixel);
        }
    }
}

static ImageFormat format_from_container(const GUID& container)
{
    for (const FormatInfo& info : FORMATS)
    {
        if (IsEqualGUID(container, *info.container))
        {
            return info.format;
        }
    }
    // Formats Fude reads but doesn't write (HEIC, WebP, ...) save as PNG.
    return ImageFormat::PNG;
}

static bool format_from_path(const std::wstring& path, ImageFormat& format)
{
    size_t dot = path.find_last_of(L'.');
    size_t slash = path.find_last_of(L"\\/");
    if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash))
    {
        return false;
    }

    std::wstring extension = path.substr(dot);
    for (wchar_t& c : extension)
    {
        c = (wchar_t)towlower(c);
    }
    for (const ExtensionInfo& info : EXTENSIONS)
    {
        if (extension == info.extension)
        {
            format = info.format;
            return true;
        }
    }
    return false;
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

static size_t utf8_to_utf16_index(const std::string& text, size_t index)
{
    std::string prefix = text.substr(0, std::min(index, text.size()));
    return to_wide(prefix.c_str()).size();
}

static size_t utf16_to_utf8_index(const std::wstring& text, size_t index)
{
    std::wstring prefix = text.substr(0, index);
    std::string utf8;
    to_utf8(prefix.c_str(), utf8);
    return utf8.size();
}
