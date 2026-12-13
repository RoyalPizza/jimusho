#include "ui.hpp"

#include "log.hpp"

#include <string>

// Layout at 100% scale, in pixels.
constexpr float WINDOW_WIDTH = 360.0f;
constexpr float TITLE_HEIGHT = 40.0f;
constexpr float TITLE_BUTTON_WIDTH = 46.0f;
constexpr float TITLE_GLYPH_SIZE = 10.0f;
constexpr float ICON_SIZE = 22.0f;
constexpr float ICON_MARGIN = 10.0f;
constexpr float PADDING = 14.0f;
constexpr float GAP = 8.0f;
constexpr float DISPLAY_HEIGHT = 120.0f;
constexpr float DISPLAY_PADDING = 14.0f;
constexpr float DISPLAY_TOP_LINE_HEIGHT = 22.0f;
constexpr float DISPLAY_LABEL_WIDTH = 44.0f;
constexpr int KEY_COLUMNS = 4;
constexpr int KEY_ROWS = 8;
constexpr float KEY_HEIGHT = 54.0f;
constexpr float KEY_WIDTH =
    (WINDOW_WIDTH - 2.0f * PADDING - (KEY_COLUMNS - 1) * GAP) / KEY_COLUMNS;
constexpr float KEYPAD_TOP = TITLE_HEIGHT + PADDING + DISPLAY_HEIGHT + PADDING;
constexpr float WINDOW_HEIGHT =
    KEYPAD_TOP + KEY_ROWS * KEY_HEIGHT + (KEY_ROWS - 1) * GAP + PADDING;
constexpr float ROUNDING = 8.0f;
constexpr float DISPLAY_SHADOW_OFFSET = 3.0f;
constexpr float KEY_SHADOW_OFFSET = 2.0f;
constexpr float KEY_PRESS_OFFSET = 1.0f;
constexpr float LINE_WIDTH = 1.0f;

// Font sizes at 100% scale.
constexpr float TITLE_FONT_SIZE = 18.0f;
constexpr float DIGIT_FONT_SIZE = 24.0f;
constexpr float FUNCTION_FONT_SIZE = 19.0f;
constexpr float SMALL_FONT_SIZE = 15.0f;
constexpr float RESULT_FONT_SIZE = 44.0f;
constexpr float RESULT_MIN_FONT_SIZE = 20.0f;
constexpr float RESULT_FONT_STEP = 2.0f;

// Shippo pattern at 100% scale (dev-standards themes/matsuri.md).
constexpr float SHIPPO_STEP = 30.0f;
constexpr float SHIPPO_LINE_WIDTH = 1.5f;
constexpr float SHIPPO_DOT_RADIUS = 2.5f;

constexpr const char* APP_TITLE = "Soroban";

// Fonts in order of preference: Matsuri's textbook font, then Segoe UI.
constexpr const char* FONT_FAMILIES[] = { "UD Digi Kyokasho NP", "Segoe UI" };

