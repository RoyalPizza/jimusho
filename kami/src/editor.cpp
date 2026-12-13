#include "editor.hpp"

#include "rtf.hpp"
#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

constexpr float INDENT_STEP_POINTS = 36.0f; // half an inch
constexpr float WHEEL_LINES = 3.0f;
constexpr float LINE_PIXELS = 20.0f; // one wheel line at 100% scale
constexpr float ZOOM_STEP = 1.1f;
constexpr int AUTOSCROLL_INTERVAL_MS = 50;
// Clicks this close together (pixels) count as one place for double and triple clicks.
constexpr float CLICK_SLOP = 4.0f;

static float scale_now();
static void refresh(App& app);
static void collapse(App& app, Position p);
static Position line_edge(App& app, bool end);
static Position vertical(App& app, float distance);
static void select_by_unit(App& app, Position p);
static void delete_selection(App& app);
static CharFormat insertion_format(const App& app);
static bool picture_at(App& app, float x, float y, Position& at);
static Rect handle_rect(Rect picture, float scale);
static std::string link_at(App& app, float x, float y);

bool editor_has_selection(const App& app)
{
    return document_compare(app.anchor, app.caret) != 0;
}

void editor_selection(const App& app, Position& start, Position& end)
{
    start = app.anchor;
    end = app.caret;
    if (document_compare(start, end) > 0)
    {
        std::swap(start, end);
    }
}

void editor_move_to(App& app, Position p, bool extend)
{
    app.caret = document_clamp(app.document, p);
    if (!extend)
    {
        app.anchor = app.caret;
    }
    app.typing_format_set = false;
    document_stop_merging(app.document);
}

