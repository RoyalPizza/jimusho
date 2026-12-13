#include "app.hpp"

#include "editor.hpp"
#include "log.hpp"
#include "markdown.hpp"
#include "rtf.hpp"
#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <ctime>

constexpr const char* APP_NAME = "Kami";
constexpr float INDENT_STEP_POINTS = 36.0f;
constexpr float SPACE_AFTER_POINTS = 10.0f;
constexpr float POINTS_PER_INCH = 72.0f;
constexpr float ZOOM_STEP = 1.25f;

// The date and time formats Insert > Date and time offers (strftime).
static const char* const DATE_FORMATS[] = {
    "%m/%d/%Y", "%A, %B %d, %Y", "%d %B %Y", "%Y-%m-%d", "%I:%M %p", "%H:%M",
};
constexpr int DATE_FORMAT_COUNT = (int)(sizeof(DATE_FORMATS) / sizeof(DATE_FORMATS[0]));

static void new_document(App& app);
static void after_new_document(App& app);
static bool ask_discard(App& app, PendingAction action, const std::string& path);
static void run_pending(App& app, PendingAction action, const std::string& path);
static bool save_to(App& app, const std::string& path, FileKind kind);
static bool document_has_formatting(const Document& document);
static bool document_beyond_markdown(const Document& document);
static void toggle_list(App& app, ListKind kind);
static void set_style(App& app, Style style);
static void open_link_dialog(App& app);
static void load_pictures(App& app, const std::string& document_path);
static bool read_content(App& app, const std::string& path, const std::string& bytes,
                         Fragment& content);
static std::string folder_of(const std::string& path);
static bool has_extension(const std::string& path, const char* extension);
static void toggle_char(App& app, uint32_t mask);
static void set_align(App& app, Align align);
static void set_spacing(App& app, float spacing);
static bool parse_number(const std::string& text, float& value);
static std::string format_number(float value);

void app_init(App& app)
{
    new_document(app);
}

