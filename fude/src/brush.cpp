#include "brush.hpp"

#include "raster.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

constexpr float PI = 3.14159265358979f;
// Calligraphy nib thickness as a share of its width.
constexpr float NIB_THICKNESS = 0.15f;
// Highlighter tip: a flat chisel, this wide relative to its height.
constexpr float HIGHLIGHTER_WIDTH = 0.35f;
// Airbrush dots: per burst, and per pixel moved, relative to the circle's area.
constexpr float SPRAY_DOTS_PER_AREA = 0.05f;
constexpr float SPRAY_DOTS_PER_PIXEL = 0.02f;
constexpr int MIN_SPRAY_DOTS = 3;

static Point snap_center(const BrushSettings& settings, Point p);
static void cover_segment(Stroke& stroke, Point a, Point b);
static void nib_shape(const BrushSettings& settings, Point center, std::vector<Point>& shape);
static void rect_shape(Point center, float width, float height, std::vector<Point>& shape);
static void spray_at(Stroke& stroke, Point center, float distance);
static void add_dirty(Stroke& stroke, PixelRect rect);

void stroke_begin(Stroke& stroke, const BrushSettings& settings, int width, int height, Point p)
{
    stroke.settings = settings;
    if (stroke.settings.kind == BrushKind::PENCIL)
    {
        stroke.settings.smooth = false;
    }
    stroke.settings.size = std::max(stroke.settings.size, 1.0f);
    mask_create(stroke.mask, PixelRect{ 0, 0, width, height });
    stroke.dirty = PixelRect{};
    stroke.last = snap_center(stroke.settings, p);
    cover_segment(stroke, stroke.last, stroke.last);
}

void stroke_add_point(Stroke& stroke, Point p)
{
    Point next = snap_center(stroke.settings, p);
    if (next.x == stroke.last.x && next.y == stroke.last.y)
    {
        return;
    }
    cover_segment(stroke, stroke.last, next);
    stroke.last = next;
}

void stroke_spray(Stroke& stroke)
{
    if (stroke.settings.kind == BrushKind::AIRBRUSH)
    {
        spray_at(stroke, stroke.last, 0.0f);
    }
}

PixelRect stroke_take_dirty(Stroke& stroke)
{
    PixelRect dirty = pixel_rect_clip(stroke.dirty, stroke.mask.width, stroke.mask.height);
    stroke.dirty = PixelRect{};
    return dirty;
}

BlendMode brush_blend_mode(BrushKind kind)
{
    switch (kind)
    {
        case BrushKind::PENCIL:
        case BrushKind::BRUSH:
        case BrushKind::CALLIGRAPHY:
        case BrushKind::AIRBRUSH:
            return BlendMode::NORMAL;
        case BrushKind::HIGHLIGHTER:
            return BlendMode::MULTIPLY;
        case BrushKind::ERASER:
            return BlendMode::ERASE;
    }
    return BlendMode::NORMAL;
}

float brush_radius(const BrushSettings& settings)
{
    return std::max(settings.size, 1.0f) * 0.5f;
}

// Hard edges look right only when the dab sits on the pixel grid: odd sizes centre on a pixel,
// even sizes on a pixel corner.
static Point snap_center(const BrushSettings& settings, Point p)
{
    if (settings.smooth)
    {
        return p;
    }

    int size = (int)std::lround(settings.size);
    if (size % 2 == 1)
    {
        return Point{ std::floor(p.x) + 0.5f, std::floor(p.y) + 0.5f };
    }
    return Point{ std::round(p.x), std::round(p.y) };
}

