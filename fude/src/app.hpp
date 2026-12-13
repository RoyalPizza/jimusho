#pragma once

#include "brush.hpp"
#include "document.hpp"
#include "image.hpp"
#include "objects.hpp"
#include "platform.hpp"

#include <cstdint>
#include <string>
#include <vector>

// The running app: the document and how it's shown, the tools and their settings, what the
// mouse is doing, and the dialogs. Shared by app.cpp (commands and files), view.cpp (the canvas
// picture), tools.cpp (the mouse on the canvas) and ui.cpp (everything around it).

// In tool-column order.
enum class Tool
{
    SELECT,
    PENCIL,
    BRUSH,
    CALLIGRAPHY,
    AIRBRUSH,
    HIGHLIGHTER,
    ERASER,
    FILL,
    PICKER,
    TEXT,
    SHAPE,
};
constexpr int TOOL_COUNT = 11;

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
    PASTE_AS_NEW,
    SELECT_ALL,
    INVERT_SELECTION,
    DELETE_SELECTION,
    MERGE_OBJECT,
    MERGE_ALL,
    BRING_TO_FRONT,
    SEND_TO_BACK,
    RESIZE,
    CANVAS_SIZE,
    CROP,
    ROTATE_RIGHT,
    ROTATE_LEFT,
    ROTATE_180,
    FLIP_HORIZONTAL,
    FLIP_VERTICAL,
    INVERT_COLORS,
    PIXELATE,
    ZOOM_IN,
    ZOOM_OUT,
    ZOOM_FIT,
    ZOOM_ACTUAL,
    TOGGLE_GRID,
};

enum class DialogKind
{
    NONE,
    NEW_IMAGE,
    RESIZE,
    CANVAS_SIZE,
    COLOR,
    DISCARD,    // unsaved changes: save, don't save, cancel
    SAVE_LOSSY, // saving would lose frames or bit depth: save, save as, cancel
    MESSAGE,
};

// What to do once the unsaved-changes question is answered.
enum class PendingAction
{
    NONE,
    NEW,
    OPEN,
    OPEN_PATH,
    PASTE_AS_NEW,
    EXIT,
};

// A dialog's editable state.
struct Dialog
{
    DialogKind kind = DialogKind::NONE;
    std::string message;
    PendingAction pending = PendingAction::NONE;
    std::string pending_path;

    // Number fields (NEW_IMAGE, RESIZE, CANVAS_SIZE): texts as typed.
    std::string width_text;
    std::string height_text;
    int focus = 0;            // which field has the keyboard: 0 width, 1 height, 2 hex (COLOR)
    bool transparent = false; // NEW_IMAGE
    bool percent = false;     // RESIZE
    bool keep_aspect = true;  // RESIZE
    bool smooth = true;       // RESIZE
    int anchor = 0;           // CANVAS_SIZE: 0-8, row by row from top-left

    // COLOR: which colour is being edited and its value as hue, saturation, value, alpha.
    int color_slot = 1;
    float hue = 0.0f;        // 0-360
    float saturation = 0.0f; // 0-1
    float value = 0.0f;      // 0-1
    int alpha = 255;
    std::string hex_text;
};

// How the image is shown: zoom, scroll, and the finished picture of the canvas area.
struct View
{
    float zoom = 1.0f;
    float offset_x = 0.0f; // window position of the image's top-left corner
    float offset_y = 0.0f;
    Rect area;             // the canvas area in the window
    bool show_grid = true; // pixel grid from 800%

    Image flat;              // pixels with objects drawn over them, straight alpha
    std::vector<Image> mips; // flat at 1/2, 1/4, ... size, premultiplied
    bool flat_valid = false;

    std::vector<uint32_t> screen; // premultiplied picture of the visible part of the image
    PixelRect screen_rect;        // where it goes in the window
    PixelRect screen_changed;     // part of screen redrawn since it was last shown
    bool screen_valid = false;
};

// What a mouse drag on the canvas is doing.
enum class DragKind
{
    NONE,
    PAINT,
    SELECT_RECT,
    SELECT_LASSO,
    MOVE_SELECTION, // pressed inside the pixel selection; lifts it once the mouse moves
    MOVE_OBJECT,
    RESIZE_OBJECT,
    MOVE_POINT,
    DRAW_SHAPE,
    DRAW_TEXT_BOX,
    PAN,
    CANVAS_RESIZE,
    SCROLL_HORIZONTAL,
    SCROLL_VERTICAL,
};

