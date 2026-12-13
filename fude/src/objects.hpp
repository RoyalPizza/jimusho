#pragma once

#include "image.hpp"

#include <cstdint>
#include <string>
#include <vector>

// Things placed on the image that stay editable while it's open: text, shapes and images
// (docs/design.md, section 4). Each keeps a cached picture of itself, drawn with Fude's own
// rasterizer, so what's on screen is exactly what a merge or a save writes.

enum class ObjectKind
{
    TEXT,
    SHAPE,
    IMAGE,
};

enum class ShapeKind
{
    LINE,
    CURVE,
    RECTANGLE,
    ROUNDED_RECTANGLE,
    ELLIPSE,
    POLYGON,
    ARROW,
};

struct TextStyle
{
    std::string font = "Segoe UI";
    float size = 32.0f; // image pixels
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
};

struct Object
{
    ObjectKind kind = ObjectKind::SHAPE;

    // Geometry in image coordinates.
    //   LINE, ARROW: start and end. CURVE: start, two bend points, end. POLYGON: its corners.
    //   RECTANGLE, ROUNDED_RECTANGLE, ELLIPSE, TEXT, IMAGE: two opposite corners of the box.
    std::vector<Point> points;

    ShapeKind shape = ShapeKind::RECTANGLE;
    uint32_t color = PIXEL_BLACK;      // outline, line, arrow and text colour
    uint32_t fill_color = PIXEL_WHITE; // shape fill and text background
    bool outline = true;
    bool fill = false;
    float line_width = 3.0f;
    bool smooth = true; // anti-aliased edges; for images, smooth scaling

    std::string text;        // TEXT, UTF-8, '\n' between lines
    TextStyle style;         // TEXT
    bool background = false; // TEXT: fill the box with fill_color
    bool auto_width = false; // TEXT: the box grows with the text instead of wrapping
    int image_index = -1;    // IMAGE: index into Document::object_images

    // The cached picture, rebuilt when cache_valid is false.
    Image cache;
    int cache_x = 0;
    int cache_y = 0;
    bool cache_valid = false;
};

// Bounding box of the object's geometry: left, top, right, bottom (stroke width not included).
void object_box(const Object& object, float& left, float& top, float& right, float& bottom);

// Bounding pixel rectangle of everything the object draws.
PixelRect object_pixel_bounds(const Object& object);

// Rebuilds the cache of a SHAPE or IMAGE object (images come from the document's pool).
void object_render(Object& object, const std::vector<Image>& pool);

// Rebuilds the cache of a TEXT object from its glyph coverage (glyphs.x, glyphs.y relative to
// the box's top-left).
void object_render_text(Object& object, const Mask& glyphs);

// True if p (image coordinates) touches what the object draws, within tolerance pixels.
bool object_hit(const Object& object, Point p, float tolerance);

void object_move(Object& object, float dx, float dy);

// Maps the object's geometry from one box to another (resize by handles, image resize).
void object_map_box(Object& object, float from_left, float from_top, float from_right,
                    float from_bottom, float to_left, float to_top, float to_right,
                    float to_bottom);

// Puts the box corners in order (left/top first) after a resize may have flipped them.
void object_normalize_box(Object& object);

// A copy without the cached picture, for undo snapshots.
void object_copy_without_cache(const Object& object, Object& out);

// True for shapes whose points are handles of their own (line ends, curve bends, corners)
// rather than the corners of a box.
bool object_has_point_handles(const Object& object);
