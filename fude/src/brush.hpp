#pragma once

#include "image.hpp"

#include <cstdint>

// The free-hand painting tools. A stroke only builds coverage, one mask the size of the image;
// document.cpp mixes the colour into the pixels from that mask (docs/design.md, section 10.3).

enum class BrushKind
{
    PENCIL,
    BRUSH,
    CALLIGRAPHY,
    AIRBRUSH,
    HIGHLIGHTER,
    ERASER,
};

struct BrushSettings
{
    BrushKind kind = BrushKind::BRUSH;
    float size = 8.0f;   // diameter in image pixels
    int opacity = 100;   // percent
    bool smooth = true;  // anti-aliased edge; the pencil ignores it and is always hard
    float angle = 45.0f; // calligraphy nib, degrees clockwise from horizontal
};

struct Stroke
{
    BrushSettings settings;
    Mask mask; // covers the whole image
    Point last;
    uint32_t seed = 0x12345678;
    PixelRect dirty; // where coverage changed since stroke_take_dirty
};

// Starts a stroke at p on an image of width x height and covers the first dab.
void stroke_begin(Stroke& stroke, const BrushSettings& settings, int width, int height, Point p);

// Extends the stroke in a straight line from the last point to p.
void stroke_add_point(Stroke& stroke, Point p);

// One airbrush burst at the last point, for when the mouse is held still.
void stroke_spray(Stroke& stroke);

// The rectangle that changed since the last call, then forgets it.
PixelRect stroke_take_dirty(Stroke& stroke);

// The blend mode the brush paints with.
BlendMode brush_blend_mode(BrushKind kind);

// The brush's coverage outline at p, for drawing the cursor: radius in image pixels.
float brush_radius(const BrushSettings& settings);
