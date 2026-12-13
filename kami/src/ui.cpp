#include "ui.hpp"

#include "editor.hpp"
#include "log.hpp"
#include "theme.hpp"
#include "view.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

constexpr const char* FONT_FAMILIES[] = { "UD Digi Kyokasho NP", "Segoe UI" };
constexpr const char* APP_TITLE = "Kami";

// Layout pieces at 100% scale.
constexpr float MENU_TITLE_PADDING = 10.0f;
constexpr float MENU_ITEM_HEIGHT = 30.0f;
constexpr float MENU_WIDTH = 280.0f;
constexpr float MENU_SEPARATOR = 9.0f;
constexpr float ICON_SIZE = 24.0f;
constexpr float BAR_BUTTON = 30.0f;
constexpr float BAR_GAP = 3.0f;
constexpr float GROUP_GAP = 14.0f;
constexpr float FONT_BUTTON_WIDTH = 140.0f;
constexpr float SIZE_BUTTON_WIDTH = 58.0f;
constexpr float COLOR_BUTTON_WIDTH = 40.0f;
constexpr int LIST_ROWS = 14;
constexpr float LIST_ROW_HEIGHT = 26.0f;
constexpr float SWATCH = 22.0f;
constexpr float FIELD_HEIGHT = 28.0f;
constexpr float FIND_FIELD_WIDTH = 200.0f;
constexpr float DIALOG_WIDTH = 420.0f;
constexpr float DIALOG_ROW = 36.0f;
constexpr float DIALOG_BUTTON_WIDTH = 104.0f;
constexpr float STATUS_ZOOM_BUTTON = 24.0f;
constexpr float STATUS_ZOOM_VALUE = 56.0f;
constexpr float CARET_WIDTH = 1.5f;
constexpr int MAX_FIELD_LENGTH = 200;
constexpr int MAX_NUMBER_LENGTH = 6;
constexpr int MAX_LINK_LENGTH = 2000;

struct MenuItem
{
    const char* label;
    const char* shortcut;
    Command command;
    bool separator_before;
};

static const MenuItem FILE_MENU[] = {
    { "New", "Ctrl+N", Command::NEW, false },
    { "Open...", "Ctrl+O", Command::OPEN, false },
    { "Save", "Ctrl+S", Command::SAVE, false },
    { "Save as...", "Ctrl+Shift+S", Command::SAVE_AS, false },
    { "Exit", "Alt+F4", Command::EXIT, true },
};

static const MenuItem EDIT_MENU[] = {
    { "Undo", "Ctrl+Z", Command::UNDO, false },
    { "Redo", "Ctrl+Y", Command::REDO, false },
    { "Cut", "Ctrl+X", Command::CUT, true },
    { "Copy", "Ctrl+C", Command::COPY, false },
    { "Paste", "Ctrl+V", Command::PASTE, false },
    { "Paste plain text", "Ctrl+Shift+V", Command::PASTE_PLAIN, false },
    { "Select all", "Ctrl+A", Command::SELECT_ALL, true },
    { "Find...", "Ctrl+F", Command::FIND, true },
    { "Replace...", "Ctrl+H", Command::REPLACE, false },
    { "Find next", "F3", Command::FIND_NEXT, false },
};

static const MenuItem FORMAT_MENU[] = {
    { "Bold", "Ctrl+B", Command::BOLD, false },
    { "Italic", "Ctrl+I", Command::ITALIC, false },
    { "Underline", "Ctrl+U", Command::UNDERLINE, false },
    { "Strikethrough", "Ctrl+Shift+X", Command::STRIKETHROUGH, false },
    { "Code", "", Command::CODE, false },
    { "Bigger font", "Ctrl+Shift+>", Command::GROW_FONT, true },
    { "Smaller font", "Ctrl+Shift+<", Command::SHRINK_FONT, false },
    { "Align left", "Ctrl+L", Command::ALIGN_LEFT, true },
    { "Centre", "Ctrl+E", Command::ALIGN_CENTER, false },
    { "Align right", "Ctrl+R", Command::ALIGN_RIGHT, false },
    { "Justify", "Ctrl+J", Command::ALIGN_JUSTIFY, false },
    { "Bullets", "Ctrl+Shift+L", Command::BULLETS, true },
    { "Numbered list", "", Command::NUMBERS, false },
    { "Increase indent", "", Command::INDENT_MORE, false },
    { "Decrease indent", "", Command::INDENT_LESS, false },
    { "Normal", "Ctrl+Shift+N", Command::STYLE_NORMAL, true },
    { "Heading 1", "Ctrl+Alt+1", Command::STYLE_HEADING_1, false },
    { "Heading 2", "Ctrl+Alt+2", Command::STYLE_HEADING_2, false },
    { "Heading 3", "Ctrl+Alt+3", Command::STYLE_HEADING_3, false },
    { "Quote", "", Command::STYLE_QUOTE, false },
    { "Code block", "", Command::STYLE_CODE, false },
    { "Paragraph...", "", Command::PARAGRAPH, true },
};

// After the date and time choices.
static const MenuItem INSERT_MENU_ITEMS[] = {
    { "Picture...", "", Command::INSERT_PICTURE, true },
    { "Link...", "Ctrl+K", Command::INSERT_LINK, false },
};

static const MenuItem STYLE_MENU[] = {
    { "Normal", "Ctrl+Shift+N", Command::STYLE_NORMAL, false },
    { "Heading 1", "Ctrl+Alt+1", Command::STYLE_HEADING_1, false },
    { "Heading 2", "Ctrl+Alt+2", Command::STYLE_HEADING_2, false },
    { "Heading 3", "Ctrl+Alt+3", Command::STYLE_HEADING_3, false },
    { "Quote", "", Command::STYLE_QUOTE, false },
    { "Code block", "", Command::STYLE_CODE, false },
};

static const MenuItem VIEW_MENU[] = {
    { "Zoom in", "Ctrl+Plus", Command::ZOOM_IN, false },
    { "Zoom out", "Ctrl+Minus", Command::ZOOM_OUT, false },
    { "100%", "Ctrl+0", Command::ZOOM_RESET, false },
    { "Wrap to window", "", Command::WRAP_TO_WINDOW, true },
    { "Dark page", "", Command::DARK_PAGE, false },
};

static const MenuItem ALIGN_MENU[] = {
    { "Align left", "Ctrl+L", Command::ALIGN_LEFT, false },
    { "Centre", "Ctrl+E", Command::ALIGN_CENTER, false },
    { "Align right", "Ctrl+R", Command::ALIGN_RIGHT, false },
    { "Justify", "Ctrl+J", Command::ALIGN_JUSTIFY, false },
};

static const MenuItem SPACING_MENU[] = {
    { "1.0", "Ctrl+1", Command::SPACING_1, false },
    { "1.15", "", Command::SPACING_115, false },
    { "1.5", "Ctrl+5", Command::SPACING_15, false },
    { "2.0", "Ctrl+2", Command::SPACING_2, false },
    { "Add 10 pt after paragraphs", "", Command::SPACE_AFTER, true },
};

struct Menu
{
    const char* title;
    const MenuItem* items;
    int count;
};

// The Insert menu (index 2) starts with the current date and time.
static const Menu MENUS[] = {
    { "File", FILE_MENU, (int)(sizeof(FILE_MENU) / sizeof(FILE_MENU[0])) },
    { "Edit", EDIT_MENU, (int)(sizeof(EDIT_MENU) / sizeof(EDIT_MENU[0])) },
    { "Insert", INSERT_MENU_ITEMS,
      (int)(sizeof(INSERT_MENU_ITEMS) / sizeof(INSERT_MENU_ITEMS[0])) },
    { "Format", FORMAT_MENU, (int)(sizeof(FORMAT_MENU) / sizeof(FORMAT_MENU[0])) },
    { "View", VIEW_MENU, (int)(sizeof(VIEW_MENU) / sizeof(VIEW_MENU[0])) },
    { "", SPACING_MENU, (int)(sizeof(SPACING_MENU) / sizeof(SPACING_MENU[0])) },
    { "", ALIGN_MENU, (int)(sizeof(ALIGN_MENU) / sizeof(ALIGN_MENU[0])) },
    { "", STYLE_MENU, (int)(sizeof(STYLE_MENU) / sizeof(STYLE_MENU[0])) },
};
constexpr int MENU_BAR_COUNT = 5;
constexpr int INSERT_MENU = 2;
constexpr int SPACING_MENU_INDEX = 5;
constexpr int ALIGN_MENU_INDEX = 6;
constexpr int STYLE_MENU_INDEX = 7;
constexpr float STYLE_BUTTON_WIDTH = 118.0f;
// Width of the format bar's alignment and line spacing dropdowns.
constexpr float ICON_DROPDOWN_WIDTH = 46.0f;

// Keyboard shortcuts with Ctrl (docs/design.md, section 5).
struct Shortcut
{
    PlatformKey key;
    char letter;
    int digit;
    bool shift;
    Command command;
    bool alt = false; // Ctrl+Alt
};

static const Shortcut SHORTCUTS[] = {
    { PlatformKey::LETTER, 'N', 0, false, Command::NEW },
    { PlatformKey::LETTER, 'O', 0, false, Command::OPEN },
    { PlatformKey::LETTER, 'S', 0, false, Command::SAVE },
    { PlatformKey::LETTER, 'S', 0, true, Command::SAVE_AS },
    { PlatformKey::LETTER, 'Z', 0, false, Command::UNDO },
    { PlatformKey::LETTER, 'Y', 0, false, Command::REDO },
    { PlatformKey::LETTER, 'Z', 0, true, Command::REDO },
    { PlatformKey::LETTER, 'X', 0, false, Command::CUT },
    { PlatformKey::LETTER, 'C', 0, false, Command::COPY },
    { PlatformKey::LETTER, 'V', 0, false, Command::PASTE },
    { PlatformKey::LETTER, 'V', 0, true, Command::PASTE_PLAIN },
    { PlatformKey::LETTER, 'A', 0, false, Command::SELECT_ALL },
    { PlatformKey::LETTER, 'F', 0, false, Command::FIND },
    { PlatformKey::LETTER, 'H', 0, false, Command::REPLACE },
    { PlatformKey::LETTER, 'B', 0, false, Command::BOLD },
    { PlatformKey::LETTER, 'I', 0, false, Command::ITALIC },
    { PlatformKey::LETTER, 'U', 0, false, Command::UNDERLINE },
    { PlatformKey::LETTER, 'X', 0, true, Command::STRIKETHROUGH },
    { PlatformKey::LETTER, 'L', 0, false, Command::ALIGN_LEFT },
    { PlatformKey::LETTER, 'E', 0, false, Command::ALIGN_CENTER },
    { PlatformKey::LETTER, 'R', 0, false, Command::ALIGN_RIGHT },
    { PlatformKey::LETTER, 'J', 0, false, Command::ALIGN_JUSTIFY },
    { PlatformKey::LETTER, 'L', 0, true, Command::BULLETS },
    { PlatformKey::LETTER, 'K', 0, false, Command::INSERT_LINK },
    { PlatformKey::LETTER, 'N', 0, true, Command::STYLE_NORMAL },
    { PlatformKey::DIGIT, 0, 1, false, Command::STYLE_HEADING_1, true },
    { PlatformKey::DIGIT, 0, 2, false, Command::STYLE_HEADING_2, true },
    { PlatformKey::DIGIT, 0, 3, false, Command::STYLE_HEADING_3, true },
    { PlatformKey::PERIOD, 0, 0, true, Command::GROW_FONT },
    { PlatformKey::COMMA, 0, 0, true, Command::SHRINK_FONT },
    { PlatformKey::RIGHT_BRACKET, 0, 0, false, Command::GROW_FONT },
    { PlatformKey::LEFT_BRACKET, 0, 0, false, Command::SHRINK_FONT },
    { PlatformKey::DIGIT, 0, 1, false, Command::SPACING_1 },
    { PlatformKey::DIGIT, 0, 5, false, Command::SPACING_15 },
    { PlatformKey::DIGIT, 0, 2, false, Command::SPACING_2 },
    { PlatformKey::DIGIT, 0, 0, false, Command::ZOOM_RESET },
    { PlatformKey::PLUS, 0, 0, false, Command::ZOOM_IN },
    { PlatformKey::PLUS, 0, 0, true, Command::ZOOM_IN },
    { PlatformKey::MINUS, 0, 0, false, Command::ZOOM_OUT },
};

// The format bar's buttons for commands, in order, with a gap before some. The alignment
// dropdown sits before the bullets.
struct BarButton
{
    Command command;
    bool gap_before;
};

static const BarButton BAR_BUTTONS[] = {
    { Command::BOLD, true },           { Command::ITALIC, false }, { Command::UNDERLINE, false },
    { Command::STRIKETHROUGH, false }, { Command::CODE, false },   { Command::INDENT_LESS, false },
    { Command::INDENT_MORE, false },
};

