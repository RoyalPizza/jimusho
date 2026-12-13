#pragma once

#include <cstdint>
#include <vector>

// Pixels and coverage masks, the data every drawing module works on. No platform code.
//
// A pixel is a uint32_t 0xAARRGGBB: in memory B, G, R, A, the order Windows Imaging Component
// and Direct2D use. Alpha is straight (not premultiplied) in documents, so a nearly
// transparent pixel keeps its exact colour and a PNG round-trips unchanged.

constexpr uint32_t PIXEL_TRANSPARENT = 0x00000000;
constexpr uint32_t PIXEL_WHITE = 0xFFFFFFFF;
constexpr uint32_t PIXEL_BLACK = 0xFF000000;
constexpr uint32_t PIXEL_CYAN = 0xFF00FFFF;

struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};

// A rectangle of whole pixels. Empty when width or height is 0 or less.
struct PixelRect
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct Image
{
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels; // rows top to bottom, no padding
};

// Coverage of a shape, one byte per pixel (0 = none, 255 = full), over a rectangle of an image.
struct Mask
{
    int x = 0; // position of the mask's top-left pixel in image coordinates
    int y = 0;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> coverage;
};

// File formats Fude reads and writes.
enum class ImageFormat
{
    PNG,
    JPEG,
    BMP,
    GIF,
    TIFF,
    ICO,
};

// How a colour is mixed into existing pixels.
enum class BlendMode
{
    NORMAL,   // paint over
    MULTIPLY, // darken by the colour, like a highlighter pen
    ERASE,    // remove alpha
    REPLACE,  // set the colour, alpha included
};

// Makes image width x height filled with color. Returns false if the size is invalid or too big
// to allocate.
bool image_create(Image& image, int width, int height, uint32_t color);

uint32_t pixel_make(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
uint8_t pixel_r(uint32_t pixel);
uint8_t pixel_g(uint32_t pixel);
uint8_t pixel_b(uint32_t pixel);
uint8_t pixel_a(uint32_t pixel);
uint32_t pixel_with_alpha(uint32_t pixel, uint8_t alpha);

// Straight alpha to premultiplied and back.
uint32_t pixel_premultiply(uint32_t pixel);
uint32_t pixel_unpremultiply(uint32_t pixel);

// Mixes color into dst by amount (0-255) with the blend mode, all straight alpha.
uint32_t pixel_blend(uint32_t dst, uint32_t color, int amount, BlendMode mode);

// Puts src (straight alpha) over dst (straight alpha) with src's alpha scaled by amount.
uint32_t pixel_over(uint32_t dst, uint32_t src, int amount);

// The part of rect inside an image of width x height.
PixelRect pixel_rect_clip(PixelRect rect, int width, int height);
PixelRect pixel_rect_union(PixelRect a, PixelRect b);
bool pixel_rect_is_empty(PixelRect rect);

// Copies the rect part of src into a new image. Pixels outside src become transparent.
void image_crop(const Image& src, PixelRect rect, Image& out);

// Draws src over dst with its top-left at (x, y), alpha-blended.
void image_draw_over(Image& dst, const Image& src, int x, int y);

// Makes mask cover rect with nothing (all 0).
void mask_create(Mask& mask, PixelRect rect);

// Coverage at image position (x, y); 0 outside the mask.
uint8_t mask_at(const Mask& mask, int x, int y);

// Raises each coverage value in dst to at least the one in src, growing dst as needed.
void mask_max(Mask& dst, const Mask& src);

// Bounding rectangle of the mask's non-zero coverage. Empty if there is none.
PixelRect mask_bounds(const Mask& mask);
