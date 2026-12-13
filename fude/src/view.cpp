#include "view.hpp"

#include "theme.hpp"

#include <algorithm>
#include <cmath>

constexpr float ZOOM_STEPS[] = { 0.1f,  0.125f, 0.1667f, 0.25f, 0.3333f, 0.5f, 0.6667f,
                                 1.0f,  1.5f,   2.0f,    3.0f,  4.0f,    6.0f, 8.0f,
                                 12.0f, 16.0f,  24.0f,   32.0f, 48.0f,   64.0f };
constexpr int ZOOM_STEP_COUNT = (int)(sizeof(ZOOM_STEPS) / sizeof(ZOOM_STEPS[0]));
constexpr float MIN_ZOOM = 0.1f;
constexpr float MAX_ZOOM = 64.0f;
// How far past the image's edge it can be scrolled, at 100% scale.
constexpr float SCROLL_MARGIN = 48.0f;
// Space kept around the image when fitting it, at 100% scale.
constexpr float FIT_MARGIN = 24.0f;
// Checkerboard squares, in screen pixels.
constexpr int CHECKER_SHIFT = 3;
constexpr int FULL = 255;

// Bilinear sampling along one axis: two source pixels and the weight (0-256) of the second.
struct Tap2
{
    int first;
    int second;
    int weight;
};

static const Image& visible_source(const View& view, const Document& document);
static void update_flat(View& view, const Document& document, PixelRect rect);
static void update_mips(View& view, const Image& source, PixelRect rect);
static void build_mips(View& view, const Image& source);
static void draw_screen(View& view, const Image& source, PixelRect screen_rect);
static PixelRect image_to_screen_rect(const View& view, PixelRect rect);
static uint32_t over_checker(uint32_t premultiplied, int sx, int sy, const View& view);
static Tap2 make_tap(float position, int size);
static uint32_t mix4(uint32_t a, uint32_t b, uint32_t c, uint32_t d, int wx, int wy);

void view_set_area(View& view, Rect area)
{
    if (area.x != view.area.x || area.y != view.area.y || area.width != view.area.width ||
        area.height != view.area.height)
    {
        view.area = area;
        view.screen_valid = false;
    }
}

void view_fit(View& view, const Image& image)
{
    float margin = FIT_MARGIN;
    float zoom_x = (view.area.width - 2.0f * margin) / (float)std::max(image.width, 1);
    float zoom_y = (view.area.height - 2.0f * margin) / (float)std::max(image.height, 1);
    view.zoom = std::clamp(std::min(std::min(zoom_x, zoom_y), 1.0f), MIN_ZOOM, MAX_ZOOM);
    view.offset_x = view.area.x + (view.area.width - (float)image.width * view.zoom) * 0.5f;
    view.offset_y = view.area.y + (view.area.height - (float)image.height * view.zoom) * 0.5f;
    view.offset_x = std::round(view.offset_x);
    view.offset_y = std::round(view.offset_y);
    view_invalidate(view);
}

void view_zoom_at(View& view, const Image& image, float zoom, float screen_x, float screen_y)
{
    zoom = std::clamp(zoom, MIN_ZOOM, MAX_ZOOM);
    Point anchor = view_to_image(view, screen_x, screen_y);
    view.zoom = zoom;
    view.offset_x = std::round(screen_x - anchor.x * zoom);
    view.offset_y = std::round(screen_y - anchor.y * zoom);
    view_clamp(view, image, 1.0f);
    view_invalidate(view);
}

float view_step_zoom(float zoom, bool zoom_in)
{
    if (zoom_in)
    {
        for (int i = 0; i < ZOOM_STEP_COUNT; i++)
        {
            if (ZOOM_STEPS[i] > zoom * 1.01f)
            {
                return ZOOM_STEPS[i];
            }
        }
        return MAX_ZOOM;
    }
    for (int i = ZOOM_STEP_COUNT - 1; i >= 0; i--)
    {
        if (ZOOM_STEPS[i] < zoom * 0.99f)
        {
            return ZOOM_STEPS[i];
        }
    }
    return MIN_ZOOM;
}

