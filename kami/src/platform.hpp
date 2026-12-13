#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Everything the app needs from the operating system: the window, input events, drawing, rich
// text layouts, files, dialogs and the clipboard. Implemented once per windowing system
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

struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};

enum class TextAlign
{
    LEFT,
    CENTER,
    RIGHT,
    JUSTIFY, // text layouts only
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
    PERIOD,
    COMMA,
    F3,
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

// One stretch of a paragraph in one character format, for a text layout.
struct LayoutRun
{
    size_t start = 0; // byte offset in the text
    size_t length = 0;
    std::string font;
    float size = 14.0f; // pixels
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
    uint32_t color = 0xFF000000; // 0xAARRGGBB
    uint32_t highlight = 0;      // 0: none
    // A run of picture characters (U+FFFC): each is drawn as this picture (a handle from
    // platform_picture_create; 0 draws an empty frame), picture_width x picture_height pixels.
    bool is_picture = false;
    int picture = 0;
    float picture_width = 0.0f;
    float picture_height = 0.0f;
};

// A paragraph to lay out: its text (UTF-8; U+2028 breaks a line), runs covering all of it,
// the width it wraps at, alignment, line spacing (a multiple of one line) and tab stops.
struct LayoutRequest
{
    std::string text;
    std::vector<LayoutRun> runs;
    float width = 100.0f;
    TextAlign align = TextAlign::LEFT;
    float line_spacing = 1.0f;
    float tab_width = 48.0f;
};

// What a file is saved as.
enum class FileKind
{
    RTF,
    TEXT,
    MARKDOWN,
};

// Starts the platform: drawing and text libraries. Returns false if they can't be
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

// Lays out a paragraph. Returns a handle (never 0), and the laid-out height; 0 on failure.
int platform_layout_create(const LayoutRequest& request, float& height);

void platform_layout_destroy(int layout);

// Draws the layout with its top-left at (x, y): highlights, then text in its colours.
void platform_layout_draw(int layout, float x, float y);

// The byte offset of the caret position nearest (x, y), relative to the layout's top-left.
size_t platform_layout_hit(int layout, float x, float y);

// Where the caret goes before the byte at offset: x, top and height. False on failure.
bool platform_layout_caret(int layout, size_t offset, float& x, float& y, float& height);

// Rectangles covering the text from start to end (selection), relative to the top-left.
void platform_layout_ranges(int layout, size_t start, size_t end, std::vector<Rect>& rects);

// Where the picture at byte offset is drawn, relative to the layout's top-left. False if
// there's no picture there.
bool platform_layout_picture_rect(int layout, size_t offset, Rect& rect);

// Decodes a picture (PNG, JPEG, GIF, BMP, anything Windows reads) for drawing in layouts.
// Returns a handle (never 0) and its size in pixels; 0 if it can't be read.
int platform_picture_create(const std::string& bytes, int& width, int& height);
void platform_picture_destroy(int picture);

// Re-encodes a picture Windows can read as PNG. Returns false if it can't be read.
bool platform_picture_to_png(const std::string& bytes, std::string& png);

// The installed font families, sorted.
void platform_list_fonts(std::vector<std::string>& fonts);

// Reads a whole file. On failure returns false with a message for the user in error.
bool platform_read_file(const std::string& path, std::string& bytes, std::string& error);

// Writes a whole file through a temporary file that then replaces the original, so a failure
// never leaves a half-written file. On failure returns false with a message in error.
bool platform_write_file(const std::string& path, const std::string& bytes, std::string& error);

bool platform_file_is_read_only(const std::string& path);

// Windows' Open dialog for documents. Returns false if cancelled.
bool platform_open_file_dialog(std::string& path);

// Windows' Open dialog for pictures. Returns false if cancelled.
bool platform_open_picture_dialog(std::string& path);

// Opens a web address (or file) in its default program. Returns false on failure.
bool platform_open_url(const std::string& url);

// Windows' Save dialog: suggests current_path and lets the user pick RTF, plain text or
// Markdown.
// Returns false if cancelled.
bool platform_save_file_dialog(const std::string& current_path, FileKind& kind, std::string& path);

// Puts text on the clipboard, plain and as RTF (rtf may be empty). Returns false on failure.
bool platform_set_clipboard(const std::string& text, const std::string& rtf);

// The clipboard's RTF or plain text. Returns false if it has none.
bool platform_get_clipboard_rtf(std::string& rtf);
bool platform_get_clipboard_text(std::string& text);
bool platform_clipboard_has_text();

// A picture on the clipboard, as PNG. Returns false if there's none.
bool platform_get_clipboard_picture(std::string& png);
bool platform_clipboard_has_picture();

// Converts text in a legacy Windows code page (932 Japanese, 1251 Cyrillic, ...) to UTF-8.
// Returns false if the code page isn't installed.
bool platform_decode_codepage(int codepage, const std::string& bytes, std::string& utf8);

// For scripted test runs: a failed assert or a crash prints and exits instead of waiting on a
// message box.
void platform_quiet_failures();

// Tells the user about a fatal error in a message box.
void platform_show_error(const char* message);
