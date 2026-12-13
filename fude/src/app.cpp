#include "app.hpp"

#include "log.hpp"
#include "theme.hpp"
#include "tools.hpp"
#include "transform.hpp"
#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

constexpr int DEFAULT_WIDTH = 1280;
constexpr int DEFAULT_HEIGHT = 720;
constexpr int MAX_RECENT_COLORS = 10;
constexpr int MAX_SIDE = 16384;
constexpr int PERCENT = 100;
// Pasting an object Fude copied puts it this far from the original.
constexpr float PASTE_OFFSET = 10.0f;
// Text boxes grow a little past the text, so italics aren't cut off.
constexpr float TEXT_BOX_PAD = 0.15f;
constexpr const char* APP_NAME = "Fude";

// Default settings per brush, in BrushKind order.
static const BrushSettings DEFAULT_BRUSHES[6] = {
    { BrushKind::PENCIL, 1.0f, 100, false, 45.0f },
    { BrushKind::BRUSH, 8.0f, 100, true, 45.0f },
    { BrushKind::CALLIGRAPHY, 14.0f, 100, true, 45.0f },
    { BrushKind::AIRBRUSH, 24.0f, 100, true, 45.0f },
    { BrushKind::HIGHLIGHTER, 20.0f, 100, true, 45.0f },
    { BrushKind::ERASER, 16.0f, 100, true, 45.0f },
};

static void new_image(App& app, int width, int height, bool transparent);
static void after_new_document(App& app);
static bool ask_discard(App& app, PendingAction action, const std::string& path);
static void run_pending(App& app, PendingAction action, const std::string& path);
static bool save_to(App& app, const std::string& path, ImageFormat format);
static void copy_selection(App& app, bool cut);
static void paste(App& app, bool as_new);
static void paste_image(App& app, const Image& image);
static void turn(App& app, Turn turn);
static void zoom_center(App& app, float zoom);
static bool parse_size(const std::string& text, int& value);
static uint32_t hsv_to_pixel(float hue, float saturation, float value, int alpha);
static uint64_t image_bytes(int width, int height);
static bool clipboard_has_image(const App& app);
static bool clipboard_get(const App& app, Image& image);
static bool clipboard_set(App& app, const Image& image);
static uint32_t clipboard_sequence(const App& app);

void app_init(App& app, int width, int height)
{
    for (int i = 0; i < 6; i++)
    {
        app.brushes[i] = DEFAULT_BRUSHES[i];
    }
    app.text_style.font = "Segoe UI";
    app.text_style.size = 32.0f;
    new_image(app, width > 0 ? width : DEFAULT_WIDTH, height > 0 ? height : DEFAULT_HEIGHT, false);
}

