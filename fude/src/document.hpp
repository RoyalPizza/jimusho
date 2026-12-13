#pragma once

#include "brush.hpp"
#include "image.hpp"
#include "objects.hpp"

#include <cstdint>
#include <vector>

// The open image: its pixels, its objects, the pixel selection and the undo history, and every
// change made to them. No platform or UI code.
//
// Every change is an undo step: document_begin_step, then what the change touches is recorded
// (document_touch for pixels, document_save_objects, document_save_image), then
// document_end_step. Simple operations below do all of this themselves.

// Undo works on squares of this many pixels.
constexpr int UNDO_TILE_SIZE = 64;

struct UndoTile
{
    int index = 0; // tile number, row by row
    std::vector<uint32_t> pixels;
};

// What one step changed, kept as the state on the other side of the change: undo and redo
// both swap it with the document.
struct UndoStep
{
    std::vector<UndoTile> tiles;
    std::vector<int> tile_slots; // per tile of the image: index into tiles, or -1
    bool has_image = false;      // whole-image change: image holds the other image
    Image image;
    bool has_objects = false;
    std::vector<Object> objects;
    size_t bytes = 0;
};

struct Selection
{
    bool active = false;
    Mask mask;                // what's selected; may be partly covered at free-form edges
    PixelRect bounds;         // of the selected pixels
    std::vector<Point> edges; // its outline as pairs of points, worked out once per change
};

struct Document
{
    Image image;
    std::vector<Object> objects;      // bottom to top
    std::vector<Image> object_images; // pictures of image objects, never removed while open
    Selection selection;
    int selected_object = -1;

    std::vector<UndoStep> undo;
    int undo_position = 0;  // steps currently applied
    int saved_position = 0; // undo_position when last saved, -1 if that state is gone
    bool step_open = false;

    // Where pixels or objects changed since document_take_dirty, for the screen.
    PixelRect dirty;
    bool size_changed = false;
};

// A new document width x height filled with color. Returns false if the size is invalid.
bool document_new(Document& document, int width, int height, uint32_t color);

// Replaces the document's pixels with a loaded image and forgets everything else.
void document_set_image(Document& document, Image& image);

bool document_is_modified(const Document& document);
void document_mark_saved(Document& document);

void document_begin_step(Document& document);

// Records the pixels in rect before they change. Call before changing them, inside a step.
void document_touch(Document& document, PixelRect rect);

// Records the object list before it changes, inside a step.
void document_save_objects(Document& document);

// Records the whole image (and objects) before a change of size or of every pixel. Must come
// before any document_touch in the same step.
void document_save_image(Document& document);

// Closes the step. A step that recorded nothing is dropped.
void document_end_step(Document& document);

// Puts back everything the open step recorded and drops it (a cancelled drag).
void document_cancel_step(Document& document);

bool document_can_undo(const Document& document);
bool document_can_redo(const Document& document);
void document_undo(Document& document);
void document_redo(Document& document);

// The pixel at (x, y) as it was when the open step started.
uint32_t document_before_pixel(const Document& document, int x, int y);

// Mixes a stroke into the pixels in rect: color at the stroke's coverage times its opacity, over
// the pixels as they were before the stroke began. match_only: only pixels close to match
// change (the colour eraser). Call inside the stroke's step.
void document_apply_stroke(Document& document, const Stroke& stroke, PixelRect rect,
                           uint32_t color, bool match_only, uint32_t match);

// Flood fill from (x, y) with color. Returns false if nothing changed.
bool document_fill(Document& document, int x, int y, uint32_t color, int tolerance);

// Marks a region (pixels or objects) for redrawing.
void document_mark_dirty(Document& document, PixelRect rect);
void document_mark_all_dirty(Document& document);

// The region to redraw since the last call, then forgets it.
PixelRect document_take_dirty(Document& document);

// --- Selection ---------------------------------------------------------------------------

void document_select_rect(Document& document, PixelRect rect);
void document_select_polygon(Document& document, const std::vector<Point>& points);
void document_select_all(Document& document);
void document_invert_selection(Document& document);
void document_clear_selection(Document& document);

// Edges between selected and unselected pixels, as pairs of points (image coordinates).
const std::vector<Point>& document_selection_edges(const Document& document);

// Deletes the selected pixels (to transparent). Returns false if nothing is selected.
bool document_delete_selection(Document& document);

// Lifts the selected pixels into a new image object, leaving transparency; selects it.
// Returns false if nothing is selected.
bool document_lift_selection(Document& document, bool leave_copy);

// --- Objects ------------------------------------------------------------------------------

// Adds an object on top and selects it, as its own undo step.
int document_add_object(Document& document, const Object& object);

// Adds an image to the pool for image objects; returns its index.
int document_add_object_image(Document& document, const Image& image);

void document_delete_object(Document& document, int index);
void document_raise_object(Document& document, int index, bool to_top);

// Blends the object's cached picture into the pixels and removes it. The cache must be valid.
void document_merge_object(Document& document, int index);
void document_merge_all_objects(Document& document);

// Marks an object's old and new area for redrawing after it changed.
void document_object_changed(Document& document, int index, PixelRect old_bounds);

// The topmost object under p, or -1.
int document_object_at(const Document& document, Point p, float tolerance);

// --- Whole image ---------------------------------------------------------------------------

// New size, with the old pixels at (offset_x, offset_y) and new areas filled with fill;
// objects move with the pixels. Returns false if the size is invalid.
bool document_canvas_size(Document& document, int width, int height, int offset_x, int offset_y,
                          uint32_t fill);

// Scales pixels and objects. Returns false if the size is invalid.
bool document_resize(Document& document, int width, int height, bool smooth);

enum class Turn
{
    ROTATE_RIGHT,
    ROTATE_LEFT,
    ROTATE_180,
    FLIP_HORIZONTAL,
    FLIP_VERTICAL,
};

// Turns or flips the whole image. Objects are merged into the pixels first (their caches must
// be valid).
void document_turn(Document& document, Turn turn);

// Turns or flips an image object's picture.
void document_turn_object(Document& document, int index, Turn turn);

// Crops the canvas to the selection's bounds. Returns false without a selection.
bool document_crop_to_selection(Document& document);

// Pixelates the selection, or the whole image without one.
void document_pixelate(Document& document, int block);

// Inverts colours in the selection, or the whole image without one.
void document_invert_colors(Document& document);
