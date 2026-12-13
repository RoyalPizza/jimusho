#include "objects.hpp"

#include "raster.hpp"
#include "transform.hpp"

#include <algorithm>
#include <cmath>

constexpr int FULL = 255;
// Extra pixels around a cache so anti-aliased edges are never cut off.
constexpr float CACHE_MARGIN = 2.0f;
// Arrow head size relative to the line width, with minimums for thin lines.
constexpr float ARROW_HEAD_LENGTH = 4.0f;
constexpr float ARROW_HEAD_HALF_WIDTH = 2.5f;
constexpr float MIN_ARROW_HEAD_LENGTH = 10.0f;
constexpr float MIN_ARROW_HEAD_HALF_WIDTH = 6.0f;
// Rounded rectangle corners: a share of the shorter side, up to a limit.
constexpr float CORNER_SHARE = 0.2f;
constexpr float MAX_CORNER_RADIUS = 24.0f;
// Alpha below this doesn't count as touching the object.
constexpr int HIT_ALPHA = 16;

static float arrow_head_half_width(const Object& object);
static void outline_contours(const Object& object, std::vector<std::vector<Point>>& contours);
static void fill_contour(const Object& object, std::vector<Point>& contour);
static void box_outline(const Object& object, float grow, std::vector<Point>& points);
static void arrow_parts(const Object& object, Point& shaft_end, std::vector<Point>& head);
static void reverse_points(std::vector<Point>& points);

void object_box(const Object& object, float& left, float& top, float& right, float& bottom)
{
    left = 0.0f;
    top = 0.0f;
    right = 0.0f;
    bottom = 0.0f;
    if (object.points.empty())
    {
        return;
    }

    left = object.points[0].x;
    right = left;
    top = object.points[0].y;
    bottom = top;
    for (const Point& point : object.points)
    {
        left = std::min(left, point.x);
        right = std::max(right, point.x);
        top = std::min(top, point.y);
        bottom = std::max(bottom, point.y);
    }
}

PixelRect object_pixel_bounds(const Object& object)
{
    float margin = CACHE_MARGIN;
    if (object.kind == ObjectKind::SHAPE)
    {
        margin += object.line_width * 0.5f;
        if (object.shape == ShapeKind::ARROW)
        {
            margin += arrow_head_half_width(object);
        }
    }
    return raster_bounds(object.points, margin);
}

void object_render(Object& object, const std::vector<Image>& pool)
{
    object.cache_valid = true;
    object.cache = Image{};
    if (object.points.size() < 2)
    {
        return;
    }

    if (object.kind == ObjectKind::IMAGE)
    {
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;
        object_box(object, left, top, right, bottom);
        if (object.image_index < 0 || object.image_index >= (int)pool.size())
        {
            return;
        }
        int width = std::max(1, (int)std::lround(right - left));
        int height = std::max(1, (int)std::lround(bottom - top));
        transform_resize(pool[(size_t)object.image_index], width, height, object.smooth,
                         object.cache);
        object.cache_x = (int)std::lround(left);
        object.cache_y = (int)std::lround(top);
        return;
    }

    if (object.kind != ObjectKind::SHAPE)
    {
        return;
    }

    PixelRect bounds = object_pixel_bounds(object);
    if (!image_create(object.cache, bounds.width, bounds.height, PIXEL_TRANSPARENT))
    {
        return;
    }
    object.cache_x = bounds.x;
    object.cache_y = bounds.y;

    bool can_fill = object.shape != ShapeKind::LINE && object.shape != ShapeKind::CURVE &&
                    object.shape != ShapeKind::ARROW;
    Mask fill_mask;
    if (can_fill && object.fill)
    {
        mask_create(fill_mask, bounds);
        std::vector<std::vector<Point>> contours(1);
        fill_contour(object, contours[0]);
        raster_fill_contours(fill_mask, contours, object.smooth);
    }

    Mask line_mask;
    bool draws_line = object.outline || !can_fill;
    if (draws_line)
    {
        mask_create(line_mask, bounds);
        float radius = std::max(object.line_width, 1.0f) * 0.5f;
        switch (object.shape)
        {
            case ShapeKind::LINE:
                raster_polyline(line_mask, object.points, radius, false, object.smooth);
                break;

            case ShapeKind::CURVE:
            {
                std::vector<Point> curve;
                if (object.points.size() >= 4)
                {
                    raster_bezier_points(object.points[0], object.points[1], object.points[2],
                                         object.points[3], curve);
                }
                else
                {
                    curve = object.points;
                }
                raster_polyline(line_mask, curve, radius, false, object.smooth);
                break;
            }

            case ShapeKind::POLYGON:
                raster_polyline(line_mask, object.points, radius, true, object.smooth);
                break;

            case ShapeKind::ARROW:
            {
                Point shaft_end;
                std::vector<std::vector<Point>> head(1);
                arrow_parts(object, shaft_end, head[0]);
                raster_capsule(line_mask, object.points[0], shaft_end, radius, object.smooth);
                raster_fill_contours(line_mask, head, object.smooth);
                break;
            }

            case ShapeKind::RECTANGLE:
            case ShapeKind::ROUNDED_RECTANGLE:
            case ShapeKind::ELLIPSE:
            {
                std::vector<std::vector<Point>> contours;
                outline_contours(object, contours);
                raster_fill_contours(line_mask, contours, object.smooth);
                break;
            }
        }
    }

    for (int y = 0; y < bounds.height; y++)
    {
        for (int x = 0; x < bounds.width; x++)
        {
            size_t index = (size_t)y * (size_t)bounds.width + (size_t)x;
            uint32_t pixel = PIXEL_TRANSPARENT;
            if (!fill_mask.coverage.empty())
            {
                pixel = pixel_over(pixel, object.fill_color, fill_mask.coverage[index]);
            }
            if (!line_mask.coverage.empty())
            {
                pixel = pixel_over(pixel, object.color, line_mask.coverage[index]);
            }
            object.cache.pixels[index] = pixel;
        }
    }
}