void app_run_command(App& app, Command command)
{
    Document& document = app.document;
    if (!app_command_enabled(app, command))
    {
        return;
    }
    tools_finish_all(app);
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
            document_undo(document);
            view_clamp(app.view, document.image, platform_window_scale());
            return;

        case Command::REDO:
            document_redo(document);
            view_clamp(app.view, document.image, platform_window_scale());
            return;

        case Command::CUT:
            copy_selection(app, true);
            return;

        case Command::COPY:
            copy_selection(app, false);
            return;

        case Command::PASTE:
            paste(app, false);
            return;

        case Command::PASTE_AS_NEW:
            if (!ask_discard(app, PendingAction::PASTE_AS_NEW, ""))
            {
                run_pending(app, PendingAction::PASTE_AS_NEW, "");
            }
            return;

        case Command::SELECT_ALL:
            document.selected_object = -1;
            document_select_all(document);
            app_select_tool(app, Tool::SELECT);
            return;

        case Command::INVERT_SELECTION:
            document_invert_selection(document);
            return;

        case Command::DELETE_SELECTION:
            if (document.selected_object >= 0)
            {
                document_delete_object(document, document.selected_object);
            }
            else
            {
                document_delete_selection(document);
            }
            return;

        case Command::MERGE_OBJECT:
            app_update_caches(app);
            document_merge_object(document, document.selected_object);
            return;

        case Command::MERGE_ALL:
            app_update_caches(app);
            document_merge_all_objects(document);
            return;

        case Command::BRING_TO_FRONT:
            document_raise_object(document, document.selected_object, true);
            return;

        case Command::SEND_TO_BACK:
            document_raise_object(document, document.selected_object, false);
            return;

        case Command::RESIZE:
            app.dialog = Dialog{};
            app.dialog.kind = DialogKind::RESIZE;
            app.dialog.width_text = std::to_string(document.image.width);
            app.dialog.height_text = std::to_string(document.image.height);
            return;

        case Command::CANVAS_SIZE:
            app.dialog = Dialog{};
            app.dialog.kind = DialogKind::CANVAS_SIZE;
            app.dialog.width_text = std::to_string(document.image.width);
            app.dialog.height_text = std::to_string(document.image.height);
            return;

        case Command::CROP:
            document_crop_to_selection(document);
            view_fit(app.view, document.image);
            return;

        case Command::ROTATE_RIGHT:
            turn(app, Turn::ROTATE_RIGHT);
            return;

        case Command::ROTATE_LEFT:
            turn(app, Turn::ROTATE_LEFT);
            return;

        case Command::ROTATE_180:
            turn(app, Turn::ROTATE_180);
            return;

        case Command::FLIP_HORIZONTAL:
            turn(app, Turn::FLIP_HORIZONTAL);
            return;

        case Command::FLIP_VERTICAL:
            turn(app, Turn::FLIP_VERTICAL);
            return;

        case Command::INVERT_COLORS:
            if (document.selected_object >= 0)
            {
                app.status = "Invert works on pixels: merge the object first (Ctrl+M).";
                return;
            }
            if (!app_enough_memory(app, image_bytes(document.image.width, document.image.height)))
            {
                return;
            }
            document_invert_colors(document);
            return;

        case Command::PIXELATE:
            if (document.selected_object >= 0)
            {
                app.status = "Pixelate works on pixels: merge the object first (Ctrl+M).";
                return;
            }
            if (!app_enough_memory(app, image_bytes(document.image.width, document.image.height)))
            {
                return;
            }
            document_pixelate(document, app.pixelate_block);
            app.status = "Pixelated. Press again for bigger blocks.";
            app.pixelate_block *= 2;
            return;

        case Command::ZOOM_IN:
            zoom_center(app, view_step_zoom(app.view.zoom, true));
            return;

        case Command::ZOOM_OUT:
            zoom_center(app, view_step_zoom(app.view.zoom, false));
            return;

        case Command::ZOOM_FIT:
            view_fit(app.view, document.image);
            return;

        case Command::ZOOM_ACTUAL:
            zoom_center(app, 1.0f);
            return;

        case Command::TOGGLE_GRID:
            app.view.show_grid = !app.view.show_grid;
            return;
    }
}

bool app_command_enabled(const App& app, Command command)
{
    const Document& document = app.document;
    bool has_object = document.selected_object >= 0;
    bool has_selection = document.selection.active;

    switch (command)
    {
        case Command::UNDO:
            return document.undo_position > 0 || app.editing_text >= 0 || app.polygon_open;
        case Command::REDO:
            return document.undo_position < (int)document.undo.size() && !document.step_open;
        case Command::CUT:
        case Command::DELETE_SELECTION:
            return has_object || has_selection;
        case Command::MERGE_OBJECT:
        case Command::BRING_TO_FRONT:
        case Command::SEND_TO_BACK:
            return has_object;
        case Command::MERGE_ALL:
            return !document.objects.empty();
        case Command::CROP:
            return has_selection;
        case Command::PASTE:
        case Command::PASTE_AS_NEW:
            return clipboard_has_image(app);
        case Command::NEW:
        case Command::OPEN:
        case Command::SAVE:
        case Command::SAVE_AS:
        case Command::EXIT:
        case Command::COPY:
        case Command::SELECT_ALL:
        case Command::INVERT_SELECTION:
        case Command::RESIZE:
        case Command::CANVAS_SIZE:
        case Command::ROTATE_RIGHT:
        case Command::ROTATE_LEFT:
        case Command::ROTATE_180:
        case Command::FLIP_HORIZONTAL:
        case Command::FLIP_VERTICAL:
        case Command::INVERT_COLORS:
        case Command::PIXELATE:
        case Command::ZOOM_IN:
        case Command::ZOOM_OUT:
        case Command::ZOOM_FIT:
        case Command::ZOOM_ACTUAL:
        case Command::TOGGLE_GRID:
            return true;
    }
    return true;
}

