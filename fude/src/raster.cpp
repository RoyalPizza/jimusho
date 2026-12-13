#include "raster.hpp"

#include <algorithm>
#include <cmath>

constexpr float PI = 3.14159265358979f;
constexpr int FULL = 255;
// Hard edges: a pixel counts as inside when at least this much of it is covered.
constexpr float HARD_THRESHOLD = 0.5f;
// Curves are split into straight pieces about this long, in pixels.
constexpr float CURVE_STEP = 2.0f;
constexpr int MIN_CURVE_SEGMENTS = 12;
constexpr int MAX_CURVE_SEGMENTS = 2048;

static void accumulate_line(std::vector<float>& area, int width, int height, Point p0, Point p1);
static uint8_t coverage_to_byte(float coverage, bool smooth);
static void put_max(Mask& mask, int x, int y, uint8_t value);
static float cross(Point o, Point a, Point b);
static bool point_less(const Point& a, const Point& b);
static void convex_hull(std::vector<Point>& points, std::vector<Point>& hull);
static int curve_segments(float length);

void raster_fill_contours(Mask& mask, const std::vector<std::vector<Point>>& contours, bool smooth)
{
    std::vector<Point> all;
    for (const std::vector<Point>& contour : contours)
    {
        all.insert(all.end(), contour.begin(), contour.end());
    }
    PixelRect bounds = raster_bounds(all, 1.0f);
    PixelRect mask_rect = { mask.x, mask.y, mask.width, mask.height };
    PixelRect area_rect = pixel_rect_clip(
        PixelRect{ bounds.x - mask.x, bounds.y - mask.y, bounds.width, bounds.height }, mask.width,
        mask.height);
    if (pixel_rect_is_empty(area_rect) || pixel_rect_is_empty(mask_rect))
    {
        return;
    }

    // Signed area accumulation (the method font rasterizers use): each edge adds the area it
    // covers to the cells it crosses; a running sum along each row gives the winding coverage.
    int width = area_rect.width;
    int height = area_rect.height;
    float left = (float)(mask.x + area_rect.x);
    float top = (float)(mask.y + area_rect.y);
    std::vector<float> area((size_t)(width + 2) * (size_t)height, 0.0f);
    for (const std::vector<Point>& contour : contours)
    {
        size_t count = contour.size();
        for (size_t i = 0; i < count; i++)
        {
            Point a = contour[i];
            Point b = contour[(i + 1) % count];
            accumulate_line(area, width, height, Point{ a.x - left, a.y - top },
                            Point{ b.x - left, b.y - top });
        }
    }

    for (int y = 0; y < height; y++)
    {
        float sum = 0.0f;
        const float* row = &area[(size_t)y * (size_t)(width + 2)];
        for (int x = 0; x < width; x++)
        {
            sum += row[x];
            uint8_t value = coverage_to_byte(std::fabs(sum), smooth);
            if (value != 0)
            {
                put_max(mask, mask.x + area_rect.x + x, mask.y + area_rect.y + y, value);
            }
        }
    }
}

void raster_capsule(Mask& mask, Point a, Point b, float radius, bool smooth)
{
    std::vector<Point> ends = { a, b };
    PixelRect bounds = raster_bounds(ends, radius + 1.0f);
    PixelRect local = pixel_rect_clip(
        PixelRect{ bounds.x - mask.x, bounds.y - mask.y, bounds.width, bounds.height }, mask.width,
        mask.height);

    for (int y = local.y; y < local.y + local.height; y++)
    {
        for (int x = local.x; x < local.x + local.width; x++)
        {
            Point center = { (float)(mask.x + x) + 0.5f, (float)(mask.y + y) + 0.5f };
            float distance = raster_segment_distance(center, a, b);
            float coverage = 0.0f;
            if (smooth)
            {
                coverage = std::clamp(radius + 0.5f - distance, 0.0f, 1.0f);
            }
            else
            {
                coverage = distance <= radius ? 1.0f : 0.0f;
            }
            uint8_t value = (uint8_t)(coverage * (float)FULL + 0.5f);
            if (value != 0)
            {
                put_max(mask, mask.x + x, mask.y + y, value);
            }
        }
    }
}

void raster_polyline(Mask& mask, const std::vector<Point>& points, float radius, bool closed,
                     bool smooth)
{
    if (points.empty())
    {
        return;
    }
    if (points.size() == 1)
    {
        raster_capsule(mask, points[0], points[0], radius, smooth);
        return;
    }

    for (size_t i = 0; i + 1 < points.size(); i++)
    {
        raster_capsule(mask, points[i], points[i + 1], radius, smooth);
    }
    if (closed && points.size() > 2)
    {
        raster_capsule(mask, points.back(), points.front(), radius, smooth);
    }
}

void raster_sweep_convex(Mask& mask, const std::vector<Point>& shape, Point delta, bool smooth)
{
    // A convex shape moved in a straight line covers the convex hull of its start and end.
    std::vector<Point> points = shape;
    for (const Point& point : shape)
    {
        points.push_back(Point{ point.x + delta.x, point.y + delta.y });
    }

    std::vector<Point> hull;
    convex_hull(points, hull);
    if (hull.size() < 3)
    {
        return;
    }
    std::vector<std::vector<Point>> contours = { hull };
    raster_fill_contours(mask, contours, smooth);
}

