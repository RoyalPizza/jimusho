#include "document.hpp"

#include "fill.hpp"
#include "raster.hpp"
#include "transform.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>

// Undo limits (docs/design.md, section 10.5): whichever comes first.
constexpr size_t MAX_UNDO_STEPS = 100;
constexpr size_t MAX_UNDO_BYTES = 512u * 1024u * 1024u;
constexpr int FULL = 255;
constexpr int PERCENT = 100;
// Half covered counts as selected when drawing the selection's edge.
constexpr uint8_t SELECTED = 128;
// Colour eraser: how close a pixel must be to colour 1 to be erased.
constexpr int MATCH_TOLERANCE = 48;
// A selection lifted as an object is drawn crisp: no resampling at its own size.
constexpr bool LIFTED_SMOOTH = true;

static int tile_columns(const Image& image);
static int tile_count(const Image& image);
static PixelRect tile_rect(const Image& image, int index);
static void swap_step(Document& document, UndoStep& step);
static void strip_caches(std::vector<Object>& objects);
static size_t step_bytes(const UndoStep& step);
static void enforce_undo_limits(Document& document);
static bool close_colors(uint32_t a, uint32_t b);
static void set_selection_mask(Document& document, Mask& mask, bool rectangle);
static bool selection_inside(const Mask& mask, int x, int y);
static void find_edges(const Mask& mask, PixelRect bounds, std::vector<Point>& segments);
static void merge_into_pixels(Document& document, const Object& object);
static void turn_points(Object& object, Turn turn);
static PixelRect full_rect(const Document& document);

bool document_new(Document& document, int width, int height, uint32_t color)
{
    Image image;
    if (!image_create(image, width, height, color))
    {
        return false;
    }
    document_set_image(document, image);
    return true;
}

void document_set_image(Document& document, Image& image)
{
    std::swap(document.image, image);
    document.objects.clear();
    document.object_images.clear();
    document.selection = Selection{};
    document.selected_object = -1;
    document.undo.clear();
    document.undo_position = 0;
    document.saved_position = 0;
    document.step_open = false;
    document.size_changed = true;
    document_mark_all_dirty(document);
}

bool document_is_modified(const Document& document)
{
    return document.undo_position != document.saved_position;
}

void document_mark_saved(Document& document)
{
    document.saved_position = document.undo_position;
}

void document_begin_step(Document& document)
{
    assert(!document.step_open);

    // A new change makes everything after the current position unreachable.
    document.undo.resize((size_t)document.undo_position);
    if (document.saved_position > document.undo_position)
    {
        document.saved_position = -1;
    }

    UndoStep step;
    step.tile_slots.assign((size_t)tile_count(document.image), -1);
    document.undo.push_back(step);
    document.step_open = true;
}

void document_touch(Document& document, PixelRect rect)
{
    assert(document.step_open);
    UndoStep& step = document.undo.back();
    if (step.has_image)
    {
        return;
    }

    rect = pixel_rect_clip(rect, document.image.width, document.image.height);
    if (pixel_rect_is_empty(rect))
    {
        return;
    }

    int columns = tile_columns(document.image);
    int first_x = rect.x / UNDO_TILE_SIZE;
    int last_x = (rect.x + rect.width - 1) / UNDO_TILE_SIZE;
    int first_y = rect.y / UNDO_TILE_SIZE;
    int last_y = (rect.y + rect.height - 1) / UNDO_TILE_SIZE;
    for (int ty = first_y; ty <= last_y; ty++)
    {
        for (int tx = first_x; tx <= last_x; tx++)
        {
            int index = ty * columns + tx;
            if (step.tile_slots[(size_t)index] >= 0)
            {
                continue;
            }

            UndoTile tile;
            tile.index = index;
            Image saved;
            image_crop(document.image, tile_rect(document.image, index), saved);
            tile.pixels = saved.pixels;
            step.tile_slots[(size_t)index] = (int)step.tiles.size();
            step.tiles.push_back(tile);
        }
    }
}

