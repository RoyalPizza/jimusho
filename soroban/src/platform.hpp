#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Everything the app needs from the operating system: the window, input events, drawing, the
// clipboard. Implemented once per windowing system (platform_win32.cpp). All coordinates and
// sizes are in physical pixels; the app scales its own layout by platform_window_scale().
// All text is UTF-8.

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
    SCALE_CHANGED,
    MOUSE_MOVE,
    MOUSE_LEAVE,
    MOUSE_DOWN,
    MOUSE_UP,
    KEY_DOWN,
    CHAR,
};

// Keys the app reacts to by key rather than by the character they type.
enum class PlatformKey
{
    ENTER,
    ESCAPE,
    BACKSPACE,
    C,
    V,
};

struct PlatformEvent
{
    PlatformEventType type = PlatformEventType::PAINT;
    float x = 0.0f; // MOUSE_*: position in the window
    float y = 0.0f;
    PlatformKey key = PlatformKey::ENTER; // KEY_DOWN
    bool ctrl = false;                    // KEY_DOWN: Ctrl held
    uint32_t codepoint = 0;               // CHAR: the typed character, never a control character
    float scale = 1.0f;                   // SCALE_CHANGED: the new DPI scale
};

// Starts the platform: drawing and text libraries. Returns false if they can't be loaded.
bool platform_init();

// Releases everything platform_init and platform_create_window made.
void platform_shutdown();

// The command-line arguments as UTF-8, program name first.
void platform_get_arguments(std::vector<std::string>& args);

// Creates the borderless main window, width x height at 100% scale; the platform scales it to
// the monitor's DPI and centres it. visible false keeps it hidden (for screenshots). Returns
// false on failure.
bool platform_create_window(const char* title, int width, int height, bool visible);

// The window's DPI scale: 1.0 at 96 DPI.
float platform_window_scale();

// Blocks until an event arrives and returns it. The app sleeps here while idle.
void platform_wait_event(PlatformEvent& event);

// Returns the next waiting event without blocking; false if there is none.
bool platform_poll_event(PlatformEvent& event);

// Lets the user drag the window with the mouse button that is down. Call on MOUSE_DOWN.
void platform_begin_window_drag();

void platform_minimize_window();

// Uses the installed font family for all text. Returns false if it isn't installed.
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

// One line of text, vertically centred in rect. Text wider than rect overflows it (clip with
// platform_push_clip).
void platform_draw_text(const char* text, Rect rect, float size, TextAlign align, Color color);

// Width of one line of text in pixels. Returns 0 on failure.
float platform_measure_text(const char* text, float size);

// Limits drawing to rect until the matching platform_pop_clip.
void platform_push_clip(Rect rect);

void platform_pop_clip();

// Returns false if the clipboard can't be opened.
bool platform_set_clipboard_text(const std::string& text);

// Returns false if the clipboard can't be opened or holds no text.
bool platform_get_clipboard_text(std::string& text);

// Tells the user about a fatal error in a message box.
void platform_show_error(const char* message);