// Matsuri palette.
constexpr Color COLOR_TITLE_BAR = { 0x16, 0x1A, 0x2B, 0xFF };
constexpr Color COLOR_PANEL = { 0x26, 0x2B, 0x42, 0xFF };
constexpr Color COLOR_VIEWER = { 0x2A, 0x2F, 0x4A, 0xFF };
constexpr Color COLOR_FRAME = { 0x32, 0x38, 0x56, 0xFF };
constexpr Color COLOR_BORDER = { 0x3A, 0x40, 0x62, 0xFF };
constexpr Color COLOR_FRAME_HOVER = { 0x3D, 0x44, 0x66, 0xFF };
constexpr Color COLOR_ACCENT_SOFT = { 0x5B, 0x30, 0x48, 0xFF };
constexpr Color COLOR_TEXT_DISABLED = { 0x8D, 0x93, 0xB0, 0xFF };
constexpr Color COLOR_TEXT = { 0xF6, 0xEE, 0xDF, 0xFF };
constexpr Color COLOR_ACCENT = { 0xFF, 0x5A, 0x3C, 0xFF };
constexpr Color COLOR_ACCENT_HOVER = { 0xFF, 0x78, 0x5F, 0xFF };
constexpr Color COLOR_ACCENT_PRESSED = { 0xD9, 0x45, 0x2B, 0xFF };
constexpr Color COLOR_PATTERN = { 0x35, 0x3B, 0x5C, 0xFF };
constexpr Color COLOR_PATTERN_ACCENT = { 0xFF, 0xB6, 0x27, 0xFF };
constexpr Color COLOR_SHADOW = { 0x00, 0x00, 0x00, 140 };
constexpr Color COLOR_KEY_SHADOW = { 0x00, 0x00, 0x00, 90 };
constexpr Color COLOR_WINDOW_BUTTON_HOVER = { 0xFF, 0xFF, 0xFF, 30 };
constexpr Color COLOR_WINDOW_BUTTON_PRESSED = { 0xFF, 0xFF, 0xFF, 50 };
constexpr Color COLOR_CLOSE_HOVER = { 0xC4, 0x2B, 0x1C, 0xFF };
constexpr Color COLOR_ON_ACCENT = { 0x1E, 0x22, 0x35, 0xFF };

// Matsuri tool colours, one per key group.
constexpr Color COLOR_MARIGOLD = { 0xFF, 0xB6, 0x27, 0xFF };
constexpr Color COLOR_MINT = { 0x6B, 0xD6, 0x8A, 0xFF };
constexpr Color COLOR_TEAL = { 0x35, 0xC9, 0xC9, 0xFF };
constexpr Color COLOR_CORNFLOWER = { 0x5B, 0x8D, 0xEF, 0xFF };
constexpr Color COLOR_LAVENDER = { 0xB5, 0x7B, 0xFF, 0xFF };

enum class KeyGroup
{
    DIGIT,
    OPERATOR,
    FUNCTION,
    CONSTANT,
    PAREN,
    CLEAR,
    MODE,
    EQUALS,
};

struct KeyInfo
{
    CalcKey key;
    const char* label;
    KeyGroup group;
};

// The keypad, row by row (docs/design.md).
static constexpr KeyInfo KEYS[] = {
    { CalcKey::ANGLE_UNIT, "DEG", KeyGroup::MODE }, { CalcKey::SIN, "sin", KeyGroup::FUNCTION },
    { CalcKey::COS, "cos", KeyGroup::FUNCTION },    { CalcKey::TAN, "tan", KeyGroup::FUNCTION },

    { CalcKey::LN, "ln", KeyGroup::FUNCTION },      { CalcKey::LOG, "log", KeyGroup::FUNCTION },
    { CalcKey::SQRT, "√", KeyGroup::FUNCTION },     { CalcKey::POWER, "xʸ", KeyGroup::OPERATOR },

    { CalcKey::PI, "π", KeyGroup::CONSTANT },       { CalcKey::E, "e", KeyGroup::CONSTANT },
    { CalcKey::OPEN_PAREN, "(", KeyGroup::PAREN },  { CalcKey::CLOSE_PAREN, ")", KeyGroup::PAREN },

    { CalcKey::CLEAR, "C", KeyGroup::CLEAR },       { CalcKey::BACKSPACE, "⌫", KeyGroup::CLEAR },
    { CalcKey::PERCENT, "%", KeyGroup::OPERATOR },  { CalcKey::DIVIDE, "÷", KeyGroup::OPERATOR },

    { CalcKey::DIGIT_7, "7", KeyGroup::DIGIT },     { CalcKey::DIGIT_8, "8", KeyGroup::DIGIT },
    { CalcKey::DIGIT_9, "9", KeyGroup::DIGIT },     { CalcKey::MULTIPLY, "×", KeyGroup::OPERATOR },

    { CalcKey::DIGIT_4, "4", KeyGroup::DIGIT },     { CalcKey::DIGIT_5, "5", KeyGroup::DIGIT },
    { CalcKey::DIGIT_6, "6", KeyGroup::DIGIT },     { CalcKey::SUBTRACT, "−", KeyGroup::OPERATOR },

    { CalcKey::DIGIT_1, "1", KeyGroup::DIGIT },     { CalcKey::DIGIT_2, "2", KeyGroup::DIGIT },
    { CalcKey::DIGIT_3, "3", KeyGroup::DIGIT },     { CalcKey::ADD, "+", KeyGroup::OPERATOR },

    { CalcKey::NEGATE, "±", KeyGroup::DIGIT },      { CalcKey::DIGIT_0, "0", KeyGroup::DIGIT },
    { CalcKey::POINT, ".", KeyGroup::DIGIT },       { CalcKey::EQUALS, "=", KeyGroup::EQUALS },
};

