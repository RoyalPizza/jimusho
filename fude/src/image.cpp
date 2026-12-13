#include "image.hpp"

#include <algorithm>
#include <cstring>

// Larger images are refused (docs/design.md): 16384 x 16384 is 1 GB.
constexpr int MAX_IMAGE_SIDE = 16384;
constexpr int FULL = 255;

static int div255(int value);

bool image_create(Image& image, int width, int height, uint32_t color)
{
    if (width <= 0 || height <= 0 || width > MAX_IMAGE_SIDE || height > MAX_IMAGE_SIDE)
    {
        return false;
    }

    size_t count = (size_t)width * (size_t)height;
    image.pixels.clear();
    image.pixels.shrink_to_fit();
    image.pixels.resize(count, color);
    image.width = width;
    image.height = height;
    return true;
}

uint32_t pixel_make(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

uint8_t pixel_r(uint32_t pixel)
{
    return (uint8_t)((pixel >> 16) & 0xFF);
}

uint8_t pixel_g(uint32_t pixel)
{
    return (uint8_t)((pixel >> 8) & 0xFF);
}

uint8_t pixel_b(uint32_t pixel)
{
    return (uint8_t)(pixel & 0xFF);
}

uint8_t pixel_a(uint32_t pixel)
{
    return (uint8_t)(pixel >> 24);
}

uint32_t pixel_with_alpha(uint32_t pixel, uint8_t alpha)
{
    return (pixel & 0x00FFFFFF) | ((uint32_t)alpha << 24);
}

uint32_t pixel_premultiply(uint32_t pixel)
{
    int a = pixel_a(pixel);
    if (a == FULL)
    {
        return pixel;
    }

    int r = div255(pixel_r(pixel) * a);
    int g = div255(pixel_g(pixel) * a);
    int b = div255(pixel_b(pixel) * a);
    return pixel_make((uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a);
}

uint32_t pixel_unpremultiply(uint32_t pixel)
{
    int a = pixel_a(pixel);
    if (a == FULL)
    {
        return pixel;
    }
    if (a == 0)
    {
        return PIXEL_TRANSPARENT;
    }

    int r = std::min(FULL, (pixel_r(pixel) * FULL + a / 2) / a);
    int g = std::min(FULL, (pixel_g(pixel) * FULL + a / 2) / a);
    int b = std::min(FULL, (pixel_b(pixel) * FULL + a / 2) / a);
    return pixel_make((uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a);
}

uint32_t pixel_blend(uint32_t dst, uint32_t color, int amount, BlendMode mode)
{
    if (amount <= 0)
    {
        return dst;
    }
    amount = std::min(amount, FULL);

    switch (mode)
    {
        case BlendMode::NORMAL:
            return pixel_over(dst, color, amount);

        case BlendMode::MULTIPLY:
        {
            // Multiply the colour channels, then mix by the colour's alpha and amount.
            uint32_t multiplied =
                pixel_make((uint8_t)div255(pixel_r(dst) * pixel_r(color)),
                           (uint8_t)div255(pixel_g(dst) * pixel_g(color)),
                           (uint8_t)div255(pixel_b(dst) * pixel_b(color)), pixel_a(dst));
            if (pixel_a(dst) == 0)
            {
                // Nothing to darken: behave like normal paint on transparency.
                return pixel_over(dst, color, amount);
            }
            int mix = div255(amount * pixel_a(color));
            int r = pixel_r(dst) + div255((pixel_r(multiplied) - pixel_r(dst)) * mix);
            int g = pixel_g(dst) + div255((pixel_g(multiplied) - pixel_g(dst)) * mix);
            int b = pixel_b(dst) + div255((pixel_b(multiplied) - pixel_b(dst)) * mix);
            return pixel_make((uint8_t)r, (uint8_t)g, (uint8_t)b, pixel_a(dst));
        }

        case BlendMode::ERASE:
        {
            int a = div255(pixel_a(dst) * (FULL - amount));
            return a == 0 ? PIXEL_TRANSPARENT : pixel_with_alpha(dst, (uint8_t)a);
        }

        case BlendMode::REPLACE:
        {
            if (amount == FULL)
            {
                return color;
            }
            // Partial coverage at a shape's edge: mix every channel, alpha included.
            int r = pixel_r(dst) + div255((pixel_r(color) - pixel_r(dst)) * amount);
            int g = pixel_g(dst) + div255((pixel_g(color) - pixel_g(dst)) * amount);
            int b = pixel_b(dst) + div255((pixel_b(color) - pixel_b(dst)) * amount);
            int a = pixel_a(dst) + div255((pixel_a(color) - pixel_a(dst)) * amount);
            return pixel_make((uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a);
        }
    }
    return dst;
}

uint32_t pixel_over(uint32_t dst, uint32_t src, int amount)
{
    int src_a = div255(pixel_a(src) * std::min(amount, FULL));
    if (src_a <= 0)
    {
        return dst;
    }
    if (src_a == FULL)
    {
        return src | 0xFF000000;
    }

    // Porter-Duff "over" in straight alpha: out_a = sa + da(1 - sa).
    int dst_a = pixel_a(dst);
    int dst_part = div255(dst_a * (FULL - src_a));
    int out_a = src_a + dst_part;
    if (out_a <= 0)
    {
        return PIXEL_TRANSPARENT;
    }

    int r = (pixel_r(src) * src_a + pixel_r(dst) * dst_part + out_a / 2) / out_a;
    int g = (pixel_g(src) * src_a + pixel_g(dst) * dst_part + out_a / 2) / out_a;
    int b = (pixel_b(src) * src_a + pixel_b(dst) * dst_part + out_a / 2) / out_a;
    return pixel_make((uint8_t)std::min(r, FULL), (uint8_t)std::min(g, FULL),
                      (uint8_t)std::min(b, FULL), (uint8_t)out_a);
}

PixelRect pixel_rect_clip(PixelRect rect, int width, int height)
{
    int left = std::max(rect.x, 0);
    int top = std::max(rect.y, 0);
    int right = std::min(rect.x + rect.width, width);
    int bottom = std::min(rect.y + rect.height, height);
    if (right <= left || bottom <= top)
    {
        return PixelRect{};
    }
    return PixelRect{ left, top, right - left, bottom - top };
}

PixelRect pixel_rect_union(PixelRect a, PixelRect b)
{
    if (pixel_rect_is_empty(a))
    {
        return b;
    }
    if (pixel_rect_is_empty(b))
    {
        return a;
    }

    int left = std::min(a.x, b.x);
    int top = std::min(a.y, b.y);
    int right = std::max(a.x + a.width, b.x + b.width);
    int bottom = std::max(a.y + a.height, b.y + b.height);
    return PixelRect{ left, top, right - left, bottom - top };
}

bool pixel_rect_is_empty(PixelRect rect)
{
    return rect.width <= 0 || rect.height <= 0;
}

void image_crop(const Image& src, PixelRect rect, Image& out)
{
    if (!image_create(out, rect.width, rect.height, PIXEL_TRANSPARENT))
    {
        return;
    }

    PixelRect inside = pixel_rect_clip(rect, src.width, src.height);
    for (int y = inside.y; y < inside.y + inside.height; y++)
    {
        const uint32_t* from = &src.pixels[(size_t)y * (size_t)src.width + (size_t)inside.x];
        uint32_t* to =
            &out.pixels[(size_t)(y - rect.y) * (size_t)out.width + (size_t)(inside.x - rect.x)];
        memcpy(to, from, (size_t)inside.width * sizeof(uint32_t));
    }
}

void image_draw_over(Image& dst, const Image& src, int x, int y)
{
    PixelRect area =
        pixel_rect_clip(PixelRect{ x, y, src.width, src.height }, dst.width, dst.height);
    for (int row = area.y; row < area.y + area.height; row++)
    {
        uint32_t* to = &dst.pixels[(size_t)row * (size_t)dst.width];
        const uint32_t* from = &src.pixels[(size_t)(row - y) * (size_t)src.width];
        for (int column = area.x; column < area.x + area.width; column++)
        {
            to[column] = pixel_over(to[column], from[column - x], FULL);
        }
    }
}

void mask_create(Mask& mask, PixelRect rect)
{
    mask.x = rect.x;
    mask.y = rect.y;
    mask.width = std::max(rect.width, 0);
    mask.height = std::max(rect.height, 0);
    mask.coverage.assign((size_t)mask.width * (size_t)mask.height, 0);
}

uint8_t mask_at(const Mask& mask, int x, int y)
{
    int mx = x - mask.x;
    int my = y - mask.y;
    if (mx < 0 || my < 0 || mx >= mask.width || my >= mask.height)
    {
        return 0;
    }
    return mask.coverage[(size_t)my * (size_t)mask.width + (size_t)mx];
}

void mask_max(Mask& dst, const Mask& src)
{
    PixelRect dst_rect = { dst.x, dst.y, dst.width, dst.height };
    PixelRect src_rect = { src.x, src.y, src.width, src.height };
    PixelRect both = pixel_rect_union(dst_rect, src_rect);
    if (both.x != dst.x || both.y != dst.y || both.width != dst.width || both.height != dst.height)
    {
        Mask grown;
        mask_create(grown, both);
        for (int y = 0; y < dst.height; y++)
        {
            for (int x = 0; x < dst.width; x++)
            {
                size_t to = (size_t)(y + dst.y - both.y) * (size_t)both.width +
                            (size_t)(x + dst.x - both.x);
                grown.coverage[to] = dst.coverage[(size_t)y * (size_t)dst.width + (size_t)x];
            }
        }
        dst = grown;
    }

    for (int y = 0; y < src.height; y++)
    {
        for (int x = 0; x < src.width; x++)
        {
            uint8_t value = src.coverage[(size_t)y * (size_t)src.width + (size_t)x];
            size_t to =
                (size_t)(y + src.y - dst.y) * (size_t)dst.width + (size_t)(x + src.x - dst.x);
            if (value > dst.coverage[to])
            {
                dst.coverage[to] = value;
            }
        }
    }
}

PixelRect mask_bounds(const Mask& mask)
{
    int left = mask.width;
    int top = mask.height;
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < mask.height; y++)
    {
        for (int x = 0; x < mask.width; x++)
        {
            if (mask.coverage[(size_t)y * (size_t)mask.width + (size_t)x] != 0)
            {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    if (right < 0)
    {
        return PixelRect{};
    }
    return PixelRect{ mask.x + left, mask.y + top, right - left + 1, bottom - top + 1 };
}

// Exact rounding of value / 255 for 0 <= value <= 255 * 255 (and small negatives).
static int div255(int value)
{
    value += 128;
    return (value + (value >> 8)) >> 8;
}
