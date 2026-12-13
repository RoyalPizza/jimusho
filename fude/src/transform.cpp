#include "transform.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

constexpr int FULL = 255;
constexpr int CHANNELS = 4;

// One output pixel's sources along one axis.
struct Tap
{
    int first;                  // first source index
    std::vector<float> weights; // one per source pixel from first on, summing to 1
};

static void make_taps(int src_size, int dst_size, std::vector<Tap>& taps);
static void premultiplied_floats(uint32_t straight, float* value);
static void pixel_floats(uint32_t pixel, float* value);
static uint32_t premultiplied_pixel(const float* value);
static uint32_t from_premultiplied_floats(const float* value);
static uint32_t mixed_pixel(uint32_t original, uint32_t changed, uint8_t amount);

bool transform_resize(const Image& src, int width, int height, bool smooth, Image& out)
{
    if (!image_create(out, width, height, PIXEL_TRANSPARENT))
    {
        return false;
    }

    if (!smooth)
    {
        for (int y = 0; y < height; y++)
        {
            // The source pixel under the centre of the output pixel.
            int sy = (int)(((int64_t)(2 * y + 1) * src.height) / (2 * (int64_t)height));
            sy = std::min(std::max(sy, 0), src.height - 1);
            for (int x = 0; x < width; x++)
            {
                int sx = (int)(((int64_t)(2 * x + 1) * src.width) / (2 * (int64_t)width));
                sx = std::min(std::max(sx, 0), src.width - 1);
                out.pixels[(size_t)y * (size_t)width + (size_t)x] =
                    src.pixels[(size_t)sy * (size_t)src.width + (size_t)sx];
            }
        }
        return true;
    }

    // Separable: rows first into a width x src.height picture, then columns. The middle
    // picture is premultiplied 8-bit (4 bytes a pixel, like the image itself) rather than
    // floats, so resizing a 16k image needs about 1 GB extra, not 4.
    std::vector<Tap> x_taps;
    std::vector<Tap> y_taps;
    make_taps(src.width, width, x_taps);
    make_taps(src.height, height, y_taps);

    std::vector<uint32_t> middle((size_t)width * (size_t)src.height);
    std::vector<float> row((size_t)src.width * CHANNELS);
    for (int y = 0; y < src.height; y++)
    {
        const uint32_t* source = &src.pixels[(size_t)y * (size_t)src.width];
        for (int x = 0; x < src.width; x++)
        {
            premultiplied_floats(source[x], &row[(size_t)x * CHANNELS]);
        }

        uint32_t* to_row = &middle[(size_t)y * (size_t)width];
        for (int x = 0; x < width; x++)
        {
            const Tap& tap = x_taps[(size_t)x];
            float sum[CHANNELS] = { 0.0f, 0.0f, 0.0f, 0.0f };
            for (size_t i = 0; i < tap.weights.size(); i++)
            {
                const float* from = &row[(size_t)(tap.first + (int)i) * CHANNELS];
                for (int c = 0; c < CHANNELS; c++)
                {
                    sum[c] += from[c] * tap.weights[i];
                }
            }
            to_row[x] = premultiplied_pixel(sum);
        }
    }

    for (int y = 0; y < height; y++)
    {
        const Tap& tap = y_taps[(size_t)y];
        for (int x = 0; x < width; x++)
        {
            float sum[CHANNELS] = { 0.0f, 0.0f, 0.0f, 0.0f };
            for (size_t i = 0; i < tap.weights.size(); i++)
            {
                float from[CHANNELS];
                pixel_floats(middle[(size_t)(tap.first + (int)i) * (size_t)width + (size_t)x],
                             from);
                for (int c = 0; c < CHANNELS; c++)
                {
                    sum[c] += from[c] * tap.weights[i];
                }
            }
            out.pixels[(size_t)y * (size_t)width + (size_t)x] = from_premultiplied_floats(sum);
        }
    }
    return true;
}