constexpr int KEY_COUNT = (int)(sizeof(KEYS) / sizeof(KEYS[0]));
static_assert(KEY_COUNT == KEY_COLUMNS * KEY_ROWS, "keypad table must fill the grid");

static Rect scaled(float scale, float x, float y, float width, float height);
static Rect title_rect(float scale);
static Rect minimize_rect(float scale);
static Rect close_rect(float scale);
static Rect display_rect(float scale);
static Rect key_rect(float scale, int index);
static Rect offset_rect(Rect rect, float dx, float dy);
static Rect inset_rect(Rect rect, float amount);
static bool contains(Rect rect, float x, float y);
static bool same_hit(UiHit a, UiHit b);
static UiHit hit_test(float scale, float x, float y);
static void activate(Ui& ui, Calc& calc, UiHit hit);
static bool handle_key(Calc& calc, const PlatformEvent& event);
static void draw_background(float scale);
static void draw_shippo(Rect area, float scale);
static void draw_title(const Ui& ui);
static void draw_app_icon(float x, float y, float size);
static void draw_display(const Ui& ui, const Calc& calc);
static void draw_keys(const Ui& ui, const Calc& calc);
static Color key_label_color(KeyGroup group);
static const char* error_text(CalcError error);

void ui_window_size(int& width, int& height)
{
    width = (int)WINDOW_WIDTH;
    height = (int)WINDOW_HEIGHT;
}

void ui_init(Ui& ui)
{
    ui.scale = platform_window_scale();

    for (const char* family : FONT_FAMILIES)
    {
        if (platform_set_font_family(family))
        {
            log_info("font: %s", family);
            return;
        }
        log_warning("font not installed: %s", family);
    }
}

bool ui_handle_event(Ui& ui, Calc& calc, const PlatformEvent& event)
{
    switch (event.type)
    {
        case PlatformEventType::CLOSE:
            ui.quit = true;
            return false;

        case PlatformEventType::PAINT:
            return true;

        case PlatformEventType::SCALE_CHANGED:
            ui.scale = event.scale;
            return true;

        case PlatformEventType::MOUSE_MOVE:
        {
            UiHit hit = hit_test(ui.scale, event.x, event.y);
            if (same_hit(hit, ui.hover))
            {
                return false;
            }
            ui.hover = hit;
            return true;
        }

        case PlatformEventType::MOUSE_LEAVE:
            ui.hover = UiHit();
            return true;

        case PlatformEventType::MOUSE_DOWN:
        {
            UiHit hit = hit_test(ui.scale, event.x, event.y);
            if (hit.target == UiTarget::TITLE)
            {
                platform_begin_window_drag();
                return false;
            }
            ui.pressed = hit;
            return hit.target != UiTarget::NONE;
        }

        case PlatformEventType::MOUSE_UP:
        {
            UiHit hit = hit_test(ui.scale, event.x, event.y);
            UiHit pressed = ui.pressed;
            ui.pressed = UiHit();
            if (pressed.target != UiTarget::NONE && same_hit(hit, pressed))
            {
                activate(ui, calc, pressed);
            }
            return true;
        }

        case PlatformEventType::KEY_DOWN:
            return handle_key(calc, event);

        case PlatformEventType::CHAR:
            return calc_type_char(calc, event.codepoint);
    }

    return false;
}

