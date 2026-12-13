#include "ui.hpp"

#include "log.hpp"
#include "theme.hpp"
#include "tools.hpp"
#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

// Fonts in order of preference: Matsuri's textbook font, then Segoe UI.
constexpr const char* FONT_FAMILIES[] = { "UD Digi Kyokasho NP", "Segoe UI" };
constexpr const char* APP_TITLE = "Fude";

// Layout pieces at 100% scale.
constexpr float MENU_TITLE_PADDING = 10.0f;
constexpr float MENU_ITEM_HEIGHT = 30.0f;
constexpr float MENU_WIDTH = 270.0f;
constexpr float MENU_SEPARATOR = 9.0f;
constexpr float ICON_SIZE = 24.0f;
constexpr float OPTION_GAP = 12.0f;
constexpr float OPTION_HEIGHT = 28.0f;
constexpr float SLIDER_WIDTH = 110.0f;
constexpr float SLIDER_VALUE_WIDTH = 58.0f;
constexpr float TOGGLE_PADDING = 10.0f;
constexpr float SWATCH = 16.0f;
constexpr float SWATCH_GAP = 3.0f;
// Narrower windows than this leave out the recent colours.
constexpr float RECENT_MIN_WIDTH = 1150.0f;
constexpr float COLOR_PAIR = 26.0f;
constexpr float FONT_BUTTON_WIDTH = 170.0f;
constexpr int FONT_LIST_ROWS = 14;
constexpr float FONT_ROW_HEIGHT = 26.0f;
constexpr float DIALOG_WIDTH = 380.0f;
constexpr float DIALOG_ROW = 34.0f;
constexpr float DIALOG_BUTTON_WIDTH = 100.0f;
constexpr float FIELD_WIDTH = 110.0f;
constexpr float COLOR_SQUARE_SIZE = 200.0f;
constexpr float COLOR_STRIP = 22.0f;
constexpr float HANDLE_SIZE = 8.0f;
constexpr float POINT_HANDLE_RADIUS = 5.0f;
constexpr float STATUS_ZOOM_BUTTON = 24.0f;
constexpr float STATUS_ZOOM_VALUE = 56.0f;
constexpr float GRID_MIN_ZOOM = 8.0f;
constexpr float CARET_WIDTH = 2.0f;
constexpr float SCROLLBAR_ROUNDING = 4.0f;
constexpr int PERCENT = 100;
constexpr int MAX_FIELD_LENGTH = 6;

// Brush and line sizes, and slider ranges.
constexpr float MAX_BRUSH_SIZE = 200.0f;
constexpr float MAX_LINE_WIDTH = 50.0f;
constexpr float MIN_FONT_SIZE = 6.0f;
constexpr float MAX_FONT_SIZE = 300.0f;
constexpr float MAX_ANGLE = 180.0f;

// The bitmap slots this file draws with (the canvas uses slot 0).
constexpr int CANVAS_SLOT = 0;
constexpr int SQUARE_SLOT = 1;
constexpr int HUE_SLOT = 2;
constexpr int ALPHA_SLOT = 3;

struct MenuItem
{
    const char* label;
    const char* shortcut;
    Command command;
    bool separator_before;
};

static const MenuItem FILE_MENU[] = {
    { "New...", "Ctrl+N", Command::NEW, false },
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
    { "Paste as new image", "Ctrl+Alt+V", Command::PASTE_AS_NEW, false },
    { "Select all", "Ctrl+A", Command::SELECT_ALL, true },
    { "Invert selection", "Ctrl+Shift+I", Command::INVERT_SELECTION, false },
    { "Delete", "Del", Command::DELETE_SELECTION, false },
    { "Merge object into image", "Ctrl+M", Command::MERGE_OBJECT, true },
    { "Merge all objects", "Ctrl+Shift+M", Command::MERGE_ALL, false },
    { "Bring to front", "", Command::BRING_TO_FRONT, false },
    { "Send to back", "", Command::SEND_TO_BACK, false },
};

static const MenuItem IMAGE_MENU[] = {
    { "Resize...", "Ctrl+W", Command::RESIZE, false },
    { "Canvas size...", "Ctrl+E", Command::CANVAS_SIZE, false },
    { "Crop to selection", "Ctrl+Shift+X", Command::CROP, false },
    { "Rotate right", "Ctrl+R", Command::ROTATE_RIGHT, true },
    { "Rotate left", "Ctrl+Shift+R", Command::ROTATE_LEFT, false },
    { "Rotate 180\xC2\xB0", "", Command::ROTATE_180, false },
    { "Flip horizontal", "", Command::FLIP_HORIZONTAL, false },
    { "Flip vertical", "", Command::FLIP_VERTICAL, false },
    { "Invert colours", "Ctrl+I", Command::INVERT_COLORS, true },
    { "Pixelate", "Ctrl+Shift+P", Command::PIXELATE, false },
};

static const MenuItem VIEW_MENU[] = {
    { "Zoom in", "Ctrl+Plus", Command::ZOOM_IN, false },
    { "Zoom out", "Ctrl+Minus", Command::ZOOM_OUT, false },
    { "Fit to window", "Ctrl+0", Command::ZOOM_FIT, false },
    { "Actual size", "Ctrl+1", Command::ZOOM_ACTUAL, false },
    { "Pixel grid", "Ctrl+G", Command::TOGGLE_GRID, true },
};

static const MenuItem CONTEXT_MENU[] = {
    { "Cut", "Ctrl+X", Command::CUT, false },
    { "Copy", "Ctrl+C", Command::COPY, false },
    { "Paste", "Ctrl+V", Command::PASTE, false },
    { "Delete", "Del", Command::DELETE_SELECTION, false },
    { "Crop to selection", "Ctrl+Shift+X", Command::CROP, true },
    { "Rotate right", "Ctrl+R", Command::ROTATE_RIGHT, false },
    { "Rotate left", "Ctrl+Shift+R", Command::ROTATE_LEFT, false },
    { "Flip horizontal", "", Command::FLIP_HORIZONTAL, false },
    { "Flip vertical", "", Command::FLIP_VERTICAL, false },
    { "Invert colours", "Ctrl+I", Command::INVERT_COLORS, false },
    { "Pixelate", "Ctrl+Shift+P", Command::PIXELATE, false },
    { "Merge into image", "Ctrl+M", Command::MERGE_OBJECT, true },
    { "Bring to front", "", Command::BRING_TO_FRONT, false },
    { "Send to back", "", Command::SEND_TO_BACK, false },
};

struct Menu
{
    const char* title;
    const MenuItem* items;
    int count;
};

static const Menu MENUS[] = {
    { "File", FILE_MENU, (int)(sizeof(FILE_MENU) / sizeof(FILE_MENU[0])) },
    { "Edit", EDIT_MENU, (int)(sizeof(EDIT_MENU) / sizeof(EDIT_MENU[0])) },
    { "Image", IMAGE_MENU, (int)(sizeof(IMAGE_MENU) / sizeof(IMAGE_MENU[0])) },
    { "View", VIEW_MENU, (int)(sizeof(VIEW_MENU) / sizeof(VIEW_MENU[0])) },
    { "", CONTEXT_MENU, (int)(sizeof(CONTEXT_MENU) / sizeof(CONTEXT_MENU[0])) },
};
constexpr int MENU_BAR_COUNT = 4;
constexpr int CONTEXT_MENU_INDEX = 4;

// Keyboard shortcuts with Ctrl (docs/design.md, section 8).
struct Shortcut
{
    PlatformKey key;
    char letter;
    int digit;
    bool shift;
    bool alt;
    Command command;
};

static const Shortcut SHORTCUTS[] = {
    { PlatformKey::LETTER, 'N', 0, false, false, Command::NEW },
    { PlatformKey::LETTER, 'O', 0, false, false, Command::OPEN },
    { PlatformKey::LETTER, 'S', 0, false, false, Command::SAVE },
    { PlatformKey::LETTER, 'S', 0, true, false, Command::SAVE_AS },
    { PlatformKey::LETTER, 'Z', 0, false, false, Command::UNDO },
    { PlatformKey::LETTER, 'Y', 0, false, false, Command::REDO },
    { PlatformKey::LETTER, 'Z', 0, true, false, Command::REDO },
    { PlatformKey::LETTER, 'X', 0, false, false, Command::CUT },
    { PlatformKey::LETTER, 'C', 0, false, false, Command::COPY },
    { PlatformKey::LETTER, 'V', 0, false, false, Command::PASTE },
    { PlatformKey::LETTER, 'V', 0, false, true, Command::PASTE_AS_NEW },
    { PlatformKey::LETTER, 'A', 0, false, false, Command::SELECT_ALL },
    { PlatformKey::LETTER, 'I', 0, true, false, Command::INVERT_SELECTION },
    { PlatformKey::LETTER, 'M', 0, false, false, Command::MERGE_OBJECT },
    { PlatformKey::LETTER, 'M', 0, true, false, Command::MERGE_ALL },
    { PlatformKey::LETTER, 'W', 0, false, false, Command::RESIZE },
    { PlatformKey::LETTER, 'E', 0, false, false, Command::CANVAS_SIZE },
    { PlatformKey::LETTER, 'X', 0, true, false, Command::CROP },
    { PlatformKey::LETTER, 'R', 0, false, false, Command::ROTATE_RIGHT },
    { PlatformKey::LETTER, 'R', 0, true, false, Command::ROTATE_LEFT },
    { PlatformKey::LETTER, 'I', 0, false, false, Command::INVERT_COLORS },
    { PlatformKey::LETTER, 'P', 0, true, false, Command::PIXELATE },
    { PlatformKey::LETTER, 'G', 0, false, false, Command::TOGGLE_GRID },
    { PlatformKey::PLUS, 0, 0, false, false, Command::ZOOM_IN },
    { PlatformKey::PLUS, 0, 0, true, false, Command::ZOOM_IN },
    { PlatformKey::MINUS, 0, 0, false, false, Command::ZOOM_OUT },
    { PlatformKey::PAGE_UP, 0, 0, false, false, Command::ZOOM_IN },
    { PlatformKey::PAGE_DOWN, 0, 0, false, false, Command::ZOOM_OUT },
    { PlatformKey::DIGIT, 0, 0, false, false, Command::ZOOM_FIT },
    { PlatformKey::DIGIT, 0, 1, false, false, Command::ZOOM_ACTUAL },
};

// One-letter tool keys.
struct ToolKey
{
    char letter;
    Tool tool;
};

static const ToolKey TOOL_KEYS[] = {
    { 'S', Tool::SELECT },      { 'P', Tool::PENCIL },   { 'B', Tool::BRUSH },
    { 'C', Tool::CALLIGRAPHY }, { 'A', Tool::AIRBRUSH }, { 'H', Tool::HIGHLIGHTER },
    { 'E', Tool::ERASER },      { 'G', Tool::FILL },     { 'I', Tool::PICKER },
    { 'T', Tool::TEXT },        { 'U', Tool::SHAPE },
};

static const char* TOOL_NAMES[TOOL_COUNT] = {
    "Select (S)", "Pencil (P)", "Brush (B)",  "Calligraphy (C)", "Airbrush (A)", "Highlighter (H)",
    "Eraser (E)", "Fill (G)",   "Picker (I)", "Text (T)",        "Shapes (U)",
};

static const ShapeKind SHAPE_KINDS[] = {
    ShapeKind::LINE,    ShapeKind::CURVE,   ShapeKind::RECTANGLE, ShapeKind::ROUNDED_RECTANGLE,
    ShapeKind::ELLIPSE, ShapeKind::POLYGON, ShapeKind::ARROW,
};
constexpr int SHAPE_KIND_COUNT = (int)(sizeof(SHAPE_KINDS) / sizeof(SHAPE_KINDS[0]));

// The basic palette, two rows of ten.
static const uint32_t PALETTE[20] = {
    0xFF000000, 0xFF7F7F7F, 0xFF880015, 0xFFED1C24, 0xFFFF7F27, 0xFFFFF200, 0xFF22B14C,
    0xFF00A2E8, 0xFF3F48CC, 0xFFA349A4, 0xFFFFFFFF, 0xFFC3C3C3, 0xFFB97A57, 0xFFFFAEC9,
    0xFFFFC90E, 0xFFEFE4B0, 0xFFB5E61D, 0xFF99D9EA, 0xFF7092BE, 0xFFC8BFE7,
};

static float s(const Ui& ui, float value);
static Rect make_rect(float x, float y, float width, float height);
static bool contains(Rect rect, float x, float y);
static Widget& add(Ui& ui, WidgetId id, int index, WidgetKind kind, Rect rect, int layer);
static const Widget* hit(const Ui& ui, float x, float y);
static Rect canvas_area(const Ui& ui);
static bool modal_open(const Ui& ui, const App& app);
static void layout_title(Ui& ui, App& app);
static void layout_tools(Ui& ui, App& app);
static void layout_options(Ui& ui, App& app);
static float add_slider(Ui& ui, WidgetId id, float x, const char* label, float value,
                        const char* detail);
static float add_toggle(Ui& ui, WidgetId id, int index, float x, const char* label, bool on);
static void layout_colors(Ui& ui, App& app);
static void layout_status(Ui& ui, App& app);
static void layout_menu(Ui& ui, App& app);
static void layout_font_list(Ui& ui, App& app);
static void layout_dialog(Ui& ui, App& app);
static float dialog_height(const Ui& ui, const Dialog& dialog);
static Rect dialog_panel(const Ui& ui, float height);
static void add_dialog_buttons(Ui& ui, Rect panel, const char* ok, const char* second,
                               const char* cancel);
