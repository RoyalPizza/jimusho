#pragma once

#include "image.hpp"

#include <cstdint>
#include <vector>

// Turns geometry into coverage. Every function draws into an existing mask, keeping the larger
// coverage where shapes overlap (so a stroke never gets darker where it crosses itself), and
// ignores whatever falls outside the mask's rectangle.
//
// Coordinates are image coordinates: pixel (i, j) covers the square from (i, j) to
// (i + 1, j + 1), so its centre is (i + 0.5, j + 0.5).

// Fills closed contours (non-zero winding, so a contour wound the other way inside another cuts
// a hole). smooth: exact area coverage; otherwise pixels at least half covered are full.
void raster_fill_contours(Mask& mask, const std::vector<std::vector<Point>>& contours,
                          bool smooth);

// A thick line with round ends from a to b: every point within radius of the segment.
void raster_capsule(Mask& mask, Point a, Point b, float radius, bool smooth);

// Thick lines through points (round joins), closed back to the first point if closed.
void raster_polyline(Mask& mask, const std::vector<Point>& points, float radius, bool closed,
                     bool smooth);

// The area a convex shape (points around it) covers when moved in a straight line by delta.
void raster_sweep_convex(Mask& mask, const std::vector<Point>& shape, Point delta, bool smooth);

// One-pixel line from pixel (x0, y0) to pixel (x1, y1), exactly the pixels Bresenham's
// algorithm picks.
void raster_pixel_line(Mask& mask, int x0, int y0, int x1, int y1);

// count random single-pixel dots inside the circle, adding coverage. seed advances.
void raster_spray(Mask& mask, Point center, float radius, int count, uint32_t& seed);

// Outlines as points (clockwise in screen terms), for filling or stroking.
void raster_ellipse_points(float left, float top, float right, float bottom,
                           std::vector<Point>& points);
void raster_rounded_rect_points(float left, float top, float right, float bottom, float radius,
                                std::vector<Point>& points);
void raster_bezier_points(Point p0, Point p1, Point p2, Point p3, std::vector<Point>& points);

// Smallest pixel rectangle containing all points grown by margin on every side.
PixelRect raster_bounds(const std::vector<Point>& points, float margin);

// Distance from p to the segment a-b.
float raster_segment_distance(Point p, Point a, Point b);