void raster_pixel_line(Mask& mask, int x0, int y0, int x1, int y1)
{
    int dx = std::abs(x1 - x0);
    int dy = -std::abs(y1 - y0);
    int step_x = x0 < x1 ? 1 : -1;
    int step_y = y0 < y1 ? 1 : -1;
    int error = dx + dy;

    while (true)
    {
        put_max(mask, x0, y0, FULL);
        if (x0 == x1 && y0 == y1)
        {
            break;
        }
        int doubled = 2 * error;
        if (doubled >= dy)
        {
            error += dy;
            x0 += step_x;
        }
        if (doubled <= dx)
        {
            error += dx;
            y0 += step_y;
        }
    }
}

void raster_spray(Mask& mask, Point center, float radius, int count, uint32_t& seed)
{
    for (int i = 0; i < count; i++)
    {
        // xorshift32: small, fast and repeatable for tests.
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        float angle = (float)(seed & 0xFFFF) / 65535.0f * 2.0f * PI;
        float distance = std::sqrt((float)(seed >> 16) / 65535.0f) * radius;

        int x = (int)std::floor(center.x + std::cos(angle) * distance);
        int y = (int)std::floor(center.y + std::sin(angle) * distance);
        int mx = x - mask.x;
        int my = y - mask.y;
        if (mx < 0 || my < 0 || mx >= mask.width || my >= mask.height)
        {
            continue;
        }
        uint8_t& value = mask.coverage[(size_t)my * (size_t)mask.width + (size_t)mx];
        value = (uint8_t)std::min(FULL, (int)value + FULL / 2);
    }
}

void raster_ellipse_points(float left, float top, float right, float bottom,
                           std::vector<Point>& points)
{
    points.clear();
    float cx = (left + right) * 0.5f;
    float cy = (top + bottom) * 0.5f;
    float rx = std::fabs(right - left) * 0.5f;
    float ry = std::fabs(bottom - top) * 0.5f;
    int count = curve_segments(2.0f * PI * std::max(rx, ry));
    for (int i = 0; i < count; i++)
    {
        float angle = (float)i / (float)count * 2.0f * PI;
        points.push_back(Point{ cx + std::cos(angle) * rx, cy + std::sin(angle) * ry });
    }
}

void raster_rounded_rect_points(float left, float top, float right, float bottom, float radius,
                                std::vector<Point>& points)
{
    points.clear();
    float x0 = std::min(left, right);
    float x1 = std::max(left, right);
    float y0 = std::min(top, bottom);
    float y1 = std::max(top, bottom);
    radius = std::min(radius, std::min(x1 - x0, y1 - y0) * 0.5f);

    // Corner centres in drawing order: top-right, bottom-right, bottom-left, top-left, each arc
    // starting at the angle where the previous one ended.
    Point centers[4] = { { x1 - radius, y0 + radius },
                         { x1 - radius, y1 - radius },
                         { x0 + radius, y1 - radius },
                         { x0 + radius, y0 + radius } };
    float start_angles[4] = { -0.5f * PI, 0.0f, 0.5f * PI, PI };
    int arc_count = std::max(2, curve_segments(0.5f * PI * radius) / 4);
    for (int corner = 0; corner < 4; corner++)
    {
        for (int i = 0; i <= arc_count; i++)
        {
            float angle = start_angles[corner] + (float)i / (float)arc_count * 0.5f * PI;
            points.push_back(Point{ centers[corner].x + std::cos(angle) * radius,
                                    centers[corner].y + std::sin(angle) * radius });
        }
    }
}

void raster_bezier_points(Point p0, Point p1, Point p2, Point p3, std::vector<Point>& points)
{
    points.clear();
    float length = std::hypot(p1.x - p0.x, p1.y - p0.y) + std::hypot(p2.x - p1.x, p2.y - p1.y) +
                   std::hypot(p3.x - p2.x, p3.y - p2.y);
    int count = curve_segments(length);
    for (int i = 0; i <= count; i++)
    {
        float t = (float)i / (float)count;
        float u = 1.0f - t;
        float a = u * u * u;
        float b = 3.0f * u * u * t;
        float c = 3.0f * u * t * t;
        float d = t * t * t;
        points.push_back(Point{ a * p0.x + b * p1.x + c * p2.x + d * p3.x,
                                a * p0.y + b * p1.y + c * p2.y + d * p3.y });
    }
}

PixelRect raster_bounds(const std::vector<Point>& points, float margin)
{
    if (points.empty())
    {
        return PixelRect{};
    }

    float left = points[0].x;
    float right = points[0].x;
    float top = points[0].y;
    float bottom = points[0].y;
    for (const Point& point : points)
    {
        left = std::min(left, point.x);
        right = std::max(right, point.x);
        top = std::min(top, point.y);
        bottom = std::max(bottom, point.y);
    }

    int x0 = (int)std::floor(left - margin);
    int y0 = (int)std::floor(top - margin);
    int x1 = (int)std::ceil(right + margin);
    int y1 = (int)std::ceil(bottom + margin);
    return PixelRect{ x0, y0, x1 - x0, y1 - y0 };
}