static bool handle_mouse_down(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_mouse_move(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_mouse_up(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_key(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_dialog_key(Ui& ui, App& app, const PlatformEvent& event);
static bool handle_char(Ui& ui, App& app, uint32_t codepoint);
static void activate(Ui& ui, App& app, const Widget& widget, MouseButton button);
static void drag_widget(Ui& ui, App& app, const Widget& widget, float x, float y);
static void set_slider(App& app, WidgetId id, float value);
static float slider_value(const App& app, WidgetId id);
static void option_changed(App& app);
static void open_context_menu(Ui& ui, App& app, float x, float y);
static void close_popups(Ui& ui);
static std::string* focused_field(App& app);
static void resize_field_changed(App& app, bool width_changed);
static void hex_changed(App& app);
static void update_cursor(Ui& ui, App& app);
static void draw_background(Ui& ui);
static void draw_shippo(Rect area, float scale);
static void draw_canvas(Ui& ui, App& app);
static void draw_grid(Ui& ui, App& app);
static void draw_selection(Ui& ui, App& app);
static void draw_drag_preview(Ui& ui, App& app);
static void draw_object_marks(Ui& ui, App& app);
static void draw_caret(Ui& ui, App& app);
static void draw_canvas_handles(Ui& ui, App& app);
static void draw_scrollbars(Ui& ui, App& app);
static void draw_brush_cursor(Ui& ui, App& app);
static void draw_title(Ui& ui, App& app);
static void draw_app_icon(float x, float y, float size);
static void draw_widget(Ui& ui, App& app, const Widget& widget);
static void draw_tool_icon(Tool tool, Rect rect, Color color, float scale);
static void draw_shape_icon(ShapeKind shape, Rect rect, Color color, float scale);
static void draw_status(Ui& ui, App& app);
static void draw_dialog_backdrop(Ui& ui, App& app);
static void draw_color_dialog_parts(Ui& ui, App& app);
static void draw_wrapped_text(const std::string& text, Rect rect, float size, Color color);
static void draw_checker(Rect rect, float cell);
static Color to_color(uint32_t pixel);
static bool hovered(const Ui& ui, const Widget& widget);
static bool pressed(const Ui& ui, const Widget& widget);
static Tool tool_at(int index);
static const char* shape_name(ShapeKind shape);
static std::string format_size(int width, int height);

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
    view_fit(app.view, app.document.image);
}

void ui_layout(Ui& ui, App& app)
{
    ui.scale = platform_window_scale();
    platform_window_size(ui.width, ui.height);
    ui.widgets.clear();

    view_set_area(app.view, canvas_area(ui));
    layout_title(ui, app);
    layout_tools(ui, app);
    layout_colors(ui, app);
    layout_options(ui, app);
    layout_status(ui, app);
    if (ui.open_menu >= 0)
    {
        layout_menu(ui, app);
    }
    if (ui.font_list_open)
    {
        layout_font_list(ui, app);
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
            close_popups(ui);
            app_request_exit(app);
            return true;

        case PlatformEventType::PAINT:
            return true;

        case PlatformEventType::RESIZE:
        case PlatformEventType::SCALE_CHANGED:
            ui_layout(ui, app);
            view_clamp(app.view, app.document.image, ui.scale);
            view_invalidate(app.view);
            return true;

        case PlatformEventType::MOUSE_MOVE:
            return handle_mouse_move(ui, app, event);

        case PlatformEventType::MOUSE_LEAVE:
            ui.mouse_in_window = false;
            ui.hot = WidgetId::NONE;
            app.mouse_on_canvas = false;
            return true;

        case PlatformEventType::MOUSE_DOWN:
            ui.alt_alone = false;
            return handle_mouse_down(ui, app, event);

        case PlatformEventType::MOUSE_UP:
            return handle_mouse_up(ui, app, event);

        case PlatformEventType::MOUSE_WHEEL:
            if (ui.font_list_open)
            {
                int count = (int)app.fonts.size();
                ui.font_scroll -= (int)std::lround(event.wheel * 3.0f);
                ui.font_scroll =
                    std::clamp(ui.font_scroll, 0, std::max(0, count - FONT_LIST_ROWS));
                return true;
            }
            if (modal_open(ui, app) || !contains(app.view.area, event.x, event.y))
            {
                return false;
            }
            return tools_wheel(app, event);

        case PlatformEventType::KEY_DOWN:
            return handle_key(ui, app, event);

        case PlatformEventType::KEY_UP:
            if (event.key == PlatformKey::SPACE)
            {
                app.space_down = false;
                update_cursor(ui, app);
            }
            if (event.key == PlatformKey::ALT && ui.alt_alone)
            {
                ui.alt_alone = false;
                if (app.dialog.kind == DialogKind::NONE)
                {
                    ui.open_menu = ui.open_menu >= 0 ? -1 : 0;
                    ui.font_list_open = false;
                }
                return true;
            }
            return false;

        case PlatformEventType::CHAR:
            return handle_char(ui, app, event.codepoint);

        case PlatformEventType::FOCUS_LOST:
            tools_end_drag(app);
            app.space_down = false;
            ui.active = WidgetId::NONE;
            ui.alt_alone = false;
            return true;

        case PlatformEventType::FILE_DROPPED:
            close_popups(ui);
            if (app.dialog.kind == DialogKind::NONE)
            {
                app_open_path(app, event.path, false);
            }
            return true;

        case PlatformEventType::TIMER:
            return tools_timer(app);
    }
    return false;
}

void ui_draw(Ui& ui, App& app)
{
    ui_layout(ui, app);
    draw_background(ui);
    draw_canvas(ui, app);
    draw_title(ui, app);
    for (const Widget& widget : ui.widgets)
    {
        if (widget.layer == 0)
        {
            draw_widget(ui, app, widget);
        }
    }
    draw_status(ui, app);

    // Menus and the font list over the window.
    bool popup = ui.open_menu >= 0 || ui.font_list_open;
    if (popup)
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
        draw_dialog_backdrop(ui, app);
        for (const Widget& widget : ui.widgets)
        {
            if (widget.layer == 2)
            {
                draw_widget(ui, app, widget);
            }
        }
        if (app.dialog.kind == DialogKind::COLOR)
        {
            draw_color_dialog_parts(ui, app);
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

// The topmost widget under (x, y) on the topmost layer that is open.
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

static Rect canvas_area(const Ui& ui)
{
    float top = s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT);
    float left = s(ui, TOOL_COLUMN_WIDTH);
    float bottom = (float)ui.height - s(ui, STATUS_HEIGHT);
    return make_rect(left, top, std::max((float)ui.width - left, 1.0f),
                     std::max(bottom - top, 1.0f));
}

static bool modal_open(const Ui& ui, const App& app)
{
    return app.dialog.kind != DialogKind::NONE || ui.open_menu >= 0 || ui.font_list_open;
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
        widget.on = ui.open_menu == i;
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

    // The empty middle of the title row behaves like a normal title bar.
    platform_set_caption_area(make_rect(x, 0.0f, std::max(minimize.x - x, 0.0f), height));
    platform_set_maximize_button(app.dialog.kind == DialogKind::NONE ? maximize : Rect{});
}

static void layout_tools(Ui& ui, App& app)
{
    float size = s(ui, TOOL_BUTTON_SIZE);
    float x = (s(ui, TOOL_COLUMN_WIDTH) - size) * 0.5f;
    float y = s(ui, TITLE_HEIGHT + 8.0f);
    for (int i = 0; i < TOOL_COUNT; i++)
    {
        Widget& widget =
            add(ui, WidgetId::TOOL, i, WidgetKind::TOOL, make_rect(x, y, size, size), 0);
        widget.on = (int)app.tool == i;
        widget.label = TOOL_NAMES[i];
        y += size + s(ui, TOOL_GAP);
    }
}

static void layout_options(Ui& ui, App& app)
{
    float x = s(ui, TOOL_COLUMN_WIDTH + PADDING);
    char text[32];

    BrushSettings* brush = app_brush_settings(app, app.tool);
    if (brush != nullptr)
    {
        snprintf(text, sizeof(text), "%d px", (int)std::lround(brush->size));
        x = add_slider(ui, WidgetId::SIZE, x, "Size", slider_value(app, WidgetId::SIZE), text);
        snprintf(text, sizeof(text), "%d%%", brush->opacity);
        x = add_slider(ui, WidgetId::OPACITY, x, "Opacity", slider_value(app, WidgetId::OPACITY),
                       text);
        if (app.tool == Tool::CALLIGRAPHY)
        {
            snprintf(text, sizeof(text), "%d\xC2\xB0", (int)std::lround(brush->angle));
            x = add_slider(ui, WidgetId::ANGLE, x, "Angle", slider_value(app, WidgetId::ANGLE),
                           text);
        }
        if (app.tool != Tool::PENCIL && app.tool != Tool::AIRBRUSH)
        {
            add_toggle(ui, WidgetId::SMOOTH, 0, x, "Smooth", brush->smooth);
        }
        return;
    }

    switch (app.tool)
    {
        case Tool::SELECT:
            x = add_toggle(ui, WidgetId::SELECT_RECT, 0, x, "Rectangle", !app.lasso);
            add_toggle(ui, WidgetId::SELECT_LASSO, 0, x - s(ui, OPTION_GAP) + s(ui, 4.0f),
                       "Free-form", app.lasso);
            return;

        case Tool::FILL:
            snprintf(text, sizeof(text), "%d%%", app.fill_tolerance);
            add_slider(ui, WidgetId::TOLERANCE, x, "Tolerance",
                       slider_value(app, WidgetId::TOLERANCE), text);
            return;

        case Tool::TEXT:
        {
            float height = s(ui, OPTION_HEIGHT);
            float y = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - height) * 0.5f;
            Widget& font = add(ui, WidgetId::FONT, 0, WidgetKind::BUTTON,
                               make_rect(x, y, s(ui, FONT_BUTTON_WIDTH), height), 0);
            font.label = app.text_style.font;
            font.on = ui.font_list_open;
            x += s(ui, FONT_BUTTON_WIDTH) + s(ui, OPTION_GAP);
            snprintf(text, sizeof(text), "%d px", (int)std::lround(app.text_style.size));
            x = add_slider(ui, WidgetId::FONT_SIZE, x, "Size",
                           slider_value(app, WidgetId::FONT_SIZE), text);
            x = add_toggle(ui, WidgetId::BOLD, 0, x, "B", app.text_style.bold);
            x = add_toggle(ui, WidgetId::ITALIC, 0, x - s(ui, 8.0f), "I", app.text_style.italic);
            x = add_toggle(ui, WidgetId::UNDERLINE, 0, x - s(ui, 8.0f), "U",
                           app.text_style.underline);
            x = add_toggle(ui, WidgetId::STRIKETHROUGH, 0, x - s(ui, 8.0f), "S",
                           app.text_style.strikethrough);
            x = add_toggle(ui, WidgetId::BACKGROUND, 0, x, "Background", app.text_background);
            add_toggle(ui, WidgetId::SMOOTH, 0, x - s(ui, 8.0f), "Smooth", app.text_smooth);
            return;
        }

        case Tool::SHAPE:
        {
            float size = s(ui, OPTION_HEIGHT);
            float y = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - size) * 0.5f;
            for (int i = 0; i < SHAPE_KIND_COUNT; i++)
            {
                Widget& kind = add(ui, WidgetId::SHAPE_KIND, i, WidgetKind::TOGGLE,
                                   make_rect(x, y, size, size), 0);
                kind.on = app.shape == SHAPE_KINDS[i];
                kind.label = shape_name(SHAPE_KINDS[i]);
                x += size + s(ui, 2.0f);
            }
            x += s(ui, OPTION_GAP);
            snprintf(text, sizeof(text), "%d px", (int)std::lround(app.shape_width));
            x = add_slider(ui, WidgetId::LINE_WIDTH, x, "Width",
                           slider_value(app, WidgetId::LINE_WIDTH), text);
            x = add_toggle(ui, WidgetId::OUTLINE, 0, x, "Outline", app.shape_outline);
            x = add_toggle(ui, WidgetId::FILL, 0, x - s(ui, 8.0f), "Fill", app.shape_fill);
            add_toggle(ui, WidgetId::SMOOTH, 0, x - s(ui, 8.0f), "Smooth", app.shape_smooth);
            return;
        }

        case Tool::PICKER:
        case Tool::PENCIL:
        case Tool::BRUSH:
        case Tool::CALLIGRAPHY:
        case Tool::AIRBRUSH:
        case Tool::HIGHLIGHTER:
        case Tool::ERASER:
            return;
    }
}

static float add_slider(Ui& ui, WidgetId id, float x, const char* label, float value,
                        const char* detail)
{
    float height = s(ui, OPTION_HEIGHT);
    float y = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - height) * 0.5f;
    float label_width = platform_measure_text(label, s(ui, FONT_SIZE)) + s(ui, 8.0f);
    float right = x + label_width + s(ui, SLIDER_WIDTH + SLIDER_VALUE_WIDTH);
    if (right > ui.options_limit)
    {
        return x; // no room in a narrow window: left out rather than drawn over the colours
    }
    Widget& widget = add(ui, id, 0, WidgetKind::SLIDER,
                         make_rect(x + label_width, y, s(ui, SLIDER_WIDTH), height), 0);
    widget.label = label;
    widget.detail = detail;
    widget.value = value;
    return x + label_width + s(ui, SLIDER_WIDTH + SLIDER_VALUE_WIDTH) + s(ui, OPTION_GAP);
}

static float add_toggle(Ui& ui, WidgetId id, int index, float x, const char* label, bool on)
{
    float height = s(ui, OPTION_HEIGHT);
    float y = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - height) * 0.5f;
    float width = std::max(
        platform_measure_text(label, s(ui, FONT_SIZE)) + 2.0f * s(ui, TOGGLE_PADDING), height);
    if (x + width > ui.options_limit)
    {
        return x;
    }
    Widget& widget = add(ui, id, index, WidgetKind::TOGGLE, make_rect(x, y, width, height), 0);
    widget.label = label;
    widget.on = on;
    return x + width + s(ui, OPTION_GAP);
}

