#pragma once

#include "app.hpp"
#include "platform.hpp"

#include <string>
#include <vector>

// Everything around the canvas: the title row with its menus, the tool column, the options
// bar, the colours, the status bar, the dialogs, and what's drawn over the canvas (selection,
// handles, brush outline). Laid out fresh for every event and frame from the app's state, then
// hit-tested and drawn from that one layout.

enum class WidgetId
{
    NONE,
    MENU_TITLE,
    MENU_ITEM,
    MINIMIZE,
    MAXIMIZE,
    CLOSE,
    TOOL,
    SIZE,
    OPACITY,
    SMOOTH,
    ANGLE,
    TOLERANCE,
    SELECT_RECT,
    SELECT_LASSO,
    SHAPE_KIND,
    LINE_WIDTH,
    OUTLINE,
    FILL,
    FONT,
    FONT_ITEM,
    FONT_SIZE,
    BOLD,
    ITALIC,
    UNDERLINE,
    STRIKETHROUGH,
    BACKGROUND,
    COLOR1,
    COLOR2,
    SWAP_COLORS,
    PALETTE,
    RECENT,
    ZOOM_OUT,
    ZOOM_VALUE,
    ZOOM_IN,
    DIALOG_OK,
    DIALOG_SECOND,
    DIALOG_CANCEL,
    DIALOG_WIDTH,
    DIALOG_HEIGHT,
    DIALOG_TRANSPARENT,
    DIALOG_PERCENT,
    DIALOG_PIXELS,
    DIALOG_KEEP_ASPECT,
    DIALOG_SMOOTH,
    DIALOG_ANCHOR,
    COLOR_SQUARE,
    COLOR_HUE,
    COLOR_ALPHA,
    COLOR_HEX,
    COLOR_PREVIEW,
};

enum class WidgetKind
{
    BUTTON,
    TOGGLE,
    SLIDER,
    FIELD,
    SWATCH,
    TOOL,
    MENU_TITLE,
    MENU_ITEM,
    WINDOW_BUTTON,
    CUSTOM,
};

struct Widget
{
    WidgetId id = WidgetId::NONE;
    int index = 0;
    WidgetKind kind = WidgetKind::BUTTON;
    int layer = 0; // 0 the window, 1 menus and lists, 2 dialogs
    Rect rect;
    std::string label;
    std::string detail; // shortcut, or the slider's value
    bool on = false;
    bool enabled = true;
    float value = 0.0f; // SLIDER: 0-1
    uint32_t color = 0; // SWATCH
};

struct Ui
{
    float scale = 1.0f;
    int width = 0;
    int height = 0;
    float options_limit = 0.0f; // the options bar ends here, where the colours begin
    std::vector<Widget> widgets;

    WidgetId hot = WidgetId::NONE; // under the mouse
    int hot_index = 0;
    WidgetId active = WidgetId::NONE; // pressed
    int active_index = 0;
    MouseButton active_button = MouseButton::LEFT;
    float mouse_x = -1.0f;
    float mouse_y = -1.0f;
    bool mouse_in_window = false;

    int open_menu = -1; // 0-3 the menu bar, 4 the right-click menu
    float context_x = 0.0f;
    float context_y = 0.0f;
    bool font_list_open = false;
    int font_scroll = 0;
    bool alt_alone = false; // Alt pressed with nothing else: opens the menus on release
    int hovered_object = -1;

    float hue_drawn = -1.0f; // the colour square was last drawn for this hue
    std::vector<uint32_t> square_pixels;
    std::vector<uint32_t> hue_pixels;
    std::vector<uint32_t> alpha_pixels;
    uint32_t alpha_drawn = 1; // colour the alpha strip was drawn for (1: never)
};

void ui_init(Ui& ui, App& app);

// Lays out everything for the window's current size and the app's state.
void ui_layout(Ui& ui, App& app);

// Handles one event. Returns true if the window needs redrawing.
bool ui_handle_event(Ui& ui, App& app, const PlatformEvent& event);

void ui_draw(Ui& ui, App& app);

// Background colour the frame is cleared to.
Color ui_clear_color();
