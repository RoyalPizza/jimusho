#pragma once

#include "document.hpp"
#include "platform.hpp"
#include "text_file.hpp"

#include <cstdint>
#include <string>
#include <vector>

// The running app: the document, how it's shown, the caret and selection, find and replace,
// and the dialogs. Shared by app.cpp (commands and files), view.cpp (layout and geometry),
// editor.cpp (the caret, typing, the mouse in the text) and ui.cpp (everything around it).

enum class Command
{
    NEW,
    OPEN,
    SAVE,
    SAVE_AS,
    EXIT,
    UNDO,
    REDO,
    CUT,
    COPY,
    PASTE,
    PASTE_PLAIN,
    SELECT_ALL,
    FIND,
    REPLACE,
    FIND_NEXT,
    FIND_PREVIOUS,
    INSERT_DATE,
    BOLD,
    ITALIC,
    UNDERLINE,
    STRIKETHROUGH,
    GROW_FONT,
    SHRINK_FONT,
    ALIGN_LEFT,
    ALIGN_CENTER,
    ALIGN_RIGHT,
    ALIGN_JUSTIFY,
    BULLETS,
    NUMBERS,
    CODE,
    STYLE_NORMAL,
    STYLE_HEADING_1,
    STYLE_HEADING_2,
    STYLE_HEADING_3,
    STYLE_QUOTE,
    STYLE_CODE,
    INSERT_LINK,
    INSERT_PICTURE,
    DARK_PAGE,
    INDENT_MORE,
    INDENT_LESS,
    SPACING_1,
    SPACING_115,
    SPACING_15,
    SPACING_2,
    SPACE_AFTER,
    PARAGRAPH,
    ZOOM_IN,
    ZOOM_OUT,
    ZOOM_RESET,
    WRAP_TO_WINDOW,
};

enum class DialogKind
{
    NONE,
    PARAGRAPH,
    DISCARD,    // unsaved changes: save, don't save, cancel
    PLAIN_TEXT, // saving as a kind that loses formatting (text, Markdown): save, cancel
    LINK,       // Insert > Link: text and address
    MESSAGE,
};

// What to do once the unsaved-changes question is answered.
enum class PendingAction
{
    NONE,
    NEW,
    OPEN,
    OPEN_PATH,
    EXIT,
};

struct Dialog
{
    DialogKind kind = DialogKind::NONE;
    std::string message;
    PendingAction pending = PendingAction::NONE;
    std::string pending_path;

    // PARAGRAPH: fields as typed (inches and points), and the choices.
    std::string left_text;
    std::string right_text;
    std::string after_text;
    float spacing = 1.0f;
    Align align = Align::LEFT;
    int focus = 0; // PARAGRAPH: 0 left, 1 right, 2 after; LINK: 0 text, 1 address

    // PLAIN_TEXT: the kind to save as.
    FileKind save_kind = FileKind::TEXT;

    // LINK: the text and address as typed, and the stretch of the document it replaces.
    std::string link_text;
    std::string link_address;
    bool editing_link = false;
    Position link_start;
    Position link_end;
};

// Which single-line field has the keyboard, if not the document.
enum class Field
{
    NONE,
    FIND,
    REPLACE,
    DIALOG,
};

struct FindState
{
    bool open = false;
    bool replace = false; // the replace row is showing
    bool match_case = false;
    std::string find_text;
    std::string replace_text;
};

// One paragraph's laid-out text.
// What the view knows about one paragraph.
struct LayoutEntry
{
    uint64_t version = 0;   // the paragraph's version this is for
    int layout = 0;         // platform handle; 0 until the paragraph is shown
    int bullet = 0;         // the list marker's own little layout, if the paragraph has one
    std::string marker;     // the marker's text when its layout was made ("3.", "•")
    float height = 0.0f;    // text height in pixels, laid out or estimated
    bool estimated = false; // height is an estimate (no layout yet)
};

// How the document is shown: the page, zoom, scrolling and the layout of every paragraph.
struct View
{
    Rect area; // the page area in the window
    float zoom = 1.0f;
    float scroll_x = 0.0f;
    float scroll_y = 0.0f;

    bool dark = true;              // the dark page (View > Dark page), the default
    bool laid_dark = false;        // the page the entries' colours were laid out for
    float pixels_per_point = 1.0f; // what the entries were laid out at
    float text_width = 0.0f;       // pixels between the margins