static void cover_segment(Stroke& stroke, Point a, Point b)
{
    const BrushSettings& settings = stroke.settings;
    float radius = brush_radius(settings);
    std::vector<Point> ends = { a, b };
    add_dirty(stroke, raster_bounds(ends, radius + 2.0f));

    switch (settings.kind)
    {
        case BrushKind::PENCIL:
        {
            if (settings.size <= 1.0f)
            {
                raster_pixel_line(stroke.mask, (int)std::floor(a.x), (int)std::floor(a.y),
                                  (int)std::floor(b.x), (int)std::floor(b.y));
                return;
            }
            std::vector<Point> square;
            rect_shape(a, settings.size, settings.size, square);
            raster_sweep_convex(stroke.mask, square, Point{ b.x - a.x, b.y - a.y }, false);
            return;
        }

        case BrushKind::BRUSH:
        case BrushKind::ERASER:
            raster_capsule(stroke.mask, a, b, radius, settings.smooth);
            return;

        case BrushKind::CALLIGRAPHY:
        {
            std::vector<Point> nib;
            nib_shape(settings, a, nib);
            raster_sweep_convex(stroke.mask, nib, Point{ b.x - a.x, b.y - a.y }, settings.smooth);
            return;
        }

        case BrushKind::HIGHLIGHTER:
        {
            std::vector<Point> tip;
            rect_shape(a, settings.size * HIGHLIGHTER_WIDTH, settings.size, tip);
            raster_sweep_convex(stroke.mask, tip, Point{ b.x - a.x, b.y - a.y }, settings.smooth);
            return;
        }

        case BrushKind::AIRBRUSH:
        {
            // Spray along the whole segment, a burst every half radius.
            float distance = std::hypot(b.x - a.x, b.y - a.y);
            int steps = std::max(1, (int)std::ceil(distance / std::max(radius * 0.5f, 1.0f)));
            for (int i = 1; i <= steps; i++)
            {
                float t = (float)i / (float)steps;
                Point at = { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
                spray_at(stroke, at, distance / (float)steps);
            }
            return;
        }
    }
}

static void nib_shape(const BrushSettings& settings, Point center, std::vector<Point>& shape)
{
    float angle = settings.angle * PI / 180.0f;
    float half_width = settings.size * 0.5f;
    float half_thickness = std::max(0.5f, settings.size * NIB_THICKNESS * 0.5f);
    float ux = std::cos(angle);
    float uy = std::sin(angle);
    float vx = -uy;
    float vy = ux;

    shape.clear();
    shape.push_back(Point{ center.x - ux * half_width - vx * half_thickness,
                           center.y - uy * half_width - vy * half_thickness });
    shape.push_back(Point{ center.x + ux * half_width - vx * half_thickness,
                           center.y + uy * half_width - vy * half_thickness });
    shape.push_back(Point{ center.x + ux * half_width + vx * half_thickness,
                           center.y + uy * half_width + vy * half_thickness });
    shape.push_back(Point{ center.x - ux * half_width + vx * half_thickness,
                           center.y - uy * half_width + vy * half_thickness });
}

static void rect_shape(Point center, float width, float height, std::vector<Point>& shape)
{
    float hw = width * 0.5f;
    float hh = height * 0.5f;
    shape.clear();
    shape.push_back(Point{ center.x - hw, center.y - hh });
    shape.push_back(Point{ center.x + hw, center.y - hh });
    shape.push_back(Point{ center.x + hw, center.y + hh });
    shape.push_back(Point{ center.x - hw, center.y + hh });
}

static void spray_at(Stroke& stroke, Point center, float distance)
{
    float radius = brush_radius(stroke.settings);
    float area = PI * radius * radius;
    int count = (int)(area * SPRAY_DOTS_PER_AREA + distance * radius * SPRAY_DOTS_PER_PIXEL);
    count = std::max(count, MIN_SPRAY_DOTS);
    raster_spray(stroke.mask, center, radius, count, stroke.seed);

    std::vector<Point> ends = { center };
    add_dirty(stroke, raster_bounds(ends, radius + 2.0f));
}

static void add_dirty(Stroke& stroke, PixelRect rect)
{
    stroke.dirty = pixel_rect_union(stroke.dirty, rect);
}