void app_run_command(App& app, Command command)
{
    if (!app_command_enabled(app, command))
    {
        return;
    }
    app.status.clear();

    switch (command)
    {
        case Command::NEW:
            if (!ask_discard(app, PendingAction::NEW, ""))
            {
                run_pending(app, PendingAction::NEW, "");
            }
            return;
        case Command::OPEN:
            if (!ask_discard(app, PendingAction::OPEN, ""))
            {
                run_pending(app, PendingAction::OPEN, "");
            }
            return;
        case Command::SAVE:
            app_save(app, false);
            return;
        case Command::SAVE_AS:
            app_save(app, true);
            return;
        case Command::EXIT:
            app_request_exit(app);
            return;

        case Command::UNDO:
            document_undo(app.document, app.anchor, app.caret);
            app.typing_format_set = false;
            editor_reveal_caret(app);
            return;
        case Command::REDO:
            document_redo(app.document, app.anchor, app.caret);
            app.typing_format_set = false;
            editor_reveal_caret(app);
            return;
        case Command::CUT:
            editor_cut(app);
            return;
        case Command::COPY:
            editor_copy(app);
            return;
        case Command::PASTE:
            editor_paste(app, false);
            return;
        case Command::PASTE_PLAIN:
            editor_paste(app, true);
            return;
        case Command::SELECT_ALL:
            editor_select_all(app);
            return;

        case Command::FIND:
        case Command::REPLACE:
        {
            app.find.open = true;
            app.find.replace = command == Command::REPLACE;
            app.field = Field::FIND;
            // Start from the selected text, as Word does.
            Position start;
            Position end;
            editor_selection(app, start, end);
            if (editor_has_selection(app) && start.paragraph == end.paragraph)
            {
                app.find.find_text = document_text(app.document, start, end, "");
            }
            return;
        }
        case Command::FIND_NEXT:
        case Command::FIND_PREVIOUS:
            if (app.find.find_text.empty())
            {
                app_run_command(app, Command::FIND);
                return;
            }
            editor_find(app, command == Command::FIND_NEXT);
            return;

        case Command::INSERT_DATE:
            app_insert_date(app, 0);
            return;

        case Command::BOLD:
            toggle_char(app, CHAR_BOLD);
            return;
        case Command::ITALIC:
            toggle_char(app, CHAR_ITALIC);
            return;
        case Command::UNDERLINE:
            toggle_char(app, CHAR_UNDERLINE);
            return;
        case Command::STRIKETHROUGH:
            toggle_char(app, CHAR_STRIKETHROUGH);
            return;
        case Command::GROW_FONT:
            editor_set_char_format(app, CharFormat{}, CHAR_GROW);
            return;
        case Command::SHRINK_FONT:
            editor_set_char_format(app, CharFormat{}, CHAR_SHRINK);
            return;

        case Command::ALIGN_LEFT:
            set_align(app, Align::LEFT);
            return;
        case Command::ALIGN_CENTER:
            set_align(app, Align::CENTER);
            return;
        case Command::ALIGN_RIGHT:
            set_align(app, Align::RIGHT);
            return;
        case Command::ALIGN_JUSTIFY:
            set_align(app, Align::JUSTIFY);
            return;
        case Command::BULLETS:
            toggle_list(app, ListKind::BULLET);
            return;
        case Command::NUMBERS:
            toggle_list(app, ListKind::NUMBER);
            return;
        case Command::CODE:
            toggle_char(app, CHAR_CODE);
            return;
        case Command::STYLE_NORMAL:
            set_style(app, Style::NORMAL);
            return;
        case Command::STYLE_HEADING_1:
            set_style(app, Style::HEADING_1);
            return;
        case Command::STYLE_HEADING_2:
            set_style(app, Style::HEADING_2);
            return;
        case Command::STYLE_HEADING_3:
            set_style(app, Style::HEADING_3);
            return;
        case Command::STYLE_QUOTE:
            set_style(app, Style::QUOTE);
            return;
        case Command::STYLE_CODE:
            set_style(app, Style::CODE);
            return;
        case Command::INSERT_LINK:
            open_link_dialog(app);
            return;
        case Command::INSERT_PICTURE:
        {
            std::string path;
            if (!app.headless && platform_open_picture_dialog(path))
            {
                app_insert_picture_file(app, path);
            }
            return;
        }
        case Command::INDENT_MORE:
            editor_indent(app, INDENT_STEP_POINTS);
            return;
        case Command::INDENT_LESS:
            editor_indent(app, -INDENT_STEP_POINTS);
            return;
        case Command::SPACING_1:
            set_spacing(app, 1.0f);
            return;
        case Command::SPACING_115:
            set_spacing(app, 1.15f);
            return;
        case Command::SPACING_15:
            set_spacing(app, 1.5f);
            return;
        case Command::SPACING_2:
            set_spacing(app, 2.0f);
            return;
        case Command::SPACE_AFTER:
        {
            ParaFormat format;
            format.space_after =
                editor_current_paragraph(app).space_after > 0.0f ? 0.0f : SPACE_AFTER_POINTS;
            editor_set_para_format(app, format, PARA_SPACE_AFTER);
            return;
        }
        case Command::PARAGRAPH:
        {
            const ParaFormat& current = editor_current_paragraph(app);
            app.dialog = Dialog{};
            app.dialog.kind = DialogKind::PARAGRAPH;
            app.dialog.left_text = format_number(current.left_indent / POINTS_PER_INCH);
            app.dialog.right_text = format_number(current.right_indent / POINTS_PER_INCH);
            app.dialog.after_text = format_number(current.space_after);
            app.dialog.spacing = current.line_spacing;
            app.dialog.align = current.align;
            app.field = Field::DIALOG;
            return;
        }

        case Command::ZOOM_IN:
            app.view.zoom = std::min(MAX_ZOOM, app.view.zoom * ZOOM_STEP);
            return;
        case Command::ZOOM_OUT:
            app.view.zoom = std::max(MIN_ZOOM, app.view.zoom / ZOOM_STEP);
            return;
        case Command::ZOOM_RESET:
            app.view.zoom = 1.0f;
            return;
        case Command::WRAP_TO_WINDOW:
            app.wrap_to_window = !app.wrap_to_window;
            app.view.scroll_x = 0.0f;
            return;
        case Command::DARK_PAGE:
            app.view.dark = !app.view.dark;
            return;
    }
}

bool app_command_enabled(const App& app, Command command)
{
    if (!app_kind_allows(app, command))
    {
        return false;
    }
    switch (command)
    {
        case Command::UNDO:
            return document_can_undo(app.document);
        case Command::REDO:
            return document_can_redo(app.document);
        case Command::CUT:
        case Command::COPY:
            return editor_has_selection(app);
        case Command::PASTE:
            return app_clipboard_has_text(app) || (!app.headless && app.kind != FileKind::TEXT &&
                                                   platform_clipboard_has_picture());
        case Command::PASTE_PLAIN:
            return app_clipboard_has_text(app);
        case Command::NEW:
        case Command::OPEN:
        case Command::SAVE:
        case Command::SAVE_AS:
        case Command::EXIT:
        case Command::SELECT_ALL:
        case Command::FIND:
        case Command::REPLACE:
        case Command::FIND_NEXT:
        case Command::FIND_PREVIOUS:
        case Command::INSERT_DATE:
        case Command::BOLD:
        case Command::ITALIC:
        case Command::UNDERLINE:
        case Command::STRIKETHROUGH:
        case Command::GROW_FONT:
        case Command::SHRINK_FONT:
        case Command::ALIGN_LEFT:
        case Command::ALIGN_CENTER:
        case Command::ALIGN_RIGHT:
        case Command::ALIGN_JUSTIFY:
        case Command::BULLETS:
        case Command::NUMBERS:
        case Command::CODE:
        case Command::STYLE_NORMAL:
        case Command::STYLE_HEADING_1:
        case Command::STYLE_HEADING_2:
        case Command::STYLE_HEADING_3:
        case Command::STYLE_QUOTE:
        case Command::STYLE_CODE:
        case Command::INSERT_LINK:
        case Command::INSERT_PICTURE:
        case Command::INDENT_MORE:
        case Command::INDENT_LESS:
        case Command::SPACING_1:
        case Command::SPACING_115:
        case Command::SPACING_15:
        case Command::SPACING_2:
        case Command::SPACE_AFTER:
        case Command::PARAGRAPH:
        case Command::ZOOM_IN:
        case Command::ZOOM_OUT:
        case Command::ZOOM_RESET:
        case Command::WRAP_TO_WINDOW:
        case Command::DARK_PAGE:
            return true;
    }
    return true;
}