bool editor_key(App& app, const PlatformEvent& event)
{
    Document& document = app.document;
    bool shift = event.shift;
    bool ctrl = event.ctrl;
    bool keep_column = false;

    switch (event.key)
    {
        case PlatformKey::LEFT:
            if (editor_has_selection(app) && !shift)
            {
                Position start;
                Position end;
                editor_selection(app, start, end);
                collapse(app, start);
            }
            else
            {
                editor_move_to(app,
                               ctrl ? document_previous_word(document, app.caret)
                                    : document_previous_char(document, app.caret),
                               shift);
            }
            break;

        case PlatformKey::RIGHT:
            if (editor_has_selection(app) && !shift)
            {
                Position start;
                Position end;
                editor_selection(app, start, end);
                collapse(app, end);
            }
            else
            {
                editor_move_to(app,
                               ctrl ? document_next_word(document, app.caret)
                                    : document_next_char(document, app.caret),
                               shift);
            }
            break;

        case PlatformKey::UP:
        case PlatformKey::DOWN:
        {
            Position target = vertical(app, event.key == PlatformKey::UP ? -1.0f : 1.0f);
            editor_move_to(app, target, shift);
            keep_column = true;
            break;
        }

        case PlatformKey::PAGE_UP:
        case PlatformKey::PAGE_DOWN:
        {
            float page = app.view.area.height * 0.9f;
            float distance = event.key == PlatformKey::PAGE_UP ? -page : page;
            Position target = vertical(app, distance);
            app.view.scroll_y += distance;
            view_clamp_scroll(app.view, scale_now());
            editor_move_to(app, target, shift);
            keep_column = true;
            break;
        }

        case PlatformKey::HOME:
            editor_move_to(app, ctrl ? document_start(document) : line_edge(app, false), shift);
            break;

        case PlatformKey::END:
            editor_move_to(app, ctrl ? document_end(document) : line_edge(app, true), shift);
            break;

        case PlatformKey::BACKSPACE:
        {
            if (editor_has_selection(app))
            {
                delete_selection(app);
                break;
            }
            Paragraph& paragraph = document.paragraphs[(size_t)app.caret.paragraph];
            if (app.caret.offset == 0 && paragraph.format.list != ListKind::NONE && !ctrl)
            {
                // Backspace at the start of a list item takes the bullet away first, as in Word.
                ParaFormat format;
                format.list = ListKind::NONE;
                document_set_para_format(document, app.caret.paragraph, app.caret.paragraph,
                                         format, PARA_LIST);
                break;
            }
            Position from = ctrl ? document_previous_word(document, app.caret)
                                 : document_previous_char(document, app.caret);
            app.caret = document_delete(document, from, app.caret);
            app.anchor = app.caret;
            break;
        }

        case PlatformKey::DELETE_KEY:
        {
            if (editor_has_selection(app))
            {
                delete_selection(app);
                break;
            }
            Position to = ctrl ? document_next_word(document, app.caret)
                               : document_next_char(document, app.caret);
            app.caret = document_delete(document, app.caret, to);
            app.anchor = app.caret;
            break;
        }

        case PlatformKey::ENTER:
        {
            const Paragraph& paragraph = document.paragraphs[(size_t)app.caret.paragraph];
            bool empty = !shift && paragraph.text.empty() && !editor_has_selection(app);
            if (empty && paragraph.format.list != ListKind::NONE)
            {
                // Enter on an empty list item ends the list, as in Word.
                ParaFormat format;
                format.list = ListKind::NONE;
                document_set_para_format(document, app.caret.paragraph, app.caret.paragraph,
                                         format, PARA_LIST);
                break;
            }
            if (empty &&
                (paragraph.format.style == Style::QUOTE || paragraph.format.style == Style::CODE))
            {
                // Enter on an empty quote or code line ends it.
                document_set_style(document, app.caret.paragraph, app.caret.paragraph,
                                   Style::NORMAL);
                app.typing_format_set = false;
                break;
            }
            editor_insert_text(app, shift ? LINE_BREAK : "\n", false);
            break;
        }

        case PlatformKey::TAB:
        {
            Position start;
            Position end;
            editor_selection(app, start, end);
            const Paragraph& paragraph = document.paragraphs[(size_t)app.caret.paragraph];
            bool list = paragraph.format.list != ListKind::NONE;
            bool list_start = list && app.caret.offset == 0;
            if (app.kind != FileKind::TEXT &&
                (start.paragraph != end.paragraph || list_start || (shift && list)) &&
                app_kind_allows(app, Command::INDENT_MORE))
            {
                editor_indent(app, shift ? -INDENT_STEP_POINTS : INDENT_STEP_POINTS);
                break;
            }
            if (shift)
            {
                return true;
            }
            editor_insert_text(app, "\t", true);
            break;
        }

        case PlatformKey::OTHER:
        case PlatformKey::ESCAPE:
        case PlatformKey::SPACE:
        case PlatformKey::PLUS:
        case PlatformKey::MINUS:
        case PlatformKey::LEFT_BRACKET:
        case PlatformKey::RIGHT_BRACKET:
        case PlatformKey::PERIOD:
        case PlatformKey::COMMA:
        case PlatformKey::F3:
        case PlatformKey::F4:
        case PlatformKey::F11:
        case PlatformKey::F12:
        case PlatformKey::ALT:
        case PlatformKey::LETTER:
        case PlatformKey::DIGIT:
            return false;
    }

    // Up and Down keep the column they started in; anything else forgets it.
    if (!keep_column)
    {
        app.desired_x = -1.0f;
    }
    editor_reveal_caret(app);
    return true;
}

bool editor_char(App& app, uint32_t codepoint)
{
    if (codepoint == '\t')
    {
        return false;
    }
    std::string text;
    utf8_append(text, codepoint);
    editor_insert_text(app, text, true);
    return true;
}