void document_save_objects(Document& document)
{
    assert(document.step_open);
    UndoStep& step = document.undo.back();
    if (step.has_objects)
    {
        return;
    }

    step.has_objects = true;
    step.objects.resize(document.objects.size());
    for (size_t i = 0; i < document.objects.size(); i++)
    {
        object_copy_without_cache(document.objects[i], step.objects[i]);
    }
}

void document_save_image(Document& document)
{
    assert(document.step_open);
    UndoStep& step = document.undo.back();
    assert(step.tiles.empty());
    if (!step.has_image)
    {
        step.has_image = true;
        step.image = document.image;
    }
    document_save_objects(document);
}

void document_end_step(Document& document)
{
    assert(document.step_open);
    document.step_open = false;

    UndoStep& step = document.undo.back();
    step.tile_slots.clear();
    step.tile_slots.shrink_to_fit();
    if (step.tiles.empty() && !step.has_image && !step.has_objects)
    {
        document.undo.pop_back();
        return;
    }

    step.bytes = step_bytes(step);
    document.undo_position++;
    enforce_undo_limits(document);
}

void document_cancel_step(Document& document)
{
    assert(document.step_open);
    document.step_open = false;
    swap_step(document, document.undo.back());
    document.undo.pop_back();
}

bool document_can_undo(const Document& document)
{
    return !document.step_open && document.undo_position > 0;
}

bool document_can_redo(const Document& document)
{
    return !document.step_open && document.undo_position < (int)document.undo.size();
}

void document_undo(Document& document)
{
    if (!document_can_undo(document))
    {
        return;
    }
    document.undo_position--;
    swap_step(document, document.undo[(size_t)document.undo_position]);
}

void document_redo(Document& document)
{
    if (!document_can_redo(document))
    {
        return;
    }
    swap_step(document, document.undo[(size_t)document.undo_position]);
    document.undo_position++;
}

uint32_t document_before_pixel(const Document& document, int x, int y)
{
    const Image& image = document.image;
    uint32_t current = image.pixels[(size_t)y * (size_t)image.width + (size_t)x];
    if (!document.step_open)
    {
        return current;
    }

    const UndoStep& step = document.undo.back();
    if (step.has_image)
    {
        return step.image.pixels[(size_t)y * (size_t)step.image.width + (size_t)x];
    }

    int index = (y / UNDO_TILE_SIZE) * tile_columns(image) + x / UNDO_TILE_SIZE;
    int slot = step.tile_slots[(size_t)index];
    if (slot < 0)
    {
        return current;
    }

    PixelRect rect = tile_rect(image, index);
    const UndoTile& tile = step.tiles[(size_t)slot];
    return tile.pixels[(size_t)(y - rect.y) * (size_t)rect.width + (size_t)(x - rect.x)];
}

void document_apply_stroke(Document& document, const Stroke& stroke, PixelRect rect,
                           uint32_t color, bool match_only, uint32_t match)
{
    Image& image = document.image;
    rect = pixel_rect_clip(rect, image.width, image.height);
    if (pixel_rect_is_empty(rect))
    {
        return;
    }
    document_touch(document, rect);

    BlendMode mode = brush_blend_mode(stroke.settings.kind);
    int opacity = std::clamp(stroke.settings.opacity, 0, PERCENT);
    bool limited = document.selection.active;
    for (int y = rect.y; y < rect.y + rect.height; y++)
    {
        for (int x = rect.x; x < rect.x + rect.width; x++)
        {
            size_t index = (size_t)y * (size_t)image.width + (size_t)x;
            uint32_t before = document_before_pixel(document, x, y);
            int coverage = stroke.mask.coverage[index];
            if (limited)
            {
                coverage = coverage * mask_at(document.selection.mask, x, y) / FULL;
            }
            if (coverage == 0 || (match_only && !close_colors(before, match)))
            {
                image.pixels[index] = before;
                continue;
            }
            int amount = (coverage * opacity + PERCENT / 2) / PERCENT;
            image.pixels[index] = pixel_blend(before, color, amount, mode);
        }
    }
    document_mark_dirty(document, rect);
}

