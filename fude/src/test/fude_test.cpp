// Tests for the drawing core: pixels, rasterizer, brushes, fill, transforms, objects, undo.
// Runs without a window: bin\fude-test.exe. Prints each failure and exits non-zero if any.

#include "brush.hpp"
#include "document.hpp"
#include "fill.hpp"
#include "image.hpp"
#include "log.hpp"
#include "objects.hpp"
#include "raster.hpp"
#include "transform.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

constexpr uint32_t RED = 0xFFFF0000;
constexpr uint32_t BLUE = 0xFF0000FF;
constexpr uint32_t HALF_RED = 0x80FF0000;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what);
static uint32_t pixel_at(const Image& image, int x, int y);
static int count_covered(const Mask& mask);
static void test_blend();
static void test_pixel_line();
static void test_fill_contours();
static void test_capsule();
static void test_stroke_opacity();
static void test_fill();
static void test_big_fill();
static void test_transforms();
static void test_resize();
static void test_undo();
static void test_undo_whole_image();
static void test_objects();
static void test_lift_selection();
static void test_selection_edges();
static void test_pixelate();
static void test_resize_average();
static void test_edges_agree();

int main()
{
    test_blend();
    test_pixel_line();
    test_fill_contours();
    test_capsule();
    test_stroke_opacity();
    test_fill();
    test_big_fill();
    test_transforms();
    test_resize();
    test_undo();
    test_undo_whole_image();
    test_objects();
    test_lift_selection();
    test_selection_edges();
    test_pixelate();
    test_resize_average();
    test_edges_agree();

    if (failures > 0)
    {
        log_error("%d of %d checks failed", failures, checks);
        return 1;
    }
    log_output("ok: %d checks", checks);
    return 0;
}

static void check(bool ok, const char* what)
{
    checks++;
    if (!ok)
    {
        failures++;
        log_error("failed: %s", what);
    }
}

static uint32_t pixel_at(const Image& image, int x, int y)
{
    return image.pixels[(size_t)y * (size_t)image.width + (size_t)x];
}

static int count_covered(const Mask& mask)
{
    int count = 0;
    for (uint8_t value : mask.coverage)
    {
        if (value != 0)
        {
            count++;
        }
    }
    return count;
}

static void test_blend()
{
    check(pixel_over(PIXEL_WHITE, RED, 255) == RED, "opaque over replaces");
    check(pixel_over(PIXEL_WHITE, RED, 0) == PIXEL_WHITE, "zero amount keeps");
    uint32_t half = pixel_over(PIXEL_TRANSPARENT, HALF_RED, 255);
    check(half == HALF_RED, "half red over transparent stays half red, colour exact");
    uint32_t mixed = pixel_over(PIXEL_WHITE, HALF_RED, 255);
    check(pixel_a(mixed) == 255 && pixel_r(mixed) == 255 && pixel_g(mixed) == 127,
          "half red over white is pink");
    check(pixel_blend(RED, 0, 255, BlendMode::ERASE) == PIXEL_TRANSPARENT, "full erase");
    check(pixel_a(pixel_blend(RED, 0, 128, BlendMode::ERASE)) == 127, "half erase");
    uint32_t marked = pixel_blend(PIXEL_WHITE, 0xFFFFFF00, 255, BlendMode::MULTIPLY);
    check(marked == 0xFFFFFF00, "yellow highlighter on white is yellow");
    uint32_t text = pixel_blend(PIXEL_BLACK, 0xFFFFFF00, 255, BlendMode::MULTIPLY);
    check(text == PIXEL_BLACK, "highlighter keeps black text black");
    check(pixel_unpremultiply(pixel_premultiply(HALF_RED)) == HALF_RED, "premultiply round trip");
}

static void test_pixel_line()
{
    Mask mask;
    mask_create(mask, PixelRect{ 0, 0, 10, 10 });
    raster_pixel_line(mask, 0, 0, 9, 3);
    check(count_covered(mask) == 10, "Bresenham line covers one pixel per column");
    check(mask_at(mask, 0, 0) == 255 && mask_at(mask, 9, 3) == 255, "line ends covered");
}