// Colours at the right end of the options bar: the colour pair, the palette, recent colours.
static void layout_colors(Ui& ui, App& app)
{
    float swatch = s(ui, SWATCH);
    float gap = s(ui, SWATCH_GAP);
    float top = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - 2.0f * swatch - gap) * 0.5f;
    float x = (float)ui.width - s(ui, PADDING);

    // Recent colours: 5 x 2, newest top-left. A narrow window leaves them out, so the
    // options keep their room.
    bool show_recent = (float)ui.width >= s(ui, RECENT_MIN_WIDTH);
    if (show_recent)
    {
        x -= 5.0f * (swatch + gap) + s(ui, OPTION_GAP);
    }
    for (int i = 0; i < 10 && show_recent; i++)
    {
        Rect rect = make_rect(x + (float)(i % 5) * (swatch + gap),
                              top + (float)(i / 5) * (swatch + gap), swatch, swatch);
        Widget& widget = add(ui, WidgetId::RECENT, i, WidgetKind::SWATCH, rect, 0);
        widget.enabled = i < (int)app.recent_colors.size();
        widget.color = widget.enabled ? app.recent_colors[(size_t)i] : 0;
    }

    x -= 10.0f * (swatch + gap);
    for (int i = 0; i < 20; i++)
    {
        Rect rect = make_rect(x + (float)(i % 10) * (swatch + gap),
                              top + (float)(i / 10) * (swatch + gap), swatch, swatch);
        Widget& widget = add(ui, WidgetId::PALETTE, i, WidgetKind::SWATCH, rect, 0);
        widget.color = PALETTE[i];
    }

    float pair = s(ui, COLOR_PAIR);
    float offset = s(ui, 10.0f);
    x -= s(ui, OPTION_GAP) + pair + offset;
    float y = s(ui, TITLE_HEIGHT) + (s(ui, OPTIONS_HEIGHT) - pair - offset) * 0.5f;
    Widget& second = add(ui, WidgetId::COLOR2, 0, WidgetKind::SWATCH,
                         make_rect(x + offset, y + offset, pair, pair), 0);
    second.color = app.color2;
    second.label = "Colour 2 (right mouse)";
    Widget& first =
        add(ui, WidgetId::COLOR1, 0, WidgetKind::SWATCH, make_rect(x, y, pair, pair), 0);
    first.color = app.color1;
    first.label = "Colour 1 (left mouse)";
    add(ui, WidgetId::SWAP_COLORS, 0, WidgetKind::CUSTOM,
        make_rect(x + pair, y - s(ui, 2.0f), offset + s(ui, 2.0f), offset + s(ui, 2.0f)), 0);
    ui.options_limit = x - s(ui, OPTION_GAP);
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

static void layout_menu(Ui& ui, App& app)
{
    const Menu& menu = MENUS[ui.open_menu];
    float x = 0.0f;
    float y = s(ui, TITLE_HEIGHT);
    if (ui.open_menu == CONTEXT_MENU_INDEX)
    {
        x = ui.context_x;
        y = ui.context_y;
    }
    else
    {
        for (const Widget& widget : ui.widgets)
        {
            if (widget.id == WidgetId::MENU_TITLE && widget.index == ui.open_menu)
            {
                x = widget.rect.x;
            }
        }
    }

    // Keep the menu inside the window.
    float total = 0.0f;
    for (int i = 0; i < menu.count; i++)
    {
        total += s(ui, MENU_ITEM_HEIGHT) +
                 (menu.items[i].separator_before ? s(ui, MENU_SEPARATOR) : 0.0f);
    }
    float width = s(ui, MENU_WIDTH);
    x = std::min(x, (float)ui.width - width - s(ui, 8.0f));
    y = std::min(y, (float)ui.height - total - s(ui, 8.0f));
    x = std::max(x, s(ui, 4.0f));
    y = std::max(y, s(ui, 4.0f));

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
        widget.on = item.command == Command::TOGGLE_GRID && app.view.show_grid;
        widget.value = item.separator_before ? 1.0f : 0.0f;
        y += s(ui, MENU_ITEM_HEIGHT);
    }
}

static void layout_font_list(Ui& ui, App& app)
{
    float x = 0.0f;
    float y = s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT);
    for (const Widget& widget : ui.widgets)
    {
        if (widget.id == WidgetId::FONT)
        {
            x = widget.rect.x;
            y = widget.rect.y + widget.rect.height + s(ui, 6.0f);
        }
    }

    int count = (int)app.fonts.size();
    int first = std::clamp(ui.font_scroll, 0, std::max(0, count - FONT_LIST_ROWS));
    int last = std::min(count, first + FONT_LIST_ROWS);
    for (int i = first; i < last; i++)
    {
        Widget& widget =
            add(ui, WidgetId::FONT_ITEM, i, WidgetKind::MENU_ITEM,
                make_rect(x, y, s(ui, FONT_BUTTON_WIDTH + 80.0f), s(ui, FONT_ROW_HEIGHT)), 1);
        widget.label = app.fonts[(size_t)i];
        widget.on = app.fonts[(size_t)i] == app.text_style.font;
        y += s(ui, FONT_ROW_HEIGHT);
    }
}

static void layout_dialog(Ui& ui, App& app)
{
    Dialog& dialog = app.dialog;
    float row = s(ui, DIALOG_ROW);
    float field_width = s(ui, FIELD_WIDTH);
    float label_width = s(ui, 110.0f);

    switch (dialog.kind)
    {
        case DialogKind::NONE:
            return;

        case DialogKind::NEW_IMAGE:
        case DialogKind::RESIZE:
        case DialogKind::CANVAS_SIZE:
        {
            Rect panel = dialog_panel(ui, dialog_height(ui, dialog));
            float x = panel.x + s(ui, PADDING);
            float y = panel.y + s(ui, PADDING) + row;

            if (dialog.kind == DialogKind::RESIZE)
            {
                Widget& percent =
                    add(ui, WidgetId::DIALOG_PERCENT, 0, WidgetKind::TOGGLE,
                        make_rect(x + label_width, y, s(ui, 90.0f), s(ui, 28.0f)), 2);
                percent.label = "Percent";
                percent.on = dialog.percent;
                Widget& pixels = add(
                    ui, WidgetId::DIALOG_PIXELS, 0, WidgetKind::TOGGLE,
                    make_rect(x + label_width + s(ui, 96.0f), y, s(ui, 90.0f), s(ui, 28.0f)), 2);
                pixels.label = "Pixels";
                pixels.on = !dialog.percent;
                y += row;
            }

            const char* unit = dialog.kind == DialogKind::RESIZE && dialog.percent ? "%" : "px";
            Widget& width = add(ui, WidgetId::DIALOG_WIDTH, 0, WidgetKind::FIELD,
                                make_rect(x + label_width, y, field_width, s(ui, 28.0f)), 2);
            width.label = dialog.width_text;
            width.detail = unit;
            width.on = dialog.focus == 0;
            y += row;
            Widget& height = add(ui, WidgetId::DIALOG_HEIGHT, 0, WidgetKind::FIELD,
                                 make_rect(x + label_width, y, field_width, s(ui, 28.0f)), 2);
            height.label = dialog.height_text;
            height.detail = unit;
            height.on = dialog.focus == 1;
            y += row;

            if (dialog.kind == DialogKind::NEW_IMAGE)
            {
                Widget& transparent =
                    add(ui, WidgetId::DIALOG_TRANSPARENT, 0, WidgetKind::TOGGLE,
                        make_rect(x + label_width, y, s(ui, 200.0f), s(ui, 28.0f)), 2);
                transparent.label = "Transparent background";
                transparent.on = dialog.transparent;
            }
            if (dialog.kind == DialogKind::RESIZE)
            {
                Widget& keep = add(ui, WidgetId::DIALOG_KEEP_ASPECT, 0, WidgetKind::TOGGLE,
                                   make_rect(x + label_width, y, s(ui, 130.0f), s(ui, 28.0f)), 2);
                keep.label = "Keep shape";
                keep.on = dialog.keep_aspect;
                Widget& smooth = add(
                    ui, WidgetId::DIALOG_SMOOTH, 0, WidgetKind::TOGGLE,
                    make_rect(x + label_width + s(ui, 136.0f), y, s(ui, 90.0f), s(ui, 28.0f)), 2);
                smooth.label = "Smooth";
                smooth.on = dialog.smooth;
            }
            if (dialog.kind == DialogKind::CANVAS_SIZE)
            {
                float cell = s(ui, 26.0f);
                for (int i = 0; i < 9; i++)
                {
                    Rect rect = make_rect(x + label_width + (float)(i % 3) * (cell + s(ui, 4.0f)),
                                          y + (float)(i / 3) * (cell + s(ui, 4.0f)), cell, cell);
                    Widget& anchor =
                        add(ui, WidgetId::DIALOG_ANCHOR, i, WidgetKind::TOGGLE, rect, 2);
                    anchor.on = dialog.anchor == i;
                }
            }
            add_dialog_buttons(ui, panel, "OK", nullptr, "Cancel");
            return;
        }

        case DialogKind::COLOR:
        {
            float square = s(ui, COLOR_SQUARE_SIZE);
            float strip = s(ui, COLOR_STRIP);
            Rect panel = dialog_panel(ui, dialog_height(ui, dialog));
            float x = panel.x + s(ui, PADDING);
            float y = panel.y + s(ui, PADDING) + row;
            add(ui, WidgetId::COLOR_SQUARE, 0, WidgetKind::CUSTOM, make_rect(x, y, square, square),
                2);
            add(ui, WidgetId::COLOR_HUE, 0, WidgetKind::CUSTOM,
                make_rect(x + square + s(ui, 12.0f), y, strip, square), 2);
            add(ui, WidgetId::COLOR_ALPHA, 0, WidgetKind::CUSTOM,
                make_rect(x, y + square + s(ui, 12.0f), square, strip), 2);
            float side_x = x + square + strip + s(ui, 26.0f);
            add(ui, WidgetId::COLOR_PREVIEW, 0, WidgetKind::CUSTOM,
                make_rect(side_x, y, s(ui, 90.0f), s(ui, 60.0f)), 2);
            Widget& hex = add(ui, WidgetId::COLOR_HEX, 0, WidgetKind::FIELD,
                              make_rect(side_x, y + s(ui, 92.0f), s(ui, 90.0f), s(ui, 28.0f)), 2);
            hex.label = dialog.hex_text;
            hex.detail = "#";
            hex.on = true;
            add_dialog_buttons(ui, panel, "OK", nullptr, "Cancel");
            return;
        }

        case DialogKind::DISCARD:
        case DialogKind::SAVE_LOSSY:
        case DialogKind::MESSAGE:
        {
            Rect panel = dialog_panel(ui, dialog_height(ui, dialog));
            if (dialog.kind == DialogKind::DISCARD)
            {
                add_dialog_buttons(ui, panel, "Save", "Don't save", "Cancel");
            }
            else if (dialog.kind == DialogKind::SAVE_LOSSY)
            {
                add_dialog_buttons(ui, panel, "Save", "Save as...", "Cancel");
            }
            else
            {
                add_dialog_buttons(ui, panel, "OK", nullptr, nullptr);
            }
            return;
        }
    }
}