float raster_segment_distance(Point p, Point a, Point b)
{
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float length_squared = dx * dx + dy * dy;
    float t = 0.0f;
    if (length_squared > 0.0f)
    {
        t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length_squared, 0.0f, 1.0f);
    }
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

// Adds the signed area one edge covers to each cell of a (width + 2) x height buffer.
static void accumulate_line(std::vector<float>& area, int width, int height, Point p0, Point p1)
{
    if (p0.y == p1.y)
    {
        return;
    }

    float direction = 1.0f;
    if (p0.y > p1.y)
    {
        direction = -1.0f;
        std::swap(p0, p1);
    }

    float dxdy = (p1.x - p0.x) / (p1.y - p0.y);
    float x = p0.x;
    float y_start = p0.y;
    if (y_start < 0.0f)
    {
        x -= y_start * dxdy;
        y_start = 0.0f;
    }
    float y_end = std::min(p1.y, (float)height);
    if (y_start >= y_end)
    {
        return;
    }

    int stride = width + 2;
    float max_x = (float)width;
    for (int y = (int)y_start; (float)y < y_end; y++)
    {
        float row_top = std::max((float)y, y_start);
        float row_bottom = std::min((float)(y + 1), y_end);
        float dy = row_bottom - row_top;
        float x_next = x + dxdy * dy;
        float d = dy * direction;

        // Coverage left of the area still counts (it lands in column 0); right of it, nothing.
        float xa = std::clamp(std::min(x, x_next), 0.0f, max_x);
        float xb = std::clamp(std::max(x, x_next), 0.0f, max_x);
        float* row = &area[(size_t)y * (size_t)stride];

        float x0_floor = std::floor(xa);
        int x0i = (int)x0_floor;
        float x1_ceil = std::ceil(xb);
        int x1i = (int)x1_ceil;
        if (x1i <= x0i + 1)
        {
            float middle = 0.5f * (xa + xb) - x0_floor;
            row[x0i] += d - d * middle;
            row[x0i + 1] += d * middle;
        }
        else
        {
            float s = 1.0f / (xb - xa);
            float x0f = xa - x0_floor;
            float a0 = 0.5f * s * (1.0f - x0f) * (1.0f - x0f);
            float x1f = xb - x1_ceil + 1.0f;
            float am = 0.5f * s * x1f * x1f;
            row[x0i] += d * a0;
            if (x1i == x0i + 2)
            {
                row[x0i + 1] += d * (1.0f - a0 - am);
            }
            else
            {
                float a1 = s * (1.5f - x0f);
                row[x0i + 1] += d * (a1 - a0);
                for (int xi = x0i + 2; xi < x1i - 1; xi++)
                {
                    row[xi] += d * s;
                }
                float a2 = a1 + (float)(x1i - x0i - 3) * s;
                row[x1i - 1] += d * (1.0f - a2 - am);
            }
            row[x1i] += d * am;
        }
        x = x_next;
    }
}

static uint8_t coverage_to_byte(float coverage, bool smooth)
{
    coverage = std::min(coverage, 1.0f);
    if (!smooth)
    {
        return coverage >= HARD_THRESHOLD ? (uint8_t)FULL : (uint8_t)0;
    }
    return (uint8_t)(coverage * (float)FULL + 0.5f);
}

static void put_max(Mask& mask, int x, int y, uint8_t value)
{
    int mx = x - mask.x;
    int my = y - mask.y;
    if (mx < 0 || my < 0 || mx >= mask.width || my >= mask.height)
    {
        return;
    }
    uint8_t& current = mask.coverage[(size_t)my * (size_t)mask.width + (size_t)mx];
    if (value > current)
    {
        current = value;
    }
}

static float cross(Point o, Point a, Point b)
{
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

static bool point_less(const Point& a, const Point& b)
{
    return a.x < b.x || (a.x == b.x && a.y < b.y);
}

// Andrew's monotone chain. points is sorted in place.
static void convex_hull(std::vector<Point>& points, std::vector<Point>& hull)
{
    hull.clear();
    std::sort(points.begin(), points.end(), point_less);
    size_t count = points.size();
    if (count < 3)
    {
        hull = points;
        return;
    }

    hull.resize(2 * count);
    size_t k = 0;
    for (size_t i = 0; i < count; i++)
    {
        while (k >= 2 && cross(hull[k - 2], hull[k - 1], points[i]) <= 0.0f)
        {
            k--;
        }
        hull[k++] = points[i];
    }
    size_t lower = k + 1;
    for (size_t i = count - 1; i > 0; i--)
    {
        while (k >= lower && cross(hull[k - 2], hull[k - 1], points[i - 1]) <= 0.0f)
        {
            k--;
        }
        hull[k++] = points[i - 1];
    }
    hull.resize(k - 1);
}

static int curve_segments(float length)
{
    int count = (int)(length / CURVE_STEP);
    return std::clamp(count, MIN_CURVE_SEGMENTS, MAX_CURVE_SEGMENTS);
}