bool app_open_path(App& app, const std::string& path, bool force)
{
    tools_finish_all(app);
    if (!force && ask_discard(app, PendingAction::OPEN_PATH, path))
    {
        return true;
    }

    Image image;
    ImageInfo info;
    std::string error;
    if (!platform_load_image(path, image, info, error))
    {
        app_show_message(app, error);
        return false;
    }

    document_set_image(app.document, image);
    app.path = path;
    app.info = info;
    app.format = info.format;
    app.lossy_confirmed = false;
    after_new_document(app);
    if (info.frame_count > 1)
    {
        char text[96];
        snprintf(text, sizeof(text), "Showing frame 1 of %d.", info.frame_count);
        app.status = text;
    }
    return true;
}

void app_request_exit(App& app)
{
    tools_finish_all(app);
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
    if (save_first && !app_save(app, false))
    {
        return;
    }
    run_pending(app, action, path);
}

bool app_save(App& app, bool save_as)
{
    tools_finish_all(app);

    bool needs_dialog = save_as || app.path.empty();
    if (!needs_dialog && platform_file_is_read_only(app.path))
    {
        app.status = "The file is read-only: choose where to save a copy.";
        needs_dialog = true;
    }

    // Saving over a file would lose frames or bit depth: ask once.
    bool lossy = app.info.frame_count > 1 || app.info.high_bit_depth;
    if (!needs_dialog && lossy && !app.lossy_confirmed)
    {
        app.dialog = Dialog{};
        app.dialog.kind = DialogKind::SAVE_LOSSY;
        app.dialog.message = app.info.frame_count > 1
                                 ? "This file has several frames. Saving keeps only the first."
                                 : "This file has more than 8 bits per colour. Saving keeps 8.";
        return false;
    }

    std::string path = app.path;
    ImageFormat format = app.format;
    if (needs_dialog)
    {
        if (path.empty())
        {
            format = ImageFormat::PNG;
        }
        if (app.headless || !platform_save_file_dialog(app.path, format, app.jpeg_quality, path))
        {
            return false;
        }
    }
    return save_to(app, path, format);
}

bool app_apply_dialog(App& app)
{
    Dialog& dialog = app.dialog;
    Document& document = app.document;
    int width = 0;
    int height = 0;
    bool valid = parse_size(dialog.width_text, width) && parse_size(dialog.height_text, height);

    switch (dialog.kind)
    {
        case DialogKind::NEW_IMAGE:
            if (!valid)
            {
                return false;
            }
            new_image(app, width, height, dialog.transparent);
            app.dialog = Dialog{};
            return true;

        case DialogKind::RESIZE:
        {
            if (!valid)
            {
                return false;
            }
            if (dialog.percent)
            {
                width = (int)std::lround((double)document.image.width * width / PERCENT);
                height = (int)std::lround((double)document.image.height * height / PERCENT);
            }
            if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE)
            {
                return false;
            }
            tools_finish_all(app);
            // The new image, the resize's middle picture, and the old image kept for undo.
            uint64_t needed = 2 * image_bytes(width, height) +
                              image_bytes(document.image.width, document.image.height);
            if (!app_enough_memory(app, needed))
            {
                return true;
            }
            if (!document_resize(document, width, height, dialog.smooth))
            {
                app_show_message(app, "There isn't enough memory for an image that big.");
                return true;
            }
            app.dialog = Dialog{};
            view_fit(app.view, document.image);
            return true;
        }

        case DialogKind::CANVAS_SIZE:
        {
            if (!valid)
            {
                return false;
            }
            // The anchor says which part stays put: 0 top-left ... 8 bottom-right.
            int column = dialog.anchor % 3;
            int row = dialog.anchor / 3;
            int offset_x = (width - document.image.width) * column / 2;
            int offset_y = (height - document.image.height) * row / 2;
            tools_finish_all(app);
            uint64_t needed = image_bytes(width, height) +
                              image_bytes(document.image.width, document.image.height);
            if (!app_enough_memory(app, needed))
            {
                return true;
            }
            if (!document_canvas_size(document, width, height, offset_x, offset_y, app.color2))
            {
                app_show_message(app, "There isn't enough memory for an image that big.");
                return true;
            }
            app.dialog = Dialog{};
            view_fit(app.view, document.image);
            return true;
        }

        case DialogKind::COLOR:
        {
            uint32_t color = app_dialog_color(dialog);
            int slot = dialog.color_slot;
            app.dialog = Dialog{};
            app_set_color(app, slot, color);
            tools_recolor_selection(app, slot, color);
            return true;
        }

        case DialogKind::NONE:
        case DialogKind::DISCARD:
        case DialogKind::SAVE_LOSSY:
        case DialogKind::MESSAGE:
            app.dialog = Dialog{};
            return true;
    }
    return true;
}