// Title row, the content rows, the button row, padding.
static float dialog_height(const Ui& ui, const Dialog& dialog)
{
    float row = s(ui, DIALOG_ROW);
    float padding = s(ui, 2.0f * PADDING + 8.0f);
    switch (dialog.kind)
    {
        case DialogKind::NEW_IMAGE:
            return 5.0f * row + padding;
        case DialogKind::RESIZE:
            return 6.0f * row + padding;
        case DialogKind::CANVAS_SIZE:
            return 7.0f * row + s(ui, 30.0f) + padding;
        case DialogKind::COLOR:
            return 2.0f * row + s(ui, COLOR_SQUARE_SIZE + COLOR_STRIP + 12.0f) + padding;
        case DialogKind::DISCARD:
        case DialogKind::SAVE_LOSSY:
        case DialogKind::MESSAGE:
            return 4.0f * row + padding; // room for two lines of message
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

    // A popup closes when clicking anywhere outside it.
    if ((ui.open_menu >= 0 || ui.font_list_open) && (widget == nullptr || widget->layer != 1))
    {
        bool on_menu_title = widget != nullptr && widget->id == WidgetId::MENU_TITLE;
        bool on_font_button = widget != nullptr && widget->id == WidgetId::FONT;
        close_popups(ui);
        if (!on_menu_title && !on_font_button)
        {
            return true;
        }
        ui_layout(ui, app);
        widget = hit(ui, event.x, event.y);
        if (widget != nullptr && widget->id == WidgetId::FONT)
        {
            return true;
        }
    }

    if (app.dialog.kind != DialogKind::NONE && (widget == nullptr || widget->layer != 2))
    {
        return false;
    }

    if (widget != nullptr)
    {
        ui.active = widget->id;
        ui.active_index = widget->index;
        ui.active_button = event.button;
        if (widget->kind == WidgetKind::SLIDER || widget->id == WidgetId::COLOR_SQUARE ||
            widget->id == WidgetId::COLOR_HUE || widget->id == WidgetId::COLOR_ALPHA)
        {
            drag_widget(ui, app, *widget, event.x, event.y);
        }
        if (widget->id == WidgetId::MENU_TITLE)
        {
            ui.open_menu = ui.open_menu == widget->index ? -1 : widget->index;
            ui.active = WidgetId::NONE;
        }
        if (widget->id == WidgetId::DIALOG_WIDTH || widget->id == WidgetId::DIALOG_HEIGHT)
        {
            app.dialog.focus = widget->id == WidgetId::DIALOG_WIDTH ? 0 : 1;
        }
        return true;
    }

    if (!contains(app.view.area, event.x, event.y))
    {
        return false;
    }

    // Right-click with the select tool on a selection or an object: its menu.
    if (event.button == MouseButton::RIGHT && app.tool == Tool::SELECT &&
        app.drag.kind == DragKind::NONE)
    {
        Point p = view_to_image(app.view, event.x, event.y);
        int under = document_object_at(app.document, p, 4.0f * ui.scale / app.view.zoom);
        if (under >= 0)
        {
            app.document.selected_object = under;
            document_clear_selection(app.document);
        }
        open_context_menu(ui, app, event.x, event.y);
        return true;
    }
    return tools_mouse_down(app, event);
}

static bool handle_mouse_move(Ui& ui, App& app, const PlatformEvent& event)
{
    ui.mouse_x = event.x;
    ui.mouse_y = event.y;
    ui.mouse_in_window = true;

    if (ui.active != WidgetId::NONE)
    {
        for (const Widget& widget : ui.widgets)
        {
            if (widget.id == ui.active && widget.index == ui.active_index)
            {
                drag_widget(ui, app, widget, event.x, event.y);
                break;
            }
        }
        return true;
    }

    WidgetId old_hot = ui.hot;
    int old_index = ui.hot_index;
    const Widget* widget = hit(ui, event.x, event.y);
    ui.hot = widget != nullptr ? widget->id : WidgetId::NONE;
    ui.hot_index = widget != nullptr ? widget->index : 0;

    // Moving across the menu bar with a menu open switches menus.
    if (widget != nullptr && widget->id == WidgetId::MENU_TITLE && ui.open_menu >= 0 &&
        ui.open_menu < MENU_BAR_COUNT && ui.open_menu != widget->index)
    {
        ui.open_menu = widget->index;
    }

    bool redraw = old_hot != ui.hot || old_index != ui.hot_index;
    bool on_canvas =
        widget == nullptr && !modal_open(ui, app) && contains(app.view.area, event.x, event.y);
    if (app.drag.kind != DragKind::NONE || app.polygon_open)
    {
        on_canvas = true;
    }
    bool was_on_canvas = app.mouse_on_canvas;
    app.mouse_on_canvas = on_canvas;

    if (on_canvas)
    {
        if (tools_mouse_move(app, event))
        {
            redraw = true;
        }
        Point p = view_to_image(app.view, event.x, event.y);
        int under = app.tool == Tool::SELECT
                        ? document_object_at(app.document, p, 4.0f * ui.scale / app.view.zoom)
                        : -1;
        if (under != ui.hovered_object)
        {
            ui.hovered_object = under;
            redraw = true;
        }
    }
    update_cursor(ui, app);
    return redraw || was_on_canvas != on_canvas;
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
        if (widget != nullptr && widget->id == id && widget->index == index &&
            widget->kind != WidgetKind::SLIDER)
        {
            Widget copy = *widget;
            activate(ui, app, copy, event.button);
        }
        return true;
    }

    bool redraw = tools_mouse_up(app, event);
    update_cursor(ui, app);
    return redraw;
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
        return handle_dialog_key(ui, app, event);
    }

    if (ui.open_menu >= 0 || ui.font_list_open)
    {
        if (event.key == PlatformKey::ESCAPE)
        {
            close_popups(ui);
            return true;
        }
        if (event.key == PlatformKey::LEFT || event.key == PlatformKey::RIGHT)
        {
            if (ui.open_menu >= 0 && ui.open_menu < MENU_BAR_COUNT)
            {
                int step = event.key == PlatformKey::LEFT ? MENU_BAR_COUNT - 1 : 1;
                ui.open_menu = (ui.open_menu + step) % MENU_BAR_COUNT;
            }
            return true;
        }
        close_popups(ui);
    }

    if (tools_key(app, event))
    {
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
        return false;
    }

    switch (event.key)
    {
        case PlatformKey::LETTER:
            if (event.alt)
            {
                // Alt+F, Alt+E, Alt+I, Alt+V open the menus.
                constexpr char MENU_LETTERS[MENU_BAR_COUNT] = { 'F', 'E', 'I', 'V' };
                for (int i = 0; i < MENU_BAR_COUNT; i++)
                {
                    if (event.letter == MENU_LETTERS[i])
                    {
                        ui.open_menu = i;
                        return true;
                    }
                }
                return false;
            }
            if (event.letter == 'X')
            {
                std::swap(app.color1, app.color2);
                return true;
            }
            for (const ToolKey& tool_key : TOOL_KEYS)
            {
                if (tool_key.letter == event.letter)
                {
                    // Pressing a tool's key again switches between its variants.
                    if (app.tool == tool_key.tool && tool_key.tool == Tool::SELECT)
                    {
                        app.lasso = !app.lasso;
                    }
                    app_select_tool(app, tool_key.tool);
                    update_cursor(ui, app);
                    return true;
                }
            }
            return false;

        case PlatformKey::LEFT_BRACKET:
        case PlatformKey::RIGHT_BRACKET:
        {
            bool bigger = event.key == PlatformKey::RIGHT_BRACKET;
            BrushSettings* brush = app_brush_settings(app, app.tool);
            if (brush != nullptr)
            {
                float step = std::max(1.0f, std::round(brush->size * 0.15f));
                brush->size =
                    std::clamp(brush->size + (bigger ? step : -step), 1.0f, MAX_BRUSH_SIZE);
            }
            else if (app.tool == Tool::SHAPE)
            {
                app.shape_width =
                    std::clamp(app.shape_width + (bigger ? 1.0f : -1.0f), 1.0f, MAX_LINE_WIDTH);
                option_changed(app);
            }
            return true;
        }

        case PlatformKey::DELETE_KEY:
            app_run_command(app, Command::DELETE_SELECTION);
            return true;

        case PlatformKey::SPACE:
            app.space_down = true;
            update_cursor(ui, app);
            return true;

        case PlatformKey::F12:
            app_run_command(app, Command::SAVE_AS);
            return true;

        case PlatformKey::OTHER:
        case PlatformKey::ENTER:
        case PlatformKey::ESCAPE:
        case PlatformKey::BACKSPACE:
        case PlatformKey::TAB:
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
        case PlatformKey::F4:
        case PlatformKey::F11:
        case PlatformKey::ALT:
        case PlatformKey::DIGIT:
            return false;
    }
    return false;
}

static bool handle_dialog_key(Ui& ui, App& app, const PlatformEvent& event)
{
    Dialog& dialog = app.dialog;
    switch (event.key)
    {
        case PlatformKey::ESCAPE:
            app.dialog = Dialog{};
            return true;

        case PlatformKey::ENTER:
        {
            Widget ok;
            ok.id = WidgetId::DIALOG_OK;
            activate(ui, app, ok, MouseButton::LEFT);
            return true;
        }

        case PlatformKey::TAB:
            if (dialog.kind == DialogKind::NEW_IMAGE || dialog.kind == DialogKind::RESIZE ||
                dialog.kind == DialogKind::CANVAS_SIZE)
            {
                dialog.focus = dialog.focus == 0 ? 1 : 0;
            }
            return true;

        case PlatformKey::BACKSPACE:
        {
            std::string* field = focused_field(app);
            if (field != nullptr && !field->empty())
            {
                field->pop_back();
                if (dialog.kind == DialogKind::RESIZE)
                {
                    resize_field_changed(app, dialog.focus == 0);
                }
                if (dialog.kind == DialogKind::COLOR)
                {
                    hex_changed(app);
                }
            }
            return true;
        }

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
        case PlatformKey::F4:
        case PlatformKey::F11:
        case PlatformKey::F12:
        case PlatformKey::ALT:
        case PlatformKey::LETTER:
        case PlatformKey::DIGIT:
            return false;
    }
    return false;
}

static bool handle_char(Ui& ui, App& app, uint32_t codepoint)
{
    (void)ui;
    Dialog& dialog = app.dialog;
    if (dialog.kind != DialogKind::NONE)
    {
        std::string* field = focused_field(app);
        if (field == nullptr || field->size() >= MAX_FIELD_LENGTH)
        {
            return false;
        }
        bool digit = codepoint >= '0' && codepoint <= '9';
        bool hex_letter =
            (codepoint >= 'a' && codepoint <= 'f') || (codepoint >= 'A' && codepoint <= 'F');
        if (dialog.kind == DialogKind::COLOR)
        {
            if (!digit && !hex_letter)
            {
                return false;
            }
            field->push_back((char)toupper((int)codepoint));
            hex_changed(app);
            return true;
        }
        if (!digit)
        {
            return false;
        }
        field->push_back((char)codepoint);
        if (dialog.kind == DialogKind::RESIZE)
        {
            resize_field_changed(app, dialog.focus == 0);
        }
        return true;
    }
    return tools_char(app, codepoint);
}

static void activate(Ui& ui, App& app, const Widget& widget, MouseButton button)
{
    Dialog& dialog = app.dialog;
    switch (widget.id)
    {
        case WidgetId::NONE:
        case WidgetId::MENU_TITLE:
        case WidgetId::SIZE:
        case WidgetId::OPACITY:
        case WidgetId::ANGLE:
        case WidgetId::TOLERANCE:
        case WidgetId::LINE_WIDTH:
        case WidgetId::FONT_SIZE:
        case WidgetId::COLOR_SQUARE:
        case WidgetId::COLOR_HUE:
        case WidgetId::COLOR_ALPHA:
        case WidgetId::COLOR_PREVIEW:
        case WidgetId::DIALOG_WIDTH:
        case WidgetId::DIALOG_HEIGHT:
        case WidgetId::COLOR_HEX:
            return;

        case WidgetId::MENU_ITEM:
        {
            const Menu& menu = MENUS[ui.open_menu];
            Command command = menu.items[widget.index].command;
            close_popups(ui);
            if (widget.enabled)
            {
                app_run_command(app, command);
            }
            return;
        }

        case WidgetId::MINIMIZE:
            platform_minimize_window();
            return;
        case WidgetId::MAXIMIZE:
            platform_toggle_maximize();
            return;
        case WidgetId::CLOSE:
            app_request_exit(app);
            return;

        case WidgetId::TOOL:
            app_select_tool(app, tool_at(widget.index));
            return;

        case WidgetId::SMOOTH:
        {
            BrushSettings* brush = app_brush_settings(app, app.tool);
            if (brush != nullptr)
            {
                brush->smooth = !brush->smooth;
            }
            else if (app.tool == Tool::TEXT)
            {
                app.text_smooth = !app.text_smooth;
                option_changed(app);
            }
            else if (app.tool == Tool::SHAPE)
            {
                app.shape_smooth = !app.shape_smooth;
                option_changed(app);
            }
            return;
        }

        case WidgetId::SELECT_RECT:
            app.lasso = false;
            return;
        case WidgetId::SELECT_LASSO:
            app.lasso = true;
            return;

        case WidgetId::SHAPE_KIND:
            tools_finish_all(app);
            app.shape = SHAPE_KINDS[widget.index];
            option_changed(app);
            return;

        case WidgetId::OUTLINE:
            app.shape_outline = !app.shape_outline;
            if (!app.shape_outline)
            {
                app.shape_fill = true;
            }
            option_changed(app);
            return;
        case WidgetId::FILL:
            app.shape_fill = !app.shape_fill;
            if (!app.shape_fill)
            {
                app.shape_outline = true;
            }
            option_changed(app);
            return;

        case WidgetId::FONT:
            ui.font_list_open = !ui.font_list_open;
            if (ui.font_list_open)
            {
                // Open the list at the current font.
                auto found = std::find(app.fonts.begin(), app.fonts.end(), app.text_style.font);
                int index = found == app.fonts.end() ? 0 : (int)(found - app.fonts.begin());
                ui.font_scroll = std::max(0, index - FONT_LIST_ROWS / 2);
            }
            return;
        case WidgetId::FONT_ITEM:
            app.text_style.font = app.fonts[(size_t)widget.index];
            ui.font_list_open = false;
            option_changed(app);
            return;

        case WidgetId::BOLD:
            app.text_style.bold = !app.text_style.bold;
            option_changed(app);
            return;
        case WidgetId::ITALIC:
            app.text_style.italic = !app.text_style.italic;
            option_changed(app);
            return;
        case WidgetId::UNDERLINE:
            app.text_style.underline = !app.text_style.underline;
            option_changed(app);
            return;
        case WidgetId::STRIKETHROUGH:
            app.text_style.strikethrough = !app.text_style.strikethrough;
            option_changed(app);
            return;
        case WidgetId::BACKGROUND:
            app.text_background = !app.text_background;
            option_changed(app);
            return;

        case WidgetId::COLOR1:
            app_edit_color(app, 1);
            return;
        case WidgetId::COLOR2:
            app_edit_color(app, 2);
            return;
        case WidgetId::SWAP_COLORS:
            std::swap(app.color1, app.color2);
            return;

        case WidgetId::PALETTE:
        case WidgetId::RECENT:
        {
            if (!widget.enabled)
            {
                return;
            }
            int slot = button == MouseButton::RIGHT ? 2 : 1;
            app_set_color(app, slot, widget.color);
            tools_recolor_selection(app, slot, widget.color);
            return;
        }

        case WidgetId::ZOOM_OUT:
            app_run_command(app, Command::ZOOM_OUT);
            return;
        case WidgetId::ZOOM_IN:
            app_run_command(app, Command::ZOOM_IN);
            return;
        case WidgetId::ZOOM_VALUE:
            app_run_command(app, app.view.zoom == 1.0f ? Command::ZOOM_FIT : Command::ZOOM_ACTUAL);
            return;

        case WidgetId::DIALOG_OK:
            switch (dialog.kind)
            {
                case DialogKind::DISCARD:
                    app_finish_discard(app, true);
                    return;
                case DialogKind::SAVE_LOSSY:
                    app.dialog = Dialog{};
                    app.lossy_confirmed = true;
                    app_save(app, false);
                    return;
                case DialogKind::NEW_IMAGE:
                case DialogKind::RESIZE:
                case DialogKind::CANVAS_SIZE:
                    if (!app_apply_dialog(app))
                    {
                        app.status = "Sizes are whole numbers from 1 to 16384.";
                    }
                    return;
                case DialogKind::COLOR:
                case DialogKind::MESSAGE:
                case DialogKind::NONE:
                    app_apply_dialog(app);
                    return;
            }
            return;

        case WidgetId::DIALOG_SECOND:
            if (dialog.kind == DialogKind::DISCARD)
            {
                app_finish_discard(app, false);
            }
            else if (dialog.kind == DialogKind::SAVE_LOSSY)
            {
                app.dialog = Dialog{};
                app_save(app, true);
            }
            return;

        case WidgetId::DIALOG_CANCEL:
            app.dialog = Dialog{};
            return;

        case WidgetId::DIALOG_TRANSPARENT:
            dialog.transparent = !dialog.transparent;
            return;

        case WidgetId::DIALOG_PERCENT:
        case WidgetId::DIALOG_PIXELS:
        {
            bool percent = widget.id == WidgetId::DIALOG_PERCENT;
            if (percent != dialog.percent)
            {
                dialog.percent = percent;
                const Image& image = app.document.image;
                dialog.width_text = percent ? "100" : std::to_string(image.width);
                dialog.height_text = percent ? "100" : std::to_string(image.height);
            }
            return;
        }

        case WidgetId::DIALOG_KEEP_ASPECT:
            dialog.keep_aspect = !dialog.keep_aspect;
            if (dialog.keep_aspect)
            {
                resize_field_changed(app, true);
            }
            return;
        case WidgetId::DIALOG_SMOOTH:
            dialog.smooth = !dialog.smooth;
            return;
        case WidgetId::DIALOG_ANCHOR:
            dialog.anchor = widget.index;
            return;
    }
}