// Text and highlight colours, two rows of ten.
static const uint32_t PALETTE[20] = {
    0xFF000000, 0xFF7F7F7F, 0xFF880015, 0xFFED1C24, 0xFFFF7F27, 0xFFFFF200, 0xFF22B14C,
    0xFF00A2E8, 0xFF3F48CC, 0xFFA349A4, 0xFFFFFFFF, 0xFFC3C3C3, 0xFFB97A57, 0xFFFFAEC9,
    0xFFFFC90E, 0xFFEFE4B0, 0xFFB5E61D, 0xFF99D9EA, 0xFF7092BE, 0xFFC8BFE7,
};
constexpr int PALETTE_COUNT = 20;
// The palette popup's extra item: "Automatic" (text) or "None" (highlight).
constexpr int COLOR_DEFAULT_INDEX = 20;

static float s(const Ui& ui, float value);
static Command current_alignment(const App& app);
static const char* current_style_name(const App& app);
static Rect make_rect(float x, float y, float width, float height);
static bool contains(Rect rect, float x, float y);
static Widget& add(Ui& ui, WidgetId id, int index, WidgetKind kind, Rect rect, int layer);
static const Widget* hit(const Ui& ui, float x, float y);
static float find_bar_height(const Ui& ui, const App& app);
static Rect page_area(const Ui& ui, const App& app);
static void layout_title(Ui& ui, App& app);
static void layout_format_bar(Ui& ui, App& app);
static void layout_find_bar(Ui& ui, App& app);
static void layout_status(Ui& ui, App& app);
static void layout_popup(Ui& ui, App& app);
static void layout_dialog(Ui& ui, App& app);
static float dialog_height(const Ui& ui, const Dialog& dialog);
static Rect dialog_panel(const Ui& ui, float height);
static void add_dialog_buttons(Ui& ui, Rect panel, const char* ok, const char* second,
                               const char* cancel);
