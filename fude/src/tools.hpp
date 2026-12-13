#pragma once

#include "app.hpp"
#include "platform.hpp"

#include <vector>

// The mouse and keys on the canvas: painting, selecting, drawing shapes and text, moving and
// resizing objects, panning (docs/design.md, section 7).

constexpr int AIRBRUSH_TIMER = 1;

// Handle positions of the selected object in window coordinates. point_handles: the handles
// are the object's own points (line ends, curve bends, corners) rather than its box.
void tools_object_handles(const App& app, std::vector<Point>& handles, bool& point_handles);

// The canvas resize handles (right edge, bottom edge, corner) in window coordinates.
void tools_canvas_handles(const App& app, Rect handles[3]);

// Scrollbar track and thumb rectangles; visible false when the image fits.
void tools_scrollbars(const App& app, Rect& horizontal_thumb, bool& horizontal_visible,
                      Rect& vertical_thumb, bool& vertical_visible);

// Mouse events over the canvas area. Each returns true if the window needs redrawing.
bool tools_mouse_down(App& app, const PlatformEvent& event);
bool tools_mouse_move(App& app, const PlatformEvent& event);
bool tools_mouse_up(App& app, const PlatformEvent& event);
bool tools_wheel(App& app, const PlatformEvent& event);

// The airbrush keeps spraying while the mouse is held still.
bool tools_timer(App& app);

// Keys for the canvas (typing into text, Escape, Enter, arrows). Returns true if used.
bool tools_key(App& app, const PlatformEvent& event);
bool tools_char(App& app, uint32_t codepoint);

// Ends whatever the mouse was doing, keeping what was drawn so far (focus lost).
void tools_end_drag(App& app);

// Finishes typing into a text object (an empty one disappears).
void tools_finish_text(App& app);

// Finishes or cancels a polygon being clicked out, and text being typed. Call before any
// command that changes the document.
void tools_finish_all(App& app);

// The mouse cursor for a window position over the canvas.
PlatformCursor tools_cursor(const App& app, float x, float y);

// The text tool's request for a text object (font, size, wrapping).
TextRequest tools_text_request(const Object& object);

// Applies the options bar's settings to the selected object, as one undo step.
void tools_apply_options(App& app);

// Recolours the selected object: slot 1 its line or text, slot 2 its fill or background.
void tools_recolor_selection(App& app, int slot, uint32_t color);