void object_render_text(Object& object, const Mask& glyphs)
{
    object.cache_valid = true;
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    object_box(object, left, top, right, bottom);
    int width = std::max(1, (int)std::lround(right - left));
    int height = std::max(1, (int)std::lround(bottom - top));
    uint32_t background = object.background ? object.fill_color : PIXEL_TRANSPARENT;
    if (!image_create(object.cache, width, height, background))
    {
        return;
    }
    object.cache_x = (int)std::lround(left);
    object.cache_y = (int)std::lround(top);

    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            uint8_t coverage = mask_at(glyphs, x, y);
            if (coverage != 0)
            {
                uint32_t& pixel = object.cache.pixels[(size_t)y * (size_t)width + (size_t)x];
                pixel = pixel_over(pixel, object.color, coverage);
            }
        }
    }
}

bool object_hit(const Object& object, Point p, float tolerance)
{
    if (object.kind == ObjectKind::TEXT || object.kind == ObjectKind::IMAGE)
    {
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;
        object_box(object, left, top, right, bottom);
        return p.x >= left - tolerance && p.x <= right + tolerance && p.y >= top - tolerance &&
               p.y <= bottom + tolerance;
    }

    // Shapes: any visible pixel of the cached picture near p.
    if (!object.cache_valid || object.cache.width == 0)
    {
        return false;
    }
    int reach = std::max(0, (int)std::ceil(tolerance));
    int cx = (int)std::floor(p.x) - object.cache_x;
    int cy = (int)std::floor(p.y) - object.cache_y;
    for (int y = cy - reach; y <= cy + reach; y++)
    {
        for (int x = cx - reach; x <= cx + reach; x++)
        {
            if (x < 0 || y < 0 || x >= object.cache.width || y >= object.cache.height)
            {
                continue;
            }
            uint32_t pixel = object.cache.pixels[(size_t)y * (size_t)object.cache.width + x];
            if (pixel_a(pixel) >= HIT_ALPHA)
            {
                return true;
            }
        }
    }
    return false;
}

void object_move(Object& object, float dx, float dy)
{
    for (Point& point : object.points)
    {
        point.x += dx;
        point.y += dy;
    }
    if (object.cache_valid)
    {
        // Whole-pixel moves keep the cache; anything else redraws it.
        int ix = (int)dx;
        int iy = (int)dy;
        if ((float)ix == dx && (float)iy == dy)
        {
            object.cache_x += ix;
            object.cache_y += iy;
            return;
        }
        object.cache_valid = false;
    }
}

void object_map_box(Object& object, float from_left, float from_top, float from_right,
                    float from_bottom, float to_left, float to_top, float to_right,
                    float to_bottom)
{
    float from_width = from_right - from_left;
    float from_height = from_bottom - from_top;
    for (Point& point : object.points)
    {
        float tx = from_width != 0.0f ? (point.x - from_left) / from_width : 0.0f;
        float ty = from_height != 0.0f ? (point.y - from_top) / from_height : 0.0f;
        point.x = to_left + tx * (to_right - to_left);
        point.y = to_top + ty * (to_bottom - to_top);
    }
    object.cache_valid = false;
}

void object_normalize_box(Object& object)
{
    if (object_has_point_handles(object) || object.points.size() < 2)
    {
        return;
    }

    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    object_box(object, left, top, right, bottom);
    object.points.resize(2);
    object.points[0] = Point{ left, top };
    object.points[1] = Point{ right, bottom };
}