static bool handle_mouse_down(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_mouse_move(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_mouse_up(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_key(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_field_key(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_char(Ui& ui, App& app, uint32_t codepoint);
static void activate(Ui& ui, App& app, const Widget& widget);
static std::string* focused_field(App& app);
static void close_popup(Ui& ui);
static void open_popup(Ui& ui, Popup popup, int menu, float x, float y);
static void update_cursor(Ui& ui, App& app);
static void matching_fonts(const Ui& ui, const App& app, std::vector<int>& out);
static void pick_font(Ui& ui, App& app, int index);
static void draw_page(Ui& ui, App& app);
static void draw_shippo(Rect area, float scale);
static void draw_title(Ui& ui, App& app);
static void draw_app_icon(float x, float y, float size);
static void draw_widget(Ui& ui, App& app, const Widget& widget);
static void draw_command_icon(Command command, Rect rect, Color color, float scale);
static void draw_status(Ui& ui, App& app);
static void draw_find_bar(Ui& ui, App& app);
static void draw_dialog_frame(Ui& ui, App& app);
static void draw_wrapped_text(const std::string& text, Rect rect, float size, Color color);
static Color to_color(uint32_t pixel);
static bool hovered(const Ui& ui, const Widget& widget);
static bool pressed(const Ui& ui, const Widget& widget);
static std::string format_size(float size);
static void pop_utf8(std::string& text);

void ui_init(Ui& ui, App& app)
{
    for (const char* family : FONT_FAMILIES)
    {
        if (platform_set_font_family(family))
        {
            break;
        }
        log_warning("font %s is not installed", family);
    }
    platform_list_fonts(app.fonts);
    ui_layout(ui, app);
}

void ui_layout(Ui& ui, App& app)
{
    ui.scale = platform_window_scale();
    platform_window_size(ui.width, ui.height);
    ui.widgets.clear();

    app.view.area = page_area(ui, app);
    view_update(app.view, app.document, app.wrap_to_window, ui.scale);
    view_clamp_scroll(app.view, ui.scale);
    view_update(app.view, app.document, app.wrap_to_window, ui.scale);

    layout_title(ui, app);
    layout_format_bar(ui, app);
    if (app.find.open)
    {
        layout_find_bar(ui, app);
    }
    layout_status(ui, app);
    if (ui.popup != Popup::NONE)
    {
        layout_popup(ui, app);
    }
    if (app.dialog.kind != DialogKind::NONE)
    {
        layout_dialog(ui, app);
    }
}

bool ui_handle_event(Ui& ui, App& app, const PlatformEvent& event)
{
    ui_layout(ui, app);

    switch (event.type)
    {
        case PlatformEventType::CLOSE:
            close_popup(ui);
            app_request_exit(app);
            return true;

        case PlatformEventType::PAINT:
            return true;

        case PlatformEventType::RESIZE:
        case PlatformEventType::SCALE_CHANGED:
            ui_layout(ui, app);
            return true;

        case PlatformEventType::MOUSE_MOVE:
            return handle_mouse_move(ui, app, event);

        case PlatformEventType::MOUSE_LEAVE:
            ui.mouse_in_window = false;
            ui.hot = WidgetId::NONE;
            return true;

        case PlatformEventType::MOUSE_DOWN:
            ui.alt_alone = false;
            return handle_mouse_down(ui, app, event);

        case PlatformEventType::MOUSE_UP:
            return handle_mouse_up(ui, app, event);

        case PlatformEventType::MOUSE_WHEEL:
            if (ui.popup == Popup::FONTS || ui.popup == Popup::SIZES)
            {
                std::vector<int> fonts;
                matching_fonts(ui, app, fonts);
                int count = ui.popup == Popup::FONTS ? (int)fonts.size()
                                                     : (int)document_font_sizes().size();
                ui.list_scroll -= (int)std::lround(event.wheel * 3.0f);
                ui.list_scroll = std::clamp(ui.list_scroll, 0, std::max(0, count - LIST_ROWS));
                return true;
            }
            if (ui.popup != Popup::NONE || app.dialog.kind != DialogKind::NONE)
            {
                return false;
            }
            return editor_wheel(app, event);

        case PlatformEventType::KEY_DOWN:
            return handle_key(ui, app, event);

        case PlatformEventType::KEY_UP:
            if (event.key == PlatformKey::ALT && ui.alt_alone)
            {
                ui.alt_alone = false;
                if (app.dialog.kind == DialogKind::NONE)
                {
                    if (ui.popup == Popup::MENU)
                    {
                        close_popup(ui);
                    }
                    else
                    {
                        open_popup(ui, Popup::MENU, 0, 0.0f, 0.0f);
                    }
                }
                return true;
            }
            return false;

        case PlatformEventType::CHAR:
            return handle_char(ui, app, event.codepoint);

        case PlatformEventType::FOCUS_LOST:
            app.selecting = false;
            ui.active = WidgetId::NONE;
            ui.alt_alone = false;
            return true;

        case PlatformEventType::FILE_DROPPED:
            close_popup(ui);
            if (app.dialog.kind == DialogKind::NONE)
            {
                app_open_path(app, event.path, false);
            }
            return true;

        case PlatformEventType::TIMER:
            return editor_timer(app);
    }
    return false;
}

void ui_draw(Ui& ui, App& app)
{
    ui_layout(ui, app);
    draw_page(ui, app);

    // The bars over the page.
    platform_fill_rect(make_rect(0.0f, 0.0f, (float)ui.width, s(ui, TITLE_HEIGHT)),
                       COLOR_TITLE_BAR);
    platform_fill_rect(
        make_rect(0.0f, s(ui, TITLE_HEIGHT), (float)ui.width, s(ui, OPTIONS_HEIGHT)),
        COLOR_WINDOW);
    float bar_bottom = s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT) + find_bar_height(ui, app);
    if (app.find.open)
    {
        draw_find_bar(ui, app);
    }
    platform_fill_rect(make_rect(0.0f, bar_bottom - 1.0f, (float)ui.width, 1.0f), COLOR_BORDER);
    draw_title(ui, app);
    for (const Widget& widget : ui.widgets)
    {
        if (widget.layer == 0)
        {
            draw_widget(ui, app, widget);
        }
    }
    draw_status(ui, app);

    if (ui.popup != Popup::NONE)
    {
        Rect panel = {};
        bool first = true;
        for (const Widget& widget : ui.widgets)
        {
            if (widget.layer != 1)
            {
                continue;
            }
            if (first)
            {
                panel = widget.rect;
                first = false;
            }
            float right = std::max(panel.x + panel.width, widget.rect.x + widget.rect.width);
            float bottom = std::max(panel.y + panel.height, widget.rect.y + widget.rect.height);
            panel.x = std::min(panel.x, widget.rect.x);
            panel.y = std::min(panel.y, widget.rect.y);
            panel.width = right - panel.x;
            panel.height = bottom - panel.y;
        }
        float pad = s(ui, 4.0f);
        Rect outer = make_rect(panel.x - pad, panel.y - pad, panel.width + 2.0f * pad,
                               panel.height + 2.0f * pad);
        platform_fill_round_rect(make_rect(outer.x + s(ui, SHADOW_OFFSET),
                                           outer.y + s(ui, SHADOW_OFFSET), outer.width,
                                           outer.height),
                                 s(ui, ROUNDING), COLOR_SHADOW);
        platform_fill_round_rect(outer, s(ui, ROUNDING), COLOR_PANEL);
        platform_draw_round_rect(outer, s(ui, ROUNDING), 1.0f, COLOR_BORDER);
        for (const Widget& widget : ui.widgets)
        {
            if (widget.layer == 1)
            {
                draw_widget(ui, app, widget);
            }
        }
    }

    if (app.dialog.kind != DialogKind::NONE)
    {
        draw_dialog_frame(ui, app);
        for (const Widget& widget : ui.widgets)
        {
            if (widget.layer == 2)
            {
                draw_widget(ui, app, widget);
            }
        }
    }
}

Color ui_clear_color()
{
    return COLOR_WINDOW;
}

static float s(const Ui& ui, float value)
{
    return value * ui.scale;
}

static Rect make_rect(float x, float y, float width, float height)
{
    return Rect{ x, y, width, height };
}

static bool contains(Rect rect, float x, float y)
{
    return x >= rect.x && y >= rect.y && x < rect.x + rect.width && y < rect.y + rect.height;
}

static Widget& add(Ui& ui, WidgetId id, int index, WidgetKind kind, Rect rect, int layer)
{
    Widget widget;
    widget.id = id;
    widget.index = index;
    widget.kind = kind;
    widget.rect = rect;
    widget.layer = layer;
    ui.widgets.push_back(widget);
    return ui.widgets.back();
}

static const Widget* hit(const Ui& ui, float x, float y)
{
    int top_layer = 0;
    for (const Widget& widget : ui.widgets)
    {
        top_layer = std::max(top_layer, widget.layer);
    }
    for (int i = (int)ui.widgets.size() - 1; i >= 0; i--)
    {
        const Widget& widget = ui.widgets[(size_t)i];
        if (widget.layer == top_layer && contains(widget.rect, x, y))
        {
            return &widget;
        }
    }
    return nullptr;
}

static float find_bar_height(const Ui& ui, const App& app)
{
    return app.find.open ? s(ui, FIND_BAR_HEIGHT) : 0.0f;
}

static Rect page_area(const Ui& ui, const App& app)
{
    float top = s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT) + find_bar_height(ui, app);
    float bottom = (float)ui.height - s(ui, STATUS_HEIGHT);
    return make_rect(0.0f, top, std::max((float)ui.width, 1.0f), std::max(bottom - top, 1.0f));
}

static void layout_title(Ui& ui, App& app)
{
    float height = s(ui, TITLE_HEIGHT);
    float x = s(ui, 10.0f + ICON_SIZE + 10.0f);
    for (int i = 0; i < MENU_BAR_COUNT; i++)
    {
        float width = platform_measure_text(MENUS[i].title, s(ui, FONT_SIZE)) +
                      2.0f * s(ui, MENU_TITLE_PADDING);
        Widget& widget = add(ui, WidgetId::MENU_TITLE, i, WidgetKind::MENU_TITLE,
                             make_rect(x, 0.0f, width, height), 0);
        widget.label = MENUS[i].title;
        widget.on = ui.popup == Popup::MENU && ui.open_menu == i;
        x += width;
    }

    float button_width = s(ui, WINDOW_BUTTON_WIDTH);
    float right = (float)ui.width;
    Rect close = make_rect(right - button_width, 0.0f, button_width, height);
    Rect maximize = make_rect(right - 2.0f * button_width, 0.0f, button_width, height);
    Rect minimize = make_rect(right - 3.0f * button_width, 0.0f, button_width, height);
    add(ui, WidgetId::MINIMIZE, 0, WidgetKind::WINDOW_BUTTON, minimize, 0);
    add(ui, WidgetId::MAXIMIZE, 0, WidgetKind::WINDOW_BUTTON, maximize, 0);
    add(ui, WidgetId::CLOSE, 0, WidgetKind::WINDOW_BUTTON, close, 0);

    platform_set_caption_area(make_rect(x, 0.0f, std::max(minimize.x - x, 0.0f), height));
    platform_set_maximize_button(app.dialog.kind == DialogKind::NONE ? maximize : Rect{});
}

static void layout_format_bar(Ui& ui, App& app)
{
    float height = s(ui, BAR_BUTTON);
    float y = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - height) * 0.5f;
    float x = s(ui, PADDING);
    CharFormat format = editor_current_format(app);
    bool rich = app.kind == FileKind::RTF;
    bool text = app.kind == FileKind::TEXT;

    Widget& style = add(ui, WidgetId::STYLE, 0, WidgetKind::DROPDOWN,
                        make_rect(x, y, s(ui, STYLE_BUTTON_WIDTH), height), 0);
    style.label = current_style_name(app);
    style.on = ui.popup == Popup::MENU && ui.open_menu == STYLE_MENU_INDEX;
    style.enabled = !text;
    x += s(ui, STYLE_BUTTON_WIDTH) + s(ui, BAR_GAP);
    Widget& font = add(ui, WidgetId::FONT, 0, WidgetKind::DROPDOWN,
                       make_rect(x, y, s(ui, FONT_BUTTON_WIDTH), height), 0);
    font.label = format.font;
    font.on = ui.popup == Popup::FONTS;
    font.enabled = rich;
    x += s(ui, FONT_BUTTON_WIDTH) + s(ui, BAR_GAP);
    Widget& size = add(ui, WidgetId::SIZE, 0, WidgetKind::DROPDOWN,
                       make_rect(x, y, s(ui, SIZE_BUTTON_WIDTH), height), 0);
    size.label = format_size(format.size);
    size.on = ui.popup == Popup::SIZES;
    size.enabled = rich;
    x += s(ui, SIZE_BUTTON_WIDTH);

    for (const BarButton& button : BAR_BUTTONS)
    {
        if (button.command == Command::INDENT_LESS)
        {
            // Alignment and lists before the indents.
            x += s(ui, GROUP_GAP);
            Widget& align = add(ui, WidgetId::ALIGN, 0, WidgetKind::DROPDOWN,
                                make_rect(x, y, s(ui, ICON_DROPDOWN_WIDTH), height), 0);
            align.index = (int)current_alignment(app);
            align.on = ui.popup == Popup::MENU && ui.open_menu == ALIGN_MENU_INDEX;
            align.enabled = rich;
            x += s(ui, ICON_DROPDOWN_WIDTH) + s(ui, GROUP_GAP);
            // Bullets and numbers: one press each.
            const Command lists[2] = { Command::BULLETS, Command::NUMBERS };
            for (Command command : lists)
            {
                Widget& list = add(ui, WidgetId::COMMAND, (int)command, WidgetKind::TOGGLE,
                                   make_rect(x, y, height, height), 0);
                list.on = app_command_checked(app, command);
                list.enabled = app_command_enabled(app, command);
                x += height + s(ui, BAR_GAP);
            }
        }
        else
        {
            x += button.gap_before ? s(ui, GROUP_GAP) : s(ui, BAR_GAP);
        }
        Widget& widget = add(ui, WidgetId::COMMAND, (int)button.command, WidgetKind::TOGGLE,
                             make_rect(x, y, height, height), 0);
        widget.on = app_command_checked(app, button.command);
        widget.enabled = app_command_enabled(app, button.command);
        x += height;
        if (button.command == Command::CODE)
        {
            // The two colour buttons follow the character styles.
            x += s(ui, BAR_GAP);
            Widget& text_color = add(ui, WidgetId::TEXT_COLOR, 0, WidgetKind::DROPDOWN,
                                     make_rect(x, y, s(ui, COLOR_BUTTON_WIDTH), height), 0);
            text_color.color = format.color;
            text_color.on = ui.popup == Popup::TEXT_COLORS;
            text_color.enabled = rich;
            x += s(ui, COLOR_BUTTON_WIDTH) + s(ui, BAR_GAP);
            Widget& highlight = add(ui, WidgetId::HIGHLIGHT_COLOR, 0, WidgetKind::DROPDOWN,
                                    make_rect(x, y, s(ui, COLOR_BUTTON_WIDTH), height), 0);
            highlight.color = format.highlight;
            highlight.on = ui.popup == Popup::HIGHLIGHT_COLORS;
            highlight.enabled = rich;
            x += s(ui, COLOR_BUTTON_WIDTH);
        }
    }

    x += s(ui, GROUP_GAP);
    Widget& spacing = add(ui, WidgetId::SPACING, 0, WidgetKind::DROPDOWN,
                          make_rect(x, y, s(ui, ICON_DROPDOWN_WIDTH), height), 0);
    spacing.on = ui.popup == Popup::MENU && ui.open_menu == SPACING_MENU_INDEX;
    spacing.enabled = rich;
    x += s(ui, ICON_DROPDOWN_WIDTH) + s(ui, BAR_GAP);
    Widget& paragraph = add(ui, WidgetId::COMMAND, (int)Command::PARAGRAPH, WidgetKind::BUTTON,
                            make_rect(x, y, height, height), 0);
    paragraph.enabled = rich;
}

// The style list's label: the caret paragraph's style.
static const char* current_style_name(const App& app)
{
    switch (editor_current_paragraph(app).style)
    {
        case Style::NORMAL:
            return "Normal";
        case Style::HEADING_1:
            return "Heading 1";
        case Style::HEADING_2:
            return "Heading 2";
        case Style::HEADING_3:
            return "Heading 3";
        case Style::QUOTE:
            return "Quote";
        case Style::CODE:
            return "Code block";
        case Style::RAW:
            return "Markdown";
    }
    return "Normal";
}

// The alignment command checked at the caret (or for the selection); left when mixed.
static Command current_alignment(const App& app)
{
    const Command commands[3] = { Command::ALIGN_CENTER, Command::ALIGN_RIGHT,
                                  Command::ALIGN_JUSTIFY };
    for (Command command : commands)
    {
        if (app_command_checked(app, command))
        {
            return command;
        }
    }
    return Command::ALIGN_LEFT;
}

static void layout_find_bar(Ui& ui, App& app)
{
    float top = s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT);
    float height = s(ui, FIELD_HEIGHT);
    float y = top + (s(ui, FIND_BAR_HEIGHT) - height) * 0.5f;
    float x = s(ui, PADDING) + platform_measure_text("Find", s(ui, FONT_SIZE)) + s(ui, 10.0f);

    Widget& find = add(ui, WidgetId::FIND_FIELD, 0, WidgetKind::FIELD,
                       make_rect(x, y, s(ui, FIND_FIELD_WIDTH), height), 0);
    find.label = app.find.find_text;
    find.on = app.field == Field::FIND;
    x += s(ui, FIND_FIELD_WIDTH) + s(ui, BAR_GAP);
    add(ui, WidgetId::FIND_PREVIOUS, 0, WidgetKind::BUTTON, make_rect(x, y, height, height), 0)
        .label = "\xE2\x86\x91";
    x += height + s(ui, BAR_GAP);
    add(ui, WidgetId::FIND_NEXT, 0, WidgetKind::BUTTON, make_rect(x, y, height, height), 0).label =
        "\xE2\x86\x93";
    x += height + s(ui, BAR_GAP);
    Widget& match = add(ui, WidgetId::MATCH_CASE, 0, WidgetKind::TOGGLE,
                        make_rect(x, y, s(ui, 40.0f), height), 0);
    match.label = "Aa";
    match.on = app.find.match_case;
    x += s(ui, 40.0f) + s(ui, GROUP_GAP);

    if (app.find.replace)
    {
        x += platform_measure_text("Replace", s(ui, FONT_SIZE)) + s(ui, 10.0f);
        Widget& replace = add(ui, WidgetId::REPLACE_FIELD, 0, WidgetKind::FIELD,
                              make_rect(x, y, s(ui, FIND_FIELD_WIDTH), height), 0);
        replace.label = app.find.replace_text;
        replace.on = app.field == Field::REPLACE;
        x += s(ui, FIND_FIELD_WIDTH) + s(ui, BAR_GAP);
        float width = platform_measure_text("Replace", s(ui, FONT_SIZE)) + s(ui, 20.0f);
        add(ui, WidgetId::REPLACE_ONE, 0, WidgetKind::BUTTON, make_rect(x, y, width, height), 0)
            .label = "Replace";
        x += width + s(ui, BAR_GAP);
        width = platform_measure_text("All", s(ui, FONT_SIZE)) + s(ui, 20.0f);
        add(ui, WidgetId::REPLACE_ALL, 0, WidgetKind::BUTTON, make_rect(x, y, width, height), 0)
            .label = "All";
    }

    add(ui, WidgetId::FIND_CLOSE, 0, WidgetKind::BUTTON,
        make_rect((float)ui.width - s(ui, PADDING) - height, y, height, height), 0)
        .label = "\xC3\x97";
}

static void layout_status(Ui& ui, App& app)
{
    float height = s(ui, STATUS_HEIGHT);
    float y = (float)ui.height - height;
    float button = s(ui, STATUS_ZOOM_BUTTON);
    float value_width = s(ui, STATUS_ZOOM_VALUE);
    float x = (float)ui.width - s(ui, PADDING) - button;
    float button_y = y + (height - button) * 0.5f;

    add(ui, WidgetId::ZOOM_IN, 0, WidgetKind::BUTTON, make_rect(x, button_y, button, button), 0)
        .label = "+";
    x -= value_width;
    char text[32];
    snprintf(text, sizeof(text), "%d%%", (int)std::lround(app.view.zoom * 100.0f));
    add(ui, WidgetId::ZOOM_VALUE, 0, WidgetKind::BUTTON,
        make_rect(x, button_y, value_width, button), 0)
        .label = text;
    x -= button;
    add(ui, WidgetId::ZOOM_OUT, 0, WidgetKind::BUTTON, make_rect(x, button_y, button, button), 0)
        .label = "\xE2\x88\x92";
}

static void layout_popup(Ui& ui, App& app)
{
    float x = ui.popup_x;
    float y = ui.popup_y;

    switch (ui.popup)
    {
        case Popup::NONE:
            return;

        case Popup::MENU:
        {
            if (ui.open_menu < MENU_BAR_COUNT)
            {
                for (const Widget& widget : ui.widgets)
                {
                    if (widget.id == WidgetId::MENU_TITLE && widget.index == ui.open_menu)
                    {
                        x = widget.rect.x;
                        y = s(ui, TITLE_HEIGHT);
                    }
                }
            }
            float width = s(ui, MENU_WIDTH);
            x = std::clamp(x, s(ui, 4.0f),
                           std::max(s(ui, 4.0f), (float)ui.width - width - s(ui, 8.0f)));

            if (ui.open_menu == INSERT_MENU)
            {
                std::vector<std::string> choices = app_date_choices();
                for (size_t i = 0; i < choices.size(); i++)
                {
                    Widget& widget = add(ui, WidgetId::DATE_ITEM, (int)i, WidgetKind::MENU_ITEM,
                                         make_rect(x, y, width, s(ui, MENU_ITEM_HEIGHT)), 1);
                    widget.label = choices[i];
                    y += s(ui, MENU_ITEM_HEIGHT);
                }
            }

            const Menu& menu = MENUS[ui.open_menu];
            for (int i = 0; i < menu.count; i++)
            {
                const MenuItem& item = menu.items[i];
                if (item.separator_before)
                {
                    y += s(ui, MENU_SEPARATOR);
                }
                Widget& widget = add(ui, WidgetId::MENU_ITEM, i, WidgetKind::MENU_ITEM,
                                     make_rect(x, y, width, s(ui, MENU_ITEM_HEIGHT)), 1);
                widget.label = item.label;
                widget.detail = item.shortcut;
                widget.enabled = app_command_enabled(app, item.command);
                widget.on = app_command_checked(app, item.command);
                widget.separator = item.separator_before;
                y += s(ui, MENU_ITEM_HEIGHT);
            }
            return;
        }

        case Popup::FONTS:
        case Popup::SIZES:
        {
            bool fonts = ui.popup == Popup::FONTS;
            std::vector<int> matches;
            matching_fonts(ui, app, matches);
            int count = fonts ? (int)matches.size() : (int)document_font_sizes().size();
            int first = std::clamp(ui.list_scroll, 0, std::max(0, count - LIST_ROWS));
            int last = std::min(count, first + LIST_ROWS);
            float width = fonts ? s(ui, FONT_BUTTON_WIDTH + 110.0f) : s(ui, 90.0f);
            CharFormat format = editor_current_format(app);
            if (fonts)
            {
                // The search box: what's typed, or a grey hint.
                Widget& search = add(ui, WidgetId::FONT_SEARCH, 0, WidgetKind::FIELD,
                                     make_rect(x, y, width, s(ui, FIELD_HEIGHT)), 1);
                search.label = ui.font_search.empty() ? "Type to search" : ui.font_search;
                search.enabled = !ui.font_search.empty();
                search.on = true;
                y += s(ui, FIELD_HEIGHT) + s(ui, 4.0f);
                if (matches.empty())
                {
                    Widget& none = add(ui, WidgetId::FONT_ITEM, -1, WidgetKind::MENU_ITEM,
                                       make_rect(x, y, width, s(ui, LIST_ROW_HEIGHT)), 1);
                    none.label = "No font matches";
                    none.enabled = false;
                }
            }
            for (int i = first; i < last; i++)
            {
                int index = fonts ? matches[(size_t)i] : i;
                Widget& widget =
                    add(ui, fonts ? WidgetId::FONT_ITEM : WidgetId::SIZE_ITEM, index,
                        WidgetKind::MENU_ITEM, make_rect(x, y, width, s(ui, LIST_ROW_HEIGHT)), 1);
                if (fonts)
                {
                    widget.label = app.fonts[(size_t)index];
                    widget.on = widget.label == format.font;
                }
                else
                {
                    float size = document_font_sizes()[(size_t)i];
                    widget.label = format_size(size);
                    widget.on = size == format.size;
                }
                y += s(ui, LIST_ROW_HEIGHT);
            }
            return;
        }

        case Popup::TEXT_COLORS:
        case Popup::HIGHLIGHT_COLORS:
        {
            float swatch = s(ui, SWATCH);
            float gap = s(ui, 4.0f);
            for (int i = 0; i < PALETTE_COUNT; i++)
            {
                Rect rect = make_rect(x + (float)(i % 10) * (swatch + gap),
                                      y + (float)(i / 10) * (swatch + gap), swatch, swatch);
                add(ui, WidgetId::COLOR_ITEM, i, WidgetKind::SWATCH, rect, 1).color = PALETTE[i];
            }
            Widget& reset =
                add(ui, WidgetId::COLOR_ITEM, COLOR_DEFAULT_INDEX, WidgetKind::MENU_ITEM,
                    make_rect(x, y + 2.0f * (swatch + gap), 10.0f * (swatch + gap) - gap,
                              s(ui, MENU_ITEM_HEIGHT)),
                    1);
            reset.label = ui.popup == Popup::TEXT_COLORS ? "Automatic" : "No highlight";
            return;
        }
    }
}

static void layout_dialog(Ui& ui, App& app)
{
    Dialog& dialog = app.dialog;
    Rect panel = dialog_panel(ui, dialog_height(ui, dialog));
    float row = s(ui, DIALOG_ROW);
    float x = panel.x + s(ui, PADDING);
    float y = panel.y + s(ui, PADDING) + row;
    float label = s(ui, 130.0f);
    float field = s(ui, 90.0f);
    float height = s(ui, FIELD_HEIGHT);

    switch (dialog.kind)
    {
        case DialogKind::NONE:
            return;

        case DialogKind::PARAGRAPH:
        {
            WidgetId ids[3] = { WidgetId::DIALOG_LEFT, WidgetId::DIALOG_RIGHT,
                                WidgetId::DIALOG_AFTER };
            const std::string* texts[3] = { &dialog.left_text, &dialog.right_text,
                                            &dialog.after_text };
            const char* units[3] = { "in", "in", "pt" };
            for (int i = 0; i < 3; i++)
            {
                Widget& widget = add(ui, ids[i], 0, WidgetKind::FIELD,
                                     make_rect(x + label, y, field, height), 2);
                widget.label = *texts[i];
                widget.detail = units[i];
                widget.on = app.field == Field::DIALOG && dialog.focus == i;
                y += row;
            }
            const float spacings[4] = { 1.0f, 1.15f, 1.5f, 2.0f };
            const char* spacing_names[4] = { "1.0", "1.15", "1.5", "2.0" };
            float bx = x + label;
            for (int i = 0; i < 4; i++)
            {
                Widget& widget = add(ui, WidgetId::DIALOG_SPACING, i, WidgetKind::TOGGLE,
                                     make_rect(bx, y, s(ui, 54.0f), height), 2);
                widget.label = spacing_names[i];
                widget.on = std::fabs(dialog.spacing - spacings[i]) < 0.01f;
                bx += s(ui, 58.0f);
            }
            y += row;
            const char* align_names[4] = { "Left", "Centre", "Right", "Justify" };
            bx = x + label;
            for (int i = 0; i < 4; i++)
            {
                Widget& widget = add(ui, WidgetId::DIALOG_ALIGN, i, WidgetKind::TOGGLE,
                                     make_rect(bx, y, s(ui, 60.0f), height), 2);
                widget.label = align_names[i];
                widget.on = (int)dialog.align == i;
                bx += s(ui, 64.0f);
            }
            add_dialog_buttons(ui, panel, "OK", nullptr, "Cancel");
            return;
        }

        case DialogKind::LINK:
        {
            float wide = panel.width - 2.0f * s(ui, PADDING) - s(ui, 90.0f);
            Widget& text = add(ui, WidgetId::DIALOG_LINK_TEXT, 0, WidgetKind::FIELD,
                               make_rect(x + s(ui, 90.0f), y, wide, height), 2);
            text.label = dialog.link_text;
            text.on = app.field == Field::DIALOG && dialog.focus == 0;
            y += row;
            Widget& address = add(ui, WidgetId::DIALOG_LINK_ADDRESS, 0, WidgetKind::FIELD,
                                  make_rect(x + s(ui, 90.0f), y, wide, height), 2);
            address.label = dialog.link_address;
            address.on = app.field == Field::DIALOG && dialog.focus == 1;
            add_dialog_buttons(ui, panel, "OK", dialog.editing_link ? "Remove link" : nullptr,
                               "Cancel");
            return;
        }
        case DialogKind::DISCARD:
            add_dialog_buttons(ui, panel, "Save", "Don't save", "Cancel");
            return;
        case DialogKind::PLAIN_TEXT:
            add_dialog_buttons(ui, panel, "Save anyway", nullptr, "Cancel");
            return;
        case DialogKind::MESSAGE:
            add_dialog_buttons(ui, panel, "OK", nullptr, nullptr);
            return;
    }
}

static float dialog_height(const Ui& ui, const Dialog& dialog)
{
    float row = s(ui, DIALOG_ROW);
    float padding = s(ui, 2.0f * PADDING + 8.0f);
    switch (dialog.kind)
    {
        case DialogKind::PARAGRAPH:
            return 7.0f * row + padding;
        case DialogKind::LINK:
            return 4.5f * row + padding;
        case DialogKind::DISCARD:
        case DialogKind::PLAIN_TEXT:
        case DialogKind::MESSAGE:
            return 4.0f * row + padding;
        case DialogKind::NONE:
            return 0.0f;
    }
    return 0.0f;
}

static Rect dialog_panel(const Ui& ui, float height)
{
    float width = s(ui, DIALOG_WIDTH);
    return make_rect(std::round(((float)ui.width - width) * 0.5f),
                     std::round(((float)ui.height - height) * 0.45f), width, height);
}

static void add_dialog_buttons(Ui& ui, Rect panel, const char* ok, const char* second,
                               const char* cancel)
{
    float width = s(ui, DIALOG_BUTTON_WIDTH);
    float height = s(ui, 30.0f);
    float y = panel.y + panel.height - s(ui, PADDING) - height;
    float x = panel.x + panel.width - s(ui, PADDING) - width;
    if (cancel != nullptr)
    {
        add(ui, WidgetId::DIALOG_CANCEL, 0, WidgetKind::BUTTON, make_rect(x, y, width, height), 2)
            .label = cancel;
        x -= width + s(ui, 8.0f);
    }
    if (second != nullptr)
    {
        add(ui, WidgetId::DIALOG_SECOND, 0, WidgetKind::BUTTON, make_rect(x, y, width, height), 2)
            .label = second;
        x -= width + s(ui, 8.0f);
    }
    Widget& button =
        add(ui, WidgetId::DIALOG_OK, 0, WidgetKind::BUTTON, make_rect(x, y, width, height), 2);
    button.label = ok;
    button.on = true;
}

static bool handle_mouse_down(Ui& ui, App& app, const PlatformEvent& event)
{
    ui.mouse_x = event.x;
    ui.mouse_y = event.y;
    const Widget* widget = hit(ui, event.x, event.y);

    // A popup closes on any click outside it; a click on its own button just closes it.
    if (ui.popup != Popup::NONE && (widget == nullptr || widget->layer != 1))
    {
        bool own_button =
            widget != nullptr &&
            ((widget->id == WidgetId::FONT && ui.popup == Popup::FONTS) ||
             (widget->id == WidgetId::SIZE && ui.popup == Popup::SIZES) ||
             (widget->id == WidgetId::TEXT_COLOR && ui.popup == Popup::TEXT_COLORS) ||
             (widget->id == WidgetId::HIGHLIGHT_COLOR && ui.popup == Popup::HIGHLIGHT_COLORS) ||
             (widget->id == WidgetId::SPACING && ui.popup == Popup::MENU &&
              ui.open_menu == SPACING_MENU_INDEX) ||
             (widget->id == WidgetId::ALIGN && ui.popup == Popup::MENU &&
              ui.open_menu == ALIGN_MENU_INDEX) ||
             (widget->id == WidgetId::STYLE && ui.popup == Popup::MENU &&
              ui.open_menu == STYLE_MENU_INDEX) ||
             (widget->id == WidgetId::MENU_TITLE && ui.popup == Popup::MENU &&
              ui.open_menu == widget->index));
        close_popup(ui);
        if (widget == nullptr || own_button)
        {
            return true;
        }
        ui_layout(ui, app);
        widget = hit(ui, event.x, event.y);
    }

    if (app.dialog.kind != DialogKind::NONE && (widget == nullptr || widget->layer != 2))
    {
        return false;
    }

    if (widget != nullptr)
    {
        if (!widget->enabled && widget->kind != WidgetKind::MENU_ITEM)
        {
            return true;
        }
        if (widget->id == WidgetId::MENU_TITLE)
        {
            open_popup(ui, Popup::MENU, widget->index, 0.0f, 0.0f);
            return true;
        }
        ui.active = widget->id;
        ui.active_index = widget->index;
        if (widget->kind == WidgetKind::FIELD)
        {
            if (widget->id == WidgetId::FIND_FIELD)
            {
                app.field = Field::FIND;
            }
            else if (widget->id == WidgetId::REPLACE_FIELD)
            {
                app.field = Field::REPLACE;
            }
            else if (widget->id == WidgetId::DIALOG_LINK_TEXT ||
                     widget->id == WidgetId::DIALOG_LINK_ADDRESS)
            {
                app.field = Field::DIALOG;
                app.dialog.focus = widget->id == WidgetId::DIALOG_LINK_TEXT ? 0 : 1;
            }
            else
            {
                app.field = Field::DIALOG;
                app.dialog.focus = widget->id == WidgetId::DIALOG_LEFT    ? 0
                                   : widget->id == WidgetId::DIALOG_RIGHT ? 1
                                                                          : 2;
            }
        }
        return true;
    }

    if (contains(app.view.area, event.x, event.y))
    {
        if (app.field == Field::FIND || app.field == Field::REPLACE)
        {
            app.field = Field::NONE;
        }
        bool handled = editor_mouse_down(app, event);
        update_cursor(ui, app);
        return handled;
    }
    return false;
}

static bool handle_mouse_move(Ui& ui, App& app, const PlatformEvent& event)
{
    ui.mouse_x = event.x;
    ui.mouse_y = event.y;
    ui.mouse_in_window = true;

    if (app.selecting || app.resizing)
    {
        editor_mouse_move(app, event);
        update_cursor(ui, app);
        return true;
    }

    WidgetId old_hot = ui.hot;
    int old_index = ui.hot_index;
    const Widget* widget = hit(ui, event.x, event.y);
    ui.hot = widget != nullptr ? widget->id : WidgetId::NONE;
    ui.hot_index = widget != nullptr ? widget->index : 0;

    // Moving along the menu bar with a menu open switches menus.
    if (widget != nullptr && widget->id == WidgetId::MENU_TITLE && ui.popup == Popup::MENU &&
        ui.open_menu < MENU_BAR_COUNT && ui.open_menu != widget->index)
    {
        open_popup(ui, Popup::MENU, widget->index, 0.0f, 0.0f);
    }
    bool link_changed = false;
    if (widget == nullptr && ui.popup == Popup::NONE && app.dialog.kind == DialogKind::NONE)
    {
        link_changed = editor_mouse_move(app, event);
    }
    else if (!app.hover_link.empty())
    {
        app.hover_link.clear();
        link_changed = true;
    }
    update_cursor(ui, app);
    return old_hot != ui.hot || old_index != ui.hot_index || link_changed;
}

static bool handle_mouse_up(Ui& ui, App& app, const PlatformEvent& event)
{
    ui.mouse_x = event.x;
    ui.mouse_y = event.y;
    if (ui.active != WidgetId::NONE)
    {
        WidgetId id = ui.active;
        int index = ui.active_index;
        ui.active = WidgetId::NONE;
        const Widget* widget = hit(ui, event.x, event.y);
        if (widget != nullptr && widget->id == id && widget->index == index)
        {
            Widget copy = *widget;
            activate(ui, app, copy);
        }
        return true;
    }
    bool handled = editor_mouse_up(app, event);
    update_cursor(ui, app);
    return handled;
}

static bool handle_key(Ui& ui, App& app, const PlatformEvent& event)
{
    if (event.key == PlatformKey::ALT)
    {
        ui.alt_alone = true;
        return false;
    }
    ui.alt_alone = false;

    if (app.dialog.kind != DialogKind::NONE)
    {
        if (event.key == PlatformKey::ESCAPE)
        {
            app.dialog = Dialog{};
            app.field = Field::NONE;
            return true;
        }
        if (event.key == PlatformKey::ENTER)
        {
            Widget ok;
            ok.id = WidgetId::DIALOG_OK;
            activate(ui, app, ok);
            return true;
        }
        if (event.key == PlatformKey::TAB && app.dialog.kind == DialogKind::PARAGRAPH)
        {
            app.field = Field::DIALOG;
            app.dialog.focus = (app.dialog.focus + (event.shift ? 2 : 1)) % 3;
            return true;
        }
        if (event.key == PlatformKey::TAB && app.dialog.kind == DialogKind::LINK)
        {
            app.field = Field::DIALOG;
            app.dialog.focus = 1 - app.dialog.focus;
            return true;
        }
        return handle_field_key(ui, app, event);
    }

    if (ui.popup == Popup::FONTS && !event.ctrl && !event.alt)
    {
        // Typing searches the font list; the characters arrive as CHAR events.
        if (event.key == PlatformKey::BACKSPACE)
        {
            pop_utf8(ui.font_search);
            ui.list_scroll = 0;
            return true;
        }
        if (event.key == PlatformKey::ENTER)
        {
            std::vector<int> matches;
            matching_fonts(ui, app, matches);
            if (!matches.empty())
            {
                pick_font(ui, app, matches[0]);
            }
            return true;
        }
        if (event.key != PlatformKey::ESCAPE && event.key != PlatformKey::TAB)
        {
            return false;
        }
    }
    if (ui.popup != Popup::NONE)
    {
        if (event.key == PlatformKey::ESCAPE)
        {
            close_popup(ui);
            return true;
        }
        if (ui.popup == Popup::MENU && ui.open_menu < MENU_BAR_COUNT &&
            (event.key == PlatformKey::LEFT || event.key == PlatformKey::RIGHT))
        {
            int step = event.key == PlatformKey::LEFT ? MENU_BAR_COUNT - 1 : 1;
            open_popup(ui, Popup::MENU, (ui.open_menu + step) % MENU_BAR_COUNT, 0.0f, 0.0f);
            return true;
        }
        close_popup(ui);
    }

    if (app.field != Field::NONE && handle_field_key(ui, app, event))
    {
        return true;
    }

    if (event.key == PlatformKey::F3)
    {
        app_run_command(app, event.shift ? Command::FIND_PREVIOUS : Command::FIND_NEXT);
        return true;
    }
    if (event.key == PlatformKey::F12)
    {
        app_run_command(app, Command::SAVE_AS);
        return true;
    }
    if (event.key == PlatformKey::ESCAPE && app.find.open)
    {
        app.find.open = false;
        app.field = Field::NONE;
        return true;
    }

    if (event.ctrl)
    {
        for (const Shortcut& shortcut : SHORTCUTS)
        {
            bool same_key =
                shortcut.key == event.key &&
                (event.key != PlatformKey::LETTER || shortcut.letter == event.letter) &&
                (event.key != PlatformKey::DIGIT || shortcut.digit == event.digit);
            if (same_key && shortcut.shift == event.shift && shortcut.alt == event.alt)
            {
                app_run_command(app, shortcut.command);
                return true;
            }
        }
    }

    if (event.alt && !event.ctrl && event.key == PlatformKey::LETTER)
    {
        constexpr char MENU_LETTERS[MENU_BAR_COUNT] = { 'F', 'E', 'I', 'O', 'V' };
        for (int i = 0; i < MENU_BAR_COUNT; i++)
        {
            if (event.letter == MENU_LETTERS[i])
            {
                open_popup(ui, Popup::MENU, i, 0.0f, 0.0f);
                return true;
            }
        }
        return false;
    }

    return editor_key(app, event);
}

// Keys for the focused single-line field (find, replace, a dialog's number).
static bool handle_field_key(Ui& ui, App& app, const PlatformEvent& event)
{
    std::string* field = focused_field(app);
    if (field == nullptr)
    {
        return false;
    }
    switch (event.key)
    {
        case PlatformKey::BACKSPACE:
            pop_utf8(*field);
            return true;
        case PlatformKey::ENTER:
            if (app.field == Field::FIND)
            {
                editor_find(app, !event.shift);
            }
            else if (app.field == Field::REPLACE)
            {
                editor_replace(app);
            }
            return true;
        case PlatformKey::ESCAPE:
            app.find.open = false;
            app.field = Field::NONE;
            return true;
        case PlatformKey::TAB:
            if (app.field == Field::FIND && app.find.replace)
            {
                app.field = Field::REPLACE;
            }
            else if (app.field == Field::REPLACE)
            {
                app.field = Field::FIND;
            }
            return true;
        case PlatformKey::LETTER:
            if (event.ctrl && event.letter == 'V')
            {
                std::string text;
                if (app_clipboard_text(app, text))
                {
                    for (char c : text)
                    {
                        if (c != '\r' && c != '\n' && field->size() < MAX_FIELD_LENGTH)
                        {
                            field->push_back(c);
                        }
                    }
                }
                return true;
            }
            if (event.ctrl && event.letter == 'A')
            {
                return true;
            }
            return !event.ctrl;
        case PlatformKey::OTHER:
        case PlatformKey::DELETE_KEY:
        case PlatformKey::SPACE:
        case PlatformKey::LEFT:
        case PlatformKey::RIGHT:
        case PlatformKey::UP:
        case PlatformKey::DOWN:
        case PlatformKey::HOME:
        case PlatformKey::END:
        case PlatformKey::PAGE_UP:
        case PlatformKey::PAGE_DOWN:
        case PlatformKey::PLUS:
        case PlatformKey::MINUS:
        case PlatformKey::LEFT_BRACKET:
        case PlatformKey::RIGHT_BRACKET:
        case PlatformKey::PERIOD:
        case PlatformKey::COMMA:
        case PlatformKey::DIGIT:
            return !event.ctrl;
        case PlatformKey::F3:
        case PlatformKey::F4:
        case PlatformKey::F11:
        case PlatformKey::F12:
        case PlatformKey::ALT:
            return false;
    }
    (void)ui;
    return false;
}

static bool handle_char(Ui& ui, App& app, uint32_t codepoint)
{
    if (ui.popup == Popup::FONTS)
    {
        if (ui.font_search.size() < MAX_FIELD_LENGTH)
        {
            utf8_append(ui.font_search, codepoint);
        }
        ui.list_scroll = 0;
        return true;
    }
    if (app.dialog.kind == DialogKind::LINK)
    {
        std::string* field = focused_field(app);
        if (field == nullptr || field->size() >= MAX_LINK_LENGTH)
        {
            return false;
        }
        utf8_append(*field, codepoint);
        return true;
    }
    if (app.dialog.kind != DialogKind::NONE)
    {
        std::string* field = focused_field(app);
        bool number_char = (codepoint >= '0' && codepoint <= '9') || codepoint == '.';
        if (field == nullptr || !number_char || field->size() >= MAX_NUMBER_LENGTH)
        {
            return false;
        }
        field->push_back((char)codepoint);
        return true;
    }
    if (app.field == Field::FIND || app.field == Field::REPLACE)
    {
        std::string* field = focused_field(app);
        if (field->size() < MAX_FIELD_LENGTH)
        {
            utf8_append(*field, codepoint);
        }
        return true;
    }
    return editor_char(app, codepoint);
}

static void activate(Ui& ui, App& app, const Widget& widget)
{
    Dialog& dialog = app.dialog;
    switch (widget.id)
    {
        case WidgetId::NONE:
        case WidgetId::MENU_TITLE:
        case WidgetId::FIND_FIELD:
        case WidgetId::REPLACE_FIELD:
        case WidgetId::DIALOG_LEFT:
        case WidgetId::DIALOG_RIGHT:
        case WidgetId::DIALOG_AFTER:
        case WidgetId::DIALOG_LINK_TEXT:
        case WidgetId::DIALOG_LINK_ADDRESS:
            return;

        case WidgetId::MENU_ITEM:
        {
            Command command = MENUS[ui.open_menu].items[widget.index].command;
            close_popup(ui);
            if (widget.enabled)
            {
                app_run_command(app, command);
            }
            return;
        }
        case WidgetId::DATE_ITEM:
            close_popup(ui);
            app_insert_date(app, widget.index);
            return;

        case WidgetId::MINIMIZE:
            platform_minimize_window();
            return;
        case WidgetId::MAXIMIZE:
            platform_toggle_maximize();
            return;
        case WidgetId::CLOSE:
            app_request_exit(app);
            return;

        case WidgetId::FONT:
        {
            // Open the list at the current font.
            CharFormat format = editor_current_format(app);
            auto found = std::find(app.fonts.begin(), app.fonts.end(), format.font);
            int index = found == app.fonts.end() ? 0 : (int)(found - app.fonts.begin());
            open_popup(ui, Popup::FONTS, -1, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            ui.font_search.clear();
            ui.list_scroll = std::max(0, index - LIST_ROWS / 2);
            return;
        }
        case WidgetId::SIZE:
            open_popup(ui, Popup::SIZES, -1, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            return;
        case WidgetId::FONT_ITEM:
            pick_font(ui, app, widget.index);
            return;
        case WidgetId::FONT_SEARCH:
            return;
        case WidgetId::SIZE_ITEM:
        {
            CharFormat value;
            value.size = document_font_sizes()[(size_t)widget.index];
            close_popup(ui);
            editor_set_char_format(app, value, CHAR_SIZE);
            return;
        }
        case WidgetId::TEXT_COLOR:
            open_popup(ui, Popup::TEXT_COLORS, -1, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            return;
        case WidgetId::HIGHLIGHT_COLOR:
            open_popup(ui, Popup::HIGHLIGHT_COLORS, -1, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            return;
        case WidgetId::COLOR_ITEM:
        {
            bool text = ui.popup == Popup::TEXT_COLORS;
            CharFormat value;
            if (text)
            {
                value.color =
                    widget.index == COLOR_DEFAULT_INDEX ? COLOR_AUTOMATIC : PALETTE[widget.index];
            }
            else
            {
                value.highlight =
                    widget.index == COLOR_DEFAULT_INDEX ? NO_HIGHLIGHT : PALETTE[widget.index];
            }
            close_popup(ui);
            editor_set_char_format(app, value, text ? CHAR_COLOR : CHAR_HIGHLIGHT);
            return;
        }
        case WidgetId::SPACING:
            open_popup(ui, Popup::MENU, SPACING_MENU_INDEX, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            return;
        case WidgetId::ALIGN:
            open_popup(ui, Popup::MENU, ALIGN_MENU_INDEX, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            return;
        case WidgetId::STYLE:
            open_popup(ui, Popup::MENU, STYLE_MENU_INDEX, widget.rect.x,
                       widget.rect.y + widget.rect.height + s(ui, 6.0f));
            return;
        case WidgetId::COMMAND:
            app_run_command(app, (Command)widget.index);
            return;

        case WidgetId::FIND_PREVIOUS:
            editor_find(app, false);
            return;
        case WidgetId::FIND_NEXT:
            editor_find(app, true);
            return;
        case WidgetId::MATCH_CASE:
            app.find.match_case = !app.find.match_case;
            return;
        case WidgetId::REPLACE_ONE:
            editor_replace(app);
            return;
        case WidgetId::REPLACE_ALL:
            editor_replace_all(app);
            return;
        case WidgetId::FIND_CLOSE:
            app.find.open = false;
            app.field = Field::NONE;
            return;

        case WidgetId::ZOOM_OUT:
            app_run_command(app, Command::ZOOM_OUT);
            return;
        case WidgetId::ZOOM_IN:
            app_run_command(app, Command::ZOOM_IN);
            return;
        case WidgetId::ZOOM_VALUE:
            app_run_command(app, Command::ZOOM_RESET);
            return;

        case WidgetId::DIALOG_OK:
            switch (dialog.kind)
            {
                case DialogKind::DISCARD:
                    app_finish_discard(app, true);
                    return;
                case DialogKind::PLAIN_TEXT:
                    app_save_plain_confirmed(app);
                    return;
                case DialogKind::PARAGRAPH:
                    if (!app_apply_paragraph_dialog(app))
                    {
                        app.status = "Indents and spacing are numbers, like 0.5.";
                    }
                    return;
                case DialogKind::LINK:
                    if (!app_apply_link_dialog(app))
                    {
                        app.status = "Type the address the link goes to.";
                    }
                    return;
                case DialogKind::MESSAGE:
                case DialogKind::NONE:
                    app.dialog = Dialog{};
                    app.field = Field::NONE;
                    return;
            }
            return;
        case WidgetId::DIALOG_SECOND:
            if (dialog.kind == DialogKind::DISCARD)
            {
                app_finish_discard(app, false);
            }
            else if (dialog.kind == DialogKind::LINK)
            {
                app_remove_link(app);
            }
            return;
        case WidgetId::DIALOG_CANCEL:
            app.dialog = Dialog{};
            app.field = Field::NONE;
            return;
        case WidgetId::DIALOG_SPACING:
        {
            const float spacings[4] = { 1.0f, 1.15f, 1.5f, 2.0f };
            dialog.spacing = spacings[std::clamp(widget.index, 0, 3)];
            return;
        }
        case WidgetId::DIALOG_ALIGN:
            dialog.align = (Align)std::clamp(widget.index, 0, 3);
            return;
    }
}

static std::string* focused_field(App& app)
{
    switch (app.field)
    {
        case Field::NONE:
            return nullptr;
        case Field::FIND:
            return &app.find.find_text;
        case Field::REPLACE:
            return &app.find.replace_text;
        case Field::DIALOG:
            if (app.dialog.kind == DialogKind::LINK)
            {
                return app.dialog.focus == 0 ? &app.dialog.link_text : &app.dialog.link_address;
            }
            if (app.dialog.kind != DialogKind::PARAGRAPH)
            {
                return nullptr;
            }
            return app.dialog.focus == 0   ? &app.dialog.left_text
                   : app.dialog.focus == 1 ? &app.dialog.right_text
                                           : &app.dialog.after_text;
    }
    return nullptr;
}

static void close_popup(Ui& ui)
{
    ui.popup = Popup::NONE;
    ui.open_menu = -1;
}

static void open_popup(Ui& ui, Popup popup, int menu, float x, float y)
{
    ui.popup = popup;
    ui.open_menu = menu;
    ui.popup_x = x;
    ui.popup_y = y;
    ui.list_scroll = 0;
}

static void update_cursor(Ui& ui, App& app)
{
    if (!ui.mouse_in_window)
    {
        return;
    }
    const Widget* widget = hit(ui, ui.mouse_x, ui.mouse_y);
    if (widget != nullptr)
    {
        platform_set_cursor(widget->kind == WidgetKind::FIELD ? PlatformCursor::TEXT
                                                              : PlatformCursor::ARROW);
        return;
    }
    bool over_page = ui.popup == Popup::NONE && app.dialog.kind == DialogKind::NONE &&
                     contains(app.view.area, ui.mouse_x, ui.mouse_y) &&
                     ui.mouse_x >= app.view.page_x &&
                     ui.mouse_x < app.view.page_x + app.view.page_width;
    Position at;
    Rect picture;
    bool on_handle = over_page && editor_selected_picture(app, at) &&
                     editor_picture_rect(app, at, picture) &&
                     contains(editor_resize_handle(picture), ui.mouse_x, ui.mouse_y);
    if (app.resizing || on_handle)
    {
        platform_set_cursor(PlatformCursor::SIZE_NWSE);
        return;
    }
    if (over_page && !app.hover_link.empty() && app.hover_ctrl)
    {
        platform_set_cursor(PlatformCursor::HAND);
        return;
    }
    platform_set_cursor(over_page || app.selecting ? PlatformCursor::TEXT : PlatformCursor::ARROW);
}

static void draw_page(Ui& ui, App& app)
{
    View& view = app.view;
    const PagePalette& palette = view_palette(view);
    Rect area = view.area;
    platform_fill_rect(area, COLOR_VIEWER);
    draw_shippo(area, ui.scale);

    platform_push_clip(area);
    float ppp = view.pixels_per_point;
    float top = view.text_y - TOP_MARGIN_POINTS * ppp;
    float height =
        std::max(view.total_height + 2.0f * TOP_MARGIN_POINTS * ppp, PAGE_HEIGHT_POINTS * ppp);
    Rect page = make_rect(view.page_x, top, view.page_width, height);
    platform_fill_rect(make_rect(page.x + s(ui, SHADOW_OFFSET), page.y + s(ui, SHADOW_OFFSET),
                                 page.width, page.height),
                       COLOR_SHADOW);
    platform_fill_rect(page, palette.page);

    Position start;
    Position end;
    editor_selection(app, start, end);
    bool has_selection = editor_has_selection(app);
    int first = 0;
    int last = 0;
    view_visible(view, first, last);
    std::vector<Rect> rects;
    for (int i = first; i <= last && i < (int)app.document.paragraphs.size(); i++)
    {
        float x = 0.0f;
        float y = 0.0f;
        view_paragraph_origin(view, app.document, i, x, y);
        const LayoutEntry& entry = view_entry(view, app.document, i);
        const ParaFormat& format = app.document.paragraphs[(size_t)i].format;

        // A code block's grey band and a quote's bar, across the paragraph's whole step.
        float band_top = view.text_y + view.tops[(size_t)i];
        float band_bottom = band_top + view.steps[(size_t)i];
        if (format.style == Style::CODE)
        {
            float pad = 6.0f * ppp;
            platform_fill_rect(make_rect(view.text_x - pad, band_top, view.text_width + 2.0f * pad,
                                         band_bottom - band_top),
                               palette.code_band);
        }
        if (format.style == Style::QUOTE)
        {
            platform_fill_rect(make_rect(x - 10.0f * ppp, band_top, std::max(3.0f * ppp, 2.0f),
                                         band_bottom - band_top),
                               palette.quote_bar);
        }

        // The selection behind the text, including the paragraph mark of a selected line.
        if (has_selection && i >= start.paragraph && i <= end.paragraph)
        {
            size_t from = i == start.paragraph ? start.offset : 0;
            size_t to =
                i == end.paragraph ? end.offset : app.document.paragraphs[(size_t)i].text.size();
            platform_layout_ranges(entry.layout, from, to, rects);
            for (const Rect& rect : rects)
            {
                platform_fill_rect(make_rect(x + rect.x, y + rect.y, rect.width, rect.height),
                                   palette.selection);
            }
            if (i < end.paragraph)
            {
                float cx = 0.0f;
                float cy = 0.0f;
                float ch = 0.0f;
                if (platform_layout_caret(
                        entry.layout, app.document.paragraphs[(size_t)i].text.size(), cx, cy, ch))
                {
                    platform_fill_rect(make_rect(x + cx, y + cy, s(ui, 6.0f), ch),
                                       palette.selection);
                }
            }
        }

        int marker = view_marker(view, app.document, i);
        if (marker != 0)
        {
            platform_layout_draw(marker, x - BULLET_HANG_POINTS * ppp, y);
        }
        platform_layout_draw(entry.layout, x, y);
    }

    // A selected picture: tinted, with its corner handle; and its new size while dragging.
    Position picture_at;
    Rect picture;
    if (editor_selected_picture(app, picture_at) && editor_picture_rect(app, picture_at, picture))
    {
        platform_fill_rect(
            picture, Color{ palette.selection.r, palette.selection.g, palette.selection.b, 90 });
        platform_draw_round_rect(picture, 0.0f, 1.0f, COLOR_ACCENT);
        if (app.resizing)
        {
            Rect preview = make_rect(picture.x, picture.y, app.resize_new_width * ppp,
                                     app.resize_new_height * ppp);
            platform_draw_dashed_line(preview.x, preview.y + preview.height,
                                      preview.x + preview.width, preview.y + preview.height, 1.0f,
                                      COLOR_ACCENT);
            platform_draw_dashed_line(preview.x + preview.width, preview.y,
                                      preview.x + preview.width, preview.y + preview.height, 1.0f,
                                      COLOR_ACCENT);
            picture = preview;
        }
        Rect handle = editor_resize_handle(picture);
        platform_fill_rect(handle, COLOR_ACCENT);
        platform_draw_round_rect(handle, 0.0f, 1.0f, palette.page);
    }

    // The caret, when the document has the keyboard.
    if (app.field == Field::NONE && app.dialog.kind == DialogKind::NONE)
    {
        float cx = 0.0f;
        float cy = 0.0f;
        float ch = 0.0f;
        if (view_caret(view, app.document, app.caret, cx, cy, ch))
        {
            platform_fill_rect(make_rect(std::round(cx), cy, s(ui, CARET_WIDTH), ch),
                               palette.caret);
            platform_set_ime_position(cx, cy);
        }
    }
    platform_pop_clip();
}

static void draw_shippo(Rect area, float scale)
{
    float step = SHIPPO_STEP * scale;
    int columns = (int)(area.width / step) + 2;
    int rows = (int)(area.height / step) + 2;
    platform_push_clip(area);
    for (int j = -1; j <= rows; j++)
    {
        for (int i = -1; i <= columns; i++)
        {
            float x = area.x + (float)i * step;
            float y = area.y + (float)j * step;
            if ((i + j) % 2 == 0)
            {
                platform_draw_circle(x, y, step, SHIPPO_LINE_WIDTH * scale, COLOR_PATTERN);
            }
            else
            {
                platform_fill_circle(x, y, SHIPPO_DOT_RADIUS * scale, COLOR_PATTERN_ACCENT);
            }
        }
    }
    platform_pop_clip();
}

static void draw_title(Ui& ui, App& app)
{
    float height = s(ui, TITLE_HEIGHT);
    float icon = s(ui, ICON_SIZE);
    draw_app_icon(s(ui, 10.0f), (height - icon) * 0.5f, icon);
    platform_draw_text(APP_TITLE, make_rect(0.0f, 0.0f, (float)ui.width, height),
                       s(ui, TITLE_FONT_SIZE), TextAlign::CENTER, COLOR_ACCENT);
    (void)app;
}

// A sheet of paper with a folded corner and lines of text, as tools/make_icon.py draws it.
static void draw_app_icon(float x, float y, float size)
{
    platform_fill_round_rect(make_rect(x, y, size, size), size * 0.22f, COLOR_WINDOW);
    float left = x + size * 0.24f;
    float top = y + size * 0.14f;
    float right = x + size * 0.76f;
    float bottom = y + size * 0.86f;
    float fold = size * 0.16f;
    Point sheet[5] = { { left, top },
                       { right - fold, top },
                       { right, top + fold },
                       { right, bottom },
                       { left, bottom } };
    platform_fill_polygon(sheet, 5, COLOR_TEXT);
    Point corner[3] = { { right - fold, top },
                        { right - fold, top + fold },
                        { right, top + fold } };
    platform_fill_polygon(corner, 3, COLOR_TEXT_DISABLED);
    float line = size * 0.06f;
    for (int i = 0; i < 4; i++)
    {
        float ly = top + size * (0.26f + 0.12f * (float)i);
        float lr = i == 3 ? left + (right - left) * 0.55f : right - size * 0.08f;
        platform_draw_line(left + size * 0.08f, ly, lr, ly, line,
                           i == 0 ? COLOR_ACCENT : COLOR_WINDOW);
    }
}

static void draw_widget(Ui& ui, App& app, const Widget& widget)
{
    Rect rect = widget.rect;
    float rounding = s(ui, ROUNDING);
    bool is_hovered = hovered(ui, widget);
    bool is_pressed = pressed(ui, widget);
    float font = s(ui, FONT_SIZE);

    switch (widget.kind)
    {
        case WidgetKind::MENU_TITLE:
            if (widget.on || is_hovered)
            {
                platform_fill_round_rect(make_rect(rect.x, rect.y + s(ui, 6.0f), rect.width,
                                                   rect.height - s(ui, 12.0f)),
                                         rounding,
                                         widget.on ? COLOR_ACCENT_SOFT : COLOR_FRAME_HOVER);
            }
            platform_draw_text(widget.label.c_str(), rect, font, TextAlign::CENTER, COLOR_TEXT);
            return;

        case WidgetKind::WINDOW_BUTTON:
        {
            if (is_hovered)
            {
                platform_fill_rect(rect, widget.id == WidgetId::CLOSE ? COLOR_CLOSE_HOVER
                                                                      : COLOR_WINDOW_BUTTON_HOVER);
            }
            float cx = rect.x + rect.width * 0.5f;
            float cy = rect.y + rect.height * 0.5f;
            float g = s(ui, 5.0f);
            if (widget.id == WidgetId::MINIMIZE)
            {
                platform_draw_line(cx - g, cy, cx + g, cy, 1.0f, COLOR_TEXT);
            }
            else if (widget.id == WidgetId::MAXIMIZE)
            {
                platform_draw_round_rect(make_rect(cx - g, cy - g, 2.0f * g, 2.0f * g), 0.0f, 1.0f,
                                         COLOR_TEXT);
            }
            else
            {
                platform_draw_line(cx - g, cy - g, cx + g, cy + g, 1.0f, COLOR_TEXT);
                platform_draw_line(cx - g, cy + g, cx + g, cy - g, 1.0f, COLOR_TEXT);
            }
            return;
        }

        case WidgetKind::BUTTON:
        case WidgetKind::TOGGLE:
        case WidgetKind::DROPDOWN:
        {
            bool primary = widget.kind == WidgetKind::BUTTON && widget.on && widget.layer == 2;
            Color fill = COLOR_FRAME;
            if (widget.kind == WidgetKind::TOGGLE && widget.on)
            {
                fill = COLOR_ACCENT_SOFT;
            }
            if (primary)
            {
                fill = COLOR_ACCENT;
            }
            if (is_hovered && widget.enabled)
            {
                fill = primary ? Color{ 0xFF, 0x78, 0x5F, 0xFF } : COLOR_FRAME_HOVER;
            }
            if (is_pressed)
            {
                fill = COLOR_ACCENT_SOFT;
            }
            // Flat buttons in the bars until hovered, as Matsuri's toolbar.
            bool flat = widget.layer == 0 && widget.kind != WidgetKind::DROPDOWN &&
                        !(widget.kind == WidgetKind::TOGGLE && widget.on) &&
                        !(is_hovered && widget.enabled) && !is_pressed;
            if (!flat)
            {
                platform_fill_round_rect(rect, rounding, fill);
            }
            if (widget.kind == WidgetKind::TOGGLE && widget.on)
            {
                platform_draw_round_rect(rect, rounding, 1.0f, COLOR_ACCENT);
            }
            // Greyed out when the file can't hold it.
            Color ink = widget.enabled ? COLOR_TEXT : COLOR_TEXT_DISABLED;
            Color text_color = primary ? COLOR_ON_TOOL : ink;

            if (widget.id == WidgetId::COMMAND)
            {
                draw_command_icon((Command)widget.index, rect, text_color, ui.scale);
                return;
            }
            if (widget.id == WidgetId::TEXT_COLOR || widget.id == WidgetId::HIGHLIGHT_COLOR)
            {
                bool text = widget.id == WidgetId::TEXT_COLOR;
                Rect glyph = make_rect(rect.x, rect.y - s(ui, 3.0f), rect.width - s(ui, 10.0f),
                                       rect.height);
                if (text)
                {
                    platform_draw_text("A", glyph, font, TextAlign::CENTER, ink);
                }
                else
                {
                    // A marker pen.
                    float cx = glyph.x + glyph.width * 0.5f;
                    float cy = glyph.y + glyph.height * 0.5f;
                    Point pen[4] = { { cx - s(ui, 2.0f), cy - s(ui, 7.0f) },
                                     { cx + s(ui, 4.0f), cy - s(ui, 3.0f) },
                                     { cx - s(ui, 1.0f), cy + s(ui, 5.0f) },
                                     { cx - s(ui, 6.0f), cy + s(ui, 1.0f) } };
                    platform_fill_polygon(pen, 4, ink);
                }
                uint32_t value = widget.color;
                Color bar = text ? (value == COLOR_AUTOMATIC ? COLOR_BLACK : to_color(value))
                                 : (value == NO_HIGHLIGHT ? COLOR_FRAME_HOVER : to_color(value));
                if (text && value == COLOR_AUTOMATIC)
                {
                    bar = ink;
                }
                platform_fill_rect(make_rect(glyph.x + s(ui, 7.0f),
                                             rect.y + rect.height - s(ui, 8.0f),
                                             glyph.width - s(ui, 14.0f), s(ui, 4.0f)),
                                   bar);
                float ax = rect.x + rect.width - s(ui, 10.0f);
                float ay = rect.y + rect.height * 0.5f;
                Point arrow[3] = { { ax - s(ui, 3.0f), ay - s(ui, 2.0f) },
                                   { ax + s(ui, 3.0f), ay - s(ui, 2.0f) },
                                   { ax, ay + s(ui, 2.0f) } };
                platform_fill_polygon(arrow, 3, COLOR_TEXT_DISABLED);
                return;
            }
            if (widget.id == WidgetId::ALIGN)
            {
                // The current alignment's icon, then the arrow.
                draw_command_icon(
                    (Command)widget.index,
                    make_rect(rect.x + s(ui, 3.0f), rect.y, s(ui, 26.0f), rect.height), ink,
                    ui.scale);
                float ax = rect.x + rect.width - s(ui, 10.0f);
                float ay = rect.y + rect.height * 0.5f;
                Point arrow[3] = { { ax - s(ui, 3.0f), ay - s(ui, 2.0f) },
                                   { ax + s(ui, 3.0f), ay - s(ui, 2.0f) },
                                   { ax, ay + s(ui, 2.0f) } };
                platform_fill_polygon(arrow, 3, COLOR_TEXT_DISABLED);
                return;
            }
            if (widget.id == WidgetId::SPACING)
            {
                float cx = rect.x + s(ui, 16.0f);
                float cy = rect.y + rect.height * 0.5f;
                for (int i = -1; i <= 1; i++)
                {
                    platform_draw_line(cx - s(ui, 6.0f), cy + (float)i * s(ui, 5.0f),
                                       cx + s(ui, 8.0f), cy + (float)i * s(ui, 5.0f), s(ui, 1.5f),
                                       ink);
                }
                float ax = rect.x + rect.width - s(ui, 10.0f);
                Point arrow[3] = { { ax - s(ui, 3.0f), cy - s(ui, 2.0f) },
                                   { ax + s(ui, 3.0f), cy - s(ui, 2.0f) },
                                   { ax, cy + s(ui, 2.0f) } };
                platform_fill_polygon(arrow, 3, COLOR_TEXT_DISABLED);
                return;
            }
            if (widget.kind == WidgetKind::DROPDOWN)
            {
                platform_push_clip(
                    make_rect(rect.x, rect.y, rect.width - s(ui, 20.0f), rect.height));
                platform_draw_text(
                    widget.label.c_str(),
                    make_rect(rect.x + s(ui, 10.0f), rect.y, rect.width, rect.height), font,
                    TextAlign::LEFT, ink);
                platform_pop_clip();
                float ax = rect.x + rect.width - s(ui, 12.0f);
                float ay = rect.y + rect.height * 0.5f;
                Point arrow[3] = { { ax - s(ui, 4.0f), ay - s(ui, 2.0f) },
                                   { ax + s(ui, 4.0f), ay - s(ui, 2.0f) },
                                   { ax, ay + s(ui, 3.0f) } };
                platform_fill_polygon(arrow, 3, COLOR_TEXT_DISABLED);
                return;
            }
            platform_draw_text(widget.label.c_str(), rect, font, TextAlign::CENTER, text_color);
            return;
        }

        case WidgetKind::FIELD:
        {
            platform_fill_round_rect(rect, rounding, COLOR_FRAME);
            if (widget.on)
            {
                platform_draw_round_rect(rect, rounding, 1.0f, COLOR_ACCENT);
            }
            float pad = s(ui, 10.0f);
            platform_push_clip(
                make_rect(rect.x + s(ui, 4.0f), rect.y, rect.width - s(ui, 8.0f), rect.height));
            float text_width = platform_measure_text(widget.label.c_str(), font);
            float shift = std::max(0.0f, text_width - (rect.width - 2.0f * pad));
            platform_draw_text(
                widget.label.c_str(),
                make_rect(rect.x + pad - shift, rect.y, rect.width + shift, rect.height), font,
                TextAlign::LEFT, COLOR_TEXT);
            if (widget.on)
            {
                platform_fill_rect(make_rect(rect.x + pad - shift + text_width + s(ui, 1.0f),
                                             rect.y + s(ui, 6.0f), s(ui, 1.5f),
                                             rect.height - s(ui, 12.0f)),
                                   COLOR_TEXT);
            }
            platform_pop_clip();
            if (!widget.detail.empty())
            {
                platform_draw_text(widget.detail.c_str(),
                                   make_rect(rect.x + rect.width + s(ui, 8.0f), rect.y,
                                             s(ui, 30.0f), rect.height),
                                   font, TextAlign::LEFT, COLOR_TEXT_DISABLED);
            }
            return;
        }

        case WidgetKind::SWATCH:
            platform_fill_round_rect(rect, s(ui, 3.0f), to_color(widget.color));
            platform_draw_round_rect(rect, s(ui, 3.0f), is_hovered ? 2.0f : 1.0f,
                                     is_hovered ? COLOR_TEXT : COLOR_BORDER);
            return;

        case WidgetKind::MENU_ITEM:
        {
            if (widget.separator)
            {
                float y = rect.y - s(ui, MENU_SEPARATOR) * 0.5f;
                platform_fill_rect(
                    make_rect(rect.x + s(ui, 8.0f), y, rect.width - s(ui, 16.0f), 1.0f),
                    COLOR_BORDER);
            }
            if (is_hovered && widget.enabled)
            {
                platform_fill_round_rect(rect, s(ui, 6.0f), COLOR_FRAME_HOVER);
            }
            if (widget.on)
            {
                platform_fill_circle(rect.x + s(ui, 14.0f), rect.y + rect.height * 0.5f,
                                     s(ui, 3.5f), COLOR_ACCENT);
            }
            float pad = s(ui, 28.0f);
            Color text = widget.enabled ? COLOR_TEXT : COLOR_TEXT_DISABLED;
            platform_draw_text(widget.label.c_str(),
                               make_rect(rect.x + pad, rect.y, rect.width - pad, rect.height),
                               widget.id == WidgetId::FONT_ITEM ? s(ui, SMALL_FONT_SIZE) : font,
                               TextAlign::LEFT, text);
            if (!widget.detail.empty())
            {
                platform_draw_text(
                    widget.detail.c_str(),
                    make_rect(rect.x, rect.y, rect.width - s(ui, 12.0f), rect.height),
                    s(ui, SMALL_FONT_SIZE), TextAlign::RIGHT, COLOR_TEXT_DISABLED);
            }
            return;
        }
    }
    (void)app;
}

static void draw_command_icon(Command command, Rect rect, Color color, float scale)
{
    float cx = rect.x + rect.width * 0.5f;
    float cy = rect.y + rect.height * 0.5f;
    float u = scale;
    float line = 1.6f * u;

    switch (command)
    {
        case Command::BOLD:
            platform_draw_text("B", rect, 17.0f * u, TextAlign::CENTER, color);
            platform_draw_text("B", make_rect(rect.x + 0.8f * u, rect.y, rect.width, rect.height),
                               17.0f * u, TextAlign::CENTER, color);
            return;
        case Command::ITALIC:
        {
            platform_draw_line(cx + 2 * u, cy - 7 * u, cx - 2 * u, cy + 7 * u, line, color);
            platform_draw_line(cx - 1 * u, cy - 7 * u, cx + 5 * u, cy - 7 * u, line, color);
            platform_draw_line(cx - 5 * u, cy + 7 * u, cx + 1 * u, cy + 7 * u, line, color);
            return;
        }
        case Command::UNDERLINE:
            platform_draw_text("U", make_rect(rect.x, rect.y - 2 * u, rect.width, rect.height),
                               16.0f * u, TextAlign::CENTER, color);
            platform_draw_line(cx - 6 * u, cy + 8 * u, cx + 6 * u, cy + 8 * u, line, color);
            return;
        case Command::STRIKETHROUGH:
            platform_draw_text("S", rect, 16.0f * u, TextAlign::CENTER, color);
            platform_draw_line(cx - 7 * u, cy + 0.5f * u, cx + 7 * u, cy + 0.5f * u, line, color);
            return;
        case Command::ALIGN_LEFT:
        case Command::ALIGN_CENTER:
        case Command::ALIGN_RIGHT:
        case Command::ALIGN_JUSTIFY:
        {
            const float widths[4] = { 14.0f, 9.0f, 14.0f, 9.0f };
            for (int i = 0; i < 4; i++)
            {
                float width = command == Command::ALIGN_JUSTIFY ? 14.0f : widths[i];
                float y = cy + (float)(i - 1) * 4.5f * u - 2.0f * u;
                float x0 = cx - 7 * u;
                if (command == Command::ALIGN_CENTER)
                {
                    x0 = cx - width * 0.5f * u;
                }
                else if (command == Command::ALIGN_RIGHT)
                {
                    x0 = cx + 7 * u - width * u;
                }
                platform_draw_line(x0, y, x0 + width * u, y, line, color);
            }
            return;
        }
        case Command::BULLETS:
            for (int i = 0; i < 3; i++)
            {
                float y = cy + (float)(i - 1) * 5.0f * u;
                platform_fill_circle(cx - 6 * u, y, 1.6f * u, color);
                platform_draw_line(cx - 2 * u, y, cx + 7 * u, y, line, color);
            }
            return;
        case Command::INDENT_MORE:
        case Command::INDENT_LESS:
        {
            for (int i = 0; i < 4; i++)
            {
                float y = cy + (float)(i - 1) * 4.5f * u - 2.0f * u;
                float x0 = i == 0 || i == 3 ? cx - 7 * u : cx - 1 * u;
                platform_draw_line(x0, y, cx + 7 * u, y, line, color);
            }
            float tip = command == Command::INDENT_MORE ? cx - 3 * u : cx - 7 * u;
            float base = command == Command::INDENT_MORE ? cx - 7 * u : cx - 3 * u;
            Point arrow[3] = { { tip, cy - 1 * u }, { base, cy - 4 * u }, { base, cy + 2 * u } };
            platform_fill_polygon(arrow, 3, color);
            return;
        }
        case Command::PARAGRAPH:
            platform_draw_text("\xC2\xB6", rect, 16.0f * u, TextAlign::CENTER, color);
            return;
        case Command::CODE:
        {
            // < / >
            platform_draw_line(cx - 3 * u, cy - 5 * u, cx - 8 * u, cy, line, color);
            platform_draw_line(cx - 8 * u, cy, cx - 3 * u, cy + 5 * u, line, color);
            platform_draw_line(cx + 3 * u, cy - 5 * u, cx + 8 * u, cy, line, color);
            platform_draw_line(cx + 8 * u, cy, cx + 3 * u, cy + 5 * u, line, color);
            platform_draw_line(cx + 1.5f * u, cy - 6 * u, cx - 1.5f * u, cy + 6 * u, line, color);
            return;
        }
        case Command::NUMBERS:
            for (int i = 0; i < 3; i++)
            {
                float y = cy + (float)(i - 1) * 5.5f * u;
                char digit[2] = { (char)('1' + i), 0 };
                platform_draw_text(digit, make_rect(cx - 10 * u, y - 4 * u, 6 * u, 8 * u),
                                   7.5f * u, TextAlign::CENTER, color);
                platform_draw_line(cx - 2 * u, y, cx + 7 * u, y, line, color);
            }
            return;
        case Command::STYLE_NORMAL:
        case Command::STYLE_HEADING_1:
        case Command::STYLE_HEADING_2:
        case Command::STYLE_HEADING_3:
        case Command::STYLE_QUOTE:
        case Command::STYLE_CODE:
        case Command::INSERT_LINK:
        case Command::INSERT_PICTURE:
        case Command::DARK_PAGE:
            return;
        case Command::NEW:
        case Command::OPEN:
        case Command::SAVE:
        case Command::SAVE_AS:
        case Command::EXIT:
        case Command::UNDO:
        case Command::REDO:
        case Command::CUT:
        case Command::COPY:
        case Command::PASTE:
        case Command::PASTE_PLAIN:
        case Command::SELECT_ALL:
        case Command::FIND:
        case Command::REPLACE:
        case Command::FIND_NEXT:
        case Command::FIND_PREVIOUS:
        case Command::INSERT_DATE:
        case Command::GROW_FONT:
        case Command::SHRINK_FONT:
        case Command::SPACING_1:
        case Command::SPACING_115:
        case Command::SPACING_15:
        case Command::SPACING_2:
        case Command::SPACE_AFTER:
        case Command::ZOOM_IN:
        case Command::ZOOM_OUT:
        case Command::ZOOM_RESET:
        case Command::WRAP_TO_WINDOW:
            return;
    }
}

static void draw_find_bar(Ui& ui, App& app)
{
    float top = s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT);
    float height = s(ui, FIND_BAR_HEIGHT);
    platform_fill_rect(make_rect(0.0f, top, (float)ui.width, height), COLOR_PANEL);
    platform_fill_rect(make_rect(0.0f, top, (float)ui.width, 1.0f), COLOR_BORDER);
    float font = s(ui, FONT_SIZE);
    platform_draw_text("Find", make_rect(s(ui, PADDING), top, s(ui, 60.0f), height), font,
                       TextAlign::LEFT, COLOR_TEXT_DISABLED);
    if (app.find.replace)
    {
        for (const Widget& widget : ui.widgets)
        {
            if (widget.id == WidgetId::REPLACE_FIELD)
            {
                float width = platform_measure_text("Replace", font);
                platform_draw_text(
                    "Replace", make_rect(widget.rect.x - width - s(ui, 10.0f), top, width, height),
                    font, TextAlign::LEFT, COLOR_TEXT_DISABLED);
            }
        }
    }
}

static void draw_status(Ui& ui, App& app)
{
    float height = s(ui, STATUS_HEIGHT);
    float y = (float)ui.height - height;
    platform_fill_rect(make_rect(0.0f, y, (float)ui.width, height), COLOR_WINDOW);
    platform_fill_rect(make_rect(0.0f, y, (float)ui.width, 1.0f), COLOR_BORDER);

    float font = s(ui, SMALL_FONT_SIZE);
    float x = s(ui, PADDING);
    Position start;
    Position end;
    editor_selection(app, start, end);
    int total = app.document.words;
    char text[96];
    if (editor_has_selection(app))
    {
        if (app.selected_changes != app.document.changes ||
            document_compare(app.selected_start, start) != 0 ||
            document_compare(app.selected_end, end) != 0)
        {
            app.selected_words = document_word_count(app.document, start, end);
            app.selected_start = start;
            app.selected_end = end;
            app.selected_changes = app.document.changes;
        }
        snprintf(text, sizeof(text), "%d of %d words", app.selected_words, total);
    }
    else
    {
        snprintf(text, sizeof(text), "%d word%s", total, total == 1 ? "" : "s");
    }
    platform_draw_text(text, make_rect(x, y, s(ui, 200.0f), height), font, TextAlign::LEFT,
                       COLOR_TEXT_DISABLED);
    x += s(ui, 200.0f);

    // The file's kind when it isn't RTF, left of the zoom.
    float right = (float)ui.width - s(ui, PADDING + 2.0f * STATUS_ZOOM_BUTTON + STATUS_ZOOM_VALUE);
    const char* kind = app.kind == FileKind::MARKDOWN ? "Markdown"
                       : app.kind == FileKind::TEXT   ? "Plain text"
                                                      : "";
    if (kind[0] != 0)
    {
        float width = platform_measure_text(kind, font) + s(ui, 16.0f);
        right -= width;
        platform_draw_text(kind, make_rect(right, y, width, height), font, TextAlign::CENTER,
                           COLOR_TEXT_DISABLED);
    }

    std::string message = app.status;
    if (!app.hover_link.empty())
    {
        message = "Ctrl+click to open " + app.hover_link;
    }
    if (!message.empty())
    {
        platform_push_clip(make_rect(x, y, std::max(right - x - s(ui, 10.0f), 0.0f), height));
        platform_draw_text(message.c_str(), make_rect(x, y, right - x, height), font,
                           TextAlign::LEFT, COLOR_PATTERN_ACCENT);
        platform_pop_clip();
    }

    for (const Widget& widget : ui.widgets)
    {
        if (widget.id == WidgetId::ZOOM_IN || widget.id == WidgetId::ZOOM_OUT ||
            widget.id == WidgetId::ZOOM_VALUE)
        {
            draw_widget(ui, app, widget);
        }
    }
}

static void draw_dialog_frame(Ui& ui, App& app)
{
    platform_fill_rect(make_rect(0.0f, 0.0f, (float)ui.width, (float)ui.height), COLOR_DIM);
    const Dialog& dialog = app.dialog;
    float row = s(ui, DIALOG_ROW);
    const char* title = "";
    switch (dialog.kind)
    {
        case DialogKind::PARAGRAPH:
            title = "Paragraph";
            break;
        case DialogKind::DISCARD:
            title = "Unsaved changes";
            break;
        case DialogKind::PLAIN_TEXT:
            title =
                dialog.save_kind == FileKind::MARKDOWN ? "Save as Markdown" : "Save as plain text";
            break;
        case DialogKind::LINK:
            title = dialog.editing_link ? "Edit link" : "Insert link";
            break;
        case DialogKind::MESSAGE:
            title = APP_TITLE;
            break;
        case DialogKind::NONE:
            return;
    }

    Rect panel = dialog_panel(ui, dialog_height(ui, dialog));
    float rounding = s(ui, ROUNDING);
    platform_fill_round_rect(make_rect(panel.x + s(ui, SHADOW_OFFSET),
                                       panel.y + s(ui, SHADOW_OFFSET), panel.width, panel.height),
                             rounding, COLOR_SHADOW);
    platform_fill_round_rect(panel, rounding, COLOR_PANEL);
    platform_draw_round_rect(panel, rounding, 1.0f, COLOR_BORDER);

    float x = panel.x + s(ui, PADDING);
    float y = panel.y + s(ui, PADDING);
    platform_draw_text(title, make_rect(x, y, panel.width, row), s(ui, TITLE_FONT_SIZE),
                       TextAlign::LEFT, COLOR_ACCENT);
    y += row;
    float font = s(ui, FONT_SIZE);
    if (dialog.kind == DialogKind::LINK)
    {
        const char* labels[2] = { "Text", "Address" };
        for (const char* label : labels)
        {
            platform_draw_text(label, make_rect(x, y, s(ui, 90.0f), s(ui, FIELD_HEIGHT)), font,
                               TextAlign::LEFT, COLOR_TEXT_DISABLED);
            y += row;
        }
        return;
    }
    if (dialog.kind == DialogKind::PARAGRAPH)
    {
        const char* labels[5] = { "Left indent", "Right indent", "Space after", "Line spacing",
                                  "Alignment" };
        for (const char* label : labels)
        {
            platform_draw_text(label, make_rect(x, y, s(ui, 130.0f), s(ui, FIELD_HEIGHT)), font,
                               TextAlign::LEFT, COLOR_TEXT_DISABLED);
            y += row;
        }
        return;
    }
    draw_wrapped_text(dialog.message, make_rect(x, y, panel.width - s(ui, 2.0f * PADDING), row),
                      font, COLOR_TEXT);
}

static void draw_wrapped_text(const std::string& text, Rect rect, float size, Color color)
{
    std::string line;
    std::string word;
    float y = rect.y;
    for (size_t i = 0; i <= text.size(); i++)
    {
        char c = i < text.size() ? text[i] : ' ';
        if (c != ' ')
        {
            word.push_back(c);
            continue;
        }
        std::string trial = line.empty() ? word : line + " " + word;
        if (!line.empty() && platform_measure_text(trial.c_str(), size) > rect.width)
        {
            platform_draw_text(line.c_str(), make_rect(rect.x, y, rect.width, size * 1.6f), size,
                               TextAlign::LEFT, color);
            y += size * 1.5f;
            line = word;
        }
        else
        {
            line = trial;
        }
        word.clear();
    }
    if (!line.empty())
    {
        platform_draw_text(line.c_str(), make_rect(rect.x, y, rect.width, size * 1.6f), size,
                           TextAlign::LEFT, color);
    }
}

static Color to_color(uint32_t pixel)
{
    return Color{ (uint8_t)(pixel >> 16), (uint8_t)(pixel >> 8), (uint8_t)pixel, 255 };
}

static bool hovered(const Ui& ui, const Widget& widget)
{
    if (!ui.mouse_in_window || (ui.active != WidgetId::NONE && ui.active != widget.id))
    {
        return false;
    }
    return ui.hot == widget.id && ui.hot_index == widget.index;
}

static bool pressed(const Ui& ui, const Widget& widget)
{
    return ui.active == widget.id && ui.active_index == widget.index;
}

static std::string format_size(float size)
{
    char text[16];
    snprintf(text, sizeof(text), "%g", size);
    return text;
}

static void pop_utf8(std::string& text)
{
    while (!text.empty() && ((unsigned char)text.back() & 0xC0) == 0x80)
    {
        text.pop_back();
    }
    if (!text.empty())
    {
        text.pop_back();
    }
}

// The installed fonts matching what's typed: those starting with it first, then those
// containing it, any case. All of them when nothing is typed.
static void matching_fonts(const Ui& ui, const App& app, std::vector<int>& out)
{
    out.clear();
    std::string needle;
    for (char c : ui.font_search)
    {
        needle.push_back((char)tolower((unsigned char)c));
    }
    std::vector<int> containing;
    for (int i = 0; i < (int)app.fonts.size(); i++)
    {
        std::string name;
        for (char c : app.fonts[(size_t)i])
        {
            name.push_back((char)tolower((unsigned char)c));
        }
        size_t found = name.find(needle);
        if (found == 0)
        {
            out.push_back(i);
        }
        else if (found != std::string::npos)
        {
            containing.push_back(i);
        }
    }
    out.insert(out.end(), containing.begin(), containing.end());
}

static void pick_font(Ui& ui, App& app, int index)
{
    if (index < 0 || index >= (int)app.fonts.size())
    {
        return;
    }
    CharFormat value;
    value.font = app.fonts[(size_t)index];
    close_popup(ui);
    editor_set_char_format(app, value, CHAR_FONT);
}