// Sliders and the colour dialog's square and strips follow the mouse while pressed.
static void drag_widget(Ui& ui, App& app, const Widget& widget, float x, float y)
{
    (void)ui;
    Rect rect = widget.rect;
    float tx = std::clamp((x - rect.x) / std::max(rect.width, 1.0f), 0.0f, 1.0f);
    float ty = std::clamp((y - rect.y) / std::max(rect.height, 1.0f), 0.0f, 1.0f);
    Dialog& dialog = app.dialog;

    // Setting the colour from the dialog refreshes the hex text, but keeps the exact hue,
    // saturation and value the mouse chose (they don't survive rounding to bytes).
    if (widget.id == WidgetId::COLOR_SQUARE || widget.id == WidgetId::COLOR_HUE)
    {
        float hue = widget.id == WidgetId::COLOR_HUE ? ty * 359.9f : dialog.hue;
        float saturation = widget.id == WidgetId::COLOR_SQUARE ? tx : dialog.saturation;
        float value = widget.id == WidgetId::COLOR_SQUARE ? 1.0f - ty : dialog.value;
        dialog.hue = hue;
        dialog.saturation = saturation;
        dialog.value = value;
        int alpha = dialog.alpha;
        app_set_dialog_color(dialog, app_dialog_color(dialog));
        dialog.hue = hue;
        dialog.saturation = saturation;
        dialog.value = value;
        dialog.alpha = alpha;
        return;
    }
    if (widget.id == WidgetId::COLOR_ALPHA)
    {
        dialog.alpha = (int)std::lround(tx * 255.0f);
        return;
    }

    if (widget.kind == WidgetKind::SLIDER)
    {
        set_slider(app, widget.id, tx);
    }
}

// Sliders for sizes use a square curve, so small sizes get most of the track.
static void set_slider(App& app, WidgetId id, float value)
{
    BrushSettings* brush = app_brush_settings(app, app.tool);
    if (id == WidgetId::SIZE && brush != nullptr)
    {
        brush->size = std::round(1.0f + value * value * (MAX_BRUSH_SIZE - 1.0f));
    }
    else if (id == WidgetId::OPACITY && brush != nullptr)
    {
        brush->opacity = std::max(1, (int)std::lround(value * PERCENT));
    }
    else if (id == WidgetId::ANGLE && brush != nullptr)
    {
        brush->angle = std::round(value * MAX_ANGLE);
    }
    else if (id == WidgetId::TOLERANCE)
    {
        app.fill_tolerance = (int)std::lround(value * PERCENT);
    }
    else if (id == WidgetId::LINE_WIDTH)
    {
        app.shape_width = std::round(1.0f + value * value * (MAX_LINE_WIDTH - 1.0f));
        option_changed(app);
    }
    else if (id == WidgetId::FONT_SIZE)
    {
        app.text_style.size =
            std::round(MIN_FONT_SIZE + value * value * (MAX_FONT_SIZE - MIN_FONT_SIZE));
        option_changed(app);
    }
}

static float slider_value(const App& app, WidgetId id)
{
    const BrushSettings* brush = app_brush_settings((App&)app, app.tool);
    if (id == WidgetId::SIZE && brush != nullptr)
    {
        return std::sqrt((brush->size - 1.0f) / (MAX_BRUSH_SIZE - 1.0f));
    }
    if (id == WidgetId::OPACITY && brush != nullptr)
    {
        return (float)brush->opacity / PERCENT;
    }
    if (id == WidgetId::ANGLE && brush != nullptr)
    {
        return brush->angle / MAX_ANGLE;
    }
    if (id == WidgetId::TOLERANCE)
    {
        return (float)app.fill_tolerance / PERCENT;
    }
    if (id == WidgetId::LINE_WIDTH)
    {
        return std::sqrt((app.shape_width - 1.0f) / (MAX_LINE_WIDTH - 1.0f));
    }
    if (id == WidgetId::FONT_SIZE)
    {
        return std::sqrt((app.text_style.size - MIN_FONT_SIZE) / (MAX_FONT_SIZE - MIN_FONT_SIZE));
    }
    return 0.0f;
}

// An option changed while an object of that kind is selected: it changes too.
static void option_changed(App& app)
{
    int index = app.document.selected_object;
    if (index < 0 || index >= (int)app.document.objects.size())
    {
        return;
    }
    ObjectKind kind = app.document.objects[(size_t)index].kind;
    if ((app.tool == Tool::SHAPE && kind == ObjectKind::SHAPE) ||
        (app.tool == Tool::TEXT && kind == ObjectKind::TEXT))
    {
        tools_apply_options(app);
    }
}

static void open_context_menu(Ui& ui, App& app, float x, float y)
{
    (void)app;
    ui.open_menu = CONTEXT_MENU_INDEX;
    ui.context_x = x;
    ui.context_y = y;
}

static void close_popups(Ui& ui)
{
    ui.open_menu = -1;
    ui.font_list_open = false;
}

static std::string* focused_field(App& app)
{
    Dialog& dialog = app.dialog;
    switch (dialog.kind)
    {
        case DialogKind::NEW_IMAGE:
        case DialogKind::RESIZE:
        case DialogKind::CANVAS_SIZE:
            return dialog.focus == 0 ? &dialog.width_text : &dialog.height_text;
        case DialogKind::COLOR:
            return &dialog.hex_text;
        case DialogKind::NONE:
        case DialogKind::DISCARD:
        case DialogKind::SAVE_LOSSY:
        case DialogKind::MESSAGE:
            return nullptr;
    }
    return nullptr;
}

// With "Keep shape" on, typing one side of the size fills in the other.
static void resize_field_changed(App& app, bool width_changed)
{
    Dialog& dialog = app.dialog;
    if (!dialog.keep_aspect)
    {
        return;
    }
    const Image& image = app.document.image;
    std::string& from = width_changed ? dialog.width_text : dialog.height_text;
    std::string& to = width_changed ? dialog.height_text : dialog.width_text;
    int value = atoi(from.c_str());
    if (value <= 0)
    {
        return;
    }
    if (dialog.percent)
    {
        to = from;
        return;
    }
    double ratio =
        width_changed ? (double)image.height / image.width : (double)image.width / image.height;
    to = std::to_string(std::max(1L, std::lround(value * ratio)));
}

static void hex_changed(App& app)
{
    Dialog& dialog = app.dialog;
    if (dialog.hex_text.size() != 6)
    {
        return;
    }
    uint32_t rgb = (uint32_t)strtoul(dialog.hex_text.c_str(), nullptr, 16);
    int alpha = dialog.alpha;
    std::string text = dialog.hex_text;
    app_set_dialog_color(dialog, 0xFF000000 | rgb);
    dialog.alpha = alpha;
    dialog.hex_text = text;
}

static void update_cursor(Ui& ui, App& app)
{
    if (!ui.mouse_in_window)
    {
        return;
    }
    const Widget* widget = hit(ui, ui.mouse_x, ui.mouse_y);
    bool on_canvas = widget == nullptr && !modal_open(ui, app) &&
                     contains(app.view.area, ui.mouse_x, ui.mouse_y);
    if (app.drag.kind != DragKind::NONE)
    {
        on_canvas = true;
    }
    if (!on_canvas)
    {
        platform_set_cursor(PlatformCursor::ARROW);
        return;
    }

    PlatformCursor cursor = tools_cursor(app, ui.mouse_x, ui.mouse_y);
    // Small brushes are hard to see as an outline: show a cross instead.
    BrushSettings* brush = app_brush_settings(app, app.tool);
    if (cursor == PlatformCursor::NONE && brush != nullptr &&
        brush->size * app.view.zoom < 6.0f * ui.scale)
    {
        cursor = PlatformCursor::CROSS;
    }
    platform_set_cursor(cursor);
}

static void draw_background(Ui& ui)
{
    platform_fill_rect(make_rect(0.0f, 0.0f, (float)ui.width, s(ui, TITLE_HEIGHT)),
                       COLOR_TITLE_BAR);
    platform_fill_rect(
        make_rect(0.0f, s(ui, TITLE_HEIGHT), (float)ui.width, s(ui, OPTIONS_HEIGHT)),
        COLOR_WINDOW);
    platform_fill_rect(make_rect(0.0f, s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT),
                                 s(ui, TOOL_COLUMN_WIDTH), (float)ui.height),
                       COLOR_WINDOW);
    platform_fill_rect(
        make_rect(0.0f, s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT) - 1.0f, (float)ui.width, 1.0f),
        COLOR_BORDER);
    platform_fill_rect(make_rect(s(ui, TOOL_COLUMN_WIDTH) - 1.0f,
                                 s(ui, TITLE_HEIGHT + OPTIONS_HEIGHT), 1.0f, (float)ui.height),
                       COLOR_BORDER);
}

// Matsuri's shippo pattern behind the image (dev-standards themes/matsuri.md).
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

static void draw_canvas(Ui& ui, App& app)
{
    Rect area = app.view.area;
    platform_fill_rect(area, COLOR_VIEWER);
    draw_shippo(area, ui.scale);

    platform_push_clip(area);
    Rect image = view_image_rect(app.view, app.document.image);
    platform_fill_rect(make_rect(image.x + s(ui, SHADOW_OFFSET), image.y + s(ui, SHADOW_OFFSET),
                                 image.width, image.height),
                       COLOR_SHADOW);

    View& view = app.view;
    if (!view.screen.empty())
    {
        platform_draw_pixels(CANVAS_SLOT, view.screen.data(), view.screen_rect.width,
                             view.screen_rect.height, view.screen_changed,
                             (float)view.screen_rect.x, (float)view.screen_rect.y);
        view.screen_changed = PixelRect{};
    }

    draw_grid(ui, app);
    draw_selection(ui, app);
    draw_object_marks(ui, app);
    draw_drag_preview(ui, app);
    draw_caret(ui, app);
    draw_canvas_handles(ui, app);
    draw_scrollbars(ui, app);
    draw_brush_cursor(ui, app);
    platform_pop_clip();
}

static void draw_grid(Ui& ui, App& app)
{
    const View& view = app.view;
    if (!view.show_grid || view.zoom < GRID_MIN_ZOOM)
    {
        return;
    }
    (void)ui;
    Rect image = view_image_rect(view, app.document.image);
    Rect area = view.area;
    float left = std::max(image.x, area.x);
    float right = std::min(image.x + image.width, area.x + area.width);
    float top = std::max(image.y, area.y);
    float bottom = std::min(image.y + image.height, area.y + area.height);
    int first_x = (int)std::ceil((left - image.x) / view.zoom);
    int last_x = (int)std::floor((right - image.x) / view.zoom);
    for (int x = first_x; x <= last_x; x++)
    {
        float sx = std::round(image.x + (float)x * view.zoom) + 0.5f;
        platform_draw_line(sx, top, sx, bottom, 1.0f, COLOR_GRID);
    }
    int first_y = (int)std::ceil((top - image.y) / view.zoom);
    int last_y = (int)std::floor((bottom - image.y) / view.zoom);
    for (int y = first_y; y <= last_y; y++)
    {
        float sy = std::round(image.y + (float)y * view.zoom) + 0.5f;
        platform_draw_line(left, sy, right, sy, 1.0f, COLOR_GRID);
    }
}

// The selection's edge: a dark line with light dashes over it, readable on any picture.
static void draw_selection(Ui& ui, App& app)
{
    (void)ui;
    const std::vector<Point>& segments = document_selection_edges(app.document);
    for (size_t i = 0; i + 1 < segments.size(); i += 2)
    {
        float x1 = 0.0f;
        float y1 = 0.0f;
        float x2 = 0.0f;
        float y2 = 0.0f;
        view_to_screen(app.view, segments[i], x1, y1);
        view_to_screen(app.view, segments[i + 1], x2, y2);
        x1 = std::round(x1) + 0.5f;
        y1 = std::round(y1) + 0.5f;
        x2 = std::round(x2) + 0.5f;
        y2 = std::round(y2) + 0.5f;
        platform_draw_line(x1, y1, x2, y2, 1.0f, COLOR_BLACK);
        platform_draw_dashed_line(x1, y1, x2, y2, 1.0f, COLOR_WHITE);
    }
}