bool app_command_checked(const App& app, Command command)
{
    CharFormat format = editor_current_format(app);
    const ParaFormat& paragraph = editor_current_paragraph(app);
    switch (command)
    {
        case Command::BOLD:
            return format.bold;
        case Command::ITALIC:
            return format.italic;
        case Command::UNDERLINE:
            return format.underline;
        case Command::STRIKETHROUGH:
            return format.strikethrough;
        case Command::ALIGN_LEFT:
            return paragraph.align == Align::LEFT;
        case Command::ALIGN_CENTER:
            return paragraph.align == Align::CENTER;
        case Command::ALIGN_RIGHT:
            return paragraph.align == Align::RIGHT;
        case Command::ALIGN_JUSTIFY:
            return paragraph.align == Align::JUSTIFY;
        case Command::BULLETS:
            return paragraph.list == ListKind::BULLET;
        case Command::NUMBERS:
            return paragraph.list == ListKind::NUMBER;
        case Command::CODE:
            return format.code;
        case Command::STYLE_NORMAL:
            return paragraph.style == Style::NORMAL;
        case Command::STYLE_HEADING_1:
            return paragraph.style == Style::HEADING_1;
        case Command::STYLE_HEADING_2:
            return paragraph.style == Style::HEADING_2;
        case Command::STYLE_HEADING_3:
            return paragraph.style == Style::HEADING_3;
        case Command::STYLE_QUOTE:
            return paragraph.style == Style::QUOTE;
        case Command::STYLE_CODE:
            return paragraph.style == Style::CODE;
        case Command::SPACING_1:
            return std::fabs(paragraph.line_spacing - 1.0f) < 0.01f;
        case Command::SPACING_115:
            return std::fabs(paragraph.line_spacing - 1.15f) < 0.01f;
        case Command::SPACING_15:
            return std::fabs(paragraph.line_spacing - 1.5f) < 0.01f;
        case Command::SPACING_2:
            return std::fabs(paragraph.line_spacing - 2.0f) < 0.01f;
        case Command::SPACE_AFTER:
            return paragraph.space_after > 0.0f;
        case Command::WRAP_TO_WINDOW:
            return app.wrap_to_window;
        case Command::DARK_PAGE:
            return app.view.dark;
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
        case Command::INDENT_MORE:
        case Command::INDENT_LESS:
        case Command::INSERT_LINK:
        case Command::INSERT_PICTURE:
        case Command::PARAGRAPH:
        case Command::ZOOM_IN:
        case Command::ZOOM_OUT:
        case Command::ZOOM_RESET:
            return false;
    }
    return false;
}

bool app_open_path(App& app, const std::string& path, bool force)
{
    if (!force && ask_discard(app, PendingAction::OPEN_PATH, path))
    {
        return true;
    }

    std::string bytes;
    std::string error;
    if (!platform_read_file(path, bytes, error))
    {
        app_show_message(app, error);
        return false;
    }

    Fragment content;
    if (!read_content(app, path, bytes, content))
    {
        return false;
    }

    view_clear(app.view);
    view_forget_pictures(app.view);
    document_set(app.document, content);
    load_pictures(app, path);
    app.path = path;
    app.plain_text_confirmed = false;
    after_new_document(app);
    return true;
}

void app_request_exit(App& app)
{
    if (!ask_discard(app, PendingAction::EXIT, ""))
    {
        app.quit = true;
    }
}

void app_finish_discard(App& app, bool save_first)
{
    PendingAction action = app.dialog.pending;
    std::string path = app.dialog.pending_path;
    app.dialog = Dialog{};
    app.field = Field::NONE;
    if (save_first && !app_save(app, false))
    {
        return;
    }
    run_pending(app, action, path);
}

