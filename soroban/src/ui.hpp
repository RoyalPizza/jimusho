#pragma once

#include "calc.hpp"
#include "platform.hpp"

// The calculator's window contents: layout, hit testing, input handling and drawing in the
// Matsuri theme. Draws only through platform_ functions.

enum class UiTarget
{
    NONE,
    TITLE,
    MINIMIZE,
    CLOSE,
    KEY,
};

struct UiHit
{
    UiTarget target = UiTarget::NONE;
    int key = -1; // index into the keypad when target is KEY
};

struct Ui
{
    float scale = 1.0f;
    UiHit hover;
    UiHit pressed;
    bool quit = false;
};

// Colour every frame is cleared to.
constexpr Color UI_CLEAR_COLOR = { 0x2A, 0x2F, 0x4A, 0xFF };

// The window size at 100% scale.
void ui_window_size(int& width, int& height);

// Picks the font and takes the window's scale. Call after the window exists.
void ui_init(Ui& ui);

// Applies one event. Returns true if the window must be redrawn.
bool ui_handle_event(Ui& ui, Calc& calc, const PlatformEvent& event);

// Draws the whole window. Call between platform_begin_frame and platform_end_frame.
void ui_draw(const Ui& ui, const Calc& calc);

// Number of keys on the keypad; valid UiHit::key values are 0 to this minus 1.
int ui_key_count();