    // One entry per paragraph, in order, kept in step with the document's splice log.
    std::vector<LayoutEntry> entries;
    uint64_t splice_log = 0;   // the document's splice log the entries follow; 0: none yet
    size_t splices_seen = 0;   // how much of that log is applied
    int layouts = 0;           // entries with a layout
    std::vector<float> steps;  // each paragraph's height plus its space after
    std::vector<float> tops;   // each paragraph's top, in pixels from the text's top
    size_t tops_from = 0;      // tops from here on are out of date
    float total_height = 0.0f; // of all paragraphs

    float page_x = 0.0f; // window position of the page's left edge (with scrolling)
    float page_width = 0.0f;
    float text_x = 0.0f; // window position of the left margin
    float text_y = 0.0f; // window position of the first paragraph's top

    // Platform handles of the document's pictures, by picture table index (0: not made yet,
    // -1: can't be read). Kept across zoom; let go with a new document.
    std::vector<int> picture_handles;
};

struct App
{
    Document document;
    View view;

    std::string path; // empty: never saved
    FileKind kind = FileKind::RTF;
    TextInfo text_info;
    bool plain_text_confirmed = false;

    Position anchor; // where the selection started; equals caret when nothing is selected
    Position caret;
    float desired_x = -1.0f;  // for Up and Down: the column to keep, in window pixels
    CharFormat typing_format; // B/I/U set with nothing selected apply to what's typed next
    bool typing_format_set = false;
    bool wrap_to_window = false;

    // Dragging a selected picture's corner: where it is, and its size and the mouse when the
    // drag started.
    bool resizing = false;
    Position resize_at;
    float resize_width = 0.0f; // points
    float resize_height = 0.0f;
    float resize_x = 0.0f;
    float resize_y = 0.0f;
    float resize_new_width = 0.0f; // points, while dragging
    float resize_new_height = 0.0f;
    std::string hover_link;  // the link under the mouse, shown in the status bar
    bool hover_ctrl = false; // Ctrl was held: a click opens the link

    // Mouse selection in progress: by character, word (double-click) or paragraph (triple).
    bool selecting = false;
    int select_unit = 0; // 0 character, 1 word, 2 paragraph
    Position select_start;
    Position select_end;
    float last_click_x = -1000.0f;
    float last_click_y = -1000.0f;
    int click_count = 0;

    FindState find;
    Field field = Field::NONE;
    Dialog dialog;
    std::string status;
    std::string last_title;
    // Words in the selection, counted again only when it or the document changes.
    int selected_words = 0;
    Position selected_start;
    Position selected_end;
    uint64_t selected_changes = UINT64_MAX; // document.changes when counted
    std::vector<std::string> fonts;
    bool quit = false;

    // Tests: no Windows dialogs and a private clipboard.
    bool headless = false;
    std::string test_clipboard_text;
    std::string test_clipboard_rtf;
};

void app_init(App& app);

void app_run_command(App& app, Command command);
bool app_command_enabled(const App& app, Command command);
// For toggles in menus and the format bar: is the command's state on at the caret?
bool app_command_checked(const App& app, Command command);

// Opens a file (asking about unsaved changes first unless force). Returns false on failure.
bool app_open_path(App& app, const std::string& path, bool force);
void app_request_exit(App& app);
void app_finish_discard(App& app, bool save_first);
bool app_save(App& app, bool save_as);
// The plain-text and Markdown warning's "Save anyway".
bool app_save_plain_confirmed(App& app);

// What the open file's kind can hold (docs/design.md, section 10.1).
bool app_kind_allows(const App& app, Command command);

// Keeps only what the open file's kind can hold in a fragment about to be pasted.
void app_filter_fragment(const App& app, Fragment& fragment);

// Insert > Link's OK and "Remove link". Return false if nothing could be done.
bool app_apply_link_dialog(App& app);
void app_remove_link(App& app);

// Inserts a picture from a file at the caret. Returns false (with a message) on failure.
bool app_insert_picture_file(App& app, const std::string& path);

// The paragraph dialog's OK. Returns false if a field isn't a number.
bool app_apply_paragraph_dialog(App& app);

// Inserts the current date or time in one of the formats app_date_formats lists.
void app_insert_date(App& app, int format);
std::vector<std::string> app_date_choices();

void app_update_title(App& app);
void app_show_message(App& app, const std::string& message);
std::string app_file_name(const App& app);

// Clipboard through the platform, or the private one in tests.
bool app_clipboard_set(App& app, const std::string& text, const std::string& rtf);
bool app_clipboard_rtf(const App& app, std::string& rtf);
bool app_clipboard_text(const App& app, std::string& text);
bool app_clipboard_has_text(const App& app);