static void test_fill_contours()
{
    Mask mask;
    mask_create(mask, PixelRect{ 0, 0, 20, 20 });
    std::vector<std::vector<Point>> square = {
        { { 5.0f, 5.0f }, { 15.0f, 5.0f }, { 15.0f, 15.0f }, { 5.0f, 15.0f } }
    };
    raster_fill_contours(mask, square, true);
    check(count_covered(mask) == 100, "10 x 10 square covers exactly 100 pixels");
    check(mask_at(mask, 5, 5) == 255 && mask_at(mask, 14, 14) == 255, "square fully covered");
    check(mask_at(mask, 4, 5) == 0 && mask_at(mask, 15, 5) == 0, "nothing outside the square");

    Mask half;
    mask_create(half, PixelRect{ 0, 0, 4, 4 });
    std::vector<std::vector<Point>> offset = {
        { { 1.5f, 1.0f }, { 3.0f, 1.0f }, { 3.0f, 2.0f }, { 1.5f, 2.0f } }
    };
    raster_fill_contours(half, offset, true);
    check(mask_at(half, 1, 1) >= 127 && mask_at(half, 1, 1) <= 128, "half-covered pixel is half");
    check(mask_at(half, 2, 1) == 255, "covered pixel is full");

    Mask ring;
    mask_create(ring, PixelRect{ 0, 0, 20, 20 });
    std::vector<std::vector<Point>> contours = {
        { { 2.0f, 2.0f }, { 18.0f, 2.0f }, { 18.0f, 18.0f }, { 2.0f, 18.0f } },
        { { 6.0f, 6.0f }, { 6.0f, 14.0f }, { 14.0f, 14.0f }, { 14.0f, 6.0f } }
    };
    raster_fill_contours(ring, contours, true);
    check(mask_at(ring, 10, 10) == 0 && mask_at(ring, 3, 10) == 255, "inner contour is a hole");
    check(count_covered(ring) == 256 - 64, "ring area");
}

static void test_capsule()
{
    Mask mask;
    mask_create(mask, PixelRect{ 0, 0, 40, 20 });
    raster_capsule(mask, Point{ 5.0f, 10.0f }, Point{ 35.0f, 10.0f }, 3.0f, false);
    check(mask_at(mask, 20, 10) == 255 && mask_at(mask, 20, 7) == 255, "capsule middle");
    check(mask_at(mask, 20, 4) == 0, "capsule stops at its radius");
}

static void test_stroke_opacity()
{
    // A 50% stroke that crosses itself has one opacity everywhere.
    Document document;
    document_new(document, 40, 40, PIXEL_WHITE);
    BrushSettings settings;
    settings.kind = BrushKind::BRUSH;
    settings.size = 6.0f;
    settings.opacity = 50;
    settings.smooth = false;

    Stroke stroke;
    document_begin_step(document);
    stroke_begin(stroke, settings, 40, 40, Point{ 5.0f, 20.0f });
    stroke_add_point(stroke, Point{ 35.0f, 20.0f });
    stroke_add_point(stroke, Point{ 20.0f, 5.0f });
    stroke_add_point(stroke, Point{ 20.0f, 35.0f });
    document_apply_stroke(document, stroke, stroke_take_dirty(stroke), PIXEL_BLACK, false, 0);
    document_end_step(document);

    uint32_t once = pixel_at(document.image, 30, 20);
    uint32_t crossed = pixel_at(document.image, 20, 20);
    check(once == crossed, "50% stroke is the same where it crosses itself");
    check(pixel_r(once) == 127 || pixel_r(once) == 128, "50% black over white is mid grey");

    document_undo(document);
    check(pixel_at(document.image, 20, 20) == PIXEL_WHITE, "undo removes the stroke");
    document_redo(document);
    check(pixel_at(document.image, 20, 20) == crossed, "redo puts it back");
}

static void test_fill()
{
    Document document;
    document_new(document, 20, 20, PIXEL_WHITE);
    for (int y = 0; y < 20; y++)
    {
        document.image.pixels[(size_t)y * 20 + 10] = PIXEL_BLACK; // a wall at x = 10
    }

    check(document_fill(document, 2, 2, RED, 10), "fill changes pixels");
    check(pixel_at(document.image, 0, 19) == RED && pixel_at(document.image, 9, 0) == RED,
          "fill reaches the whole left side");
    check(pixel_at(document.image, 10, 5) == PIXEL_BLACK, "fill keeps the wall");
    check(pixel_at(document.image, 11, 5) == PIXEL_WHITE, "fill stops at a 1 px wall");
    check(!document_fill(document, 2, 2, RED, 10) ||
              pixel_at(document.image, 11, 5) == PIXEL_WHITE,
          "filling red with red changes nothing beyond");

    document_select_rect(document, PixelRect{ 12, 0, 4, 20 });
    document_fill(document, 15, 15, BLUE, 0);
    check(pixel_at(document.image, 13, 3) == BLUE, "fill inside the selection");
    check(pixel_at(document.image, 18, 3) == PIXEL_WHITE, "fill stays inside the selection");
}

