// Kami: a small, fast rich-text editor in the spirit of WordPad.
//
// kami.exe [file]                  opens Kami, with the document if one is given.
// kami.exe --screenshot out.png    draws one frame into out.png and exits, without showing the
//     window. With it: --open FILE opens a document, --size WxH sets the window size, --light
//     shows the white page, --demo types a sample letter, --menu N opens menu N (0 File ... 4
//     View, 5 line spacing, 6 alignment, 7 styles), --dialog NAME opens a dialog (paragraph, link,
//     discard),
//     --find TEXT opens the find bar, --input FILE replays mouse and key events from FILE
//     first (one per line: move X Y, down X Y, up X Y, drag X1 Y1 X2 Y2, wheel X Y N, key NAME,
//     char TEXT; mouse and key lines may end with right, middle, double, shift, ctrl, alt),
//     --save FILE saves the document
//     (RTF, or plain text for .txt, Markdown for .md) after the input.

#include "app.hpp"
#include "editor.hpp"
#include "log.hpp"
#include "platform.hpp"
#include "rtf.hpp"
#include "theme.hpp"
#include "ui.hpp"
#include "view.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

constexpr const char* APP_TITLE = "Kami";

struct Options
{
    std::string file;
    std::string screenshot_path;
    int width = WINDOW_WIDTH;
    int height = WINDOW_HEIGHT;
    bool demo = false;
    bool light = false; // the white page instead of the dark one
    int menu = -1;
    std::string dialog;
    std::string find;
    std::string input;
    std::string save;
};

struct KeyName
{
    const char* name;
    PlatformKey key;
};

static const KeyName KEY_NAMES[] = {
    { "enter", PlatformKey::ENTER },
    { "escape", PlatformKey::ESCAPE },
    { "backspace", PlatformKey::BACKSPACE },
    { "delete", PlatformKey::DELETE_KEY },
    { "tab", PlatformKey::TAB },
    { "space", PlatformKey::SPACE },
    { "left", PlatformKey::LEFT },
    { "right", PlatformKey::RIGHT },
    { "up", PlatformKey::UP },
    { "down", PlatformKey::DOWN },
    { "home", PlatformKey::HOME },
    { "end", PlatformKey::END },
    { "pageup", PlatformKey::PAGE_UP },
    { "pagedown", PlatformKey::PAGE_DOWN },
    { "plus", PlatformKey::PLUS },
    { "minus", PlatformKey::MINUS },
    { "[", PlatformKey::LEFT_BRACKET },
    { "]", PlatformKey::RIGHT_BRACKET },
    { "period", PlatformKey::PERIOD },
    { "comma", PlatformKey::COMMA },
    { "f3", PlatformKey::F3 },
    { "f12", PlatformKey::F12 },
    { "alt", PlatformKey::ALT },
};

static int replay_line = 0;

static void out_of_memory();
static bool parse_options(const std::vector<std::string>& args, Options& options);
static void run_window(Ui& ui, App& app);
static void draw_frame(Ui& ui, App& app);
static bool take_screenshot(Ui& ui, App& app, const Options& options);
static bool replay_input(Ui& ui, App& app, const std::string& path);
static void replay_event(Ui& ui, App& app, PlatformEvent& event);
static void check_app(const App& app);
static void type_demo(App& app);