void transform_rotate_90(const Image& src, bool clockwise, Image& out)
{
    if (!image_create(out, src.height, src.width, PIXEL_TRANSPARENT))
    {
        return;
    }

    for (int y = 0; y < src.height; y++)
    {
        for (int x = 0; x < src.width; x++)
        {
            int to_x = clockwise ? src.height - 1 - y : y;
            int to_y = clockwise ? x : src.width - 1 - x;
            out.pixels[(size_t)to_y * (size_t)out.width + (size_t)to_x] =
                src.pixels[(size_t)y * (size_t)src.width + (size_t)x];
        }
    }
}

void transform_rotate_180(Image& image)
{
    std::reverse(image.pixels.begin(), image.pixels.end());
}

void transform_flip_horizontal(Image& image)
{
    for (int y = 0; y < image.height; y++)
    {
        auto row = image.pixels.begin() + (ptrdiff_t)y * image.width;
        std::reverse(row, row + image.width);
    }
}

void transform_flip_vertical(Image& image)
{
    for (int y = 0; y < image.height / 2; y++)
    {
        auto top = image.pixels.begin() + (ptrdiff_t)y * image.width;
        auto bottom = image.pixels.begin() + (ptrdiff_t)(image.height - 1 - y) * image.width;
        std::swap_ranges(top, top + image.width, bottom);
    }
}

bool transform_canvas_size(const Image& src, int width, int height, int offset_x, int offset_y,
                           uint32_t fill, Image& out)
{
    if (!image_create(out, width, height, fill))
    {
        return false;
    }

    PixelRect area =
        pixel_rect_clip(PixelRect{ offset_x, offset_y, src.width, src.height }, width, height);
    for (int y = area.y; y < area.y + area.height; y++)
    {
        for (int x = area.x; x < area.x + area.width; x++)
        {
            out.pixels[(size_t)y * (size_t)width + (size_t)x] =
                src.pixels[(size_t)(y - offset_y) * (size_t)src.width + (size_t)(x - offset_x)];
        }
    }
    return true;
}

void transform_pixelate(Image& image, PixelRect area, int block, const Mask* limit)
{
    area = pixel_rect_clip(area, image.width, image.height);
    block = std::max(block, 1);

    // Blocks line up with the area's top-left, so a selection gets whole blocks.
    for (int by = area.y; by < area.y + area.height; by += block)
    {
        for (int bx = area.x; bx < area.x + area.width; bx += block)
        {
            int right = std::min(bx + block, area.x + area.width);
            int bottom = std::min(by + block, area.y + area.height);

            float sum[CHANNELS] = { 0.0f, 0.0f, 0.0f, 0.0f };
            int count = 0;
            for (int y = by; y < bottom; y++)
            {
                for (int x = bx; x < right; x++)
                {
                    uint32_t pixel = pixel_premultiply(image.pixels[(size_t)y * image.width + x]);
                    sum[0] += (float)pixel_b(pixel);
                    sum[1] += (float)pixel_g(pixel);
                    sum[2] += (float)pixel_r(pixel);
                    sum[3] += (float)pixel_a(pixel);
                    count++;
                }
            }
            for (int c = 0; c < CHANNELS; c++)
            {
                sum[c] /= (float)count * (float)FULL;
            }
            uint32_t average = from_premultiplied_floats(sum);

            for (int y = by; y < bottom; y++)
            {
                for (int x = bx; x < right; x++)
                {
                    uint32_t& pixel = image.pixels[(size_t)y * image.width + x];
                    uint8_t amount = limit == nullptr ? (uint8_t)FULL : mask_at(*limit, x, y);
                    pixel = mixed_pixel(pixel, average, amount);
                }
            }
        }
    }
}

void transform_invert(Image& image, PixelRect area, const Mask* limit)
{
    area = pixel_rect_clip(area, image.width, image.height);
    for (int y = area.y; y < area.y + area.height; y++)
    {
        for (int x = area.x; x < area.x + area.width; x++)
        {
            uint32_t& pixel = image.pixels[(size_t)y * image.width + x];
            uint32_t inverted = (pixel & 0xFF000000) | (~pixel & 0x00FFFFFF);
            uint8_t amount = limit == nullptr ? (uint8_t)FULL : mask_at(*limit, x, y);
            pixel = mixed_pixel(pixel, inverted, amount);
        }
    }
}

