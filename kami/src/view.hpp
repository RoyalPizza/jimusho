#pragma once

#include "app.hpp"
#include "theme.hpp"

// The page on screen (docs/design.md, section 6.2): paragraphs laid out when they're shown (or
// the caret needs them) and cached by version, positions of paragraphs (estimated for those not
// laid out yet), scrolling, zoom, and mapping between window points and document positions.

// Page geometry in points.
constexpr float PAGE_WIDTH_POINTS = 612.0f;  // 8.5 inches
constexpr float SIDE_MARGIN_POINTS = 90.0f;  // 1.25 inches, WordPad's
constexpr float TOP_MARGIN_POINTS = 72.0f;   // 1 inch
constexpr float PAGE_HEIGHT_POINTS = 792.0f; // 11 inches: the shortest the page is drawn
constexpr float BULLET_HANG_POINTS = 18.0f;  // text starts this far right of its bullet
constexpr float TAB_POINTS = 36.0f;          // half an inch
constexpr float MIN_ZOOM = 0.25f;
constexpr float MAX_ZOOM = 5.0f;

// Lays out what's on screen and works out every paragraph's position. Call before drawing or
// hit testing, after the document or the window changed.
void view_update(View& view, const Document& document, bool wrap_to_window, float scale);

// Releases every layout (closing, or a new document).
void view_clear(View& view);

// The page's colours: light or dark (view.dark).
const PagePalette& view_palette(const View& view);

// Releases the pictures' handles (a new document).
void view_forget_pictures(View& view);

// The list marker layout ("•", "3.") for paragraph index, made when its text changed; 0 if the
// paragraph isn't a list item. Drawn BULLET_HANG_POINTS left of the paragraph's origin.
int view_marker(View& view, const Document& document, int index);

// Where paragraph index's text layout has its top-left, in window coordinates.
void view_paragraph_origin(View& view, const Document& document, int index, float& x, float& y);

// The layout of a paragraph, laid out now if it wasn't yet.
const LayoutEntry& view_entry(View& view, const Document& document, int index);

// The document position nearest the window point (x, y).
Position view_hit(View& view, const Document& document, float x, float y);

// The caret's rectangle for a position, in window coordinates.
bool view_caret(View& view, const Document& document, Position p, float& x, float& y,
                float& height);

// Scrolls so position p is visible.
void view_scroll_to(View& view, const Document& document, Position p, float scale);

// Keeps scrolling inside the page.
void view_clamp_scroll(View& view, float scale);

// Total height of the page in pixels, margins included.
float view_page_height(const View& view, float scale);

// The paragraphs on screen: first and last index.
void view_visible(const View& view, int& first, int& last);