int main()
{
    // Anything the program can't allocate: say so plainly rather than vanish.
    std::set_new_handler(out_of_memory);

    std::vector<std::string> args;
    platform_get_arguments(args);

    Options options;
    if (!parse_options(args, options))
    {
        log_error("usage: kami [file] [--screenshot out.png [--open FILE] [--size WxH] [--demo] "
                  "[--menu N] [--dialog NAME] [--find TEXT] [--input FILE] [--save FILE]]");
        return 1;
    }

    bool screenshot = !options.screenshot_path.empty();
    if (screenshot)
    {
        platform_quiet_failures();
    }
    if (!platform_init())
    {
        platform_show_error("Kami could not start: Direct2D or DirectWrite is unavailable.");
        return 1;
    }
    if (!platform_create_window(APP_TITLE, options.width, options.height, MIN_WINDOW_WIDTH,
                                MIN_WINDOW_HEIGHT, !screenshot))
    {
        platform_show_error("Kami could not open its window.");
        platform_shutdown();
        return 1;
    }

    App app;
    app.headless = screenshot;
    app_init(app);
    Ui ui;
    ui_init(ui, app);
    app.view.dark = !options.light;
    if (!options.file.empty())
    {
        app_open_path(app, options.file, true);
    }

    int result = 0;
    if (screenshot)
    {
        result = take_screenshot(ui, app, options) ? 0 : 1;
    }
    else
    {
        run_window(ui, app);
    }

    view_clear(app.view);
    platform_shutdown();
    return result;
}

static void out_of_memory()
{
    log_error("out of memory");
    platform_show_error("Kami ran out of memory and has to close. Unsaved changes are lost.");
    exit(1);
}

static bool parse_options(const std::vector<std::string>& args, Options& options)
{
    for (size_t i = 1; i < args.size(); i++)
    {
        const std::string& arg = args[i];
        bool has_value = i + 1 < args.size();
        if (arg == "--screenshot" && has_value)
        {
            options.screenshot_path = args[++i];
        }
        else if (arg == "--open" && has_value)
        {
            options.file = args[++i];
        }
        else if (arg == "--size" && has_value)
        {
            const std::string& size = args[++i];
            size_t x = size.find('x');
            if (x == std::string::npos)
            {
                return false;
            }
            options.width = atoi(size.substr(0, x).c_str());
            options.height = atoi(size.substr(x + 1).c_str());
            if (options.width < MIN_WINDOW_WIDTH || options.height < MIN_WINDOW_HEIGHT)
            {
                return false;
            }
        }
        else if (arg == "--light")
        {
            options.light = true;
        }
        else if (arg == "--demo")
        {
            options.demo = true;
        }
        else if (arg == "--menu" && has_value)
        {
            options.menu = atoi(args[++i].c_str());
        }
        else if (arg == "--dialog" && has_value)
        {
            options.dialog = args[++i];
        }
        else if (arg == "--find" && has_value)
        {
            options.find = args[++i];
        }
        else if (arg == "--input" && has_value)
        {
            options.input = args[++i];
        }
        else if (arg == "--save" && has_value)
        {
            options.save = args[++i];
        }
        else if (!arg.empty() && arg[0] != '-' && options.file.empty())
        {
            options.file = arg;
        }
        else
        {
            return false;
        }
    }
    return true;
}

static void run_window(Ui& ui, App& app)
{
    draw_frame(ui, app);
    while (!app.quit)
    {
        PlatformEvent event;
        platform_wait_event(event);
        bool redraw = ui_handle_event(ui, app, event);
        while (!app.quit && platform_poll_event(event))
        {
            if (ui_handle_event(ui, app, event))
            {
                redraw = true;
            }
        }
        if (redraw && !app.quit)
        {
            draw_frame(ui, app);
        }
        app_update_title(app);
    }
}

static void draw_frame(Ui& ui, App& app)
{
    platform_begin_frame(ui_clear_color());
    ui_draw(ui, app);
    if (!platform_end_frame())
    {
        log_warning("frame was not drawn; retrying on the next event");
    }
}