bool editor_mouse_down(App& app, const PlatformEvent& event)
{
    if (event.button != MouseButton::LEFT)
    {
        return false;
    }
    refresh(app);
    Position p = view_hit(app.view, app.document, event.x, event.y);

    // The corner handle of a selected picture: resize it.
    Position selected;
    Rect picture;
    if (editor_selected_picture(app, selected) && editor_picture_rect(app, selected, picture) &&
        contains_point(handle_rect(picture, scale_now()), event.x, event.y))
    {
        float ppp = app.view.pixels_per_point;
        app.resizing = true;
        app.resize_at = selected;
        app.resize_width = picture.width / ppp;
        app.resize_height = picture.height / ppp;
        app.resize_new_width = app.resize_width;
        app.resize_new_height = app.resize_height;
        app.resize_x = event.x;
        app.resize_y = event.y;
        return true;
    }
    // Ctrl+click on a link opens it.
    std::string link = link_at(app, event.x, event.y);
    if (event.ctrl && !link.empty())
    {
        if (!app.headless && !platform_open_url(link))
        {
            app.status = "Couldn't open " + link + ".";
        }
        return true;
    }
    // A click on a picture selects it.
    Position at;
    if (event.clicks == 1 && !event.shift && picture_at(app, event.x, event.y, at))
    {
        editor_move_to(app, at, false);
        editor_move_to(app, Position{ at.paragraph, at.offset + 3 }, true);
        app.click_count = 1;
        return true;
    }

    // Double-click from the platform; a third click on the same place makes a triple.
    bool same_place = std::fabs(event.x - app.last_click_x) <= CLICK_SLOP * scale_now() &&
                      std::fabs(event.y - app.last_click_y) <= CLICK_SLOP * scale_now();
    if (event.clicks == 2)
    {
        app.click_count = 2;
    }
    else if (same_place && app.click_count == 2)
    {
        app.click_count = 3;
    }
    else
    {
        app.click_count = 1;
    }
    app.last_click_x = event.x;
    app.last_click_y = event.y;

    app.selecting = true;
    app.desired_x = -1.0f;
    if (app.click_count == 1)
    {
        app.select_unit = 0;
        editor_move_to(app, p, event.shift);
        return true;
    }

    app.select_unit = app.click_count == 2 ? 1 : 2;
    if (app.select_unit == 1)
    {
        document_word_at(app.document, p, app.select_start, app.select_end);
    }
    else
    {
        app.select_start = Position{ p.paragraph, 0 };
        app.select_end =
            Position{ p.paragraph, app.document.paragraphs[(size_t)p.paragraph].text.size() };
    }
    editor_move_to(app, app.select_start, false);
    editor_move_to(app, app.select_end, true);
    return true;
}

bool editor_mouse_move(App& app, const PlatformEvent& event)
{
    if (app.resizing)
    {
        // Keeps the picture's shape; at least 8 points wide.
        float ppp = app.view.pixels_per_point;
        float width = std::max(8.0f, app.resize_width + (event.x - app.resize_x) / ppp);
        float ratio = app.resize_width > 0.0f ? app.resize_height / app.resize_width : 1.0f;
        app.resize_new_width = width;
        app.resize_new_height = width * ratio;
        return true;
    }
    if (!app.selecting)
    {
        std::string link = contains_point(app.view.area, event.x, event.y)
                               ? link_at(app, event.x, event.y)
                               : std::string();
        bool changed = link != app.hover_link || event.ctrl != app.hover_ctrl;
        app.hover_link = link;
        app.hover_ctrl = event.ctrl;
        return changed;
    }
    refresh(app);
    select_by_unit(app, view_hit(app.view, app.document, event.x, event.y));

    // Past the top or bottom: keep scrolling while the button is held.
    const Rect& area = app.view.area;
    bool outside = event.y < area.y || event.y > area.y + area.height;
    if (outside)
    {
        app.last_click_x = event.x;
        app.last_click_y = event.y;
        platform_start_timer(AUTOSCROLL_TIMER, AUTOSCROLL_INTERVAL_MS);
    }
    else
    {
        platform_stop_timer(AUTOSCROLL_TIMER);
    }
    return true;
}

