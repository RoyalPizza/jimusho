#pragma once

#include "image.hpp"

#include <cstdint>
#include <string>
#include <vector>

// Everything the app needs from the operating system: the window, input events, drawing, text,
// image files, dialogs and the clipboard. Implemented once per windowing system
// (platform_win32.cpp). All coordinates and sizes are in physical pixels; the app scales its
// own layout by platform_window_scale(). All text is UTF-8.

struct Rect
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

struct Color
{
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

enum class TextAlign
{
    LEFT,
    CENTER,
    RIGHT,
};

enum class PlatformEventType
{
    CLOSE,
    PAINT,
    RESIZE,
    SCALE_CHANGED,
    MOUSE_MOVE,
    MOUSE_LEAVE,
    MOUSE_DOWN,
    MOUSE_UP,
    MOUSE_WHEEL,
    KEY_DOWN,
    KEY_UP,
    CHAR,
    FOCUS_LOST,
    FILE_DROPPED,
    TIMER,
};

enum class MouseButton
{
    LEFT,
    RIGHT,
    MIDDLE,
};

// Keys the app reacts to by key rather than by the character they type.
enum class PlatformKey
{
    OTHER,
    ENTER,
    ESCAPE,
    BACKSPACE,
    DELETE_KEY,
    TAB,
    SPACE,
    LEFT,
    RIGHT,
    UP,
    DOWN,
    HOME,
    END,
    PAGE_UP,
    PAGE_DOWN,
    PLUS,
    MINUS,
    LEFT_BRACKET,
    RIGHT_BRACKET,
    F4,
    F11,
    F12,
    ALT,
    LETTER, // event.letter holds 'A' to 'Z'
    DIGIT,  // event.digit holds 0 to 9
};

struct PlatformEvent
{
    PlatformEventType type = PlatformEventType::PAINT;
    float x = 0.0f; // MOUSE_*: position in the window
    float y = 0.0f;
    MouseButton button = MouseButton::LEFT; // MOUSE_DOWN, MOUSE_UP
    int clicks = 1;                         // MOUSE_DOWN: 2 for a double-click
    float wheel = 0.0f;                     // MOUSE_WHEEL: notches, positive away from user
    bool wheel_horizontal = false;          // MOUSE_WHEEL: tilt wheel or touchpad sideways
    PlatformKey key = PlatformKey::OTHER;   // KEY_DOWN, KEY_UP
    char letter = 0;                        // KEY_*: with PlatformKey::LETTER
    int digit = 0;                          // KEY_*: with PlatformKey::DIGIT
    bool ctrl = false;                      // modifiers held, for mouse and key events
    bool shift = false;
    bool alt = false;
    uint32_t codepoint = 0; // CHAR: the typed character, never a control character
    float scale = 1.0f;     // SCALE_CHANGED: the new DPI scale
    std::string path;       // FILE_DROPPED
    int timer = 0;          // TIMER: the id given to platform_start_timer
};

enum class PlatformCursor
{
    ARROW,
    CROSS,
    TEXT,
    MOVE,
    SIZE_WE,
    SIZE_NS,
    SIZE_NWSE,
    SIZE_NESW,
    HAND,
    NONE,
};

// A piece of text rendered into pixels (the text tool) or measured.
struct TextRequest
{
    std::string text;
    std::string font;
    float size = 32.0f;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
    bool smooth = true;
    float wrap_width = 0.0f; // 0: one line per '\n', no wrapping
};

// What a loaded file was.
struct ImageInfo
{
    ImageFormat format = ImageFormat::PNG;
    int frame_count = 1;         // animated GIF, multi-page TIFF: only frame 1 is loaded
    bool high_bit_depth = false; // more than 8 bits per channel: saving loses precision
};

// Starts the platform: drawing, text and image libraries. Returns false if they can't be
// loaded.
bool platform_init();

// Releases everything platform_init and platform_create_window made.
void platform_shutdown();

// The command-line arguments as UTF-8, program name first.
void platform_get_arguments(std::vector<std::string>& args);

// Creates the borderless, resizable main window, width x height at 100% scale (the platform
// scales it to the monitor's DPI and centres it), never smaller than min_width x min_height.
// visible false keeps it hidden (for screenshots). Returns false on failure.
bool platform_create_window(const char* title, int width, int height, int min_width,
                            int min_height, bool visible);

// The title shown on the taskbar.
void platform_set_window_title(const char* title);

// Size of the window's drawing area.
void platform_window_size(int& width, int& height);

// The window's DPI scale: 1.0 at 96 DPI.
float platform_window_scale();

bool platform_is_maximized();
void platform_toggle_maximize();
void platform_minimize_window();

// The empty part of the title row: dragging it moves the window, double-clicking maximizes,
// right-clicking opens the window menu, as with a normal title bar.
void platform_set_caption_area(Rect rect);

// Where the maximize button is drawn, so hovering it shows Windows' snap layouts.
void platform_set_maximize_button(Rect rect);

// Blocks until an event arrives and returns it. The app sleeps here while idle.
void platform_wait_event(PlatformEvent& event);

// Returns the next waiting event without blocking; false if there is none.
bool platform_poll_event(PlatformEvent& event);

void platform_set_cursor(PlatformCursor cursor);

// Sends a TIMER event with id every interval_ms until stopped.
void platform_start_timer(int id, int interval_ms);
void platform_stop_timer(int id);

// Where an input method editor (Japanese input) shows what's being typed.
void platform_set_ime_position(float x, float y);

// Uses the installed font family for all UI text. Returns false if it isn't installed.
bool platform_set_font_family(const char* family);

// Starts drawing a frame to the window, cleared to color.
void platform_begin_frame(Color color);

// Shows the frame. Returns false if drawing failed (the next frame retries).
bool platform_end_frame();

// Starts drawing a frame into an off-screen image the size of the window, cleared to color.
// Returns false on failure.
bool platform_begin_capture(Color color);

// Finishes the captured frame and saves it as a PNG. Returns false on failure.
bool platform_end_capture(const char* path);

void platform_fill_rect(Rect rect, Color color);
void platform_fill_round_rect(Rect rect, float radius, Color color);
void platform_draw_round_rect(Rect rect, float radius, float line_width, Color color);
void platform_fill_circle(float x, float y, float radius, Color color);
void platform_draw_circle(float x, float y, float radius, float line_width, Color color);
void platform_draw_line(float x1, float y1, float x2, float y2, float line_width, Color color);

// A line in dashes as long as four line widths, starting with a dash.
void platform_draw_dashed_line(float x1, float y1, float x2, float y2, float line_width,
                               Color color);

void platform_fill_polygon(const Point* points, int count, Color color);
void platform_draw_polyline(const Point* points, int count, float line_width, bool closed,
                            Color color);

// One line of text, vertically centred in rect. Text wider than rect overflows it (clip with
// platform_push_clip).
void platform_draw_text(const char* text, Rect rect, float size, TextAlign align, Color color);

// Width of one line of text in pixels. Returns 0 on failure.
float platform_measure_text(const char* text, float size);

// Limits drawing to rect until the matching platform_pop_clip.
void platform_push_clip(Rect rect);
void platform_pop_clip();

// Draws premultiplied BGRA pixels (width x height) at (x, y), one pixel per screen pixel. The
// platform keeps a copy per slot (0 to 3) and uploads only the changed rectangle when the size
// and slot are the same as last time.
void platform_draw_pixels(int slot, const uint32_t* pixels, int width, int height,
                          PixelRect changed, float x, float y);

// Renders text into a coverage mask with its top-left at (0, 0). width and height are the
// laid-out size. Returns false on failure.
bool platform_render_text(const TextRequest& request, Mask& out, float& width, float& height);

// Where the caret goes before the byte at index: its top and height, relative to the text's
// top-left. Returns false on failure.
bool platform_text_caret(const TextRequest& request, size_t index, float& x, float& y,
                         float& height);

// The byte index of the caret position nearest (x, y) relative to the text's top-left.
size_t platform_text_hit(const TextRequest& request, float x, float y);

// The installed font families, sorted.
void platform_list_fonts(std::vector<std::string>& fonts);

// Loads the first frame of an image file into straight-alpha BGRA, upright (phone photos'
// rotation flag applied) and converted to sRGB. On failure returns false with a message for
// the user in error.
bool platform_load_image(const std::string& path, Image& image, ImageInfo& info,
                         std::string& error);

// Saves image in format (quality 1-100 for JPEG). Writes to a temporary file first and then
// replaces the original, so a failure never leaves a half-written file. On failure returns
// false with a message for the user in error.
bool platform_save_image(const std::string& path, const Image& image, ImageFormat format,
                         int quality, std::string& error);

bool platform_file_is_read_only(const std::string& path);

// Windows' Open dialog for images. Returns false if cancelled.
bool platform_open_file_dialog(std::string& path);

// Windows' Save dialog: suggests current_path, lets the user pick the format and the JPEG
// quality. Returns false if cancelled.
bool platform_save_file_dialog(const std::string& current_path, ImageFormat& format, int& quality,
                               std::string& path);

// Puts an image on the clipboard as PNG (with transparency) and as a bitmap on white (for
// older apps). Returns false on failure.
bool platform_set_clipboard_image(const Image& image);

// Takes an image from the clipboard: PNG, then a bitmap, then an image file copied in
// Explorer. Returns false if there is none.
bool platform_get_clipboard_image(Image& image);

bool platform_clipboard_has_image();

// Changes every time anything is put on the clipboard, by any app.
uint32_t platform_clipboard_sequence();

// For scripted test runs: a failed assert or a crash prints and exits instead of waiting on a
// message box.
void platform_quiet_failures();

// Bytes the app can still allocate (what's left of RAM plus the page file).
uint64_t platform_available_memory();

// Tells the user about a fatal error in a message box.
void platform_show_error(const char* message);