static bool take_screenshot(Ui& ui, App& app, const Options& options)
{
    ui_layout(ui, app);
    app.view.dark = !options.light;
    if (options.demo)
    {
        type_demo(app);
    }
    if (!options.find.empty())
    {
        app_run_command(app, Command::REPLACE);
        app.find.find_text = options.find;
        editor_find(app, true);
    }
    if (options.menu >= 0 && options.menu <= 7)
    {
        ui.popup = Popup::MENU;
        ui.open_menu = options.menu;
        ui.popup_x = (float)ui.width * 0.5f;
        ui.popup_y = 90.0f * ui.scale;
    }
    if (options.dialog == "paragraph")
    {
        app_run_command(app, Command::PARAGRAPH);
    }
    else if (options.dialog == "link")
    {
        app_run_command(app, Command::INSERT_LINK);
    }
    else if (options.dialog == "discard")
    {
        app_request_exit(app);
    }
    if (!options.input.empty() && !replay_input(ui, app, options.input))
    {
        return false;
    }
    if (!options.save.empty())
    {
        const std::string& save = options.save;
        bool text = save.size() > 4 && save.compare(save.size() - 4, 4, ".txt") == 0;
        bool markdown = save.size() > 3 && save.compare(save.size() - 3, 3, ".md") == 0;
        app.plain_text_confirmed = true;
        app.path = save;
        app.kind = text ? FileKind::TEXT : markdown ? FileKind::MARKDOWN : FileKind::RTF;
        if (!app_save(app, false))
        {
            log_error("saving %s failed", options.save.c_str());
            return false;
        }
        log_info("saved %s", options.save.c_str());
    }

    ui_layout(ui, app);
    if (!platform_begin_capture(ui_clear_color()))
    {
        return false;
    }
    ui_draw(ui, app);
    if (!platform_end_capture(options.screenshot_path.c_str()))
    {
        log_error("could not save %s", options.screenshot_path.c_str());
        return false;
    }
    log_info("saved %s", options.screenshot_path.c_str());
    return true;
}

static bool replay_input(Ui& ui, App& app, const std::string& path)
{
    FILE* file = fopen(path.c_str(), "r");
    if (file == nullptr)
    {
        log_error("can't read %s", path.c_str());
        return false;
    }

    char line[1024];
    int line_number = 0;
    while (fgets(line, sizeof(line), file) != nullptr)
    {
        line_number++;
        replay_line = line_number;
        std::string text = line;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        {
            text.pop_back();
        }
        if (text.empty() || text[0] == '#')
        {
            continue;
        }

        char verb[32] = {};
        float numbers[4] = {};
        int count = sscanf(text.c_str(), "%31s %f %f %f %f", verb, &numbers[0], &numbers[1],
                           &numbers[2], &numbers[3]);
        std::string name = verb;
        PlatformEvent event;
        event.shift = text.find(" shift") != std::string::npos;
        event.ctrl = text.find(" ctrl") != std::string::npos;
        event.alt = text.find(" alt") != std::string::npos;
        if (text.find(" right") != std::string::npos && name != "key")
        {
            event.button = MouseButton::RIGHT;
        }
        if (text.find(" middle") != std::string::npos)
        {
            event.button = MouseButton::MIDDLE;
        }
        event.clicks = text.find(" double") != std::string::npos ? 2 : 1;
        event.x = numbers[0];
        event.y = numbers[1];

        if (name == "move" && count >= 3)
        {
            event.type = PlatformEventType::MOUSE_MOVE;
            replay_event(ui, app, event);
        }
        else if ((name == "down" || name == "up") && count >= 3)
        {
            PlatformEvent move = event;
            move.type = PlatformEventType::MOUSE_MOVE;
            replay_event(ui, app, move);
            event.type =
                name == "down" ? PlatformEventType::MOUSE_DOWN : PlatformEventType::MOUSE_UP;
            replay_event(ui, app, event);
        }
        else if (name == "drag" && count >= 5)
        {
            constexpr int STEPS = 12;
            event.type = PlatformEventType::MOUSE_MOVE;
            replay_event(ui, app, event);
            event.type = PlatformEventType::MOUSE_DOWN;
            replay_event(ui, app, event);
            for (int i = 1; i <= STEPS; i++)
            {
                float t = (float)i / STEPS;
                event.type = PlatformEventType::MOUSE_MOVE;
                event.x = numbers[0] + (numbers[2] - numbers[0]) * t;
                event.y = numbers[1] + (numbers[3] - numbers[1]) * t;
                replay_event(ui, app, event);
            }
            event.type = PlatformEventType::MOUSE_UP;
            replay_event(ui, app, event);
        }
        else if (name == "wheel" && count >= 4)
        {
            event.type = PlatformEventType::MOUSE_WHEEL;
            event.wheel = numbers[2];
            replay_event(ui, app, event);
        }
        else if (name == "key" && text.size() > 4)
        {
            std::string key = text.substr(4);
            key = key.substr(0, key.find(' '));
            event.type = PlatformEventType::KEY_DOWN;
            if (key.size() == 1 && key[0] >= 'A' && key[0] <= 'Z')
            {
                event.key = PlatformKey::LETTER;
                event.letter = key[0];
            }
            else if (key.size() == 1 && key[0] >= '0' && key[0] <= '9')
            {
                event.key = PlatformKey::DIGIT;
                event.digit = key[0] - '0';
            }
            for (const KeyName& key_name : KEY_NAMES)
            {
                if (key == key_name.name)
                {
                    event.key = key_name.key;
                }
            }
            replay_event(ui, app, event);
            event.type = PlatformEventType::KEY_UP;
            replay_event(ui, app, event);
        }
        else if (name == "char" && text.size() > 5)
        {
            std::string typed = text.substr(5);
            size_t length = 0;
            for (size_t i = 0; i < typed.size(); i += length)
            {
                PlatformEvent typed_event;
                typed_event.type = PlatformEventType::CHAR;
                typed_event.codepoint = utf8_decode(typed, i, length);
                replay_event(ui, app, typed_event);
            }
        }
        else
        {
            log_error("can't understand input line: %s", text.c_str());
            fclose(file);
            return false;
        }
    }
    fclose(file);
    return true;
}