bool editor_mouse_up(App& app, const PlatformEvent& event)
{
    (void)event;
    if (app.resizing)
    {
        app.resizing = false;
        if (std::fabs(app.resize_new_width - app.resize_width) > 0.5f)
        {
            document_set_picture_size(app.document, app.resize_at, app.resize_new_width,
                                      app.resize_new_height);
            app.anchor = app.resize_at;
            app.caret = Position{ app.resize_at.paragraph, app.resize_at.offset + 3 };
        }
        return true;
    }
    if (!app.selecting)
    {
        return false;
    }
    app.selecting = false;
    platform_stop_timer(AUTOSCROLL_TIMER);
    return true;
}

bool editor_wheel(App& app, const PlatformEvent& event)
{
    if (event.ctrl)
    {
        float zoom = event.wheel > 0.0f ? app.view.zoom * ZOOM_STEP : app.view.zoom / ZOOM_STEP;
        app.view.zoom = std::clamp(zoom, MIN_ZOOM, MAX_ZOOM);
        return true;
    }
    float distance = event.wheel * WHEEL_LINES * LINE_PIXELS * scale_now();
    if (event.shift || event.wheel_horizontal)
    {
        app.view.scroll_x -= event.wheel_horizontal ? -distance : distance;
    }
    else
    {
        app.view.scroll_y -= distance;
    }
    view_clamp_scroll(app.view, scale_now());
    return true;
}

bool editor_timer(App& app)
{
    if (!app.selecting)
    {
        platform_stop_timer(AUTOSCROLL_TIMER);
        return false;
    }
    const Rect& area = app.view.area;
    float y = app.last_click_y;
    float distance = y < area.y ? y - area.y : y - (area.y + area.height);
    app.view.scroll_y += distance * 0.5f;
    view_clamp_scroll(app.view, scale_now());
    refresh(app);
    select_by_unit(app, view_hit(app.view, app.document, app.last_click_x, y));
    return true;
}

void editor_insert_text(App& app, const std::string& text, bool typing)
{
    CharFormat format = insertion_format(app);
    app.caret = document_insert_text(app.document, app.anchor, app.caret, text, format, typing);
    app.anchor = app.caret;
    app.typing_format_set = false;
    app.desired_x = -1.0f;
    editor_reveal_caret(app);
}

CharFormat editor_current_format(const App& app)
{
    if (app.typing_format_set)
    {
        return app.typing_format;
    }
    if (editor_has_selection(app))
    {
        Position start;
        Position end;
        editor_selection(app, start, end);
        return document_format_at(app.document, document_next_char(app.document, start));
    }
    return document_format_at(app.document, app.caret);
}

const ParaFormat& editor_current_paragraph(const App& app)
{
    return app.document.paragraphs[(size_t)app.caret.paragraph].format;
}

void editor_set_char_format(App& app, const CharFormat& value, uint32_t mask)
{
    if (!editor_has_selection(app))
    {
        // Nothing selected: it applies to what's typed next (and to an empty paragraph).
        CharFormat format = editor_current_format(app);
        char_format_apply(format, value, mask);
        app.typing_format = format;
        app.typing_format_set = true;
        document_stop_merging(app.document);
        return;
    }
    Position anchor = app.anchor;
    Position caret = app.caret;
    document_set_char_format(app.document, anchor, caret, value, mask);
    app.anchor = anchor;
    app.caret = caret;
}

void editor_set_para_format(App& app, const ParaFormat& value, uint32_t mask)
{
    Position start;
    Position end;
    editor_selection(app, start, end);
    Position anchor = app.anchor;
    Position caret = app.caret;
    document_set_para_format(app.document, start.paragraph, end.paragraph, value, mask);
    app.anchor = anchor;
    app.caret = caret;
}

void editor_indent(App& app, float delta)
{
    Position start;
    Position end;
    editor_selection(app, start, end);
    Position anchor = app.anchor;
    Position caret = app.caret;
    document_indent(app.document, start.paragraph, end.paragraph, delta);
    app.anchor = anchor;
    app.caret = caret;
}

void editor_select_all(App& app)
{
    app.anchor = document_start(app.document);
    app.caret = document_end(app.document);
    app.typing_format_set = false;
}