void ui_draw(const Ui& ui, const Calc& calc)
{
    draw_background(ui.scale);
    draw_title(ui);
    draw_display(ui, calc);
    draw_keys(ui, calc);
}

int ui_key_count()
{
    return KEY_COUNT;
}

static Rect scaled(float scale, float x, float y, float width, float height)
{
    return Rect{ x * scale, y * scale, width * scale, height * scale };
}

static Rect title_rect(float scale)
{
    return scaled(scale, 0.0f, 0.0f, WINDOW_WIDTH, TITLE_HEIGHT);
}

static Rect minimize_rect(float scale)
{
    return scaled(scale, WINDOW_WIDTH - 2.0f * TITLE_BUTTON_WIDTH, 0.0f, TITLE_BUTTON_WIDTH,
                  TITLE_HEIGHT);
}

static Rect close_rect(float scale)
{
    return scaled(scale, WINDOW_WIDTH - TITLE_BUTTON_WIDTH, 0.0f, TITLE_BUTTON_WIDTH,
                  TITLE_HEIGHT);
}

static Rect display_rect(float scale)
{
    return scaled(scale, PADDING, TITLE_HEIGHT + PADDING, WINDOW_WIDTH - 2.0f * PADDING,
                  DISPLAY_HEIGHT);
}

static Rect key_rect(float scale, int index)
{
    int column = index % KEY_COLUMNS;
    int row = index / KEY_COLUMNS;
    float x = PADDING + (float)column * (KEY_WIDTH + GAP);
    float y = KEYPAD_TOP + (float)row * (KEY_HEIGHT + GAP);
    return scaled(scale, x, y, KEY_WIDTH, KEY_HEIGHT);
}

static Rect offset_rect(Rect rect, float dx, float dy)
{
    return Rect{ rect.x + dx, rect.y + dy, rect.width, rect.height };
}

static Rect inset_rect(Rect rect, float amount)
{
    return Rect{ rect.x + amount, rect.y + amount, rect.width - 2.0f * amount,
                 rect.height - 2.0f * amount };
}

static bool contains(Rect rect, float x, float y)
{
    return x >= rect.x && y >= rect.y && x < rect.x + rect.width && y < rect.y + rect.height;
}

static bool same_hit(UiHit a, UiHit b)
{
    return a.target == b.target && a.key == b.key;
}

static UiHit hit_test(float scale, float x, float y)
{
    UiHit hit;

    if (contains(close_rect(scale), x, y))
    {
        hit.target = UiTarget::CLOSE;
        return hit;
    }
    if (contains(minimize_rect(scale), x, y))
    {
        hit.target = UiTarget::MINIMIZE;
        return hit;
    }
    if (contains(title_rect(scale), x, y))
    {
        hit.target = UiTarget::TITLE;
        return hit;
    }

    for (int i = 0; i < KEY_COUNT; i++)
    {
        if (contains(key_rect(scale, i), x, y))
        {
            hit.target = UiTarget::KEY;
            hit.key = i;
            return hit;
        }
    }

    return hit;
}

static void activate(Ui& ui, Calc& calc, UiHit hit)
{
    switch (hit.target)
    {
        case UiTarget::KEY:
            calc_press(calc, KEYS[hit.key].key);
            break;

        case UiTarget::MINIMIZE:
            ui.hover = UiHit();
            platform_minimize_window();
            break;

        case UiTarget::CLOSE:
            ui.quit = true;
            break;

        case UiTarget::NONE:
        case UiTarget::TITLE:
            break;
    }
}