static void replay_event(Ui& ui, App& app, PlatformEvent& event)
{
    ui_handle_event(ui, app, event);
    ui_layout(ui, app);
    check_app(app);
}

// What must always hold between events. A failure means a bug: report it and stop.
static void check_app(const App& app)
{
    const Document& document = app.document;
    int count = (int)document.paragraphs.size();
    const char* problem = nullptr;

    if (count == 0)
    {
        problem = "no paragraphs";
    }
    for (int i = 0; i < count && problem == nullptr; i++)
    {
        const Paragraph& paragraph = document.paragraphs[(size_t)i];
        if (paragraph.runs.empty() || paragraph.runs[0].start != 0)
        {
            problem = "a paragraph's runs don't start at 0";
        }
        for (size_t r = 1; r < paragraph.runs.size() && problem == nullptr; r++)
        {
            if (paragraph.runs[r].start <= paragraph.runs[r - 1].start ||
                paragraph.runs[r].start >= paragraph.text.size())
            {
                problem = "runs out of order or past the text";
            }
        }
        if (paragraph.text.find('\n') != std::string::npos ||
            paragraph.text.find('\r') != std::string::npos)
        {
            problem = "a paragraph mark inside a paragraph";
        }
    }

    const Position positions[2] = { app.anchor, app.caret };
    for (const Position& p : positions)
    {
        if (problem != nullptr)
        {
            break;
        }
        if (p.paragraph < 0 || p.paragraph >= count ||
            p.offset > document.paragraphs[(size_t)p.paragraph].text.size())
        {
            problem = "caret or anchor outside the document";
        }
        else
        {
            const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
            if (p.offset < text.size() && ((unsigned char)text[p.offset] & 0xC0) == 0x80)
            {
                problem = "caret inside a UTF-8 character";
            }
        }
    }
    if (problem == nullptr &&
        (document.undo_position < 0 || document.undo_position > (int)document.undo.size() ||
         document.saved_position > (int)document.undo.size()))
    {
        problem = "undo position out of range";
    }
    if (problem == nullptr &&
        ((int)app.view.tops.size() != count || (int)app.view.entries.size() != count ||
         (int)app.view.steps.size() != count))
    {
        problem = "layout doesn't match the paragraphs";
    }
    int layouts = 0;
    float y = 0.0f;
    for (int i = 0; i < count && problem == nullptr; i++)
    {
        const LayoutEntry& entry = app.view.entries[(size_t)i];
        layouts += entry.layout != 0 ? 1 : 0;
        if (entry.version != document.paragraphs[(size_t)i].version)
        {
            problem = "a layout entry is for an old version of its paragraph";
        }
        else if (std::fabs(app.view.tops[(size_t)i] - y) > 0.5f)
        {
            problem = "a paragraph's top is out of date";
        }
        y += app.view.steps[(size_t)i];
    }
    if (problem == nullptr && layouts != app.view.layouts)
    {
        problem = "the layout count is off";
    }
    if (problem == nullptr &&
        document.words != document_word_count(document, Position{}, Position{}))
    {
        problem = "the word count is off";
    }
    if (problem == nullptr &&
        (app.view.zoom < MIN_ZOOM - 0.001f || app.view.zoom > MAX_ZOOM + 0.001f))
    {
        problem = "zoom out of range";
    }

    if (problem != nullptr)
    {
        log_error("check failed at input line %d: %s", replay_line, problem);
        exit(2);
    }
}