void editor_copy(App& app)
{
    if (!editor_has_selection(app))
    {
        return;
    }
    Position start;
    Position end;
    editor_selection(app, start, end);
    Fragment fragment;
    document_copy(app.document, start, end, fragment);
    std::string rtf;
    rtf_write(fragment.paragraphs, fragment.pictures, rtf);
    std::string text = document_text(app.document, start, end, "\r\n");
    if (!app_clipboard_set(app, text, rtf))
    {
        app.status = "Couldn't copy to the clipboard.";
    }
}

void editor_cut(App& app)
{
    if (!editor_has_selection(app))
    {
        return;
    }
    editor_copy(app);
    delete_selection(app);
    editor_reveal_caret(app);
}

void editor_paste(App& app, bool plain)
{
    std::string rtf;
    if (!plain && app.kind != FileKind::TEXT && app_clipboard_rtf(app, rtf))
    {
        Fragment fragment;
        if (rtf_read(rtf, fragment) && !fragment.paragraphs.empty())
        {
            app_filter_fragment(app, fragment);
            app.caret = document_insert_fragment(app.document, app.anchor, app.caret, fragment);
            app.anchor = app.caret;
            app.typing_format_set = false;
            editor_reveal_caret(app);
            return;
        }
    }
    // A picture alone (a screenshot): RTF only, as Markdown needs a file.
    std::string png;
    if (!plain && !app.headless && !app_clipboard_has_text(app) && app.kind == FileKind::RTF &&
        platform_get_clipboard_picture(png))
    {
        Picture picture;
        int handle = platform_picture_create(png, picture.pixel_width, picture.pixel_height);
        platform_picture_destroy(handle);
        picture.bytes.swap(png);
        app.caret = document_insert_picture(app.document, app.anchor, app.caret, picture,
                                            (float)picture.pixel_width * 0.75f,
                                            (float)picture.pixel_height * 0.75f);
        app.anchor = app.caret;
        app.typing_format_set = false;
        editor_reveal_caret(app);
        return;
    }
    if (!plain && !app_clipboard_has_text(app) && app.kind == FileKind::MARKDOWN)
    {
        app.status = "Markdown pictures need a file: use Insert > Picture.";
        return;
    }
    std::string text;
    if (!app_clipboard_text(app, text))
    {
        app.status = "There's no text on the clipboard.";
        return;
    }
    editor_insert_text(app, text, false);
}

bool editor_find(App& app, bool forward)
{
    const std::string& needle = app.find.find_text;
    if (needle.empty())
    {
        return false;
    }
    Position start;
    Position end;
    editor_selection(app, start, end);
    Position from = forward ? end : start;
    Position found_start;
    Position found_end;
    if (!document_find(app.document, needle, from, forward, app.find.match_case, found_start,
                       found_end))
    {
        app.status = "\"" + needle + "\" wasn't found.";
        return false;
    }
    app.anchor = found_start;
    app.caret = found_end;
    app.typing_format_set = false;
    document_stop_merging(app.document);
    app.status.clear();
    editor_reveal_caret(app);
    return true;
}

bool editor_replace(App& app)
{
    // Replace what's selected if it's a match, then go on to the next one.
    const std::string& needle = app.find.find_text;
    Position start;
    Position end;
    editor_selection(app, start, end);
    if (!needle.empty() && start.paragraph == end.paragraph &&
        end.offset - start.offset == needle.size())
    {
        Position found_start;
        Position found_end;
        if (document_find(app.document, needle, start, true, app.find.match_case, found_start,
                          found_end) &&
            document_compare(found_start, start) == 0)
        {
            editor_insert_text(app, app.find.replace_text, false);
        }
    }
    return editor_find(app, true);
}

int editor_replace_all(App& app)
{
    int count = document_replace_all(app.document, app.find.find_text, app.find.replace_text,
                                     app.find.match_case);
    app.caret = document_clamp(app.document, app.caret);
    app.anchor = app.caret;
    char text[64];
    snprintf(text, sizeof(text), "Replaced %d.", count);
    app.status = text;
    return count;
}