void object_copy_without_cache(const Object& object, Object& out)
{
    out.kind = object.kind;
    out.points = object.points;
    out.shape = object.shape;
    out.color = object.color;
    out.fill_color = object.fill_color;
    out.outline = object.outline;
    out.fill = object.fill;
    out.line_width = object.line_width;
    out.smooth = object.smooth;
    out.text = object.text;
    out.style = object.style;
    out.background = object.background;
    out.auto_width = object.auto_width;
    out.image_index = object.image_index;
    out.cache = Image{};
    out.cache_x = 0;
    out.cache_y = 0;
    out.cache_valid = false;
}

bool object_has_point_handles(const Object& object)
{
    if (object.kind != ObjectKind::SHAPE)
    {
        return false;
    }

    switch (object.shape)
    {
        case ShapeKind::LINE:
        case ShapeKind::CURVE:
        case ShapeKind::POLYGON:
        case ShapeKind::ARROW:
            return true;
        case ShapeKind::RECTANGLE:
        case ShapeKind::ROUNDED_RECTANGLE:
        case ShapeKind::ELLIPSE:
            return false;
    }
    return false;
}

static float arrow_head_half_width(const Object& object)
{
    return std::max(MIN_ARROW_HEAD_HALF_WIDTH, object.line_width * ARROW_HEAD_HALF_WIDTH);
}

// The outline as a ring: the shape grown by half the line width, with the shape shrunk by half
// the line width cut out (wound the other way). Corners stay sharp.
static void outline_contours(const Object& object, std::vector<std::vector<Point>>& contours)
{
    float half = std::max(object.line_width, 1.0f) * 0.5f;
    contours.clear();
    contours.resize(1);
    box_outline(object, half, contours[0]);

    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    object_box(object, left, top, right, bottom);
    if (right - left > 2.0f * half && bottom - top > 2.0f * half)
    {
        std::vector<Point> inner;
        box_outline(object, -half, inner);
        reverse_points(inner);
        contours.push_back(inner);
    }
}

static void fill_contour(const Object& object, std::vector<Point>& contour)
{
    if (object.shape == ShapeKind::POLYGON)
    {
        contour = object.points;
        return;
    }
    box_outline(object, 0.0f, contour);
}

// The rectangle, rounded rectangle or ellipse outline, grown outward by grow pixels.
static void box_outline(const Object& object, float grow, std::vector<Point>& points)
{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    object_box(object, left, top, right, bottom);
    float radius =
        std::min(std::min(right - left, bottom - top) * CORNER_SHARE, MAX_CORNER_RADIUS);
    left -= grow;
    top -= grow;
    right += grow;
    bottom += grow;

    points.clear();
    switch (object.shape)
    {
        case ShapeKind::ELLIPSE:
            raster_ellipse_points(left, top, right, bottom, points);
            return;

        case ShapeKind::ROUNDED_RECTANGLE:
            raster_rounded_rect_points(left, top, right, bottom, std::max(radius + grow, 0.0f),
                                       points);
            return;

        case ShapeKind::RECTANGLE:
        case ShapeKind::LINE:
        case ShapeKind::CURVE:
        case ShapeKind::POLYGON:
        case ShapeKind::ARROW:
            points.push_back(Point{ left, top });
            points.push_back(Point{ right, top });
            points.push_back(Point{ right, bottom });
            points.push_back(Point{ left, bottom });
            return;
    }
}

static void arrow_parts(const Object& object, Point& shaft_end, std::vector<Point>& head)
{
    Point start = object.points[0];
    Point tip = object.points[1];
    float dx = tip.x - start.x;
    float dy = tip.y - start.y;
    float length = std::hypot(dx, dy);
    head.clear();
    if (length <= 0.0f)
    {
        shaft_end = start;
        return;
    }

    float ux = dx / length;
    float uy = dy / length;
    float head_length =
        std::min(length, std::max(MIN_ARROW_HEAD_LENGTH, object.line_width * ARROW_HEAD_LENGTH));
    float half_width = arrow_head_half_width(object);
    Point base = { tip.x - ux * head_length, tip.y - uy * head_length };

    // The shaft stops inside the head so its round end never pokes out past the point.
    shaft_end = Point{ base.x + ux * head_length * 0.5f, base.y + uy * head_length * 0.5f };
    head.push_back(tip);
    head.push_back(Point{ base.x - uy * half_width, base.y + ux * half_width });
    head.push_back(Point{ base.x + uy * half_width, base.y - ux * half_width });
}

static void reverse_points(std::vector<Point>& points)
{
    std::reverse(points.begin(), points.end());
}
