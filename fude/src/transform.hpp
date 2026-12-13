#pragma once

#include "image.hpp"

#include <cstdint>

// Whole-image and region changes: resize, rotate, flip, canvas size, pixelate, invert.

// Scales src to width x height into out. smooth false: nearest neighbour (pixel art). smooth
// true: averages every source pixel when shrinking, bilinear when growing, in premultiplied
// alpha so transparent pixels never leak dark fringes. Returns false if the size is invalid.
bool transform_resize(const Image& src, int width, int height, bool smooth, Image& out);

// Turns src a quarter turn into out.
void transform_rotate_90(const Image& src, bool clockwise, Image& out);

void transform_rotate_180(Image& image);

void transform_flip_horizontal(Image& image);

void transform_flip_vertical(Image& image);

// A canvas width x height with src's top-left at (offset_x, offset_y) and new areas filled with
// fill. Returns false if the size is invalid.
bool transform_canvas_size(const Image& src, int width, int height, int offset_x, int offset_y,
                           uint32_t fill, Image& out);

// Replaces each block x block square in area (only where limit covers, if not null) by its
// average colour.
void transform_pixelate(Image& image, PixelRect area, int block, const Mask* limit);

// Inverts the colour (not alpha) of the pixels in area (only where limit covers, if not null).
void transform_invert(Image& image, PixelRect area, const Mask* limit);