void editor_reveal_caret(App& app)
{
    refresh(app);
    view_scroll_to(app.view, app.document, app.caret, scale_now());
}

static float scale_now()
{
    return platform_window_scale();
}

static void refresh(App& app)
{
    view_update(app.view, app.document, app.wrap_to_window, scale_now());
}

static void collapse(App& app, Position p)
{
    editor_move_to(app, p, false);
}

// The start or end of the line the caret is on.
static Position line_edge(App& app, bool end)
{
    refresh(app);
    float x = 0.0f;
    float y = 0.0f;
    float height = 0.0f;
    if (!view_caret(app.view, app.document, app.caret, x, y, height))
    {
        return app.caret;
    }
    float far = end ? 1.0e6f : -1.0e6f;
    Position p = view_hit(app.view, app.document, far, y + height * 0.5f);
    // A wrapped line's end hit lands after its trailing space; keep the caret on this line.
    if (end && p.paragraph == app.caret.paragraph && p.offset > 0)
    {
        const std::string& text = app.document.paragraphs[(size_t)p.paragraph].text;
        if (p.offset < text.size() && text[p.offset - 1] == ' ')
        {
            p.offset--;
        }
    }
    return p;
}

// The position about distance pixels up or down (one line for distance -1 or 1), keeping the
// column the caret had.
static Position vertical(App& app, float distance)
{
    refresh(app);
    float x = 0.0f;
    float y = 0.0f;
    float height = 0.0f;
    if (!view_caret(app.view, app.document, app.caret, x, y, height))
    {
        return app.caret;
    }
    if (app.desired_x < 0.0f)
    {
        app.desired_x = x;
    }
    float target_y = 0.0f;
    if (distance == -1.0f)
    {
        target_y = y - 1.0f;
    }
    else if (distance == 1.0f)
    {
        target_y = y + height + 1.0f;
    }
    else
    {
        target_y = y + height * 0.5f + distance;
    }

    const View& view = app.view;
    if (target_y < view.text_y)
    {
        return document_start(app.document);
    }
    if (target_y >= view.text_y + view.total_height)
    {
        return document_end(app.document);
    }
    Position p = view_hit(app.view, app.document, app.desired_x, target_y);

    // One line down or up that landed in the space between paragraphs: on to the next
    // paragraph's first line, or the previous one's last.
    int count = (int)app.document.paragraphs.size();
    bool down = distance == 1.0f && document_compare(p, app.caret) <= 0;
    bool up = distance == -1.0f && document_compare(p, app.caret) >= 0;
    if ((down && app.caret.paragraph + 1 < count) || (up && app.caret.paragraph > 0))
    {
        int index = app.caret.paragraph + (down ? 1 : -1);
        float origin_x = 0.0f;
        float origin_y = 0.0f;
        view_paragraph_origin(app.view, app.document, index, origin_x, origin_y);
        const LayoutEntry& entry = view_entry(app.view, app.document, index);
        float y_in = down ? origin_y + 1.0f : origin_y + std::max(entry.height - 1.0f, 0.0f);
        p = view_hit(app.view, app.document, app.desired_x, y_in);
    }
    return p;
}

// Extends a mouse selection to p, by characters, whole words or whole paragraphs.
static void select_by_unit(App& app, Position p)
{
    if (app.select_unit == 0)
    {
        app.caret = p;
        return;
    }

    Position unit_start;
    Position unit_end;
    if (app.select_unit == 1)
    {
        document_word_at(app.document, p, unit_start, unit_end);
    }
    else
    {
        unit_start = Position{ p.paragraph, 0 };
        unit_end =
            Position{ p.paragraph, app.document.paragraphs[(size_t)p.paragraph].text.size() };
    }
    if (document_compare(unit_start, app.select_start) < 0)
    {
        app.anchor = app.select_end;
        app.caret = unit_start;
    }
    else
    {
        app.anchor = app.select_start;
        app.caret = document_compare(unit_end, app.select_end) > 0 ? unit_end : app.select_end;
    }
}