// Shrinking: each output pixel averages the source span it covers (partial pixels weighted by
// how much they overlap). Growing: bilinear between the two nearest source pixels.
static void make_taps(int src_size, int dst_size, std::vector<Tap>& taps)
{
    taps.clear();
    taps.resize((size_t)dst_size);
    float scale = (float)src_size / (float)dst_size;

    for (int i = 0; i < dst_size; i++)
    {
        Tap& tap = taps[(size_t)i];
        if (scale > 1.0f)
        {
            float start = (float)i * scale;
            float end = start + scale;
            tap.first = (int)std::floor(start);
            int last = std::min((int)std::ceil(end) - 1, src_size - 1);
            for (int s = tap.first; s <= last; s++)
            {
                float overlap = std::min(end, (float)(s + 1)) - std::max(start, (float)s);
                tap.weights.push_back(std::max(overlap, 0.0f) / scale);
            }
        }
        else
        {
            float center = ((float)i + 0.5f) * scale - 0.5f;
            int left = (int)std::floor(center);
            float t = center - (float)left;
            int a = std::clamp(left, 0, src_size - 1);
            int b = std::clamp(left + 1, 0, src_size - 1);
            tap.first = a;
            if (a == b)
            {
                tap.weights.push_back(1.0f);
            }
            else
            {
                tap.weights.push_back(1.0f - t);
                tap.weights.push_back(t);
            }
        }
    }
}

// One straight pixel as premultiplied B, G, R, A from 0 to 1.
static void premultiplied_floats(uint32_t straight, float* value)
{
    pixel_floats(pixel_premultiply(straight), value);
}

// A pixel's B, G, R, A from 0 to 1, as they are.
static void pixel_floats(uint32_t pixel, float* value)
{
    constexpr float SCALE = 1.0f / (float)FULL;
    value[0] = (float)pixel_b(pixel) * SCALE;
    value[1] = (float)pixel_g(pixel) * SCALE;
    value[2] = (float)pixel_r(pixel) * SCALE;
    value[3] = (float)pixel_a(pixel) * SCALE;
}

// Premultiplied floats back to a premultiplied pixel, stored with straight-alpha helpers but
// meaning premultiplied (the middle picture of a resize).
static uint32_t premultiplied_pixel(const float* value)
{
    int b = std::clamp((int)std::lround(value[0] * (float)FULL), 0, FULL);
    int g = std::clamp((int)std::lround(value[1] * (float)FULL), 0, FULL);
    int r = std::clamp((int)std::lround(value[2] * (float)FULL), 0, FULL);
    int a = std::clamp((int)std::lround(value[3] * (float)FULL), 0, FULL);
    return pixel_make((uint8_t)std::min(r, a), (uint8_t)std::min(g, a), (uint8_t)std::min(b, a),
                      (uint8_t)a);
}

static uint32_t from_premultiplied_floats(const float* value)
{
    int b = std::clamp((int)std::lround(value[0] * (float)FULL), 0, FULL);
    int g = std::clamp((int)std::lround(value[1] * (float)FULL), 0, FULL);
    int r = std::clamp((int)std::lround(value[2] * (float)FULL), 0, FULL);
    int a = std::clamp((int)std::lround(value[3] * (float)FULL), 0, FULL);
    r = std::min(r, a);
    g = std::min(g, a);
    b = std::min(b, a);
    return pixel_unpremultiply(pixel_make((uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a));
}

// A selection edge that is only partly selected gets a partial change.
static uint32_t mixed_pixel(uint32_t original, uint32_t changed, uint8_t amount)
{
    if (amount == FULL)
    {
        return changed;
    }
    if (amount == 0)
    {
        return original;
    }
    return pixel_blend(original, changed, amount, BlendMode::REPLACE);
}