static void test_big_fill()
{
    Image image;
    image_create(image, 4000, 4000, PIXEL_WHITE);
    Mask mask;
    check(fill_region(image, 0, 0, 0, nullptr, mask), "big fill runs");
    check(mask_bounds(mask).width == 4000 && mask_bounds(mask).height == 4000,
          "4000 x 4000 fill covers everything without overflowing");
}

static void test_transforms()
{
    Image image;
    image_create(image, 3, 2, PIXEL_WHITE);
    image.pixels[0] = RED; // top-left
    Image turned;
    transform_rotate_90(image, true, turned);
    check(turned.width == 2 && turned.height == 3, "quarter turn swaps the size");
    check(pixel_at(turned, 1, 0) == RED, "top-left goes to top-right turning right");

    Image back = image;
    for (int i = 0; i < 4; i++)
    {
        Image next;
        transform_rotate_90(back, true, next);
        back = next;
    }
    check(back.pixels == image.pixels, "four quarter turns give the original");

    Image flipped = image;
    transform_flip_horizontal(flipped);
    check(pixel_at(flipped, 2, 0) == RED, "flip horizontal");
    transform_flip_vertical(flipped);
    check(pixel_at(flipped, 2, 1) == RED, "flip vertical");

    Image bigger;
    transform_canvas_size(image, 5, 4, 1, 1, BLUE, bigger);
    check(pixel_at(bigger, 1, 1) == RED && pixel_at(bigger, 0, 0) == BLUE, "canvas size");
}

static void test_resize()
{
    Image image;
    image_create(image, 7, 5, 0xFF336699);
    Image out;
    transform_resize(image, 3, 11, true, out);
    bool uniform = true;
    for (uint32_t pixel : out.pixels)
    {
        uniform = uniform && pixel == 0xFF336699;
    }
    check(uniform, "smooth resize of one colour stays that colour");

    Image half;
    image_create(half, 2, 1, RED);
    half.pixels[1] = PIXEL_TRANSPARENT;
    Image small;
    transform_resize(half, 1, 1, true, small);
    check(pixel_r(small.pixels[0]) == 255 && pixel_g(small.pixels[0]) == 0,
          "shrinking next to transparency leaks no dark fringe");

    Image pixels;
    image_create(pixels, 2, 2, PIXEL_WHITE);
    pixels.pixels[0] = RED;
    Image large;
    transform_resize(pixels, 4, 4, false, large);
    check(pixel_at(large, 1, 1) == RED && pixel_at(large, 2, 2) == PIXEL_WHITE,
          "nearest neighbour keeps hard pixels");
}

static void test_undo()
{
    Document document;
    document_new(document, 200, 130, PIXEL_WHITE);
    Image original = document.image;
    document_invert_colors(document);
    check(pixel_at(document.image, 150, 100) == PIXEL_BLACK, "invert colours");
    check(document_is_modified(document), "modified after a change");
    document_undo(document);
    check(document.image.pixels == original.pixels, "undo restores bit for bit");
    check(!document_is_modified(document), "undone back to saved is not modified");
    document_redo(document);
    check(pixel_at(document.image, 0, 0) == PIXEL_BLACK, "redo");

    document_undo(document);
    document_fill(document, 0, 0, RED, 0);
    check(!document_can_redo(document), "a new change clears redo");
}

static void test_undo_whole_image()
{
    Document document;
    document_new(document, 10, 6, PIXEL_WHITE);
    document.image.pixels[0] = RED;
    document_resize(document, 20, 12, false);
    check(document.image.width == 20 && pixel_at(document.image, 1, 1) == RED, "resize");
    document_undo(document);
    check(document.image.width == 10 && pixel_at(document.image, 0, 0) == RED, "undo resize");
}

static void test_objects()
{
    Document document;
    document_new(document, 50, 50, PIXEL_WHITE);

    Object box;
    box.kind = ObjectKind::SHAPE;
    box.shape = ShapeKind::RECTANGLE;
    box.points = { { 10.5f, 10.5f }, { 30.5f, 30.5f } };
    box.line_width = 1.0f;
    box.color = RED;
    box.smooth = false;
    int index = document_add_object(document, box);
    Object& added = document.objects[(size_t)index];
    object_render(added, document.object_images);

    check(object_hit(added, Point{ 10.5f, 20.0f }, 0.0f), "outline hit");
    check(!object_hit(added, Point{ 20.0f, 20.0f }, 2.0f), "empty middle is not a hit");
    check(document_object_at(document, Point{ 30.4f, 15.0f }, 1.0f) == index, "object_at");

    document_merge_object(document, index);
    check(document.objects.empty(), "merge removes the object");
    check(pixel_at(document.image, 10, 20) == RED, "merged outline in the pixels, crisp");
    check(pixel_at(document.image, 11, 20) == PIXEL_WHITE, "1 px outline is 1 px");
    check(pixel_at(document.image, 20, 20) == PIXEL_WHITE, "no fill");

    document_undo(document);
    check(document.objects.size() == 1, "undo merge brings the object back");
    check(pixel_at(document.image, 10, 20) == PIXEL_WHITE, "and clears the pixels");
    document_undo(document);
    check(document.objects.empty(), "undo add removes it");
}