static bool handle_key(Calc& calc, const PlatformEvent& event)
{
    switch (event.key)
    {
        case PlatformKey::ENTER:
            calc_press(calc, CalcKey::EQUALS);
            return true;

        case PlatformKey::ESCAPE:
            calc_press(calc, CalcKey::CLEAR);
            return true;

        case PlatformKey::BACKSPACE:
            calc_press(calc, CalcKey::BACKSPACE);
            return true;

        case PlatformKey::C:
            if (event.ctrl && !calc.expression.empty() &&
                !platform_set_clipboard_text(calc.expression))
            {
                log_warning("could not copy to the clipboard");
            }
            return false;

        case PlatformKey::V:
        {
            if (!event.ctrl)
            {
                return false;
            }

            std::string text;
            if (!platform_get_clipboard_text(text))
            {
                return false;
            }
            calc_paste(calc, text);
            return true;
        }
    }

    return false;
}

static void draw_background(float scale)
{
    Rect body = scaled(scale, 0.0f, TITLE_HEIGHT, WINDOW_WIDTH, WINDOW_HEIGHT - TITLE_HEIGHT);
    platform_fill_rect(body, COLOR_VIEWER);
    draw_shippo(body, scale);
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

            // Rings on even grid points interlock into petals; a gold dot sits in each gap.
            // (i + j) % 2 is -1 for odd negative sums, so test for even.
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

static void draw_title(const Ui& ui)
{
    float scale = ui.scale;
    Rect title = title_rect(scale);
    platform_fill_rect(title, COLOR_TITLE_BAR);

    float icon_size = ICON_SIZE * scale;
    draw_app_icon(ICON_MARGIN * scale, title.y + (title.height - icon_size) * 0.5f, icon_size);

    platform_draw_text(APP_TITLE, title, TITLE_FONT_SIZE * scale, TextAlign::CENTER, COLOR_ACCENT);

    // Minimize: a short horizontal line.
    Rect minimize = minimize_rect(scale);
    if (ui.hover.target == UiTarget::MINIMIZE)
    {
        bool pressed = ui.pressed.target == UiTarget::MINIMIZE;
        platform_fill_rect(minimize,
                           pressed ? COLOR_WINDOW_BUTTON_PRESSED : COLOR_WINDOW_BUTTON_HOVER);
    }
    float glyph = TITLE_GLYPH_SIZE * scale;
    float center_x = minimize.x + minimize.width * 0.5f;
    float center_y = minimize.y + minimize.height * 0.5f;
    platform_draw_line(center_x - glyph * 0.5f, center_y, center_x + glyph * 0.5f, center_y,
                       LINE_WIDTH * scale, COLOR_TEXT);

    // Close: an X, on Windows' own red when hovered.
    Rect close = close_rect(scale);
    if (ui.hover.target == UiTarget::CLOSE)
    {
        platform_fill_rect(close, COLOR_CLOSE_HOVER);
    }
    center_x = close.x + close.width * 0.5f;
    center_y = close.y + close.height * 0.5f;
    float half = glyph * 0.5f;
    platform_draw_line(center_x - half, center_y - half, center_x + half, center_y + half,
                       LINE_WIDTH * scale, COLOR_TEXT);
    platform_draw_line(center_x - half, center_y + half, center_x + half, center_y - half,
                       LINE_WIDTH * scale, COLOR_TEXT);
}

static void draw_app_icon(float x, float y, float size)
{
    // A small soroban: vermilion frame and beam, cream rods, one bead above the beam and two
    // below on each rod, in the tool colours. Same design as tools/make_icon.py, in units of
    // size.
    constexpr float FRAME_LEFT = 0.08f;
    constexpr float FRAME_TOP = 0.14f;
    constexpr float FRAME_RIGHT = 0.92f;
    constexpr float FRAME_BOTTOM = 0.86f;
    constexpr float FRAME_WIDTH = 0.09f;
    constexpr float BEAM_Y = 0.40f;
    constexpr float ROD_WIDTH = 0.04f;
    constexpr float BEAD_HALF_WIDTH = 0.10f;
    constexpr float BEAD_HALF_HEIGHT = 0.065f;
    constexpr float RODS[] = { 0.29f, 0.50f, 0.71f };
    constexpr float BEADS_Y[] = { 0.28f, 0.56f, 0.71f };
    constexpr Color BEAD_COLORS[] = { COLOR_MARIGOLD, COLOR_MINT, COLOR_CORNFLOWER };

    for (float rod : RODS)
    {
        platform_draw_line(x + rod * size, y + FRAME_TOP * size, x + rod * size,
                           y + FRAME_BOTTOM * size, ROD_WIDTH * size, COLOR_TEXT);
    }

    for (int r = 0; r < 3; r++)
    {
        for (float bead_y : BEADS_Y)
        {
            Rect bead = { x + (RODS[r] - BEAD_HALF_WIDTH) * size,
                          y + (bead_y - BEAD_HALF_HEIGHT) * size, 2.0f * BEAD_HALF_WIDTH * size,
                          2.0f * BEAD_HALF_HEIGHT * size };
            platform_fill_round_rect(bead, BEAD_HALF_HEIGHT * size, BEAD_COLORS[r]);
        }
    }

    platform_draw_line(x + FRAME_LEFT * size, y + BEAM_Y * size, x + FRAME_RIGHT * size,
                       y + BEAM_Y * size, FRAME_WIDTH * 0.7f * size, COLOR_ACCENT);

    Rect frame = { x + FRAME_LEFT * size, y + FRAME_TOP * size, (FRAME_RIGHT - FRAME_LEFT) * size,
                   (FRAME_BOTTOM - FRAME_TOP) * size };
    platform_draw_round_rect(frame, FRAME_WIDTH * size, FRAME_WIDTH * size, COLOR_ACCENT);
}

static void draw_display(const Ui& ui, const Calc& calc)
{
    float scale = ui.scale;
    Rect panel = display_rect(scale);
    float radius = ROUNDING * scale;
    float shadow = DISPLAY_SHADOW_OFFSET * scale;

    platform_fill_round_rect(offset_rect(panel, shadow, shadow), radius, COLOR_SHADOW);
    platform_fill_round_rect(panel, radius, COLOR_PANEL);
    platform_draw_round_rect(inset_rect(panel, 0.5f * scale), radius, LINE_WIDTH * scale,
                             COLOR_BORDER);

    Rect inner = inset_rect(panel, DISPLAY_PADDING * scale);
    float top_height = DISPLAY_TOP_LINE_HEIGHT * scale;
    float label_width = DISPLAY_LABEL_WIDTH * scale;

    // Top line: the angle unit on the left; the evaluated expression or the error on the right.
    Rect unit_rect = { inner.x, inner.y, label_width, top_height };
    const char* unit = calc.angle_unit == AngleUnit::DEGREES ? "DEG" : "RAD";
    platform_draw_text(unit, unit_rect, SMALL_FONT_SIZE * scale, TextAlign::LEFT, COLOR_MINT);

    Rect top_rect = { inner.x + label_width, inner.y, inner.width - label_width, top_height };
    if (calc.error != CalcError::NONE)
    {
        platform_draw_text(error_text(calc.error), top_rect, SMALL_FONT_SIZE * scale,
                           TextAlign::RIGHT, COLOR_ACCENT);
    }
    else if (calc.showing_result)
    {
        std::string previous;
        calc_display_text(calc.previous, previous);
        previous += " =";
        platform_push_clip(top_rect);
        platform_draw_text(previous.c_str(), top_rect, SMALL_FONT_SIZE * scale, TextAlign::RIGHT,
                           COLOR_TEXT_DISABLED);
        platform_pop_clip();
    }

    // Main line: the expression being typed, or the result. Shrinks to fit, then shows the end.
    Rect main_rect = { inner.x, inner.y + top_height, inner.width, inner.height - top_height };
    std::string text;
    calc_display_text(calc.expression, text);
    Color color = COLOR_TEXT;
    if (text.empty())
    {
        text = "0";
        color = COLOR_TEXT_DISABLED;
    }

    float size = RESULT_FONT_SIZE * scale;
    float min_size = RESULT_MIN_FONT_SIZE * scale;
    while (size > min_size && platform_measure_text(text.c_str(), size) > main_rect.width)
    {
        size -= RESULT_FONT_STEP * scale;
    }

    platform_push_clip(main_rect);
    platform_draw_text(text.c_str(), main_rect, size, TextAlign::RIGHT, color);
    platform_pop_clip();
}

static void draw_keys(const Ui& ui, const Calc& calc)
{
    float scale = ui.scale;
    float radius = ROUNDING * scale;
    float shadow = KEY_SHADOW_OFFSET * scale;

    for (int i = 0; i < KEY_COUNT; i++)
    {
        const KeyInfo& info = KEYS[i];
        bool hovered = ui.hover.target == UiTarget::KEY && ui.hover.key == i;
        bool pressed = hovered && ui.pressed.target == UiTarget::KEY && ui.pressed.key == i;

        Rect rect = key_rect(scale, i);
        platform_fill_round_rect(offset_rect(rect, shadow, shadow), radius, COLOR_KEY_SHADOW);
        if (pressed)
        {
            rect = offset_rect(rect, KEY_PRESS_OFFSET * scale, KEY_PRESS_OFFSET * scale);
        }

        Color fill = COLOR_FRAME;
        if (info.group == KeyGroup::EQUALS)
        {
            fill = pressed ? COLOR_ACCENT_PRESSED : hovered ? COLOR_ACCENT_HOVER : COLOR_ACCENT;
        }
        else if (pressed)
        {
            fill = COLOR_ACCENT_SOFT;
        }
        else if (hovered)
        {
            fill = COLOR_FRAME_HOVER;
        }
        platform_fill_round_rect(rect, radius, fill);

        const char* label = info.label;
        if (info.key == CalcKey::ANGLE_UNIT)
        {
            label = calc.angle_unit == AngleUnit::DEGREES ? "DEG" : "RAD";
        }

        bool large = info.group == KeyGroup::DIGIT || info.group == KeyGroup::OPERATOR ||
                     info.group == KeyGroup::EQUALS;
        float size = (large ? DIGIT_FONT_SIZE : FUNCTION_FONT_SIZE) * scale;
        platform_draw_text(label, rect, size, TextAlign::CENTER, key_label_color(info.group));
    }
}

static Color key_label_color(KeyGroup group)
{
    switch (group)
    {
        case KeyGroup::DIGIT:
            return COLOR_TEXT;
        case KeyGroup::OPERATOR:
            return COLOR_MARIGOLD;
        case KeyGroup::FUNCTION:
            return COLOR_TEAL;
        case KeyGroup::CONSTANT:
            return COLOR_LAVENDER;
        case KeyGroup::PAREN:
            return COLOR_CORNFLOWER;
        case KeyGroup::CLEAR:
            return COLOR_ACCENT;
        case KeyGroup::MODE:
            return COLOR_MINT;
        case KeyGroup::EQUALS:
            return COLOR_ON_ACCENT;
    }

    return COLOR_TEXT;
}

static const char* error_text(CalcError error)
{
    switch (error)
    {
        case CalcError::NONE:
            return "";
        case CalcError::SYNTAX:
            return "Incomplete expression";
        case CalcError::DIVIDE_BY_ZERO:
            return "Can't divide by zero";
        case CalcError::INVALID_INPUT:
            return "Invalid input";
        case CalcError::TOO_LARGE:
            return "Too large";
    }

    return "Error";
}