static void delete_selection(App& app)
{
    app.caret = document_delete(app.document, app.anchor, app.caret);
    app.anchor = app.caret;
}

// What newly typed text looks like: the format set with nothing selected, or the first
// selected character's, or the character's before the caret. Typing at a link's end doesn't
// extend the link.
static CharFormat insertion_format(const App& app)
{
    CharFormat format = editor_current_format(app);
    if (!format.link.empty() && !app.typing_format_set)
    {
        Position start;
        Position end;
        editor_selection(app, start, end);
        const Paragraph& paragraph = app.document.paragraphs[(size_t)end.paragraph];
        bool inside =
            end.offset < paragraph.text.size() &&
            document_format_at(app.document, document_next_char(app.document, end)).link ==
                format.link;
        if (!inside)
        {
            format.link.clear();
            format.underline = false;
        }
    }
    return format;
}

bool editor_selected_picture(const App& app, Position& at)
{
    Position start;
    Position end;
    editor_selection(app, start, end);
    const Paragraph& paragraph = app.document.paragraphs[(size_t)start.paragraph];
    if (start.paragraph != end.paragraph || end.offset != start.offset + 3 ||
        paragraph.text.compare(start.offset, 3, PICTURE_CHAR) != 0)
    {
        return false;
    }
    at = start;
    return true;
}

bool editor_picture_rect(App& app, Position at, Rect& rect)
{
    float x = 0.0f;
    float y = 0.0f;
    view_paragraph_origin(app.view, app.document, at.paragraph, x, y);
    const LayoutEntry& entry = view_entry(app.view, app.document, at.paragraph);
    if (!platform_layout_picture_rect(entry.layout, at.offset, rect))
    {
        return false;
    }
    rect.x += x;
    rect.y += y;
    return true;
}

Rect editor_resize_handle(Rect picture)
{
    return handle_rect(picture, scale_now());
}

// The picture under (x, y), if any.
static bool picture_at(App& app, float x, float y, Position& at)
{
    Position p = view_hit(app.view, app.document, x, y);
    const std::string& text = app.document.paragraphs[(size_t)p.paragraph].text;
    size_t candidates[2] = { p.offset, p.offset >= 3 ? p.offset - 3 : text.size() };
    for (size_t offset : candidates)
    {
        if (offset + 3 > text.size() || text.compare(offset, 3, PICTURE_CHAR) != 0)
        {
            continue;
        }
        Rect rect;
        if (editor_picture_rect(app, Position{ p.paragraph, offset }, rect) &&
            contains_point(rect, x, y))
        {
            at = Position{ p.paragraph, offset };
            return true;
        }
    }
    return false;
}

static Rect handle_rect(Rect picture, float scale)
{
    float size = 9.0f * scale;
    return Rect{ picture.x + picture.width - size * 0.5f, picture.y + picture.height - size * 0.5f,
                 size, size };
}

// The address of the link under (x, y), or empty.
static std::string link_at(App& app, float x, float y)
{
    refresh(app);
    Position p = view_hit(app.view, app.document, x, y);
    const Paragraph& paragraph = app.document.paragraphs[(size_t)p.paragraph];
    if (p.offset >= paragraph.text.size())
    {
        return "";
    }
    // The character the point is over: the one after p, or before it if p is past the middle.
    std::string after = document_format_at(app.document, document_next_char(app.document, p)).link;
    std::string before = p.offset > 0 ? document_format_at(app.document, p).link : "";
    float cx = 0.0f;
    float cy = 0.0f;
    float ch = 0.0f;
    if (!view_caret(app.view, app.document, p, cx, cy, ch) || y < cy || y > cy + ch)
    {
        return "";
    }
    return x >= cx ? after : before;
}

bool contains_point(Rect rect, float x, float y)
{
    return x >= rect.x && y >= rect.y && x < rect.x + rect.width && y < rect.y + rect.height;
}