// A sample letter with every kind of formatting, for screenshots.
static void type_demo(App& app)
{
    // The letter shows off colours and alignment: rich text, unspaced to start with.
    app.kind = FileKind::RTF;
    document_init(app.document, CharFormat{});
    app_run_command(app, Command::STYLE_HEADING_1);
    editor_insert_text(app, "A letter from Kami\n", false);
    app_run_command(app, Command::SPACE_AFTER);
    editor_insert_text(app, "Dear Hana,\n", false);
    editor_insert_text(app,
                       "Thank you for the lovely tea set. Kami (\xE7\xB4\x99, paper) is a small "
                       "word processor in the spirit of WordPad: fonts, ",
                       false);
    CharFormat bold;
    bold.bold = true;
    editor_set_char_format(app, bold, CHAR_BOLD);
    editor_insert_text(app, "bold", false);
    bold.bold = false;
    editor_set_char_format(app, bold, CHAR_BOLD);
    editor_insert_text(app, ", ", false);
    CharFormat italic;
    italic.italic = true;
    editor_set_char_format(app, italic, CHAR_ITALIC);
    editor_insert_text(app, "italic", false);
    italic.italic = false;
    editor_set_char_format(app, italic, CHAR_ITALIC);
    editor_insert_text(app, ", ", false);
    CharFormat marked;
    marked.highlight = 0xFFFFF200;
    editor_set_char_format(app, marked, CHAR_HIGHLIGHT);
    editor_insert_text(app, "highlights", false);
    marked.highlight = NO_HIGHLIGHT;
    editor_set_char_format(app, marked, CHAR_HIGHLIGHT);
    editor_insert_text(app, ", ", false);
    CharFormat red;
    red.color = 0xFFC0392B;
    editor_set_char_format(app, red, CHAR_COLOR);
    editor_insert_text(app, "colours", false);
    red.color = COLOR_AUTOMATIC;
    editor_set_char_format(app, red, CHAR_COLOR);
    editor_insert_text(app, " and ", false);
    CharFormat code;
    code.code = true;
    editor_set_char_format(app, code, CHAR_CODE);
    editor_insert_text(app, "code", false);
    code.code = false;
    editor_set_char_format(app, code, CHAR_CODE);
    editor_insert_text(app, ", saved as RTF for WordPad and Word, or as ", false);
    CharFormat link;
    link.link = "https://commonmark.org";
    editor_set_char_format(app, link, CHAR_LINK);
    editor_insert_text(app, "Markdown", false);
    link.link.clear();
    editor_set_char_format(app, link, CHAR_LINK);
    editor_insert_text(app, ".\n", false);
    app_run_command(app, Command::NUMBERS);
    app_run_command(app, Command::SPACE_AFTER);
    editor_insert_text(app, "Opens in a blink\nIdles at zero CPU\nNo ribbon, no account", false);
    app_run_command(app, Command::SPACE_AFTER);
    editor_insert_text(app, "\n", false);
    app_run_command(app, Command::NUMBERS);
    app_run_command(app, Command::ALIGN_RIGHT);
    editor_insert_text(app, "With thanks,\nKami", false);
    document_mark_saved(app.document);
}