bool app_save(App& app, bool save_as)
{
    bool needs_dialog = save_as || app.path.empty();
    if (!needs_dialog && platform_file_is_read_only(app.path))
    {
        app.status = "The file is read-only: choose where to save a copy.";
        needs_dialog = true;
    }

    std::string path = app.path;
    FileKind kind = app.kind;
    if (needs_dialog)
    {
        if (app.headless || !platform_save_file_dialog(app.path, kind, path))
        {
            return false;
        }
    }

    // Plain text and Markdown lose what they can't hold: ask once.
    bool loses = (kind == FileKind::TEXT && document_has_formatting(app.document)) ||
                 (kind == FileKind::MARKDOWN && document_beyond_markdown(app.document));
    if (loses && !app.plain_text_confirmed)
    {
        app.dialog = Dialog{};
        app.dialog.kind = DialogKind::PLAIN_TEXT;
        app.dialog.pending_path = path;
        app.dialog.save_kind = kind;
        app.dialog.message =
            kind == FileKind::TEXT
                ? "Saving as plain text loses fonts, colours and other formatting. Save anyway?"
                : "Markdown keeps bold, italic, strikethrough, code, headings, lists, links and "
                  "pictures from files. Fonts, sizes, colours, underline and alignment are lost. "
                  "Save anyway?";
        return false;
    }
    return save_to(app, path, kind);
}

bool app_save_plain_confirmed(App& app)
{
    std::string path = app.dialog.pending_path;
    FileKind kind = app.dialog.save_kind;
    app.dialog = Dialog{};
    app.plain_text_confirmed = true;
    return save_to(app, path, kind);
}

bool app_kind_allows(const App& app, Command command)
{
    bool text = app.kind == FileKind::TEXT;
    bool markdown = app.kind == FileKind::MARKDOWN;
    switch (command)
    {
        case Command::BOLD:
        case Command::ITALIC:
        case Command::STRIKETHROUGH:
        case Command::BULLETS:
        case Command::NUMBERS:
        case Command::CODE:
        case Command::STYLE_NORMAL:
        case Command::STYLE_HEADING_1:
        case Command::STYLE_HEADING_2:
        case Command::STYLE_HEADING_3:
        case Command::STYLE_QUOTE:
        case Command::STYLE_CODE:
        case Command::INSERT_LINK:
        case Command::INSERT_PICTURE:
            return !text;
        case Command::INDENT_MORE:
        case Command::INDENT_LESS:
            // Markdown indents only list items (nesting).
            return !text && (!markdown || editor_current_paragraph(app).list != ListKind::NONE);
        case Command::UNDERLINE:
        case Command::GROW_FONT:
        case Command::SHRINK_FONT:
        case Command::ALIGN_LEFT:
        case Command::ALIGN_CENTER:
        case Command::ALIGN_RIGHT:
        case Command::ALIGN_JUSTIFY:
        case Command::SPACING_1:
        case Command::SPACING_115:
        case Command::SPACING_15:
        case Command::SPACING_2:
        case Command::SPACE_AFTER:
        case Command::PARAGRAPH:
            return app.kind == FileKind::RTF;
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
        case Command::ZOOM_IN:
        case Command::ZOOM_OUT:
        case Command::ZOOM_RESET:
        case Command::WRAP_TO_WINDOW:
        case Command::DARK_PAGE:
            return true;
    }
    return true;
}

void app_filter_fragment(const App& app, Fragment& fragment)
{
    if (app.kind == FileKind::RTF)
    {
        return;
    }
    for (Paragraph& paragraph : fragment.paragraphs)
    {
        ParaFormat& format = paragraph.format;
        if (app.kind == FileKind::TEXT)
        {
            // Plain text: the words only.
            std::string text;
            for (size_t i = 0; i < paragraph.text.size(); i++)
            {
                if (paragraph.text.compare(i, 3, PICTURE_CHAR) == 0)
                {
                    i += 2;
                    continue;
                }
                text.push_back(paragraph.text[i]);
            }
            paragraph.text = text;
            paragraph.format = ParaFormat{};
            paragraph.runs.assign(1, Run{ 0, CharFormat{} });
            continue;
        }
        // Markdown: styles, lists and the marks it has; the looks come from the styles.
        Style style = format.style;
        ListKind list = format.list;
        float indent = list != ListKind::NONE ? format.left_indent : 0.0f;
        format = ParaFormat{};
        format.style = style;
        style_para_format(style, format);
        format.list = list;
        format.left_indent = std::max(format.left_indent, indent);
        for (size_t r = 0; r < paragraph.runs.size(); r++)
        {
            CharFormat& chr = paragraph.runs[r].format;
            CharFormat kept = style_char_format(style, CharFormat{});
            kept.bold = chr.bold || kept.bold;
            kept.italic = chr.italic;
            kept.strikethrough = chr.strikethrough;
            kept.code = chr.code;
            kept.link = chr.link;
            kept.raw = chr.raw;
            int index = chr.picture - 1;
            bool has_path = index >= 0 && index < (int)fragment.pictures.size() &&
                            !fragment.pictures[(size_t)index].path.empty();
            if (has_path)
            {
                kept.picture = chr.picture;
                kept.picture_width = chr.picture_width;
                kept.picture_height = chr.picture_height;
            }
            chr = kept;
        }
        // Pictures without a file can't be written to Markdown: they go.
        for (size_t r = paragraph.runs.size(); r-- > 0;)
        {
            const Run& run = paragraph.runs[r];
            size_t end = r + 1 < paragraph.runs.size() ? paragraph.runs[r + 1].start
                                                       : paragraph.text.size();
            bool lost_picture =
                run.format.picture == 0 && paragraph.text.compare(run.start, 3, PICTURE_CHAR) == 0;
            if (lost_picture)
            {
                size_t length = end - run.start;
                paragraph.text.erase(run.start, length);
                for (size_t k = r + 1; k < paragraph.runs.size(); k++)
                {
                    paragraph.runs[k].start -= length;
                }
                paragraph.runs.erase(paragraph.runs.begin() + (ptrdiff_t)r);
            }
        }
        if (paragraph.runs.empty())
        {
            paragraph.runs.push_back(Run{ 0, style_char_format(style, CharFormat{}) });
        }
        paragraph.runs[0].start = 0;
    }
}

