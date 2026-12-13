#pragma once

#include "app.hpp"

// Zoom and scroll, and the picture of the canvas area (docs/design.md, section 10.6): the
// visible part of the image, objects drawn in, over a checkerboard, at screen resolution.

// Sets the canvas area; the picture is rebuilt if it moved or changed size.
void view_set_area(View& view, Rect area);

// Zooms so the whole image fits (never above 100%) and centres it.
void view_fit(View& view, const Image& image);

// Sets the zoom keeping the image point under (screen_x, screen_y) where it is.
void view_zoom_at(View& view, const Image& image, float zoom, float screen_x, float screen_y);

// The next zoom step in or out from zoom.
float view_step_zoom(float zoom, bool zoom_in);

// Keeps the image in reach: centred when smaller than the area, otherwise never scrolled
// further than a margin past its edges.
void view_clamp(View& view, const Image& image, float scale);

Point view_to_image(const View& view, float screen_x, float screen_y);
void view_to_screen(const View& view, Point p, float& screen_x, float& screen_y);

// The image's rectangle in the window.
Rect view_image_rect(const View& view, const Image& image);

// Everything must be redrawn (new image, zoom, scroll).
void view_invalidate(View& view);

// Brings the picture up to date with what changed in the document. Object caches must be
// valid (app_update_caches).
void view_update(View& view, Document& document);

// The colour the user sees at image pixel (x, y), objects included.
uint32_t view_visible_pixel(const View& view, const Document& document, int x, int y);