void view_clamp(View& view, const Image& image, float scale)
{
    float margin = SCROLL_MARGIN * scale;
    float width = (float)image.width * view.zoom;
    float height = (float)image.height * view.zoom;
    float old_x = view.offset_x;
    float old_y = view.offset_y;

    if (width <= view.area.width)
    {
        view.offset_x = std::round(view.area.x + (view.area.width - width) * 0.5f);
    }
    else
    {
        float lowest = view.area.x + view.area.width - width - margin;
        float highest = view.area.x + margin;
        view.offset_x = std::round(std::clamp(view.offset_x, lowest, highest));
    }

    if (height <= view.area.height)
    {
        view.offset_y = std::round(view.area.y + (view.area.height - height) * 0.5f);
    }
    else
    {
        float lowest = view.area.y + view.area.height - height - margin;
        float highest = view.area.y + margin;
        view.offset_y = std::round(std::clamp(view.offset_y, lowest, highest));
    }

    if (old_x != view.offset_x || old_y != view.offset_y)
    {
        view.screen_valid = false;
    }
}

Point view_to_image(const View& view, float screen_x, float screen_y)
{
    return Point{ (screen_x - view.offset_x) / view.zoom, (screen_y - view.offset_y) / view.zoom };
}

void view_to_screen(const View& view, Point p, float& screen_x, float& screen_y)
{
    screen_x = view.offset_x + p.x * view.zoom;
    screen_y = view.offset_y + p.y * view.zoom;
}

Rect view_image_rect(const View& view, const Image& image)
{
    return Rect{ view.offset_x, view.offset_y, (float)image.width * view.zoom,
                 (float)image.height * view.zoom };
}

void view_invalidate(View& view)
{
    view.screen_valid = false;
}

void view_update(View& view, Document& document)
{
    PixelRect dirty = document_take_dirty(document);
    bool has_objects = !document.objects.empty();

    // The flat picture exists only while there are objects; without them the pixels are it.
    if (!has_objects && !view.flat.pixels.empty())
    {
        view.flat = Image{};
        view.flat_valid = false;
        view.mips.clear();
    }
    if (has_objects && (!view.flat_valid || view.flat.width != document.image.width ||
                        view.flat.height != document.image.height))
    {
        image_create(view.flat, document.image.width, document.image.height, PIXEL_TRANSPARENT);
        view.flat_valid = true;
        view.mips.clear();
        dirty = PixelRect{ 0, 0, document.image.width, document.image.height };
    }
    if (has_objects && !pixel_rect_is_empty(dirty))
    {
        update_flat(view, document, dirty);
    }

    const Image& source = visible_source(view, document);
    if (view.zoom < 1.0f)
    {
        if (view.mips.empty() || view.mips[0].width != (source.width + 1) / 2 ||
            view.mips[0].height != (source.height + 1) / 2)
        {
            build_mips(view, source);
        }
        else if (!pixel_rect_is_empty(dirty))
        {
            update_mips(view, source, dirty);
        }
    }

    // Which part of the window shows the image.
    Rect image_rect = view_image_rect(view, document.image);
    int left = (int)std::max(std::floor(image_rect.x), std::floor(view.area.x));
    int top = (int)std::max(std::floor(image_rect.y), std::floor(view.area.y));
    int right = (int)std::min(std::ceil(image_rect.x + image_rect.width),
                              std::floor(view.area.x + view.area.width));
    int bottom = (int)std::min(std::ceil(image_rect.y + image_rect.height),
                               std::floor(view.area.y + view.area.height));
    PixelRect visible = { left, top, std::max(right - left, 0), std::max(bottom - top, 0) };

    if (visible.x != view.screen_rect.x || visible.y != view.screen_rect.y ||
        visible.width != view.screen_rect.width || visible.height != view.screen_rect.height)
    {
        view.screen_valid = false;
    }

    if (!view.screen_valid)
    {
        view.screen_rect = visible;
        view.screen.assign((size_t)visible.width * (size_t)visible.height, 0);
        draw_screen(view, source, visible);
        view.screen_changed = PixelRect{ 0, 0, visible.width, visible.height };
        view.screen_valid = true;
        return;
    }

    if (!pixel_rect_is_empty(dirty))
    {
        PixelRect screen_dirty = image_to_screen_rect(view, dirty);
        PixelRect clipped =
            pixel_rect_clip(PixelRect{ screen_dirty.x - visible.x, screen_dirty.y - visible.y,
                                       screen_dirty.width, screen_dirty.height },
                            visible.width, visible.height);
        if (!pixel_rect_is_empty(clipped))
        {
            draw_screen(view, source,
                        PixelRect{ clipped.x + visible.x, clipped.y + visible.y, clipped.width,
                                   clipped.height });
            view.screen_changed = pixel_rect_union(view.screen_changed, clipped);
        }
    }
}