static void draw_drag_preview(Ui& ui, App& app)
{
    const Drag& drag = app.drag;
    switch (drag.kind)
    {
        case DragKind::SELECT_RECT:
        {
            float x1 = 0.0f;
            float y1 = 0.0f;
            float x2 = 0.0f;
            float y2 = 0.0f;
            Point a = { std::floor(std::min(drag.start.x, drag.last.x)),
                        std::floor(std::min(drag.start.y, drag.last.y)) };
            Point b = { std::ceil(std::max(drag.start.x, drag.last.x)),
                        std::ceil(std::max(drag.start.y, drag.last.y)) };
            view_to_screen(app.view, a, x1, y1);
            view_to_screen(app.view, b, x2, y2);
            Point corners[4] = { { x1, y1 }, { x2, y1 }, { x2, y2 }, { x1, y2 } };
            for (int i = 0; i < 4; i++)
            {
                Point p = corners[i];
                Point q = corners[(i + 1) % 4];
                platform_draw_line(p.x, p.y, q.x, q.y, 1.0f, COLOR_BLACK);
                platform_draw_dashed_line(p.x, p.y, q.x, q.y, 1.0f, COLOR_WHITE);
            }
            return;
        }

        case DragKind::SELECT_LASSO:
        {
            std::vector<Point> points;
            for (const Point& point : drag.lasso)
            {
                Point screen;
                view_to_screen(app.view, point, screen.x, screen.y);
                points.push_back(screen);
            }
            platform_draw_polyline(points.data(), (int)points.size(), 1.0f, false, COLOR_BLACK);
            return;
        }

        case DragKind::CANVAS_RESIZE:
        {
            const Image& image = app.document.image;
            float width = (float)image.width;
            float height = (float)image.height;
            if (drag.handle == 0 || drag.handle == 2)
            {
                width = std::max(1.0f, std::round(drag.last.x));
            }
            if (drag.handle == 1 || drag.handle == 2)
            {
                height = std::max(1.0f, std::round(drag.last.y));
            }
            float x1 = 0.0f;
            float y1 = 0.0f;
            float x2 = 0.0f;
            float y2 = 0.0f;
            view_to_screen(app.view, Point{ 0.0f, 0.0f }, x1, y1);
            view_to_screen(app.view, Point{ width, height }, x2, y2);
            Point corners[4] = { { x1, y1 }, { x2, y1 }, { x2, y2 }, { x1, y2 } };
            for (int i = 0; i < 4; i++)
            {
                Point p = corners[i];
                Point q = corners[(i + 1) % 4];
                platform_draw_dashed_line(p.x, p.y, q.x, q.y, s(ui, 1.5f), COLOR_ACCENT);
            }
            char text[48];
            snprintf(text, sizeof(text), "%d \xC3\x97 %d", (int)width, (int)height);
            platform_draw_text(text, make_rect(x2 + s(ui, 8.0f), y2, s(ui, 140.0f), s(ui, 20.0f)),
                               s(ui, SMALL_FONT_SIZE), TextAlign::LEFT, COLOR_TEXT);
            return;
        }

        case DragKind::NONE:
        case DragKind::PAINT:
        case DragKind::MOVE_SELECTION:
        case DragKind::MOVE_OBJECT:
        case DragKind::RESIZE_OBJECT:
        case DragKind::MOVE_POINT:
        case DragKind::DRAW_SHAPE:
        case DragKind::DRAW_TEXT_BOX:
        case DragKind::PAN:
        case DragKind::SCROLL_HORIZONTAL:
        case DragKind::SCROLL_VERTICAL:
            return;
    }
}

// Handles of the selected object, and a faint outline on the object under the mouse.
static void draw_object_marks(Ui& ui, App& app)
{
    const Document& document = app.document;
    int hovered = ui.hovered_object;
    if (app.tool == Tool::SELECT && hovered >= 0 && hovered < (int)document.objects.size() &&
        hovered != document.selected_object && app.drag.kind == DragKind::NONE)
    {
        float box[4];
        object_box(document.objects[(size_t)hovered], box[0], box[1], box[2], box[3]);
        float x1 = 0.0f;
        float y1 = 0.0f;
        float x2 = 0.0f;
        float y2 = 0.0f;
        view_to_screen(app.view, Point{ box[0], box[1] }, x1, y1);
        view_to_screen(app.view, Point{ box[2], box[3] }, x2, y2);
        Point corners[4] = { { x1, y1 }, { x2, y1 }, { x2, y2 }, { x1, y2 } };
        for (int i = 0; i < 4; i++)
        {
            platform_draw_dashed_line(corners[i].x, corners[i].y, corners[(i + 1) % 4].x,
                                      corners[(i + 1) % 4].y, 1.0f, COLOR_ACCENT);
        }
    }

    int selected = document.selected_object;
    if (selected < 0 || selected >= (int)document.objects.size())
    {
        return;
    }

    // The box of a selected box-shaped object (and of the text being typed).
    const Object& object = document.objects[(size_t)selected];
    if (!object_has_point_handles(object))
    {
        float box[4];
        object_box(object, box[0], box[1], box[2], box[3]);
        float x1 = 0.0f;
        float y1 = 0.0f;
        float x2 = 0.0f;
        float y2 = 0.0f;
        view_to_screen(app.view, Point{ box[0], box[1] }, x1, y1);
        view_to_screen(app.view, Point{ box[2], box[3] }, x2, y2);
        Point corners[4] = { { x1, y1 }, { x2, y1 }, { x2, y2 }, { x1, y2 } };
        for (int i = 0; i < 4; i++)
        {
            platform_draw_line(corners[i].x, corners[i].y, corners[(i + 1) % 4].x,
                               corners[(i + 1) % 4].y, 1.0f, COLOR_BLACK);
            platform_draw_dashed_line(corners[i].x, corners[i].y, corners[(i + 1) % 4].x,
                                      corners[(i + 1) % 4].y, 1.0f, COLOR_WHITE);
        }
    }

    std::vector<Point> handles;
    bool point_handles = false;
    tools_object_handles(app, handles, point_handles);
    float half = s(ui, HANDLE_SIZE) * 0.5f;
    for (const Point& handle : handles)
    {
        if (point_handles)
        {
            platform_fill_circle(handle.x, handle.y, s(ui, POINT_HANDLE_RADIUS), COLOR_ACCENT);
            platform_draw_circle(handle.x, handle.y, s(ui, POINT_HANDLE_RADIUS), 1.0f,
                                 COLOR_WHITE);
        }
        else
        {
            Rect rect = make_rect(std::round(handle.x - half), std::round(handle.y - half),
                                  2.0f * half, 2.0f * half);
            platform_fill_rect(rect, COLOR_HANDLE);
            platform_draw_round_rect(rect, 0.0f, 1.0f, COLOR_ACCENT);
        }
    }
}

static void draw_caret(Ui& ui, App& app)
{
    if (app.editing_text < 0)
    {
        return;
    }
    const Object& text = app.document.objects[(size_t)app.editing_text];
    float x = 0.0f;
    float y = 0.0f;
    float height = 0.0f;
    if (!platform_text_caret(tools_text_request(text), app.caret, x, y, height))
    {
        return;
    }
    float box[4];
    object_box(text, box[0], box[1], box[2], box[3]);
    float sx = 0.0f;
    float sy = 0.0f;
    view_to_screen(app.view, Point{ box[0] + x, box[1] + y }, sx, sy);
    float screen_height = std::max(height * app.view.zoom, s(ui, 10.0f));
    platform_fill_rect(make_rect(std::round(sx), sy, s(ui, CARET_WIDTH), screen_height),
                       COLOR_ACCENT);
    platform_set_ime_position(sx, sy);
}

static void draw_canvas_handles(Ui& ui, App& app)
{
    Rect handles[3];
    tools_canvas_handles(app, handles);
    for (const Rect& rect : handles)
    {
        platform_fill_rect(rect, COLOR_HANDLE);
        platform_draw_round_rect(rect, 0.0f, 1.0f, COLOR_BORDER);
    }
    (void)ui;
}

static void draw_scrollbars(Ui& ui, App& app)
{
    Rect horizontal;
    Rect vertical;
    bool has_horizontal = false;
    bool has_vertical = false;
    tools_scrollbars(app, horizontal, has_horizontal, vertical, has_vertical);
    Color thumb = COLOR_TEXT_DISABLED;
    thumb.a = 200;
    if (has_horizontal)
    {
        platform_fill_round_rect(horizontal, s(ui, SCROLLBAR_ROUNDING), thumb);
    }
    if (has_vertical)
    {
        platform_fill_round_rect(vertical, s(ui, SCROLLBAR_ROUNDING), thumb);
    }
}

// The brush's real size around the mouse: a dark and a light ring, readable on any colour.
static void draw_brush_cursor(Ui& ui, App& app)
{
    BrushSettings* brush = app_brush_settings(app, app.tool);
    if (brush == nullptr || !app.mouse_on_canvas || app.space_down ||
        app.drag.kind == DragKind::PAN || modal_open(ui, app))
    {
        return;
    }
    float radius = brush_radius(*brush) * app.view.zoom;
    if (radius * 2.0f < 6.0f * ui.scale)
    {
        return;
    }
    float x = 0.0f;
    float y = 0.0f;
    view_to_screen(app.view, app.mouse, x, y);
    platform_draw_circle(x, y, radius, 1.0f, COLOR_BLACK);
    platform_draw_circle(x, y, radius + 1.0f, 1.0f, COLOR_WHITE);
}

static void draw_title(Ui& ui, App& app)
{
    float height = s(ui, TITLE_HEIGHT);
    float icon = s(ui, ICON_SIZE);
    draw_app_icon(s(ui, 10.0f), (height - icon) * 0.5f, icon);

    // The name in the middle, in the accent colour (romaji, as with Soroban).
    platform_draw_text(APP_TITLE, make_rect(0.0f, 0.0f, (float)ui.width, height),
                       s(ui, TITLE_FONT_SIZE), TextAlign::CENTER, COLOR_ACCENT);
    (void)app;
}