bool document_fill(Document& document, int x, int y, uint32_t color, int tolerance)
{
    const Mask* limit = document.selection.active ? &document.selection.mask : nullptr;
    Mask mask;
    if (!fill_region(document.image, x, y, tolerance, limit, mask))
    {
        return false;
    }
    PixelRect bounds = mask_bounds(mask);
    if (pixel_rect_is_empty(bounds))
    {
        return false;
    }

    document_begin_step(document);
    document_touch(document, bounds);
    Image& image = document.image;
    for (int row = bounds.y; row < bounds.y + bounds.height; row++)
    {
        for (int column = bounds.x; column < bounds.x + bounds.width; column++)
        {
            size_t index = (size_t)row * (size_t)image.width + (size_t)column;
            uint8_t coverage = mask.coverage[index];
            if (coverage != 0)
            {
                image.pixels[index] =
                    pixel_blend(image.pixels[index], color, coverage, BlendMode::REPLACE);
            }
        }
    }
    document_end_step(document);
    document_mark_dirty(document, bounds);
    return true;
}

void document_mark_dirty(Document& document, PixelRect rect)
{
    document.dirty = pixel_rect_union(document.dirty, rect);
}

void document_mark_all_dirty(Document& document)
{
    document.dirty = full_rect(document);
}

PixelRect document_take_dirty(Document& document)
{
    PixelRect dirty = pixel_rect_clip(document.dirty, document.image.width, document.image.height);
    document.dirty = PixelRect{};
    return dirty;
}

void document_select_rect(Document& document, PixelRect rect)
{
    rect = pixel_rect_clip(rect, document.image.width, document.image.height);
    if (pixel_rect_is_empty(rect))
    {
        document_clear_selection(document);
        return;
    }

    Mask mask;
    mask_create(mask, rect);
    std::fill(mask.coverage.begin(), mask.coverage.end(), (uint8_t)FULL);
    set_selection_mask(document, mask, true);
}

void document_select_polygon(Document& document, const std::vector<Point>& points)
{
    if (points.size() < 3)
    {
        document_clear_selection(document);
        return;
    }

    PixelRect bounds =
        pixel_rect_clip(raster_bounds(points, 1.0f), document.image.width, document.image.height);
    Mask mask;
    mask_create(mask, bounds);
    std::vector<std::vector<Point>> contours = { points };
    raster_fill_contours(mask, contours, false);
    set_selection_mask(document, mask, false);
}

void document_select_all(Document& document)
{
    document_select_rect(document, full_rect(document));
}

void document_invert_selection(Document& document)
{
    PixelRect all = full_rect(document);
    Mask mask;
    mask_create(mask, all);
    for (int y = 0; y < all.height; y++)
    {
        for (int x = 0; x < all.width; x++)
        {
            uint8_t selected =
                document.selection.active ? mask_at(document.selection.mask, x, y) : (uint8_t)0;
            mask.coverage[(size_t)y * (size_t)all.width + (size_t)x] = (uint8_t)(FULL - selected);
        }
    }
    set_selection_mask(document, mask, false);
}

void document_clear_selection(Document& document)
{
    if (document.selection.active)
    {
        document_mark_dirty(document, document.selection.bounds);
    }
    document.selection = Selection{};
}

const std::vector<Point>& document_selection_edges(const Document& document)
{
    return document.selection.edges;
}

bool document_delete_selection(Document& document)
{
    if (!document.selection.active)
    {
        return false;
    }

    PixelRect bounds = document.selection.bounds;
    document_begin_step(document);
    document_touch(document, bounds);
    for (int y = bounds.y; y < bounds.y + bounds.height; y++)
    {
        for (int x = bounds.x; x < bounds.x + bounds.width; x++)
        {
            uint32_t& pixel = document.image.pixels[(size_t)y * document.image.width + x];
            pixel = pixel_blend(pixel, PIXEL_TRANSPARENT, mask_at(document.selection.mask, x, y),
                                BlendMode::ERASE);
        }
    }
    document_end_step(document);
    document_mark_dirty(document, bounds);
    return true;
}