bool app_apply_link_dialog(App& app)
{
    Dialog dialog = app.dialog;
    std::string address = dialog.link_address;
    size_t begin = address.find_first_not_of(" \t");
    size_t end = address.find_last_not_of(" \t");
    address = begin == std::string::npos ? "" : address.substr(begin, end - begin + 1);
    if (address.empty())
    {
        return false;
    }
    // A bare web address gets its https://.
    if (address.find(':') == std::string::npos && address.find('.') != std::string::npos &&
        address[0] != '.' && address[0] != '/' && address[0] != '#' && address.find('/') != 0)
    {
        if (address.compare(0, 4, "www.") == 0)
        {
            address = "https://" + address;
        }
    }
    std::string text = dialog.link_text.empty() ? address : dialog.link_text;
    app.dialog = Dialog{};
    app.field = Field::NONE;

    CharFormat format = document_format_at(app.document, dialog.link_start);
    format.link = address;
    format.picture = 0;
    Position start = dialog.link_start;
    Position after =
        document_insert_text(app.document, start, dialog.link_end, text, format, false);
    app.anchor = after;
    app.caret = after;
    app.typing_format_set = false;
    editor_reveal_caret(app);
    return true;
}

void app_remove_link(App& app)
{
    Dialog dialog = app.dialog;
    app.dialog = Dialog{};
    app.field = Field::NONE;
    if (!dialog.editing_link)
    {
        return;
    }
    CharFormat none;
    document_set_char_format(app.document, dialog.link_start, dialog.link_end, none, CHAR_LINK);
    app.anchor = dialog.link_end;
    app.caret = dialog.link_end;
}

bool app_insert_picture_file(App& app, const std::string& path)
{
    std::string bytes;
    std::string error;
    if (!platform_read_file(path, bytes, error))
    {
        app_show_message(app, error);
        return false;
    }
    Picture picture;
    picture.jpeg =
        bytes.size() > 3 && (unsigned char)bytes[0] == 0xFF && (unsigned char)bytes[1] == 0xD8;
    bool png = bytes.size() > 8 && bytes.compare(1, 3, "PNG") == 0;
    if (!picture.jpeg && !png)
    {
        std::string converted;
        if (!platform_picture_to_png(bytes, converted))
        {
            app_show_message(app, "Kami can't read that picture.");
            return false;
        }
        bytes.swap(converted);
    }
    int handle = platform_picture_create(bytes, picture.pixel_width, picture.pixel_height);
    if (handle == 0)
    {
        app_show_message(app, "Kami can't read that picture.");
        return false;
    }
    platform_picture_destroy(handle);
    picture.bytes.swap(bytes);
    if (app.kind == FileKind::MARKDOWN)
    {
        // Markdown points at the file: relative to the document when it's beside or below it.
        std::string folder = folder_of(app.path);
        picture.path = path;
        if (!folder.empty() && path.size() > folder.size() + 1 &&
            path.compare(0, folder.size(), folder) == 0)
        {
            picture.path = path.substr(folder.size() + 1);
        }
        for (char& c : picture.path)
        {
            c = c == '\\' ? '/' : c;
        }
        size_t slash = path.find_last_of("\\/");
        picture.alt = slash == std::string::npos ? path : path.substr(slash + 1);
        size_t dot = picture.alt.find_last_of('.');
        picture.alt = dot == std::string::npos ? picture.alt : picture.alt.substr(0, dot);
    }
    float width = (float)picture.pixel_width * 0.75f;
    float height = (float)picture.pixel_height * 0.75f;
    app.caret =
        document_insert_picture(app.document, app.anchor, app.caret, picture, width, height);
    app.anchor = app.caret;
    app.typing_format_set = false;
    editor_reveal_caret(app);
    return true;
}