static void test_lift_selection()
{
    Document document;
    document_new(document, 30, 30, PIXEL_WHITE);
    document.image.pixels[(size_t)5 * 30 + 5] = RED;
    document_select_rect(document, PixelRect{ 4, 4, 3, 3 });
    check(document_lift_selection(document, false), "lift");
    check(document.objects.size() == 1 && document.selected_object == 0, "lifted object selected");
    check(pixel_at(document.image, 5, 5) == PIXEL_TRANSPARENT, "lifting leaves transparency");
    Object& object = document.objects[0];
    object_move(object, 10.0f, 0.0f);
    object_render(object, document.object_images);
    check(object.cache_x == 14 && pixel_at(object.cache, 1, 1) == RED, "moved piece keeps pixels");
    document_undo(document);
    check(pixel_at(document.image, 5, 5) == RED && document.objects.empty(), "undo lift");
}

static void test_selection_edges()
{
    Document document;
    document_new(document, 10, 10, PIXEL_WHITE);
    document_select_rect(document, PixelRect{ 2, 3, 4, 5 });
    const std::vector<Point>& segments = document_selection_edges(document);
    check(segments.size() == 8, "a rectangle selection has four edges");
    document_invert_selection(document);
    check(document.selection.bounds.width == 10, "inverted selection covers the rest");
    check(mask_at(document.selection.mask, 3, 4) == 0, "and not the old selection");
}

static void test_pixelate()
{
    Document document;
    document_new(document, 4, 2, PIXEL_WHITE);
    document.image.pixels[0] = PIXEL_BLACK;
    document_pixelate(document, 2);
    check(pixel_at(document.image, 0, 0) == pixel_at(document.image, 1, 1), "block is uniform");
    check(pixel_r(pixel_at(document.image, 0, 0)) == 191, "block is the average");
    check(pixel_at(document.image, 3, 0) == PIXEL_WHITE, "other block unchanged");
}

static void test_resize_average()
{
    // A grey ramp shrunk 100 times: each output pixel is the average of its 100 sources.
    Image ramp;
    image_create(ramp, 1000, 1, PIXEL_BLACK);
    for (int x = 0; x < 1000; x++)
    {
        uint8_t v = (uint8_t)(x * 255 / 999);
        ramp.pixels[(size_t)x] = pixel_make(v, v, v, 255);
    }
    Image small;
    transform_resize(ramp, 10, 1, true, small);
    bool close = true;
    for (int i = 0; i < 10; i++)
    {
        int sum = 0;
        for (int x = i * 100; x < i * 100 + 100; x++)
        {
            sum += x * 255 / 999;
        }
        int expected = (sum + 50) / 100;
        close = close && std::abs((int)pixel_r(small.pixels[(size_t)i]) - expected) <= 1;
    }
    check(close, "shrinking averages within one level");
}

static void test_edges_agree()
{
    // The rectangle shortcut and the general edge finder draw the same outline.
    Document document;
    document_new(document, 40, 30, PIXEL_WHITE);
    document_select_rect(document, PixelRect{ 5, 6, 20, 10 });
    std::vector<Point> from_rect = document_selection_edges(document);
    std::vector<Point> square = {
        { 5.0f, 6.0f }, { 25.0f, 6.0f }, { 25.0f, 16.0f }, { 5.0f, 16.0f }
    };
    document_select_polygon(document, square);
    std::vector<Point> from_mask = document_selection_edges(document);

    float rect_length = 0.0f;
    float mask_length = 0.0f;
    for (size_t i = 0; i + 1 < from_rect.size(); i += 2)
    {
        rect_length += std::fabs(from_rect[i + 1].x - from_rect[i].x) +
                       std::fabs(from_rect[i + 1].y - from_rect[i].y);
    }
    for (size_t i = 0; i + 1 < from_mask.size(); i += 2)
    {
        mask_length += std::fabs(from_mask[i + 1].x - from_mask[i].x) +
                       std::fabs(from_mask[i + 1].y - from_mask[i].y);
    }
    check(from_rect.size() == 8 && from_mask.size() == 8, "a rectangle outline has four sides");
    check(rect_length == 60.0f && mask_length == 60.0f, "both outlines are 60 pixels long");
}