bool document_lift_selection(Document& document, bool leave_copy)
{
    if (!document.selection.active)
    {
        return false;
    }

    PixelRect bounds = document.selection.bounds;
    Image piece;
    image_crop(document.image, bounds, piece);
    for (int y = 0; y < piece.height; y++)
    {
        for (int x = 0; x < piece.width; x++)
        {
            uint32_t& pixel = piece.pixels[(size_t)y * (size_t)piece.width + (size_t)x];
            int coverage = mask_at(document.selection.mask, bounds.x + x, bounds.y + y);
            pixel = pixel_with_alpha(pixel, (uint8_t)(pixel_a(pixel) * coverage / FULL));
        }
    }

    document_begin_step(document);
    document_save_objects(document);
    if (!leave_copy)
    {
        document_touch(document, bounds);
        for (int y = bounds.y; y < bounds.y + bounds.height; y++)
        {
            for (int x = bounds.x; x < bounds.x + bounds.width; x++)
            {
                uint32_t& pixel = document.image.pixels[(size_t)y * document.image.width + x];
                pixel = pixel_blend(pixel, PIXEL_TRANSPARENT,
                                    mask_at(document.selection.mask, x, y), BlendMode::ERASE);
            }
        }
    }

    Object object;
    object.kind = ObjectKind::IMAGE;
    object.image_index = document_add_object_image(document, piece);
    object.smooth = LIFTED_SMOOTH;
    object.points.push_back(Point{ (float)bounds.x, (float)bounds.y });
    object.points.push_back(
        Point{ (float)(bounds.x + bounds.width), (float)(bounds.y + bounds.height) });
    document.objects.push_back(object);
    document.selected_object = (int)document.objects.size() - 1;
    document_end_step(document);

    document_clear_selection(document);
    document_mark_dirty(document, bounds);
    return true;
}

int document_add_object(Document& document, const Object& object)
{
    document_begin_step(document);
    document_save_objects(document);
    document.objects.push_back(object);
    document_end_step(document);

    int index = (int)document.objects.size() - 1;
    document.selected_object = index;
    document_mark_dirty(document, object_pixel_bounds(object));
    return index;
}

int document_add_object_image(Document& document, const Image& image)
{
    document.object_images.push_back(image);
    return (int)document.object_images.size() - 1;
}

void document_delete_object(Document& document, int index)
{
    if (index < 0 || index >= (int)document.objects.size())
    {
        return;
    }

    document_mark_dirty(document, object_pixel_bounds(document.objects[(size_t)index]));
    document_begin_step(document);
    document_save_objects(document);
    document.objects.erase(document.objects.begin() + index);
    document_end_step(document);
    document.selected_object = -1;
}

void document_raise_object(Document& document, int index, bool to_top)
{
    int count = (int)document.objects.size();
    if (index < 0 || index >= count)
    {
        return;
    }

    document_begin_step(document);
    document_save_objects(document);
    Object object = document.objects[(size_t)index];
    document.objects.erase(document.objects.begin() + index);
    if (to_top)
    {
        document.objects.push_back(object);
        document.selected_object = count - 1;
    }
    else
    {
        document.objects.insert(document.objects.begin(), object);
        document.selected_object = 0;
    }
    document_end_step(document);
    document_mark_dirty(document, object_pixel_bounds(object));
}

void document_merge_object(Document& document, int index)
{
    if (index < 0 || index >= (int)document.objects.size())
    {
        return;
    }

    document_begin_step(document);
    document_save_objects(document);
    merge_into_pixels(document, document.objects[(size_t)index]);
    document.objects.erase(document.objects.begin() + index);
    document_end_step(document);
    document.selected_object = -1;
}

void document_merge_all_objects(Document& document)
{
    if (document.objects.empty())
    {
        return;
    }

    document_begin_step(document);
    document_save_objects(document);
    for (const Object& object : document.objects)
    {
        merge_into_pixels(document, object);
    }
    document.objects.clear();
    document_end_step(document);
    document.selected_object = -1;
}

void document_object_changed(Document& document, int index, PixelRect old_bounds)
{
    document_mark_dirty(document, old_bounds);
    if (index >= 0 && index < (int)document.objects.size())
    {
        document_mark_dirty(document, object_pixel_bounds(document.objects[(size_t)index]));
    }
}

int document_object_at(const Document& document, Point p, float tolerance)
{
    for (int i = (int)document.objects.size() - 1; i >= 0; i--)
    {
        if (object_hit(document.objects[(size_t)i], p, tolerance))
        {
            return i;
        }
    }
    return -1;
}