// The brush and its stroke, as in tools/make_icon.py (which draws the .ico file).
static void draw_app_icon(float x, float y, float size)
{
    platform_fill_round_rect(make_rect(x, y, size, size), size * 0.22f, COLOR_WINDOW);
    Point tip = { x + 0.30f * size, y + 0.70f * size };
    Point end = { x + 0.84f * size, y + 0.16f * size };
    float dx = end.x - tip.x;
    float dy = end.y - tip.y;
    float length = std::hypot(dx, dy);
    float ux = dx / length;
    float uy = dy / length;
    float vx = -uy;
    float vy = ux;

    // Handle, ferrule, hair, from the far end to the tip.
    Point handle_start = { tip.x + ux * length * 0.34f, tip.y + uy * length * 0.34f };
    platform_draw_line(handle_start.x, handle_start.y, end.x, end.y, size * 0.11f, TOOL_COLORS[1]);
    Point ferrule_start = { tip.x + ux * length * 0.24f, tip.y + uy * length * 0.24f };
    platform_draw_line(ferrule_start.x, ferrule_start.y, handle_start.x, handle_start.y,
                       size * 0.16f, COLOR_TEXT);
    float half = size * 0.085f;
    Point hair[3] = { tip,
                      { ferrule_start.x + vx * half, ferrule_start.y + vy * half },
                      { ferrule_start.x - vx * half, ferrule_start.y - vy * half } };
    platform_fill_polygon(hair, 3, COLOR_ACCENT);
    platform_draw_line(x + 0.13f * size, y + 0.86f * size, x + 0.36f * size, y + 0.76f * size,
                       size * 0.09f, COLOR_ACCENT);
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
                if (platform_is_maximized())
                {
                    platform_draw_round_rect(make_rect(cx - g + s(ui, 2.0f), cy - g,
                                                       2.0f * g - s(ui, 2.0f),
                                                       2.0f * g - s(ui, 2.0f)),
                                             0.0f, 1.0f, COLOR_TEXT);
                    platform_fill_rect(make_rect(cx - g, cy - g + s(ui, 2.0f),
                                                 2.0f * g - s(ui, 2.0f), 2.0f * g - s(ui, 2.0f)),
                                       is_hovered ? COLOR_FRAME_HOVER : COLOR_TITLE_BAR);
                    platform_draw_round_rect(make_rect(cx - g, cy - g + s(ui, 2.0f),
                                                       2.0f * g - s(ui, 2.0f),
                                                       2.0f * g - s(ui, 2.0f)),
                                             0.0f, 1.0f, COLOR_TEXT);
                }
                else
                {
                    platform_draw_round_rect(make_rect(cx - g, cy - g, 2.0f * g, 2.0f * g), 0.0f,
                                             1.0f, COLOR_TEXT);
                }
            }
            else
            {
                platform_draw_line(cx - g, cy - g, cx + g, cy + g, 1.0f, COLOR_TEXT);
                platform_draw_line(cx - g, cy + g, cx + g, cy - g, 1.0f, COLOR_TEXT);
            }
            return;
        }

        case WidgetKind::TOOL:
        {
            Color color = TOOL_COLORS[widget.index % TOOL_COLOR_COUNT];
            if (widget.on)
            {
                platform_fill_round_rect(rect, rounding, color);
            }
            else if (is_hovered)
            {
                platform_fill_round_rect(rect, rounding, COLOR_FRAME_HOVER);
            }
            draw_tool_icon(tool_at(widget.index), rect, widget.on ? COLOR_ON_TOOL : color,
                           ui.scale);
            if (is_hovered && !widget.on)
            {
                // The tool's name and key beside it.
                float width = platform_measure_text(widget.label.c_str(), s(ui, SMALL_FONT_SIZE)) +
                              s(ui, 16.0f);
                Rect tip =
                    make_rect(rect.x + rect.width + s(ui, 10.0f),
                              rect.y + (rect.height - s(ui, 24.0f)) * 0.5f, width, s(ui, 24.0f));
                platform_fill_round_rect(tip, s(ui, 6.0f), COLOR_PANEL);
                platform_draw_round_rect(tip, s(ui, 6.0f), 1.0f, COLOR_BORDER);
                platform_draw_text(widget.label.c_str(), tip, s(ui, SMALL_FONT_SIZE),
                                   TextAlign::CENTER, COLOR_TEXT);
            }
            return;
        }

        case WidgetKind::BUTTON:
        {
            Color fill = COLOR_FRAME;
            if (widget.on && widget.layer == 2)
            {
                fill = COLOR_ACCENT;
            }
            if (is_hovered)
            {
                fill = widget.on && widget.layer == 2 ? Color{ 0xFF, 0x78, 0x5F, 0xFF }
                                                      : COLOR_FRAME_HOVER;
            }
            if (is_pressed)
            {
                fill = COLOR_ACCENT_SOFT;
            }
            if (widget.layer == 0 && widget.id != WidgetId::FONT && !is_hovered && !is_pressed)
            {
                fill.a = 0; // flat buttons in the bars, as Matsuri's toolbar
            }
            platform_fill_round_rect(rect, rounding, fill);
            Color text_color = widget.on && widget.layer == 2 ? COLOR_ON_TOOL : COLOR_TEXT;
            if (widget.id == WidgetId::FONT)
            {
                platform_push_clip(
                    make_rect(rect.x, rect.y, rect.width - s(ui, 20.0f), rect.height));
                platform_draw_text(
                    widget.label.c_str(),
                    make_rect(rect.x + s(ui, 10.0f), rect.y, rect.width, rect.height), font,
                    TextAlign::LEFT, text_color);
                platform_pop_clip();
                float cx = rect.x + rect.width - s(ui, 12.0f);
                float cy = rect.y + rect.height * 0.5f;
                Point arrow[3] = { { cx - s(ui, 4.0f), cy - s(ui, 2.0f) },
                                   { cx + s(ui, 4.0f), cy - s(ui, 2.0f) },
                                   { cx, cy + s(ui, 3.0f) } };
                platform_fill_polygon(arrow, 3, COLOR_TEXT_DISABLED);
                return;
            }
            platform_draw_text(widget.label.c_str(), rect, font, TextAlign::CENTER, text_color);
            return;
        }

        case WidgetKind::TOGGLE:
        {
            Color fill = widget.on ? COLOR_ACCENT_SOFT : COLOR_FRAME;
            if (is_hovered)
            {
                fill = widget.on ? Color{ 0x6E, 0x3A, 0x57, 0xFF } : COLOR_FRAME_HOVER;
            }
            platform_fill_round_rect(rect, rounding, fill);
            if (widget.on)
            {
                platform_draw_round_rect(rect, rounding, 1.0f, COLOR_ACCENT);
            }
            if (widget.id == WidgetId::SHAPE_KIND)
            {
                draw_shape_icon(SHAPE_KINDS[widget.index], rect, COLOR_TEXT, ui.scale);
                return;
            }
            if (widget.id == WidgetId::DIALOG_ANCHOR)
            {
                if (widget.on)
                {
                    platform_fill_circle(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f,
                                         s(ui, 4.0f), COLOR_ACCENT);
                }
                return;
            }
            platform_draw_text(widget.label.c_str(), rect, font, TextAlign::CENTER, COLOR_TEXT);
            return;
        }

        case WidgetKind::SLIDER:
        {
            float label_width = platform_measure_text(widget.label.c_str(), font) + s(ui, 8.0f);
            platform_draw_text(widget.label.c_str(),
                               make_rect(rect.x - label_width, rect.y, label_width, rect.height),
                               font, TextAlign::LEFT, COLOR_TEXT_DISABLED);
            float cy = rect.y + rect.height * 0.5f;
            float track = s(ui, 4.0f);
            platform_fill_round_rect(make_rect(rect.x, cy - track * 0.5f, rect.width, track),
                                     track * 0.5f, COLOR_FRAME);
            float knob_x = rect.x + widget.value * rect.width;
            platform_fill_round_rect(make_rect(rect.x, cy - track * 0.5f, knob_x - rect.x, track),
                                     track * 0.5f, COLOR_ACCENT);
            platform_fill_circle(knob_x, cy, s(ui, is_hovered || is_pressed ? 8.0f : 7.0f),
                                 COLOR_ACCENT);
            platform_draw_text(widget.detail.c_str(),
                               make_rect(rect.x + rect.width + s(ui, 10.0f), rect.y,
                                         s(ui, SLIDER_VALUE_WIDTH), rect.height),
                               font, TextAlign::LEFT, COLOR_TEXT);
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
            std::string text = widget.label;
            if (widget.id == WidgetId::COLOR_HEX)
            {
                text = "#" + text;
            }
            float text_width = platform_measure_text(text.c_str(), font);
            platform_draw_text(text.c_str(),
                               make_rect(rect.x + pad, rect.y, rect.width, rect.height), font,
                               TextAlign::LEFT, COLOR_TEXT);
            if (widget.on)
            {
                platform_fill_rect(make_rect(rect.x + pad + text_width + s(ui, 1.0f),
                                             rect.y + s(ui, 6.0f), s(ui, 1.5f),
                                             rect.height - s(ui, 12.0f)),
                                   COLOR_TEXT);
            }
            if (widget.id != WidgetId::COLOR_HEX)
            {
                platform_draw_text(widget.detail.c_str(),
                                   make_rect(rect.x + rect.width + s(ui, 8.0f), rect.y,
                                             s(ui, 30.0f), rect.height),
                                   font, TextAlign::LEFT, COLOR_TEXT_DISABLED);
            }
            return;
        }

        case WidgetKind::SWATCH:
        {
            if (!widget.enabled)
            {
                platform_draw_round_rect(rect, s(ui, 3.0f), 1.0f, COLOR_BORDER);
                return;
            }
            if (pixel_a(widget.color) < 255)
            {
                draw_checker(rect, rect.width / 4.0f);
            }
            platform_fill_round_rect(rect, s(ui, 3.0f), to_color(widget.color));
            Color edge = is_hovered ? COLOR_TEXT : COLOR_BORDER;
            platform_draw_round_rect(rect, s(ui, 3.0f), is_hovered ? 2.0f : 1.0f, edge);
            if (widget.id == WidgetId::COLOR1 || widget.id == WidgetId::COLOR2)
            {
                platform_draw_round_rect(rect, s(ui, 3.0f), 1.0f, COLOR_TEXT_DISABLED);
            }
            return;
        }

        case WidgetKind::MENU_ITEM:
        {
            if (widget.value > 0.0f && widget.id == WidgetId::MENU_ITEM)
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
            Color text = widget.enabled ? COLOR_TEXT : COLOR_TEXT_DISABLED;
            float pad = s(ui, 28.0f);
            if (widget.on)
            {
                // A check mark for on/off items, a dot for the chosen font.
                float cx = rect.x + s(ui, 14.0f);
                float cy = rect.y + rect.height * 0.5f;
                platform_fill_circle(cx, cy, s(ui, 3.5f), COLOR_ACCENT);
            }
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

        case WidgetKind::CUSTOM:
            if (widget.id == WidgetId::SWAP_COLORS)
            {
                // A small curved arrow between the two colours.
                float cx = rect.x + rect.width * 0.5f;
                float cy = rect.y + rect.height * 0.5f;
                Color color = is_hovered ? COLOR_TEXT : COLOR_TEXT_DISABLED;
                platform_draw_line(cx - s(ui, 4.0f), cy - s(ui, 3.0f), cx + s(ui, 3.0f),
                                   cy - s(ui, 3.0f), s(ui, 1.5f), color);
                platform_draw_line(cx + s(ui, 3.0f), cy - s(ui, 3.0f), cx + s(ui, 3.0f),
                                   cy + s(ui, 4.0f), s(ui, 1.5f), color);
            }
            (void)app;
            return;
    }
}

static void draw_tool_icon(Tool tool, Rect rect, Color color, float scale)
{
    float cx = rect.x + rect.width * 0.5f;
    float cy = rect.y + rect.height * 0.5f;
    float u = scale; // one unit: 1 px at 100%
    float line = 1.8f * u;

    switch (tool)
    {
        case Tool::SELECT:
        {
            Point corners[4] = { { cx - 8 * u, cy - 7 * u },
                                 { cx + 8 * u, cy - 7 * u },
                                 { cx + 8 * u, cy + 7 * u },
                                 { cx - 8 * u, cy + 7 * u } };
            for (int i = 0; i < 4; i++)
            {
                platform_draw_dashed_line(corners[i].x, corners[i].y, corners[(i + 1) % 4].x,
                                          corners[(i + 1) % 4].y, line * 0.8f, color);
            }
            return;
        }

        case Tool::PENCIL:
        {
            Point body[4] = { { cx + 5 * u, cy - 9 * u },
                              { cx + 9 * u, cy - 5 * u },
                              { cx - 4 * u, cy + 8 * u },
                              { cx - 8 * u, cy + 4 * u } };
            platform_fill_polygon(body, 4, color);
            Point tip[3] = { { cx - 4 * u, cy + 8 * u },
                             { cx - 8 * u, cy + 4 * u },
                             { cx - 10 * u, cy + 10 * u } };
            platform_fill_polygon(tip, 3, color);
            return;
        }

        case Tool::BRUSH:
            platform_draw_line(cx + 9 * u, cy - 9 * u, cx - 1 * u, cy + 1 * u, 2.6f * u, color);
            platform_fill_circle(cx - 4 * u, cy + 4 * u, 4 * u, color);
            platform_fill_circle(cx - 7 * u, cy + 8 * u, 2.5f * u, color);
            return;

        case Tool::CALLIGRAPHY:
            platform_draw_text("\xE7\xAD\x86", rect, 20.0f * u, TextAlign::CENTER, color);
            return;

        case Tool::AIRBRUSH:
        {
            constexpr Point DOTS[] = { { -6, -5 }, { 0, -8 }, { 6, -4 }, { -8, 2 }, { -2, 0 },
                                       { 5, 3 },   { -4, 7 }, { 2, 8 },  { 8, 8 },  { 1, -3 } };
            for (const Point& dot : DOTS)
            {
                platform_fill_circle(cx + dot.x * u, cy + dot.y * u, 1.6f * u, color);
            }
            return;
        }

        case Tool::HIGHLIGHTER:
        {
            Point body[4] = { { cx + 2 * u, cy - 10 * u },
                              { cx + 10 * u, cy - 2 * u },
                              { cx + 1 * u, cy + 7 * u },
                              { cx - 7 * u, cy - 1 * u } };
            platform_fill_polygon(body, 4, color);
            Point tip[4] = { { cx - 7 * u, cy - 1 * u },
                             { cx + 1 * u, cy + 7 * u },
                             { cx - 3 * u, cy + 9 * u },
                             { cx - 9 * u, cy + 3 * u } };
            platform_fill_polygon(tip, 4, color);
            platform_draw_line(cx - 10 * u, cy + 10.5f * u, cx + 10 * u, cy + 10.5f * u, 1.5f * u,
                               color);
            return;
        }

        case Tool::ERASER:
        {
            Point body[4] = { { cx + 2 * u, cy - 9 * u },
                              { cx + 10 * u, cy - 1 * u },
                              { cx - 1 * u, cy + 10 * u },
                              { cx - 9 * u, cy + 2 * u } };
            platform_draw_polyline(body, 4, line, true, color);
            Point half[4] = { { cx - 3 * u, cy - 4 * u },
                              { cx + 5 * u, cy + 4 * u },
                              { cx - 1 * u, cy + 10 * u },
                              { cx - 9 * u, cy + 2 * u } };
            platform_fill_polygon(half, 4, color);
            return;
        }

        case Tool::FILL:
        {
            Point bucket[4] = { { cx - 8 * u, cy - 2 * u },
                                { cx + 2 * u, cy - 10 * u },
                                { cx + 9 * u, cy - 1 * u },
                                { cx - 1 * u, cy + 7 * u } };
            platform_draw_polyline(bucket, 4, line, true, color);
            Point paint[3] = { { cx - 8 * u, cy - 2 * u },
                               { cx + 9 * u, cy - 1 * u },
                               { cx - 1 * u, cy + 7 * u } };
            platform_fill_polygon(paint, 3, color);
            platform_fill_circle(cx + 9 * u, cy + 6 * u, 2.5f * u, color);
            return;
        }

        case Tool::PICKER:
            platform_draw_line(cx + 6 * u, cy - 6 * u, cx - 7 * u, cy + 7 * u, 2.4f * u, color);
            platform_fill_circle(cx + 7 * u, cy - 7 * u, 4 * u, color);
            platform_draw_line(cx + 2 * u, cy - 9 * u, cx + 9 * u, cy - 2 * u, 2.4f * u, color);
            return;

        case Tool::TEXT:
            platform_draw_text("A", rect, 22.0f * u, TextAlign::CENTER, color);
            return;

        case Tool::SHAPE:
            platform_draw_circle(cx - 3 * u, cy - 3 * u, 6 * u, line, color);
            platform_fill_rect(make_rect(cx - 1 * u, cy - 1 * u, 10 * u, 10 * u), color);
            return;
    }
}

