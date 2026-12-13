// Fude: a small, fast image editor that replaces Microsoft Paint.
//
// fude.exe [file]                  opens Fude, with the image file if one is given.
// fude.exe --screenshot out.png    draws one frame into out.png and exits, without showing the
//     window. With it: --open FILE opens an image, --size WxH sets the window size, --demo
//     draws sample strokes, shapes and text, --tool NAME picks a tool, --menu N opens menu N,
//     --dialog NAME opens a dialog (new, resize, canvas, color, discard), --zoom N sets the
//     zoom in percent, --input FILE replays mouse and key events from FILE first (one per line:
//     move X Y, down X Y, up X Y, drag X1 Y1 X2 Y2, wheel X Y N, key NAME, char TEXT; mouse and
//     key lines may end with right, middle, double, shift, ctrl, alt), --save FILE saves the
//     picture (format from the extension) after the input.

#include "app.hpp"
#include "log.hpp"
#include "platform.hpp"
#include "theme.hpp"
#include "tools.hpp"
#include "ui.hpp"
#include "view.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

constexpr const char* APP_TITLE = "Fude";

struct Options
{
    std::string file;
    std::string screenshot_path;
    int width = WINDOW_WIDTH;
    int height = WINDOW_HEIGHT;
    bool demo = false;
    std::string tool;
    int menu = -1;
    std::string dialog;
    int zoom = 0;
    std::string input;
    std::string save;
};

struct SaveFormat
{
    const char* extension;
    ImageFormat format;
};

static const SaveFormat SAVE_FORMATS[] = {
    { ".png", ImageFormat::PNG }, { ".jpg", ImageFormat::JPEG }, { ".bmp", ImageFormat::BMP },
    { ".gif", ImageFormat::GIF }, { ".tif", ImageFormat::TIFF }, { ".ico", ImageFormat::ICO },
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
    { "plus", PlatformKey::PLUS },
    { "minus", PlatformKey::MINUS },
    { "[", PlatformKey::LEFT_BRACKET },
    { "]", PlatformKey::RIGHT_BRACKET },
    { "alt", PlatformKey::ALT },
};

struct ToolName
{
    const char* name;
    Tool tool;
};

static const ToolName TOOL_NAMES[] = {
    { "select", Tool::SELECT },     { "pencil", Tool::PENCIL },
    { "brush", Tool::BRUSH },       { "calligraphy", Tool::CALLIGRAPHY },
    { "airbrush", Tool::AIRBRUSH }, { "highlighter", Tool::HIGHLIGHTER },
    { "eraser", Tool::ERASER },     { "fill", Tool::FILL },
    { "picker", Tool::PICKER },     { "text", Tool::TEXT },
    { "shape", Tool::SHAPE },
};

static void out_of_memory();
static bool parse_options(const std::vector<std::string>& args, Options& options);
static void run_window(Ui& ui, App& app);
static void draw_frame(Ui& ui, App& app);
static bool take_screenshot(Ui& ui, App& app, const Options& options);
static int replay_line = 0;

static bool replay_input(Ui& ui, App& app, const std::string& path);
static void replay_event(Ui& ui, App& app, PlatformEvent& event);
static void check_app(const App& app);
static void draw_demo(App& app);
static void demo_stroke(App& app, Tool tool, uint32_t color, const Point* points, int count);
static void demo_shape(App& app, ShapeKind shape, uint32_t color, uint32_t fill, Point a, Point b,
                       float width);

int main()
{
    // Anything the memory checks missed: say so plainly rather than vanish.
    std::set_new_handler(out_of_memory);

    std::vector<std::string> args;
    platform_get_arguments(args);

    Options options;
    if (!parse_options(args, options))
    {
        log_error("usage: fude [file] [--screenshot out.png [--open FILE] [--size WxH] [--demo] "
                  "[--tool NAME] [--menu N] [--dialog NAME] [--zoom N]]");
        return 1;
    }

    if (!platform_init())
    {
        platform_show_error("Fude could not start: Direct2D, DirectWrite or WIC is unavailable.");
        return 1;
    }

    bool screenshot = !options.screenshot_path.empty();
    if (screenshot)
    {
        platform_quiet_failures();
    }
    if (!platform_create_window(APP_TITLE, options.width, options.height, MIN_WINDOW_WIDTH,
                                MIN_WINDOW_HEIGHT, !screenshot))
    {
        platform_show_error("Fude could not open its window.");
        platform_shutdown();
        return 1;
    }

    App app;
    app.headless = screenshot;
    app_init(app, 0, 0);
    Ui ui;
    ui_init(ui, app);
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

    platform_shutdown();
    return result;
}