bool document_canvas_size(Document& document, int width, int height, int offset_x, int offset_y,
                          uint32_t fill)
{
    Image resized;
    if (!transform_canvas_size(document.image, width, height, offset_x, offset_y, fill, resized))
    {
        return false;
    }

    document_begin_step(document);
    document_save_image(document);
    std::swap(document.image, resized);
    for (Object& object : document.objects)
    {
        object_move(object, (float)offset_x, (float)offset_y);
    }
    document_end_step(document);

    document_clear_selection(document);
    document.size_changed = true;
    document_mark_all_dirty(document);
    return true;
}

bool document_resize(Document& document, int width, int height, bool smooth)
{
    Image resized;
    if (!transform_resize(document.image, width, height, smooth, resized))
    {
        return false;
    }

    float scale_x = (float)width / (float)document.image.width;
    float scale_y = (float)height / (float)document.image.height;
    document_begin_step(document);
    document_save_image(document);
    std::swap(document.image, resized);
    for (Object& object : document.objects)
    {
        for (Point& point : object.points)
        {
            point.x *= scale_x;
            point.y *= scale_y;
        }
        object.line_width *= (scale_x + scale_y) * 0.5f;
        object.style.size *= scale_y;
        object.cache_valid = false;
    }
    document_end_step(document);

    document_clear_selection(document);
    document.size_changed = true;
    document_mark_all_dirty(document);
    return true;
}

void document_turn(Document& document, Turn turn)
{
    document_begin_step(document);
    document_save_image(document);
    for (const Object& object : document.objects)
    {
        image_draw_over(document.image, object.cache, object.cache_x, object.cache_y);
    }
    document.objects.clear();
    document.selected_object = -1;

    switch (turn)
    {
        case Turn::ROTATE_RIGHT:
        case Turn::ROTATE_LEFT:
        {
            Image turned;
            transform_rotate_90(document.image, turn == Turn::ROTATE_RIGHT, turned);
            std::swap(document.image, turned);
            break;
        }
        case Turn::ROTATE_180:
            transform_rotate_180(document.image);
            break;
        case Turn::FLIP_HORIZONTAL:
            transform_flip_horizontal(document.image);
            break;
        case Turn::FLIP_VERTICAL:
            transform_flip_vertical(document.image);
            break;
    }
    document_end_step(document);

    document_clear_selection(document);
    document.size_changed = true;
    document_mark_all_dirty(document);
}

void document_turn_object(Document& document, int index, Turn turn)
{
    if (index < 0 || index >= (int)document.objects.size())
    {
        return;
    }
    Object& object = document.objects[(size_t)index];
    if (object.kind == ObjectKind::TEXT)
    {
        return;
    }

    PixelRect old_bounds = object_pixel_bounds(object);
    document_begin_step(document);
    document_save_objects(document);
    if (object.kind == ObjectKind::IMAGE && object.image_index >= 0)
    {
        Image picture = document.object_images[(size_t)object.image_index];
        switch (turn)
        {
            case Turn::ROTATE_RIGHT:
            case Turn::ROTATE_LEFT:
            {
                Image turned;
                transform_rotate_90(picture, turn == Turn::ROTATE_RIGHT, turned);
                std::swap(picture, turned);
                break;
            }
            case Turn::ROTATE_180:
                transform_rotate_180(picture);
                break;
            case Turn::FLIP_HORIZONTAL:
                transform_flip_horizontal(picture);
                break;
            case Turn::FLIP_VERTICAL:
                transform_flip_vertical(picture);
                break;
        }
        object.image_index = document_add_object_image(document, picture);
    }
    turn_points(object, turn);
    object_normalize_box(object);
    object.cache_valid = false;
    document_end_step(document);
    document_object_changed(document, index, old_bounds);
}

bool document_crop_to_selection(Document& document)
{
    if (!document.selection.active)
    {
        return false;
    }
    PixelRect bounds = document.selection.bounds;
    return document_canvas_size(document, bounds.width, bounds.height, -bounds.x, -bounds.y,
                                PIXEL_TRANSPARENT);
}