uint32_t view_visible_pixel(const View& view, const Document& document, int x, int y)
{
    const Image& source = visible_source(view, document);
    if (x < 0 || y < 0 || x >= source.width || y >= source.height)
    {
        return PIXEL_TRANSPARENT;
    }
    return source.pixels[(size_t)y * (size_t)source.width + (size_t)x];
}

static const Image& visible_source(const View& view, const Document& document)
{
    if (!document.objects.empty() && view.flat_valid)
    {
        return view.flat;
    }
    return document.image;
}

static void update_flat(View& view, const Document& document, PixelRect rect)
{
    rect = pixel_rect_clip(rect, document.image.width, document.image.height);
    for (int y = rect.y; y < rect.y + rect.height; y++)
    {
        const uint32_t* from = &document.image.pixels[(size_t)y * document.image.width + rect.x];
        uint32_t* to = &view.flat.pixels[(size_t)y * view.flat.width + rect.x];
        std::copy(from, from + rect.width, to);
    }

    for (const Object& object : document.objects)
    {
        if (!object.cache_valid || object.cache.width == 0)
        {
            continue;
        }
        PixelRect cache_rect = { object.cache_x, object.cache_y, object.cache.width,
                                 object.cache.height };
        PixelRect both = pixel_rect_clip(rect, document.image.width, document.image.height);
        int left = std::max(both.x, cache_rect.x);
        int top = std::max(both.y, cache_rect.y);
        int right = std::min(both.x + both.width, cache_rect.x + cache_rect.width);
        int bottom = std::min(both.y + both.height, cache_rect.y + cache_rect.height);
        for (int y = top; y < bottom; y++)
        {
            for (int x = left; x < right; x++)
            {
                uint32_t& pixel = view.flat.pixels[(size_t)y * view.flat.width + x];
                uint32_t over =
                    object.cache.pixels[(size_t)(y - object.cache_y) * object.cache.width +
                                        (x - object.cache_x)];
                pixel = pixel_over(pixel, over, FULL);
            }
        }
    }
}

// Each level halves the one before it, averaging 2 x 2 premultiplied pixels.
static void build_mips(View& view, const Image& source)
{
    view.mips.clear();
    int width = source.width;
    int height = source.height;
    while (width > 1 || height > 1)
    {
        width = (width + 1) / 2;
        height = (height + 1) / 2;
        Image level;
        image_create(level, width, height, PIXEL_TRANSPARENT);
        view.mips.push_back(level);
    }
    update_mips(view, source, PixelRect{ 0, 0, source.width, source.height });
}

