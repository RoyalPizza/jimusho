#pragma once

#include "image.hpp"

// Flood fill: which pixels a bucket click at (x, y) reaches.

// Covers every pixel connected to (x, y) (left, right, up, down) whose colour is within
// tolerance (0-100 percent of the largest channel difference, alpha included) of the clicked
// pixel's. limit, if not null, keeps the fill inside it (a selection). Returns false if (x, y)
// is outside the image or outside limit.
bool fill_region(const Image& image, int x, int y, int tolerance, const Mask* limit, Mask& out);