void app_edit_color(App& app, int slot)
{
    app.dialog = Dialog{};
    app.dialog.kind = DialogKind::COLOR;
    app.dialog.color_slot = slot;
    app_set_dialog_color(app.dialog, slot == 1 ? app.color1 : app.color2);
}

uint32_t app_dialog_color(const Dialog& dialog)
{
    return hsv_to_pixel(dialog.hue, dialog.saturation, dialog.value, dialog.alpha);
}

void app_set_dialog_color(Dialog& dialog, uint32_t color)
{
    float r = (float)pixel_r(color) / 255.0f;
    float g = (float)pixel_g(color) / 255.0f;
    float b = (float)pixel_b(color) / 255.0f;
    float high = std::max(r, std::max(g, b));
    float low = std::min(r, std::min(g, b));
    float range = high - low;

    // Keep the hue when the colour is grey, so dragging saturation up returns to it.
    if (range > 0.0f)
    {
        float hue = 0.0f;
        if (high == r)
        {
            hue = std::fmod((g - b) / range, 6.0f);
        }
        else if (high == g)
        {
            hue = (b - r) / range + 2.0f;
        }
        else
        {
            hue = (r - g) / range + 4.0f;
        }
        hue *= 60.0f;
        dialog.hue = hue < 0.0f ? hue + 360.0f : hue;
    }
    dialog.saturation = high > 0.0f ? range / high : 0.0f;
    dialog.value = high;
    dialog.alpha = pixel_a(color);

    char hex[16];
    snprintf(hex, sizeof(hex), "%02X%02X%02X", pixel_r(color), pixel_g(color), pixel_b(color));
    dialog.hex_text = hex;
}

void app_set_color(App& app, int slot, uint32_t color)
{
    if (slot == 1)
    {
        app.color1 = color;
    }
    else
    {
        app.color2 = color;
    }

    std::vector<uint32_t>& recent = app.recent_colors;
    recent.erase(std::remove(recent.begin(), recent.end(), color), recent.end());
    recent.insert(recent.begin(), color);
    if ((int)recent.size() > MAX_RECENT_COLORS)
    {
        recent.resize(MAX_RECENT_COLORS);
    }
}

void app_select_tool(App& app, Tool tool)
{
    if (tool == app.tool)
    {
        return;
    }
    tools_finish_all(app);
    if (tool == Tool::PICKER)
    {
        app.previous_tool = app.tool;
    }
    app.tool = tool;

    // Pixel tools leave objects alone, so a colour picked for them never recolours one. The
    // shape and text tools show the selected object's settings when it's their kind.
    int index = app.document.selected_object;
    if (index >= 0 && index < (int)app.document.objects.size())
    {
        const Object& object = app.document.objects[(size_t)index];
        bool keeps = tool == Tool::SELECT ||
                     (tool == Tool::SHAPE && object.kind == ObjectKind::SHAPE) ||
                     (tool == Tool::TEXT && object.kind == ObjectKind::TEXT);
        if (!keeps)
        {
            document_mark_dirty(app.document, object_pixel_bounds(object));
            app.document.selected_object = -1;
            return;
        }
        if (tool == Tool::SHAPE && object.kind == ObjectKind::SHAPE)
        {
            app.shape = object.shape;
            app.shape_width = object.line_width;
            app.shape_outline = object.outline;
            app.shape_fill = object.fill;
            app.shape_smooth = object.smooth;
        }
    }
}

BrushSettings* app_brush_settings(App& app, Tool tool)
{
    switch (tool)
    {
        case Tool::PENCIL:
            return &app.brushes[(int)BrushKind::PENCIL];
        case Tool::BRUSH:
            return &app.brushes[(int)BrushKind::BRUSH];
        case Tool::CALLIGRAPHY:
            return &app.brushes[(int)BrushKind::CALLIGRAPHY];
        case Tool::AIRBRUSH:
            return &app.brushes[(int)BrushKind::AIRBRUSH];
        case Tool::HIGHLIGHTER:
            return &app.brushes[(int)BrushKind::HIGHLIGHTER];
        case Tool::ERASER:
            return &app.brushes[(int)BrushKind::ERASER];
        case Tool::SELECT:
        case Tool::FILL:
        case Tool::PICKER:
        case Tool::TEXT:
        case Tool::SHAPE:
            return nullptr;
    }
    return nullptr;
}