struct Drag
{
    DragKind kind = DragKind::NONE;
    MouseButton button = MouseButton::LEFT;
    Point start;           // image coordinates where it began
    Point last;            // image coordinates last seen
    float screen_x = 0.0f; // window coordinates where it began (pan, scroll)
    float screen_y = 0.0f;
    float start_offset_x = 0.0f;
    float start_offset_y = 0.0f;
    int handle = -1;   // RESIZE_OBJECT: 0-7 clockwise from top-left; MOVE_POINT: point index
    float box[4] = {}; // object box at the start: left, top, right, bottom
    Point moved;       // MOVE_OBJECT: whole pixels moved so far
    PixelRect old_bounds;
    std::vector<Point> lasso;
    std::vector<Point> start_points; // the object's points at the start
    Stroke stroke;
    uint32_t color = 0;
    bool match_only = false;
    bool copy = false; // MOVE_SELECTION: leave the pixels where they were (Ctrl)
    bool changed = false;
};

struct App
{
    Document document;
    View view;

    std::string path; // empty: never saved
    ImageInfo info;
    ImageFormat format = ImageFormat::PNG;
    int jpeg_quality = 90;
    bool lossy_confirmed = false; // the user agreed to save fewer frames or bits this session

    Tool tool = Tool::BRUSH;
    Tool previous_tool = Tool::BRUSH; // the picker goes back to it
    // Cyan on black: the owner's default (2026-12-13).
    uint32_t color1 = PIXEL_CYAN;
    uint32_t color2 = PIXEL_BLACK;
    std::vector<uint32_t> recent_colors; // newest first

    BrushSettings brushes[6]; // by BrushKind
    int fill_tolerance = 10;
    bool lasso = false;
    ShapeKind shape = ShapeKind::RECTANGLE;
    float shape_width = 3.0f;
    bool shape_outline = true;
    bool shape_fill = false;
    bool shape_smooth = true;
    TextStyle text_style;
    bool text_background = false;
    bool text_smooth = true;
    int pixelate_block = 10;

    Drag drag;
    bool polygon_open = false; // a polygon is being clicked out
    int editing_text = -1;     // the text object being typed into
    size_t caret = 0;          // byte index in its text
    bool space_down = false;
    Point mouse;      // image coordinates of the mouse
    Point last_paint; // where the last stroke ended, for Shift+click lines
    bool has_last_paint = false;
    bool mouse_on_canvas = false;

    // What Fude last put on the clipboard, to paste an editable object back.
    Object clip_object;
    bool has_clip_object = false;
    uint32_t clip_sequence = 0;

    Dialog dialog;
    std::string status;     // a short message in the status bar
    std::string last_title; // what the taskbar shows, to update only on change
    std::vector<std::string> fonts;
    bool quit = false;

    // Tests: no Windows dialogs (Open and Save do nothing) and a private clipboard, so a
    // scripted run never blocks or touches the user's clipboard.
    bool headless = false;
    Image test_clipboard;
    uint32_t test_clipboard_sequence = 0;
};

// Sets up tool defaults and an empty white image.
void app_init(App& app, int width, int height);

void app_run_command(App& app, Command command);
bool app_command_enabled(const App& app, Command command);

// Opens a file (asking about unsaved changes first unless force). Returns false on failure.
bool app_open_path(App& app, const std::string& path, bool force);

// The window was asked to close: asks about unsaved changes, then quits.
void app_request_exit(App& app);

// Continues after the unsaved-changes dialog: save_first saves before going on.
void app_finish_discard(App& app, bool save_first);

// Saves (asking where if needed). Returns false if not saved.
bool app_save(App& app, bool save_as);

// Applies the New, Resize or Canvas size dialog. Returns false if its values are invalid.
bool app_apply_dialog(App& app);

// Opens the colour dialog for colour 1 or 2.
void app_edit_color(App& app, int slot);
uint32_t app_dialog_color(const Dialog& dialog);
void app_set_dialog_color(Dialog& dialog, uint32_t color);

// Sets colour 1 or 2 and remembers it among the recent colours.
void app_set_color(App& app, int slot, uint32_t color);

void app_select_tool(App& app, Tool tool);

// The brush settings for a brush tool, or nullptr for other tools.
BrushSettings* app_brush_settings(App& app, Tool tool);

// Redraws object pictures that changed (text uses the platform's font rendering).
void app_update_caches(App& app);

// Pixels and objects together: what the user sees and what gets saved.
void app_flatten(App& app, Image& out);

// Keeps the taskbar title in step with the file name and unsaved state.
void app_update_title(App& app);

void app_show_message(App& app, const std::string& message);

// True if about bytes more can be allocated, with room to spare; otherwise says so in a
// message and returns false. Big operations check first, so running out of memory is a
// message, never a crash.
bool app_enough_memory(App& app, uint64_t bytes);

// File name without folder, or "Untitled".
std::string app_file_name(const App& app);