static void draw_shape_icon(ShapeKind shape, Rect rect, Color color, float scale)
{
    float cx = rect.x + rect.width * 0.5f;
    float cy = rect.y + rect.height * 0.5f;
    float u = scale;
    float line = 1.5f * u;
    switch (shape)
    {
        case ShapeKind::LINE:
            platform_draw_line(cx - 7 * u, cy + 7 * u, cx + 7 * u, cy - 7 * u, line, color);
            return;
        case ShapeKind::CURVE:
        {
            Point points[5] = { { cx - 8 * u, cy + 6 * u },
                                { cx - 5 * u, cy - 4 * u },
                                { cx, cy - 6 * u },
                                { cx + 4 * u, cy + 2 * u },
                                { cx + 8 * u, cy - 6 * u } };
            platform_draw_polyline(points, 5, line, false, color);
            return;
        }
        case ShapeKind::RECTANGLE:
            platform_draw_round_rect(make_rect(cx - 8 * u, cy - 6 * u, 16 * u, 12 * u), 0.0f, line,
                                     color);
            return;
        case ShapeKind::ROUNDED_RECTANGLE:
            platform_draw_round_rect(make_rect(cx - 8 * u, cy - 6 * u, 16 * u, 12 * u), 4 * u,
                                     line, color);
            return;
        case ShapeKind::ELLIPSE:
            platform_draw_circle(cx, cy, 7 * u, line, color);
            return;
        case ShapeKind::POLYGON:
        {
            Point points[5] = { { cx, cy - 8 * u },
                                { cx + 8 * u, cy - 2 * u },
                                { cx + 5 * u, cy + 7 * u },
                                { cx - 5 * u, cy + 7 * u },
                                { cx - 8 * u, cy - 2 * u } };
            platform_draw_polyline(points, 5, line, true, color);
            return;
        }
        case ShapeKind::ARROW:
        {
            platform_draw_line(cx - 7 * u, cy + 7 * u, cx + 5 * u, cy - 5 * u, line, color);
            Point head[3] = { { cx + 8 * u, cy - 8 * u }, { cx + 7 * u, cy }, { cx, cy - 7 * u } };
            platform_fill_polygon(head, 3, color);
            return;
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
    const Document& document = app.document;
    char text[96];

    // Where the mouse is, in image pixels.
    if (app.mouse_on_canvas)
    {
        snprintf(text, sizeof(text), "%d, %d px", (int)std::floor(app.mouse.x),
                 (int)std::floor(app.mouse.y));
        platform_draw_text(text, make_rect(x, y, s(ui, 120.0f), height), font, TextAlign::LEFT,
                           COLOR_TEXT);
    }
    x += s(ui, 120.0f);

    // The selection or the selected object's size.
    std::string size_text;
    if (document.selection.active)
    {
        size_text = format_size(document.selection.bounds.width, document.selection.bounds.height);
    }
    else if (document.selected_object >= 0 &&
             document.selected_object < (int)document.objects.size())
    {
        float box[4];
        object_box(document.objects[(size_t)document.selected_object], box[0], box[1], box[2],
                   box[3]);
        size_text =
            format_size((int)std::lround(box[2] - box[0]), (int)std::lround(box[3] - box[1]));
    }
    else if (app.drag.kind == DragKind::SELECT_RECT)
    {
        size_text = format_size((int)std::fabs(std::round(app.drag.last.x - app.drag.start.x)),
                                (int)std::fabs(std::round(app.drag.last.y - app.drag.start.y)));
    }
    if (!size_text.empty())
    {
        platform_draw_text(("Selected " + size_text).c_str(),
                           make_rect(x, y, s(ui, 180.0f), height), font, TextAlign::LEFT,
                           COLOR_TEXT);
    }
    x += s(ui, 180.0f);

    std::string image_text = "Image " + format_size(document.image.width, document.image.height);
    if (!document.objects.empty())
    {
        char objects[32];
        snprintf(objects, sizeof(objects), ", %d object%s", (int)document.objects.size(),
                 document.objects.size() == 1 ? "" : "s");
        image_text += objects;
    }
    platform_draw_text(image_text.c_str(), make_rect(x, y, s(ui, 260.0f), height), font,
                       TextAlign::LEFT, COLOR_TEXT_DISABLED);
    x += s(ui, 260.0f);

    if (!app.status.empty())
    {
        float right =
            (float)ui.width - s(ui, PADDING + 2.0f * STATUS_ZOOM_BUTTON + STATUS_ZOOM_VALUE);
        platform_push_clip(make_rect(x, y, std::max(right - x - s(ui, 10.0f), 0.0f), height));
        platform_draw_text(app.status.c_str(), make_rect(x, y, right - x, height), font,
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

static void draw_dialog_backdrop(Ui& ui, App& app)
{
    platform_fill_rect(make_rect(0.0f, 0.0f, (float)ui.width, (float)ui.height), COLOR_DIM);

    // The panel is the area the dialog's widgets were laid out in.
    const Dialog& dialog = app.dialog;
    float row = s(ui, DIALOG_ROW);
    float height = dialog_height(ui, dialog);
    const char* title = "";
    switch (dialog.kind)
    {
        case DialogKind::NEW_IMAGE:
            title = "New image";
            break;
        case DialogKind::RESIZE:
            title = "Resize";
            break;
        case DialogKind::CANVAS_SIZE:
            title = "Canvas size";
            break;
        case DialogKind::COLOR:
            title = dialog.color_slot == 1 ? "Colour 1" : "Colour 2";
            break;
        case DialogKind::DISCARD:
            title = "Unsaved changes";
            break;
        case DialogKind::SAVE_LOSSY:
            title = "Save";
            break;
        case DialogKind::MESSAGE:
            title = APP_TITLE;
            break;
        case DialogKind::NONE:
            return;
    }

    Rect panel = dialog_panel(ui, height);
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
    switch (dialog.kind)
    {
        case DialogKind::NEW_IMAGE:
        case DialogKind::RESIZE:
        case DialogKind::CANVAS_SIZE:
        {
            if (dialog.kind == DialogKind::RESIZE)
            {
                platform_draw_text("By", make_rect(x, y, s(ui, 100.0f), s(ui, 28.0f)), font,
                                   TextAlign::LEFT, COLOR_TEXT_DISABLED);
                y += row;
            }
            platform_draw_text("Width", make_rect(x, y, s(ui, 100.0f), s(ui, 28.0f)), font,
                               TextAlign::LEFT, COLOR_TEXT_DISABLED);
            y += row;
            platform_draw_text("Height", make_rect(x, y, s(ui, 100.0f), s(ui, 28.0f)), font,
                               TextAlign::LEFT, COLOR_TEXT_DISABLED);
            y += row;
            if (dialog.kind == DialogKind::CANVAS_SIZE)
            {
                platform_draw_text("Keep image at", make_rect(x, y, s(ui, 110.0f), s(ui, 28.0f)),
                                   font, TextAlign::LEFT, COLOR_TEXT_DISABLED);
            }
            return;
        }
        case DialogKind::DISCARD:
        case DialogKind::SAVE_LOSSY:
        case DialogKind::MESSAGE:
            draw_wrapped_text(dialog.message,
                              make_rect(x, y, panel.width - s(ui, 2.0f * PADDING), row), font,
                              COLOR_TEXT);
            return;
        case DialogKind::COLOR:
        case DialogKind::NONE:
            return;
    }
}

// The colour square, hue strip, alpha strip and preview, drawn as pixels.
static void draw_color_dialog_parts(Ui& ui, App& app)
{
    Dialog& dialog = app.dialog;
    for (const Widget& widget : ui.widgets)
    {
        Rect rect = widget.rect;
        int width = (int)rect.width;
        int height = (int)rect.height;
        if (width <= 0 || height <= 0)
        {
            continue;
        }

        if (widget.id == WidgetId::COLOR_SQUARE)
        {
            bool fresh = ui.square_pixels.size() != (size_t)width * (size_t)height;
            if (fresh || ui.hue_drawn != dialog.hue)
            {
                ui.square_pixels.resize((size_t)width * (size_t)height);
                Dialog probe = dialog;
                probe.alpha = 255;
                for (int y = 0; y < height; y++)
                {
                    for (int x = 0; x < width; x++)
                    {
                        probe.saturation = (float)x / (float)(width - 1);
                        probe.value = 1.0f - (float)y / (float)(height - 1);
                        ui.square_pixels[(size_t)y * width + x] = app_dialog_color(probe);
                    }
                }
                ui.hue_drawn = dialog.hue;
                fresh = true;
            }
            platform_draw_pixels(SQUARE_SLOT, ui.square_pixels.data(), width, height,
                                 fresh ? PixelRect{ 0, 0, width, height } : PixelRect{}, rect.x,
                                 rect.y);
            float mx = rect.x + dialog.saturation * rect.width;
            float my = rect.y + (1.0f - dialog.value) * rect.height;
            platform_draw_circle(mx, my, s(ui, 6.0f), 2.0f, COLOR_WHITE);
            platform_draw_circle(mx, my, s(ui, 7.5f), 1.0f, COLOR_BLACK);
        }
        else if (widget.id == WidgetId::COLOR_HUE)
        {
            bool fresh = ui.hue_pixels.size() != (size_t)width * (size_t)height;
            if (fresh)
            {
                ui.hue_pixels.resize((size_t)width * (size_t)height);
                Dialog probe;
                probe.saturation = 1.0f;
                probe.value = 1.0f;
                for (int y = 0; y < height; y++)
                {
                    probe.hue = (float)y / (float)height * 360.0f;
                    uint32_t color = app_dialog_color(probe);
                    for (int x = 0; x < width; x++)
                    {
                        ui.hue_pixels[(size_t)y * width + x] = color;
                    }
                }
            }
            platform_draw_pixels(HUE_SLOT, ui.hue_pixels.data(), width, height,
                                 fresh ? PixelRect{ 0, 0, width, height } : PixelRect{}, rect.x,
                                 rect.y);
            float my = rect.y + dialog.hue / 360.0f * rect.height;
            platform_draw_round_rect(make_rect(rect.x - s(ui, 2.0f), my - s(ui, 3.0f),
                                               rect.width + s(ui, 4.0f), s(ui, 6.0f)),
                                     s(ui, 2.0f), 2.0f, COLOR_WHITE);
        }
        else if (widget.id == WidgetId::COLOR_ALPHA)
        {
            Dialog opaque = dialog;
            opaque.alpha = 255;
            uint32_t color = app_dialog_color(opaque);
            bool fresh = ui.alpha_pixels.size() != (size_t)width * (size_t)height ||
                         ui.alpha_drawn != color;
            if (fresh)
            {
                ui.alpha_pixels.resize((size_t)width * (size_t)height);
                for (int y = 0; y < height; y++)
                {
                    for (int x = 0; x < width; x++)
                    {
                        uint32_t checker =
                            (((x / 6) + (y / 6)) & 1) == 0 ? CHECKER_LIGHT : CHECKER_DARK;
                        int alpha = x * 255 / std::max(width - 1, 1);
                        ui.alpha_pixels[(size_t)y * width + x] =
                            pixel_over(checker, pixel_with_alpha(color, (uint8_t)alpha), 255);
                    }
                }
                ui.alpha_drawn = color;
            }
            platform_draw_pixels(ALPHA_SLOT, ui.alpha_pixels.data(), width, height,
                                 fresh ? PixelRect{ 0, 0, width, height } : PixelRect{}, rect.x,
                                 rect.y);
            float mx = rect.x + (float)dialog.alpha / 255.0f * rect.width;
            platform_draw_round_rect(make_rect(mx - s(ui, 3.0f), rect.y - s(ui, 2.0f), s(ui, 6.0f),
                                               rect.height + s(ui, 4.0f)),
                                     s(ui, 2.0f), 2.0f, COLOR_WHITE);
        }
        else if (widget.id == WidgetId::COLOR_PREVIEW)
        {
            uint32_t old_color = dialog.color_slot == 1 ? app.color1 : app.color2;
            Rect top = make_rect(rect.x, rect.y, rect.width, rect.height * 0.5f);
            Rect bottom =
                make_rect(rect.x, rect.y + rect.height * 0.5f, rect.width, rect.height * 0.5f);
            draw_checker(rect, s(ui, 6.0f));
            platform_fill_rect(top, to_color(app_dialog_color(dialog)));
            platform_fill_rect(bottom, to_color(old_color));
            platform_draw_round_rect(rect, 0.0f, 1.0f, COLOR_BORDER);
            platform_draw_text(
                "new",
                make_rect(rect.x + rect.width + s(ui, 6.0f), top.y, s(ui, 40.0f), top.height),
                s(ui, SMALL_FONT_SIZE), TextAlign::LEFT, COLOR_TEXT_DISABLED);
            platform_draw_text("old",
                               make_rect(rect.x + rect.width + s(ui, 6.0f), bottom.y, s(ui, 40.0f),
                                         bottom.height),
                               s(ui, SMALL_FONT_SIZE), TextAlign::LEFT, COLOR_TEXT_DISABLED);
            char alpha[32];
            snprintf(alpha, sizeof(alpha), "Opacity %d%%", dialog.alpha * 100 / 255);
            platform_draw_text(
                alpha, make_rect(rect.x, rect.y + s(ui, 128.0f), s(ui, 120.0f), s(ui, 20.0f)),
                s(ui, SMALL_FONT_SIZE), TextAlign::LEFT, COLOR_TEXT_DISABLED);
        }
    }
}

// Splits text into lines that fit rect's width, one row height apart.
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

static void draw_checker(Rect rect, float cell)
{
    platform_push_clip(rect);
    int columns = (int)std::ceil(rect.width / cell);
    int rows = (int)std::ceil(rect.height / cell);
    for (int y = 0; y < rows; y++)
    {
        for (int x = 0; x < columns; x++)
        {
            Color color = ((x + y) & 1) == 0 ? to_color(CHECKER_LIGHT) : to_color(CHECKER_DARK);
            platform_fill_rect(
                make_rect(rect.x + (float)x * cell, rect.y + (float)y * cell, cell, cell), color);
        }
    }
    platform_pop_clip();
}

static Color to_color(uint32_t pixel)
{
    return Color{ pixel_r(pixel), pixel_g(pixel), pixel_b(pixel), pixel_a(pixel) };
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

static Tool tool_at(int index)
{
    return (Tool)std::clamp(index, 0, TOOL_COUNT - 1);
}

static const char* shape_name(ShapeKind shape)
{
    switch (shape)
    {
        case ShapeKind::LINE:
            return "Line";
        case ShapeKind::CURVE:
            return "Curve";
        case ShapeKind::RECTANGLE:
            return "Rectangle";
        case ShapeKind::ROUNDED_RECTANGLE:
            return "Rounded rectangle";
        case ShapeKind::ELLIPSE:
            return "Ellipse";
        case ShapeKind::POLYGON:
            return "Polygon";
        case ShapeKind::ARROW:
            return "Arrow";
    }
    return "";
}

static std::string format_size(int width, int height)
{
    char text[48];
    snprintf(text, sizeof(text), "%d \xC3\x97 %d px", width, height);
    return text;
}