void app_update_caches(App& app)
{
    Document& document = app.document;
    for (size_t i = 0; i < document.objects.size(); i++)
    {
        Object& object = document.objects[i];
        if (object.cache_valid)
        {
            continue;
        }

        PixelRect old_bounds = { object.cache_x, object.cache_y, object.cache.width,
                                 object.cache.height };
        document_mark_dirty(document, old_bounds);
        if (object.kind == ObjectKind::TEXT)
        {
            // The box takes the height of the text, and its width too when it grows freely.
            TextRequest request = tools_text_request(object);
            Mask glyphs;
            float width = 0.0f;
            float height = 0.0f;
            if (platform_render_text(request, glyphs, width, height))
            {
                if (object.auto_width)
                {
                    float pad = object.style.size * TEXT_BOX_PAD;
                    object.points[1].x = object.points[0].x + std::ceil(width + pad);
                }
                object.points[1].y = object.points[0].y + std::ceil(std::max(height, 1.0f));
            }
            object_render_text(object, glyphs);
        }
        else
        {
            object_render(object, document.object_images);
        }
        document_mark_dirty(document, object_pixel_bounds(object));
    }
}

void app_flatten(App& app, Image& out)
{
    app_update_caches(app);
    out = app.document.image;
    for (const Object& object : app.document.objects)
    {
        image_draw_over(out, object.cache, object.cache_x, object.cache_y);
    }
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

bool app_enough_memory(App& app, uint64_t bytes)
{
    // Keep a margin for everything else the app and the system need.
    constexpr uint64_t MARGIN = 256ull * 1024 * 1024;
    constexpr uint64_t MEGABYTE = 1024 * 1024;
    if (bytes + MARGIN <= platform_available_memory())
    {
        return true;
    }
    char text[160];
    snprintf(text, sizeof(text),
             "There isn't enough memory for that: it needs about %llu MB more. Close other "
             "apps or work on a smaller image.",
             (unsigned long long)(bytes / MEGABYTE));
    app_show_message(app, text);
    return false;
}

std::string app_file_name(const App& app)
{
    if (app.path.empty())
    {
        return "Untitled";
    }
    size_t slash = app.path.find_last_of("\\/");
    return slash == std::string::npos ? app.path : app.path.substr(slash + 1);
}

static void new_image(App& app, int width, int height, bool transparent)
{
    // The image, plus what showing it and the first undo steps will take.
    if (!app_enough_memory(app, 3 * image_bytes(width, height)))
    {
        return;
    }
    // A new image is black (the owner's default), or transparent if asked.
    if (!document_new(app.document, width, height, transparent ? PIXEL_TRANSPARENT : PIXEL_BLACK))
    {
        app_show_message(app, "There isn't enough memory for an image that big.");
        return;
    }
    app.path.clear();
    app.info = ImageInfo{};
    app.format = ImageFormat::PNG;
    app.lossy_confirmed = false;
    after_new_document(app);
}

static void after_new_document(App& app)
{
    app.drag = Drag{};
    app.editing_text = -1;
    app.polygon_open = false;
    app.has_last_paint = false;
    app.pixelate_block = 10;
    app.view.flat = Image{};
    app.view.flat_valid = false;
    app.view.mips.clear();
    view_fit(app.view, app.document.image);
    app_update_title(app);
}

// Asks before throwing away unsaved changes. Returns true if the dialog is now open (the action
// continues from app_finish_discard), false if there was nothing to ask.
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
        {
            app.dialog = Dialog{};
            app.dialog.kind = DialogKind::NEW_IMAGE;
            Image clipboard;
            bool from_clipboard = clipboard_has_image(app) && clipboard_get(app, clipboard);
            app.dialog.width_text =
                std::to_string(from_clipboard ? clipboard.width : DEFAULT_WIDTH);
            app.dialog.height_text =
                std::to_string(from_clipboard ? clipboard.height : DEFAULT_HEIGHT);
            return;
        }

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

        case PendingAction::PASTE_AS_NEW:
            paste(app, true);
            return;

        case PendingAction::EXIT:
            app.quit = true;
            return;
    }
}

