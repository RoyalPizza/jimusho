#pragma once

#include "app.hpp"
#include "platform.hpp"

#include <string>
#include <vector>

// Everything around the page: the title row with its menus, the format bar, the find bar, the
// status bar, popups and dialogs, and the page itself with its text, selection and caret.
// Laid out fresh for every event and frame from the app's state, then hit-tested and drawn
// from that one layout (as Fude's UI).

enum class WidgetId
{
    NONE,
    MENU_TITLE,
    MENU_ITEM,
    DATE_ITEM,
    MINIMIZE,
    MAXIMIZE,
    CLOSE,
    FONT,
    FONT_ITEM,
    FONT_SEARCH,
    SIZE,
    SIZE_ITEM,
    COMMAND, // a format bar button for the Command in index
    TEXT_COLOR,
    HIGHLIGHT_COLOR,
    COLOR_ITEM,
    SPACING,
    STYLE, // the paragraph style list
    ALIGN, // the alignment dropdown; index holds the current alignment's Command
    FIND_FIELD,
    REPLACE_FIELD,
    FIND_PREVIOUS,
    FIND_NEXT,
    MATCH_CASE,
    REPLACE_ONE,
    REPLACE_ALL,
    FIND_CLOSE,
    ZOOM_OUT,
    ZOOM_VALUE,
    ZOOM_IN,
    DIALOG_OK,
    DIALOG_SECOND,
    DIALOG_CANCEL,
    DIALOG_LEFT,
    DIALOG_RIGHT,
    DIALOG_AFTER,
    DIALOG_SPACING,
    DIALOG_ALIGN,
    DIALOG_LINK_TEXT,
    DIALOG_LINK_ADDRESS,
};

enum class WidgetKind
{
    BUTTON,
    TOGGLE,
    FIELD,
    SWATCH,
    MENU_TITLE,
    MENU_ITEM,
    WINDOW_BUTTON,
    DROPDOWN,
};

struct Widget
{
    WidgetId id = WidgetId::NONE;
    int index = 0;
    WidgetKind kind = WidgetKind::BUTTON;
    int layer = 0; // 0 the window, 1 popups, 2 dialogs
    Rect rect;
    std::string label;
    std::string detail; // shortcut
    bool on = false;
    bool enabled = true;
    bool separator = false; // MENU_ITEM: a line above it
    uint32_t color = 0;     // SWATCH
};

// Which popup is open.
enum class Popup
{
    NONE,
    MENU, // one of the menus (open_menu)
    FONTS,
    SIZES,
    TEXT_COLORS,
    HIGHLIGHT_COLORS,
};

struct Ui
{
    float scale = 1.0f;
    int width = 0;
    int height = 0;
    std::vector<Widget> widgets;

    WidgetId hot = WidgetId::NONE;
    int hot_index = 0;
    WidgetId active = WidgetId::NONE;
    int active_index = 0;
    float mouse_x = -1.0f;
    float mouse_y = -1.0f;
    bool mouse_in_window = false;

    Popup popup = Popup::NONE;
    int open_menu = -1; // with Popup::MENU: 0-4 the menu bar, 5-7 the format bar's menus
    float popup_x = 0.0f;
    float popup_y = 0.0f;
    int list_scroll = 0;
    std::string font_search; // typed while the font list is open
    bool alt_alone = false;
};

void ui_init(Ui& ui, App& app);

// Lays out everything for the window's current size and the app's state.
void ui_layout(Ui& ui, App& app);

// Handles one event. Returns true if the window needs redrawing.
bool ui_handle_event(Ui& ui, App& app, const PlatformEvent& event);

void ui_draw(Ui& ui, App& app);

Color ui_clear_color();