static void update_mips(View& view, const Image& source, PixelRect rect)
{
    const Image* above = &source;
    bool above_straight = true;
    for (Image& level : view.mips)
    {
        int left = rect.x / 2;
        int top = rect.y / 2;
        int right = (rect.x + rect.width + 1) / 2;
        int bottom = (rect.y + rect.height + 1) / 2;
        PixelRect area = pixel_rect_clip(PixelRect{ left, top, right - left, bottom - top },
                                         level.width, level.height);

        for (int y = area.y; y < area.y + area.height; y++)
        {
            for (int x = area.x; x < area.x + area.width; x++)
            {
                int sum[4] = { 0, 0, 0, 0 };
                int count = 0;
                for (int dy = 0; dy < 2; dy++)
                {
                    for (int dx = 0; dx < 2; dx++)
                    {
                        int sx = std::min(2 * x + dx, above->width - 1);
                        int sy = std::min(2 * y + dy, above->height - 1);
                        uint32_t pixel = above->pixels[(size_t)sy * above->width + sx];
                        if (above_straight)
                        {
                            pixel = pixel_premultiply(pixel);
                        }
                        sum[0] += pixel_b(pixel);
                        sum[1] += pixel_g(pixel);
                        sum[2] += pixel_r(pixel);
                        sum[3] += pixel_a(pixel);
                        count++;
                    }
                }
                level.pixels[(size_t)y * level.width + x] =
                    pixel_make((uint8_t)((sum[2] + count / 2) / count),
                               (uint8_t)((sum[1] + count / 2) / count),
                               (uint8_t)((sum[0] + count / 2) / count),
                               (uint8_t)((sum[3] + count / 2) / count));
            }
        }

        rect = area;
        above = &level;
        above_straight = false;
    }
}

static void draw_screen(View& view, const Image& source, PixelRect screen_rect)
{
    // Nothing visible (a minimized window, the image scrolled out of view): nothing to draw.
    if (pixel_rect_is_empty(screen_rect) || view.screen.empty())
    {
        return;
    }

    PixelRect visible = view.screen_rect;
    float zoom = view.zoom;

    // Zoomed out: sample the mip level just above the zoom, so every source pixel counts.
    const Image* picture = &source;
    bool premultiplied = false;
    float level_scale = 1.0f;
    if (zoom < 1.0f && !view.mips.empty())
    {
        int level = (int)std::floor(std::log2(1.0f / zoom));
        level = std::clamp(level, 0, (int)view.mips.size());
        if (level > 0)
        {
            picture = &view.mips[(size_t)level - 1];
            premultiplied = true;
            level_scale = (float)(1 << level);
        }
    }

    if (zoom >= 1.0f)
    {
        // Zoomed in or at 100%: nearest neighbour, so pixels stay crisp squares.
        std::vector<int> columns((size_t)screen_rect.width);
        for (int i = 0; i < screen_rect.width; i++)
        {
            float sx = (float)(screen_rect.x + i) + 0.5f;
            int x = (int)std::floor((sx - view.offset_x) / zoom);
            columns[(size_t)i] = std::clamp(x, 0, picture->width - 1);
        }

        for (int j = 0; j < screen_rect.height; j++)
        {
            int screen_y = screen_rect.y + j;
            float sy = (float)screen_y + 0.5f;
            int y = (int)std::floor((sy - view.offset_y) / zoom);
            y = std::clamp(y, 0, picture->height - 1);
            const uint32_t* row = &picture->pixels[(size_t)y * (size_t)picture->width];
            uint32_t* to = &view.screen[(size_t)(screen_y - visible.y) * (size_t)visible.width +
                                        (size_t)(screen_rect.x - visible.x)];
            for (int i = 0; i < screen_rect.width; i++)
            {
                to[i] = over_checker(pixel_premultiply(row[columns[(size_t)i]]), screen_rect.x + i,
                                     screen_y, view);
            }
        }
        return;
    }

    // Zoomed out: bilinear from the mip level at or just above screen resolution, so thin lines
    // fade instead of breaking into dashes.
    std::vector<Tap2> columns((size_t)screen_rect.width);
    for (int i = 0; i < screen_rect.width; i++)
    {
        float sx = (float)(screen_rect.x + i) + 0.5f;
        columns[(size_t)i] = make_tap((sx - view.offset_x) / zoom / level_scale, picture->width);
    }

    for (int j = 0; j < screen_rect.height; j++)
    {
        int screen_y = screen_rect.y + j;
        float sy = (float)screen_y + 0.5f;
        Tap2 row_tap = make_tap((sy - view.offset_y) / zoom / level_scale, picture->height);
        const uint32_t* row0 = &picture->pixels[(size_t)row_tap.first * (size_t)picture->width];
        const uint32_t* row1 = &picture->pixels[(size_t)row_tap.second * (size_t)picture->width];
        uint32_t* to = &view.screen[(size_t)(screen_y - visible.y) * (size_t)visible.width +
                                    (size_t)(screen_rect.x - visible.x)];
        for (int i = 0; i < screen_rect.width; i++)
        {
            const Tap2& tap = columns[(size_t)i];
            uint32_t a = row0[tap.first];
            uint32_t b = row0[tap.second];
            uint32_t c = row1[tap.first];
            uint32_t d = row1[tap.second];
            if (!premultiplied)
            {
                a = pixel_premultiply(a);
                b = pixel_premultiply(b);
                c = pixel_premultiply(c);
                d = pixel_premultiply(d);
            }
            uint32_t pixel = mix4(a, b, c, d, tap.weight, row_tap.weight);
            to[i] = over_checker(pixel, screen_rect.x + i, screen_y, view);
        }
    }
}