static bool save_to(App& app, const std::string& path, ImageFormat format)
{
    Image flat;
    app_flatten(app, flat);
    std::string error;
    if (!platform_save_image(path, flat, format, app.jpeg_quality, error))
    {
        app_show_message(app, error);
        return false;
    }

    // A file saved fresh has one frame of 8-bit colour from now on.
    if (path != app.path || format != app.format)
    {
        app.info = ImageInfo{};
    }
    app.lossy_confirmed = true;
    app.path = path;
    app.format = format;
    document_mark_saved(app.document);
    app_update_title(app);
    app.status = "Saved " + app_file_name(app) + ".";
    return true;
}

static void copy_selection(App& app, bool cut)
{
    Document& document = app.document;
    app_update_caches(app);

    // An object: its picture, and Fude remembers the object to paste it back editable.
    if (document.selected_object >= 0)
    {
        const Object& object = document.objects[(size_t)document.selected_object];
        if (object.cache.width == 0 || !clipboard_set(app, object.cache))
        {
            app.status = "Couldn't copy to the clipboard.";
            return;
        }
        object_copy_without_cache(object, app.clip_object);
        app.has_clip_object = true;
        app.clip_sequence = clipboard_sequence(app);
        if (cut)
        {
            document_delete_object(document, document.selected_object);
        }
        return;
    }

    // Pixels: what the user sees in the selection, objects included. Nothing selected: all.
    Image flat;
    app_flatten(app, flat);
    Image piece;
    if (document.selection.active)
    {
        PixelRect bounds = document.selection.bounds;
        image_crop(flat, bounds, piece);
        for (int y = 0; y < piece.height; y++)
        {
            for (int x = 0; x < piece.width; x++)
            {
                uint32_t& pixel = piece.pixels[(size_t)y * (size_t)piece.width + (size_t)x];
                int coverage = mask_at(document.selection.mask, bounds.x + x, bounds.y + y);
                pixel = pixel_with_alpha(pixel, (uint8_t)(pixel_a(pixel) * coverage / 255));
            }
        }
    }
    else
    {
        piece = flat;
    }

    if (!clipboard_set(app, piece))
    {
        app.status = "Couldn't copy to the clipboard.";
        return;
    }
    app.has_clip_object = false;
    if (cut)
    {
        document_delete_selection(document);
    }
}

static void paste(App& app, bool as_new)
{
    Document& document = app.document;

    // What Fude itself copied comes back as the same editable object.
    if (!as_new && app.has_clip_object && clipboard_sequence(app) == app.clip_sequence)
    {
        Object object;
        object_copy_without_cache(app.clip_object, object);
        object_move(object, PASTE_OFFSET, PASTE_OFFSET);
        document_clear_selection(document);
        document_add_object(document, object);
        object_move(app.clip_object, PASTE_OFFSET, PASTE_OFFSET);
        app_select_tool(app, Tool::SELECT);
        return;
    }

    Image image;
    if (!clipboard_get(app, image))
    {
        app.status = "There's no picture on the clipboard.";
        return;
    }

    if (as_new)
    {
        document_set_image(document, image);
        app.path.clear();
        app.info = ImageInfo{};
        app.format = ImageFormat::PNG;
        after_new_document(app);
        document.saved_position = -1; // a pasted picture isn't saved anywhere yet
        app_update_title(app);
        return;
    }
    paste_image(app, image);
}