static void out_of_memory()
{
    log_error("out of memory");
    platform_show_error("Fude ran out of memory and has to close. Unsaved changes are lost.");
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
        else if (arg == "--demo")
        {
            options.demo = true;
        }
        else if (arg == "--tool" && has_value)
        {
            options.tool = args[++i];
        }
        else if (arg == "--menu" && has_value)
        {
            options.menu = atoi(args[++i].c_str());
        }
        else if (arg == "--dialog" && has_value)
        {
            options.dialog = args[++i];
        }
        else if (arg == "--zoom" && has_value)
        {
            options.zoom = atoi(args[++i].c_str());
        }
        else if (arg == "--input" && has_value)
        {
            options.input = args[++i];
        }
        else if (arg == "--save" && has_value)
        {
            options.save = args[++i];
        }
        else if (arg.size() > 0 && arg[0] != '-' && options.file.empty())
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
        // Sleep until something happens, then handle everything that is waiting before
        // drawing once.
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
    ui_layout(ui, app);
    app_update_caches(app);
    view_update(app.view, app.document);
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
    if (options.demo)
    {
        draw_demo(app);
    }
    for (const ToolName& name : TOOL_NAMES)
    {
        if (options.tool == name.name)
        {
            app_select_tool(app, name.tool);
        }
    }
    if (options.zoom > 0)
    {
        Rect area = app.view.area;
        view_zoom_at(app.view, app.document.image, (float)options.zoom / 100.0f,
                     area.x + area.width * 0.5f, area.y + area.height * 0.5f);
    }
    if (options.menu >= 0 && options.menu < 5)
    {
        ui.open_menu = options.menu;
        ui.context_x = app.view.area.x + app.view.area.width * 0.5f;
        ui.context_y = app.view.area.y + app.view.area.height * 0.4f;
    }
    if (options.dialog == "new")
    {
        app_run_command(app, Command::NEW);
        if (app.dialog.kind == DialogKind::DISCARD)
        {
            app_finish_discard(app, false);
        }
    }
    else if (options.dialog == "resize")
    {
        app_run_command(app, Command::RESIZE);
    }
    else if (options.dialog == "canvas")
    {
        app_run_command(app, Command::CANVAS_SIZE);
    }
    else if (options.dialog == "color")
    {
        app_edit_color(app, 1);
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
        ImageFormat format = ImageFormat::PNG;
        for (const SaveFormat& save_format : SAVE_FORMATS)
        {
            size_t length = strlen(save_format.extension);
            if (options.save.size() > length &&
                options.save.compare(options.save.size() - length, length,
                                     save_format.extension) == 0)
            {
                format = save_format.format;
            }
        }
        Image flat;
        app_flatten(app, flat);
        std::string error;
        if (!platform_save_image(options.save, flat, format, app.jpeg_quality, error))
        {
            log_error("saving %s failed: %s", options.save.c_str(), error.c_str());
            return false;
        }
        log_info("saved %s", options.save.c_str());
    }

    ui_layout(ui, app);
    app_update_caches(app);
    view_update(app.view, app.document);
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

// Feeds events from a text file through the UI, as if the user did them.
static bool replay_input(Ui& ui, App& app, const std::string& path)
{
    FILE* file = fopen(path.c_str(), "r");
    if (file == nullptr)
    {
        log_error("can't read %s", path.c_str());
        return false;
    }

    char line[512];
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
        event.button = MouseButton::LEFT;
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
            event.type =
                name == "down" ? PlatformEventType::MOUSE_DOWN : PlatformEventType::MOUSE_UP;
            PlatformEvent move = event;
            move.type = PlatformEventType::MOUSE_MOVE;
            replay_event(ui, app, move);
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
            // Plain ASCII and UTF-8 two- and three-byte characters.
            std::string typed = text.substr(5);
            for (size_t i = 0; i < typed.size();)
            {
                unsigned char c = (unsigned char)typed[i];
                uint32_t codepoint = c;
                size_t length = 1;
                if (c >= 0xE0 && i + 2 < typed.size())
                {
                    codepoint = ((c & 0x0Fu) << 12) |
                                (((unsigned char)typed[i + 1] & 0x3Fu) << 6) |
                                ((unsigned char)typed[i + 2] & 0x3Fu);
                    length = 3;
                }
                else if (c >= 0xC0 && i + 1 < typed.size())
                {
                    codepoint = ((c & 0x1Fu) << 6) | ((unsigned char)typed[i + 1] & 0x3Fu);
                    length = 2;
                }
                PlatformEvent typed_event;
                typed_event.type = PlatformEventType::CHAR;
                typed_event.codepoint = codepoint;
                replay_event(ui, app, typed_event);
                i += length;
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
    app_update_caches(app);
    view_update(app.view, app.document);
    check_app(app);
}

// What must always hold between events. A failure means a bug: report it and stop.
static void check_app(const App& app)
{
    const Document& document = app.document;
    int count = (int)document.objects.size();
    const char* problem = nullptr;

    if (document.image.width <= 0 || document.image.height <= 0 ||
        document.image.pixels.size() != (size_t)document.image.width * document.image.height)
    {
        problem = "image size doesn't match its pixels";
    }
    else if (document.selected_object < -1 || document.selected_object >= count)
    {
        problem = "selected object out of range";
    }
    else if (app.editing_text < -1 || app.editing_text >= count)
    {
        problem = "edited text out of range";
    }
    else if (app.editing_text >= 0 &&
             (document.objects[(size_t)app.editing_text].kind != ObjectKind::TEXT ||
              !document.step_open))
    {
        problem = "editing something that isn't text, or outside an undo step";
    }
    else if (app.polygon_open && (!document.step_open || document.selected_object < 0))
    {
        problem = "polygon open without its step or object";
    }
    else if (document.step_open && app.drag.kind == DragKind::NONE && app.editing_text < 0 &&
             !app.polygon_open)
    {
        problem = "undo step left open";
    }
    else if (document.undo_position < 0 || document.undo_position > (int)document.undo.size() ||
             document.saved_position > (int)document.undo.size())
    {
        problem = "undo position out of range";
    }
    else if ((app.drag.kind == DragKind::RESIZE_OBJECT || app.drag.kind == DragKind::MOVE_POINT ||
              app.drag.kind == DragKind::DRAW_SHAPE || app.drag.kind == DragKind::DRAW_TEXT_BOX) &&
             (document.selected_object < 0 || document.selected_object >= count))
    {
        problem = "drag on an object that doesn't exist";
    }
    else if (app.drag.kind == DragKind::MOVE_OBJECT &&
             (app.drag.handle < 0 || app.drag.handle >= count))
    {
        problem = "moving an object that doesn't exist";
    }
    else if (app.view.zoom < 0.09f || app.view.zoom > 65.0f)
    {
        problem = "zoom out of range";
    }
    else if (document.selection.active &&
             (pixel_rect_is_empty(document.selection.bounds) || document.selection.bounds.x < 0 ||
              document.selection.bounds.y < 0 ||
              document.selection.bounds.x + document.selection.bounds.width >
                  document.image.width ||
              document.selection.bounds.y + document.selection.bounds.height >
                  document.image.height))
    {
        problem = "selection outside the image";
    }
    for (int i = 0; i < count && problem == nullptr; i++)
    {
        const Object& object = document.objects[(size_t)i];
        if (object.points.size() < 2)
        {
            problem = "object with fewer than 2 points";
        }
        else if (object.kind == ObjectKind::IMAGE &&
                 (object.image_index < 0 ||
                  object.image_index >= (int)document.object_images.size()))
        {
            problem = "image object without a picture";
        }
        else if (object.kind == ObjectKind::SHAPE && object.shape == ShapeKind::CURVE &&
                 object.points.size() != 4)
        {
            problem = "curve without 4 points";
        }
        else if (!object.cache_valid)
        {
            problem = "object picture not redrawn";
        }
    }

    if (problem != nullptr)
    {
        log_error("check failed at input line %d: %s", replay_line, problem);
        exit(2);
    }
}

// Sample work for screenshots: every brush, a few shapes, text, an arrow, a selection.
static void draw_demo(App& app)
{
    Document& document = app.document;
    float w = (float)document.image.width;
    float h = (float)document.image.height;

    Point wave[24];
    for (int i = 0; i < 24; i++)
    {
        float t = (float)i / 23.0f;
        wave[i] = Point{ w * (0.06f + t * 0.36f), h * (0.18f + 0.06f * std::sin(t * 9.0f)) };
    }
    app.brushes[(int)BrushKind::BRUSH].size = 14.0f;
    demo_stroke(app, Tool::BRUSH, 0xFF5B8DEF, wave, 24);

    Point line[2] = { { w * 0.06f, h * 0.32f }, { w * 0.42f, h * 0.30f } };
    app.brushes[(int)BrushKind::CALLIGRAPHY].size = 22.0f;
    demo_stroke(app, Tool::CALLIGRAPHY, 0xFF161A2B, line, 2);
    Point loop[16];
    for (int i = 0; i < 16; i++)
    {
        float t = (float)i / 15.0f * 6.2832f;
        loop[i] =
            Point{ w * 0.24f + std::cos(t) * w * 0.08f, h * 0.48f + std::sin(t) * h * 0.08f };
    }
    demo_stroke(app, Tool::CALLIGRAPHY, 0xFFFF5A3C, loop, 16);

    Point spray[3] = { { w * 0.08f, h * 0.72f },
                       { w * 0.2f, h * 0.68f },
                       { w * 0.3f, h * 0.76f } };
    app.brushes[(int)BrushKind::AIRBRUSH].size = 40.0f;
    demo_stroke(app, Tool::AIRBRUSH, 0xFF6BD68A, spray, 3);

    Point pencil[4] = { { w * 0.06f, h * 0.88f },
                        { w * 0.16f, h * 0.84f },
                        { w * 0.26f, h * 0.9f },
                        { w * 0.36f, h * 0.84f } };
    demo_stroke(app, Tool::PENCIL, 0xFF000000, pencil, 4);

    demo_shape(app, ShapeKind::RECTANGLE, 0xFFED1C24, PIXEL_WHITE, { w * 0.5f, h * 0.12f },
               { w * 0.7f, h * 0.36f }, 4.0f);
    demo_shape(app, ShapeKind::ELLIPSE, 0xFF3F48CC, 0xFFFFC90E, { w * 0.74f, h * 0.12f },
               { w * 0.94f, h * 0.4f }, 3.0f);
    document.objects.back().fill = true;
    demo_shape(app, ShapeKind::ARROW, 0xFFFF5A3C, PIXEL_WHITE, { w * 0.5f, h * 0.62f },
               { w * 0.66f, h * 0.46f }, 5.0f);

    Object text;
    text.kind = ObjectKind::TEXT;
    text.text = "Fude \xE7\xAD\x86 draws";
    text.color = 0xFF161A2B;
    text.style.size = 44.0f;
    text.style.bold = true;
    text.auto_width = true;
    text.points = { { w * 0.5f, h * 0.7f }, { w * 0.5f + 1.0f, h * 0.7f + 44.0f } };
    document_add_object(document, text);

    Point highlight[2] = { { w * 0.5f, h * 0.7f + 30.0f }, { w * 0.75f, h * 0.7f + 30.0f } };
    app.brushes[(int)BrushKind::HIGHLIGHTER].size = 30.0f;
    demo_stroke(app, Tool::HIGHLIGHTER, 0xFFFFE14D, highlight, 2);

    document_select_rect(document, PixelRect{ (int)(w * 0.74f), (int)(h * 0.5f), (int)(w * 0.2f),
                                              (int)(h * 0.18f) });
    document.selected_object = 1;
    app_select_tool(app, Tool::SELECT);
}

static void demo_stroke(App& app, Tool tool, uint32_t color, const Point* points, int count)
{
    Document& document = app.document;
    BrushSettings* settings = app_brush_settings(app, tool);
    Stroke stroke;
    document_begin_step(document);
    stroke_begin(stroke, *settings, document.image.width, document.image.height, points[0]);
    for (int i = 1; i < count; i++)
    {
        stroke_add_point(stroke, points[i]);
        if (tool == Tool::AIRBRUSH)
        {
            for (int j = 0; j < 12; j++)
            {
                stroke_spray(stroke);
            }
        }
    }
    document_apply_stroke(document, stroke, stroke_take_dirty(stroke), color, false, 0);
    document_end_step(document);
}

static void demo_shape(App& app, ShapeKind shape, uint32_t color, uint32_t fill, Point a, Point b,
                       float width)
{
    Object object;
    object.kind = ObjectKind::SHAPE;
    object.shape = shape;
    object.color = color;
    object.fill_color = fill;
    object.line_width = width;
    object.points = { a, b };
    document_add_object(app.document, object);
}