bool app_apply_paragraph_dialog(App& app)
{
    Dialog& dialog = app.dialog;
    float left = 0.0f;
    float right = 0.0f;
    float after = 0.0f;
    if (!parse_number(dialog.left_text, left) || !parse_number(dialog.right_text, right) ||
        !parse_number(dialog.after_text, after))
    {
        return false;
    }
    ParaFormat format;
    format.left_indent = std::clamp(left, 0.0f, 20.0f) * POINTS_PER_INCH;
    format.right_indent = std::clamp(right, 0.0f, 20.0f) * POINTS_PER_INCH;
    format.space_after = std::clamp(after, 0.0f, 1000.0f);
    format.line_spacing = dialog.spacing;
    format.align = dialog.align;
    editor_set_para_format(app, format,
                           PARA_LEFT_INDENT | PARA_RIGHT_INDENT | PARA_SPACE_AFTER |
                               PARA_LINE_SPACING | PARA_ALIGN);
    app.dialog = Dialog{};
    app.field = Field::NONE;
    return true;
}

void app_insert_date(App& app, int format)
{
    std::vector<std::string> choices = app_date_choices();
    format = std::clamp(format, 0, (int)choices.size() - 1);
    editor_insert_text(app, choices[(size_t)format], false);
}

std::vector<std::string> app_date_choices()
{
    std::vector<std::string> choices;
    time_t now = time(nullptr);
    const struct tm* local = localtime(&now);
    for (int i = 0; i < DATE_FORMAT_COUNT && local != nullptr; i++)
    {
        char text[128];
        if (strftime(text, sizeof(text), DATE_FORMATS[i], local) > 0)
        {
            choices.push_back(text);
        }
    }
    return choices;
}

void app_update_title(App& app)
{
    std::string title = app_file_name(app) + " - " + APP_NAME;
    if (document_is_modified(app.document))
    {
        title = "\xE2\x80\xA2 " + title; // a bullet: unsaved changes
    }
    if (title != app.last_title)
    {
        app.last_title = title;
        platform_set_window_title(title.c_str());
    }
}

void app_show_message(App& app, const std::string& message)
{
    log_warning("%s", message.c_str());
    app.dialog = Dialog{};
    app.dialog.kind = DialogKind::MESSAGE;
    app.dialog.message = message;
}

std::string app_file_name(const App& app)
{
    if (app.path.empty())
    {
        return "Document";
    }
    size_t slash = app.path.find_last_of("\\/");
    return slash == std::string::npos ? app.path : app.path.substr(slash + 1);
}

bool app_clipboard_set(App& app, const std::string& text, const std::string& rtf)
{
    if (app.headless)
    {
        app.test_clipboard_text = text;
        app.test_clipboard_rtf = rtf;
        return true;
    }
    return platform_set_clipboard(text, rtf);
}

bool app_clipboard_rtf(const App& app, std::string& rtf)
{
    if (app.headless)
    {
        rtf = app.test_clipboard_rtf;
        return !rtf.empty();
    }
    return platform_get_clipboard_rtf(rtf);
}

bool app_clipboard_text(const App& app, std::string& text)
{
    if (app.headless)
    {
        text = app.test_clipboard_text;
        return !text.empty();
    }
    return platform_get_clipboard_text(text);
}

bool app_clipboard_has_text(const App& app)
{
    if (app.headless)
    {
        return !app.test_clipboard_text.empty();
    }
    return platform_clipboard_has_text();
}

static void new_document(App& app)
{
    view_clear(app.view);
    view_forget_pictures(app.view);
    // Spaced like a Markdown file Kami opens, so it looks the same after saving.
    ParaFormat spaced;
    spaced.space_after = MARKDOWN_BLOCK_SPACE;
    document_init(app.document, CharFormat{}, spaced);
    app.path.clear();
    // New documents are Markdown, the owner's usual format; Save As picks another.
    app.kind = FileKind::MARKDOWN;
    app.text_info = TextInfo{};
    app.plain_text_confirmed = false;
    after_new_document(app);
}

static void after_new_document(App& app)
{
    app.anchor = Position{};
    app.caret = Position{};
    app.desired_x = -1.0f;
    app.typing_format_set = false;
    app.selecting = false;
    app.view.scroll_x = 0.0f;
    app.view.scroll_y = 0.0f;
    app_update_title(app);
}

static bool ask_discard(App& app, PendingAction action, const std::string& path)
{
    if (!document_is_modified(app.document))
    {
        return false;
    }
    app.dialog = Dialog{};
    app.dialog.kind = DialogKind::DISCARD;
    app.dialog.pending = action;
    app.dialog.pending_path = path;
    app.dialog.message = "Save changes to " + app_file_name(app) + "?";
    return true;
}

static void run_pending(App& app, PendingAction action, const std::string& path)
{
    switch (action)
    {
        case PendingAction::NONE:
            return;
        case PendingAction::NEW:
            new_document(app);
            return;
        case PendingAction::OPEN:
        {
            std::string chosen;
            if (!app.headless && platform_open_file_dialog(chosen))
            {
                app_open_path(app, chosen, true);
            }
            return;
        }
        case PendingAction::OPEN_PATH:
            app_open_path(app, path, true);
            return;
        case PendingAction::EXIT:
            app.quit = true;
            return;
    }
}