// A pasted picture becomes an image object at the top-left of what's on screen. If it's bigger
// than the canvas, the canvas grows to fit, in the same undo step.
static void paste_image(App& app, const Image& image)
{
    Document& document = app.document;
    uint64_t needed = 2 * image_bytes(image.width, image.height);
    if (image.width > document.image.width || image.height > document.image.height)
    {
        needed += 2 * image_bytes(std::max(image.width, document.image.width),
                                  std::max(image.height, document.image.height));
    }
    if (!app_enough_memory(app, needed))
    {
        return;
    }
    document_clear_selection(document);
    Point corner = view_to_image(app.view, app.view.area.x, app.view.area.y);
    float x = std::max(0.0f, std::floor(corner.x));
    float y = std::max(0.0f, std::floor(corner.y));

    document_begin_step(document);
    if (image.width > document.image.width || image.height > document.image.height)
    {
        int width = std::max(image.width, document.image.width);
        int height = std::max(image.height, document.image.height);
        Image bigger;
        if (transform_canvas_size(document.image, width, height, 0, 0, app.color2, bigger))
        {
            document_save_image(document);
            std::swap(document.image, bigger);
            document.size_changed = true;
            document_mark_all_dirty(document);
        }
        x = 0.0f;
        y = 0.0f;
    }
    document_save_objects(document);

    Object object;
    object.kind = ObjectKind::IMAGE;
    object.image_index = document_add_object_image(document, image);
    object.points = { Point{ x, y }, Point{ x + (float)image.width, y + (float)image.height } };
    document.objects.push_back(object);
    document.selected_object = (int)document.objects.size() - 1;
    document_end_step(document);
    document_mark_dirty(document, object_pixel_bounds(object));

    if (document.size_changed)
    {
        view_fit(app.view, document.image);
    }
    app_select_tool(app, Tool::SELECT);
}

// Rotate or flip: the selected object, the selection (lifted into an object first), or the
// whole image.
static void turn(App& app, Turn turn)
{
    Document& document = app.document;
    if (!app_enough_memory(app, 3 * image_bytes(document.image.width, document.image.height)))
    {
        return;
    }
    if (document.selection.active)
    {
        document_lift_selection(document, false);
    }
    if (document.selected_object >= 0)
    {
        if (document.objects[(size_t)document.selected_object].kind == ObjectKind::TEXT)
        {
            app.status = "Text can't be turned. Merge it into the image first (Ctrl+M).";
            return;
        }
        int index = document.selected_object;
        document_turn_object(document, index, turn);
        document.selected_object = index;
        return;
    }

    app_update_caches(app);
    if (!document.objects.empty())
    {
        app.status = "Objects were merged into the image to turn it.";
    }
    document_turn(document, turn);
    view_fit(app.view, document.image);
}

static void zoom_center(App& app, float zoom)
{
    Rect area = app.view.area;
    view_zoom_at(app.view, app.document.image, zoom, area.x + area.width * 0.5f,
                 area.y + area.height * 0.5f);
}

static bool parse_size(const std::string& text, int& value)
{
    if (text.empty() || text.size() > 6)
    {
        return false;
    }
    for (char c : text)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
    }
    value = atoi(text.c_str());
    return value >= 1 && value <= MAX_SIDE * PERCENT;
}

static uint32_t hsv_to_pixel(float hue, float saturation, float value, int alpha)
{
    float c = value * saturation;
    float h = std::fmod(hue, 360.0f) / 60.0f;
    float x = c * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f));
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    if (h < 1.0f)
    {
        r = c;
        g = x;
    }
    else if (h < 2.0f)
    {
        r = x;
        g = c;
    }
    else if (h < 3.0f)
    {
        g = c;
        b = x;
    }
    else if (h < 4.0f)
    {
        g = x;
        b = c;
    }
    else if (h < 5.0f)
    {
        r = x;
        b = c;
    }
    else
    {
        r = c;
        b = x;
    }
    float m = value - c;
    return pixel_make((uint8_t)std::lround((r + m) * 255.0f),
                      (uint8_t)std::lround((g + m) * 255.0f),
                      (uint8_t)std::lround((b + m) * 255.0f), (uint8_t)std::clamp(alpha, 0, 255));
}

static bool clipboard_has_image(const App& app)
{
    return app.headless ? app.test_clipboard.width > 0 : platform_clipboard_has_image();
}

static bool clipboard_get(const App& app, Image& image)
{
    if (app.headless)
    {
        image = app.test_clipboard;
        return image.width > 0;
    }
    return platform_get_clipboard_image(image);
}

static bool clipboard_set(App& app, const Image& image)
{
    if (app.headless)
    {
        app.test_clipboard = image;
        app.test_clipboard_sequence++;
        return true;
    }
    return platform_set_clipboard_image(image);
}

static uint32_t clipboard_sequence(const App& app)
{
    return app.headless ? app.test_clipboard_sequence : platform_clipboard_sequence();
}

static uint64_t image_bytes(int width, int height)
{
    return (uint64_t)width * (uint64_t)height * sizeof(uint32_t);
}