void document_pixelate(Document& document, int block)
{
    bool limited = document.selection.active;
    PixelRect area = limited ? document.selection.bounds : full_rect(document);
    document_begin_step(document);
    document_touch(document, area);
    transform_pixelate(document.image, area, block, limited ? &document.selection.mask : nullptr);
    document_end_step(document);
    document_mark_dirty(document, area);
}

void document_invert_colors(Document& document)
{
    bool limited = document.selection.active;
    PixelRect area = limited ? document.selection.bounds : full_rect(document);
    document_begin_step(document);
    document_touch(document, area);
    transform_invert(document.image, area, limited ? &document.selection.mask : nullptr);
    document_end_step(document);
    document_mark_dirty(document, area);
}

static int tile_columns(const Image& image)
{
    return (image.width + UNDO_TILE_SIZE - 1) / UNDO_TILE_SIZE;
}

static int tile_count(const Image& image)
{
    int rows = (image.height + UNDO_TILE_SIZE - 1) / UNDO_TILE_SIZE;
    return tile_columns(image) * rows;
}

static PixelRect tile_rect(const Image& image, int index)
{
    int columns = tile_columns(image);
    int x = (index % columns) * UNDO_TILE_SIZE;
    int y = (index / columns) * UNDO_TILE_SIZE;
    return PixelRect{ x, y, std::min(UNDO_TILE_SIZE, image.width - x),
                      std::min(UNDO_TILE_SIZE, image.height - y) };
}

// Undo and redo are the same operation: exchange the step's state with the document's.
static void swap_step(Document& document, UndoStep& step)
{
    if (step.has_image)
    {
        if (step.image.width != document.image.width || step.image.height != document.image.height)
        {
            document.size_changed = true;
        }
        std::swap(document.image, step.image);
    }
    else
    {
        Image& image = document.image;
        for (UndoTile& tile : step.tiles)
        {
            PixelRect rect = tile_rect(image, tile.index);
            for (int y = 0; y < rect.height; y++)
            {
                uint32_t* row =
                    &image.pixels[(size_t)(rect.y + y) * (size_t)image.width + (size_t)rect.x];
                uint32_t* saved = &tile.pixels[(size_t)y * (size_t)rect.width];
                std::swap_ranges(row, row + rect.width, saved);
            }
        }
    }

    if (step.has_objects)
    {
        std::swap(document.objects, step.objects);
        strip_caches(step.objects);
    }

    document.selection = Selection{};
    document.selected_object = -1;
    document_mark_all_dirty(document);
}

static void strip_caches(std::vector<Object>& objects)
{
    for (Object& object : objects)
    {
        object.cache = Image{};
        object.cache_valid = false;
    }
}

static size_t step_bytes(const UndoStep& step)
{
    size_t bytes = sizeof(UndoStep);
    for (const UndoTile& tile : step.tiles)
    {
        bytes += tile.pixels.size() * sizeof(uint32_t) + sizeof(UndoTile);
    }
    bytes += step.image.pixels.size() * sizeof(uint32_t);
    for (const Object& object : step.objects)
    {
        bytes += sizeof(Object) + object.points.size() * sizeof(Point) + object.text.size();
    }
    return bytes;
}

static void enforce_undo_limits(Document& document)
{
    size_t total = 0;
    for (const UndoStep& step : document.undo)
    {
        total += step.bytes;
    }

    // Drop the oldest steps, but always keep the newest one even if it alone is too big.
    while (document.undo.size() > 1 &&
           (document.undo.size() > MAX_UNDO_STEPS || total > MAX_UNDO_BYTES))
    {
        total -= document.undo.front().bytes;
        document.undo.erase(document.undo.begin());
        document.undo_position--;
        document.saved_position = document.saved_position > 0 ? document.saved_position - 1 : -1;
    }
}

static bool close_colors(uint32_t a, uint32_t b)
{
    if (pixel_a(a) == 0)
    {
        return false;
    }
    int difference = std::abs((int)pixel_r(a) - (int)pixel_r(b));
    difference = std::max(difference, std::abs((int)pixel_g(a) - (int)pixel_g(b)));
    difference = std::max(difference, std::abs((int)pixel_b(a) - (int)pixel_b(b)));
    return difference <= MATCH_TOLERANCE;
}