static bool save_to(App& app, const std::string& path, FileKind kind)
{
    std::string bytes;
    switch (kind)
    {
        case FileKind::RTF:
            rtf_write(app.document.paragraphs, app.document.pictures, bytes);
            break;
        case FileKind::TEXT:
        case FileKind::MARKDOWN:
        {
            std::string text;
            int dropped = 0;
            if (kind == FileKind::TEXT)
            {
                text = document_text(app.document, document_start(app.document),
                                     document_end(app.document), "\n");
            }
            else
            {
                markdown_write(app.document.paragraphs, app.document.pictures, text, dropped);
            }
            bool same_kind = app.kind == FileKind::TEXT || app.kind == FileKind::MARKDOWN;
            TextInfo info = same_kind ? app.text_info : TextInfo{};
            if (info.encoding == TextEncoding::WINDOWS_1252)
            {
                info.encoding = TextEncoding::UTF8; // so no character is lost
            }
            text_encode(text, info, bytes);
            if (dropped > 0)
            {
                app.status = "Pasted pictures have no file, so Markdown leaves them out.";
            }
            break;
        }
    }

    std::string error;
    if (!platform_write_file(path, bytes, error))
    {
        app_show_message(app, error);
        return false;
    }
    FileKind old_kind = app.kind;
    app.path = path;
    app.kind = kind;
    document_mark_saved(app.document);
    app_update_title(app);
    std::string note = app.status;
    app.status = "Saved " + app_file_name(app) + "." + (note.empty() ? "" : " " + note);

    // Saved as a simpler kind: show what the file now holds.
    if (kind != old_kind && kind != FileKind::RTF)
    {
        Position caret = app.caret;
        Fragment content;
        if (read_content(app, path, bytes, content))
        {
            view_clear(app.view);
            view_forget_pictures(app.view);
            document_set(app.document, content);
            load_pictures(app, path);
            app.caret = document_clamp(app.document, caret);
            app.anchor = app.caret;
            app_update_title(app);
        }
    }
    return true;
}

// Anything plain text can't keep: a format other than the default anywhere.
static bool document_has_formatting(const Document& document)
{
    CharFormat plain;
    ParaFormat plain_paragraph;
    for (const Paragraph& paragraph : document.paragraphs)
    {
        const ParaFormat& format = paragraph.format;
        if (format.align != plain_paragraph.align || format.left_indent != 0.0f ||
            format.right_indent != 0.0f || format.line_spacing != 1.0f ||
            format.space_after != 0.0f || format.list != ListKind::NONE ||
            format.style != Style::NORMAL)
        {
            return true;
        }
        for (const Run& run : paragraph.runs)
        {
            if (!char_format_equal(run.format, plain) && !paragraph.text.empty())
            {
                return true;
            }
        }
    }
    return false;
}

static void toggle_char(App& app, uint32_t mask)
{
    CharFormat current = editor_current_format(app);
    CharFormat value;
    value.bold = !current.bold;
    value.italic = !current.italic;
    value.underline = !current.underline;
    value.strikethrough = !current.strikethrough;
    editor_set_char_format(app, value, mask);
}

static void set_align(App& app, Align align)
{
    ParaFormat format;
    format.align = align;
    editor_set_para_format(app, format, PARA_ALIGN);
}

static void set_spacing(App& app, float spacing)
{
    ParaFormat format;
    format.line_spacing = spacing;
    editor_set_para_format(app, format, PARA_LINE_SPACING);
}

static bool parse_number(const std::string& text, float& value)
{
    if (text.empty() || text.size() > 8)
    {
        return false;
    }
    char* end = nullptr;
    value = strtof(text.c_str(), &end);
    return end != nullptr && *end == '\0' && std::isfinite(value) && value >= 0.0f;
}

static std::string format_number(float value)
{
    char text[32];
    snprintf(text, sizeof(text), "%g", std::round(value * 100.0f) / 100.0f);
    return text;
}

// Anything Markdown can't hold: looks other than a style's own, alignment and spacing, and
// pictures without a file.
static bool document_beyond_markdown(const Document& document)
{
    for (const Paragraph& paragraph : document.paragraphs)
    {
        const ParaFormat& format = paragraph.format;
        ParaFormat look;
        style_para_format(format.style, look);
        float indent = format.list != ListKind::NONE ? 0.0f : format.left_indent;
        if (format.align != Align::LEFT || format.line_spacing != 1.0f ||
            format.right_indent != 0.0f || indent != look.left_indent)
        {
            return true;
        }
        for (const Run& run : paragraph.runs)
        {
            if (paragraph.text.empty())
            {
                break;
            }
            const CharFormat& chr = run.format;
            CharFormat style = style_char_format(format.style, CharFormat{});
            if (chr.underline || chr.highlight != NO_HIGHLIGHT || chr.size != style.size ||
                (chr.font != style.font && !chr.code) || chr.color != style.color)
            {
                return true;
            }
            const Picture* picture = document_picture(document, chr);
            if (chr.picture > 0 && (picture == nullptr || picture->path.empty()))
            {
                return true;
            }
        }
    }
    return false;
}