// The two source pixels around a continuous coordinate, and how far toward the second.
static Tap2 make_tap(float position, int size)
{
    float center = position - 0.5f;
    int first = (int)std::floor(center);
    float weight = center - (float)first;
    Tap2 tap;
    tap.first = std::clamp(first, 0, size - 1);
    tap.second = std::clamp(first + 1, 0, size - 1);
    tap.weight = (int)(weight * 256.0f);
    return tap;
}

// Bilinear mix of four premultiplied pixels; weights are 0-256.
static uint32_t mix4(uint32_t a, uint32_t b, uint32_t c, uint32_t d, int wx, int wy)
{
    uint32_t result = 0;
    for (int shift = 0; shift < 32; shift += 8)
    {
        int ca = (int)((a >> shift) & 0xFF);
        int cb = (int)((b >> shift) & 0xFF);
        int cc = (int)((c >> shift) & 0xFF);
        int cd = (int)((d >> shift) & 0xFF);
        int top = ca * (256 - wx) + cb * wx;
        int bottom = cc * (256 - wx) + cd * wx;
        int value = (top * (256 - wy) + bottom * wy + (1 << 15)) >> 16;
        result |= (uint32_t)std::min(value, FULL) << shift;
    }
    return result;
}

static PixelRect image_to_screen_rect(const View& view, PixelRect rect)
{
    float left = view.offset_x + (float)rect.x * view.zoom;
    float top = view.offset_y + (float)rect.y * view.zoom;
    float right = view.offset_x + (float)(rect.x + rect.width) * view.zoom;
    float bottom = view.offset_y + (float)(rect.y + rect.height) * view.zoom;
    int x0 = (int)std::floor(left) - 1;
    int y0 = (int)std::floor(top) - 1;
    int x1 = (int)std::ceil(right) + 1;
    int y1 = (int)std::ceil(bottom) + 1;
    return PixelRect{ x0, y0, x1 - x0, y1 - y0 };
}

static uint32_t over_checker(uint32_t premultiplied, int sx, int sy, const View& view)
{
    int a = pixel_a(premultiplied);
    if (a == FULL)
    {
        return premultiplied;
    }

    // The squares move with the image, so scrolling doesn't make them crawl.
    int cx = (sx - (int)view.offset_x) >> CHECKER_SHIFT;
    int cy = (sy - (int)view.offset_y) >> CHECKER_SHIFT;
    uint32_t checker = ((cx + cy) & 1) == 0 ? CHECKER_LIGHT : CHECKER_DARK;
    int rest = FULL - a;
    int r = pixel_r(premultiplied) + (pixel_r(checker) * rest + FULL / 2) / FULL;
    int g = pixel_g(premultiplied) + (pixel_g(checker) * rest + FULL / 2) / FULL;
    int b = pixel_b(premultiplied) + (pixel_b(checker) * rest + FULL / 2) / FULL;
    return pixel_make((uint8_t)std::min(r, FULL), (uint8_t)std::min(g, FULL),
                      (uint8_t)std::min(b, FULL), (uint8_t)FULL);
}