static void set_selection_mask(Document& document, Mask& mask, bool rectangle)
{
    document_clear_selection(document);
    PixelRect bounds = mask_bounds(mask);
    if (pixel_rect_is_empty(bounds))
    {
        return;
    }
    document.selection.active = true;
    std::swap(document.selection.mask, mask);
    document.selection.bounds = bounds;
    if (rectangle)
    {
        // A full rectangle: its four sides, without looking at every pixel.
        float left = (float)bounds.x;
        float top = (float)bounds.y;
        float right = (float)(bounds.x + bounds.width);
        float bottom = (float)(bounds.y + bounds.height);
        document.selection.edges = { { left, top },     { right, top },   { left, bottom },
                                     { right, bottom }, { left, top },    { left, bottom },
                                     { right, top },    { right, bottom } };
    }
    else
    {
        find_edges(document.selection.mask, bounds, document.selection.edges);
    }
    document.selected_object = -1;
    document_mark_dirty(document, bounds);
}

static bool selection_inside(const Mask& mask, int x, int y)
{
    return mask_at(mask, x, y) >= SELECTED;
}

static void merge_into_pixels(Document& document, const Object& object)
{
    assert(object.cache_valid);
    PixelRect bounds = { object.cache_x, object.cache_y, object.cache.width, object.cache.height };
    document_touch(document, bounds);
    image_draw_over(document.image, object.cache, object.cache_x, object.cache_y);
    document_mark_dirty(document, bounds);
}

// Turns an object's points around the centre of its box.
static void turn_points(Object& object, Turn turn)
{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    object_box(object, left, top, right, bottom);
    float cx = (left + right) * 0.5f;
    float cy = (top + bottom) * 0.5f;

    for (Point& point : object.points)
    {
        float dx = point.x - cx;
        float dy = point.y - cy;
        switch (turn)
        {
            case Turn::ROTATE_RIGHT:
                point = Point{ cx - dy, cy + dx };
                break;
            case Turn::ROTATE_LEFT:
                point = Point{ cx + dy, cy - dx };
                break;
            case Turn::ROTATE_180:
                point = Point{ cx - dx, cy - dy };
                break;
            case Turn::FLIP_HORIZONTAL:
                point = Point{ cx - dx, cy + dy };
                break;
            case Turn::FLIP_VERTICAL:
                point = Point{ cx + dx, cy - dy };
                break;
        }
    }
}

static PixelRect full_rect(const Document& document)
{
    return PixelRect{ 0, 0, document.image.width, document.image.height };
}

// Runs of pixel edges between inside and outside, merged into long lines. Both passes go row
// by row, so even a selection the size of a 16k image is one quick sweep.
static void find_edges(const Mask& mask, PixelRect bounds, std::vector<Point>& segments)
{
    segments.clear();
    int left = bounds.x;
    int right = bounds.x + bounds.width;
    int top = bounds.y;
    int bottom = bounds.y + bounds.height;

    // Horizontal edges: between row y - 1 and row y.
    for (int y = top; y <= bottom; y++)
    {
        int start = -1;
        for (int x = left; x <= right; x++)
        {
            bool edge =
                x < right && selection_inside(mask, x, y - 1) != selection_inside(mask, x, y);
            if (edge && start < 0)
            {
                start = x;
            }
            if (!edge && start >= 0)
            {
                segments.push_back(Point{ (float)start, (float)y });
                segments.push_back(Point{ (float)x, (float)y });
                start = -1;
            }
        }
    }

    // Vertical edges: between column x - 1 and column x, with a run start kept per column.
    std::vector<int> starts((size_t)(right - left + 1), -1);
    for (int y = top; y <= bottom; y++)
    {
        for (int x = left; x <= right; x++)
        {
            int& start = starts[(size_t)(x - left)];
            bool edge =
                y < bottom && selection_inside(mask, x - 1, y) != selection_inside(mask, x, y);
            if (edge && start < 0)
            {
                start = y;
            }
            if (!edge && start >= 0)
            {
                segments.push_back(Point{ (float)x, (float)start });
                segments.push_back(Point{ (float)x, (float)y });
                start = -1;
            }
        }
    }
}