static void toggle_list(App& app, ListKind kind)
{
    ParaFormat format;
    format.list = editor_current_paragraph(app).list == kind ? ListKind::NONE : kind;
    editor_set_para_format(app, format, PARA_LIST);
}

static void set_style(App& app, Style style)
{
    Position start;
    Position end;
    editor_selection(app, start, end);
    Position anchor = app.anchor;
    Position caret = app.caret;
    document_set_style(app.document, start.paragraph, end.paragraph, style);
    app.anchor = anchor;
    app.caret = caret;
    app.typing_format_set = false;
}

// Insert > Link: edits the link the caret is in, or makes one of the selection.
static void open_link_dialog(App& app)
{
    Dialog dialog;
    dialog.kind = DialogKind::LINK;
    Position start;
    Position end;
    editor_selection(app, start, end);
    CharFormat format = editor_current_format(app);
    if (!format.link.empty())
    {
        // The whole stretch of that link around the caret.
        const Paragraph& paragraph = app.document.paragraphs[(size_t)app.caret.paragraph];
        size_t from = app.caret.offset;
        size_t to = app.caret.offset;
        for (size_t r = 0; r < paragraph.runs.size(); r++)
        {
            const Run& run = paragraph.runs[r];
            size_t run_end = r + 1 < paragraph.runs.size() ? paragraph.runs[r + 1].start
                                                           : paragraph.text.size();
            if (run.format.link != format.link)
            {
                continue;
            }
            bool touches = run.start <= to && run_end >= from;
            if (touches)
            {
                from = std::min(from, run.start);
                to = std::max(to, run_end);
            }
        }
        start = Position{ app.caret.paragraph, from };
        end = Position{ app.caret.paragraph, to };
        dialog.editing_link = true;
        dialog.link_address = format.link;
    }
    if (start.paragraph == end.paragraph)
    {
        dialog.link_text = document_text(app.document, start, end, "");
    }
    else
    {
        end = start;
    }
    dialog.link_start = start;
    dialog.link_end = end;
    dialog.focus = dialog.link_text.empty() ? 0 : 1;
    app.dialog = dialog;
    app.field = Field::DIALOG;
}

// Reads a file's bytes as RTF, Markdown (by its extension) or plain text.
static bool read_content(App& app, const std::string& path, const std::string& bytes,
                         Fragment& content)
{
    if (rtf_detect(bytes))
    {
        if (!rtf_read(bytes, content))
        {
            app_show_message(app, "The file looks like RTF but can't be read.");
            return false;
        }
        app.kind = FileKind::RTF;
        return true;
    }
    std::string text;
    text_decode(bytes, text, app.text_info);
    if (has_extension(path, ".md") || has_extension(path, ".markdown"))
    {
        markdown_read(text, content);
        app.kind = FileKind::MARKDOWN;
        return true;
    }
    // Plain text: one paragraph per line, in Kami's default format.
    Document scratch;
    document_init(scratch, CharFormat{});
    document_insert_text(scratch, Position{}, Position{}, text, CharFormat{}, false);
    content.paragraphs = scratch.paragraphs;
    content.pictures.clear();
    app.kind = FileKind::TEXT;
    return true;
}

// Markdown's pictures: read from their files, beside the document.
static void load_pictures(App& app, const std::string& document_path)
{
    std::string folder = folder_of(document_path);
    for (Picture& picture : app.document.pictures)
    {
        if (!picture.bytes.empty() || picture.path.empty() ||
            picture.path.find("://") != std::string::npos)
        {
            continue;
        }
        std::string path = picture.path;
        bool absolute = path.size() > 1 && (path[1] == ':' || path[0] == '/' || path[0] == '\\');
        if (!absolute && !folder.empty())
        {
            path = folder + "\\" + path;
        }
        std::string bytes;
        std::string error;
        if (!platform_read_file(path, bytes, error))
        {
            continue;
        }
        picture.jpeg =
            bytes.size() > 3 && (unsigned char)bytes[0] == 0xFF && (unsigned char)bytes[1] == 0xD8;
        bool png = bytes.size() > 8 && bytes.compare(1, 3, "PNG") == 0;
        if (!picture.jpeg && !png)
        {
            std::string converted;
            if (!platform_picture_to_png(bytes, converted))
            {
                continue;
            }
            bytes.swap(converted);
        }
        int handle = platform_picture_create(bytes, picture.pixel_width, picture.pixel_height);
        platform_picture_destroy(handle);
        picture.bytes.swap(bytes);
    }
}

static std::string folder_of(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

static bool has_extension(const std::string& path, const char* extension)
{
    std::string lower;
    for (char c : path)
    {
        lower.push_back((char)tolower((unsigned char)c));
    }
    size_t length = strlen(extension);
    return lower.size() >= length && lower.compare(lower.size() - length, length, extension) == 0;
}
