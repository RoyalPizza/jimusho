#pragma once

#include "app.hpp"
#include "platform.hpp"

// The caret and selection in the document: moving, typing, deleting, the mouse in the text,
// formatting what's selected, the clipboard, find and replace (docs/design.md, sections 5
// and 6).

constexpr int AUTOSCROLL_TIMER = 1;

bool editor_has_selection(const App& app);
// The selection in document order.
void editor_selection(const App& app, Position& start, Position& end);

// Puts the caret at p; extend keeps the anchor (Shift).
void editor_move_to(App& app, Position p, bool extend);

// Keys and typed characters. Return true if used.
bool editor_key(App& app, const PlatformEvent& event);
bool editor_char(App& app, uint32_t codepoint);

// The mouse in the page area. Return true if the window needs redrawing.
bool editor_mouse_down(App& app, const PlatformEvent& event);
bool editor_mouse_move(App& app, const PlatformEvent& event);
bool editor_mouse_up(App& app, const PlatformEvent& event);
bool editor_wheel(App& app, const PlatformEvent& event);
bool editor_timer(App& app);

// Replaces the selection with text in the typing format.
void editor_insert_text(App& app, const std::string& text, bool typing);

// The character format at the caret (or the selection's start), as the format bar shows it.
CharFormat editor_current_format(const App& app);
// The paragraph format at the caret.
const ParaFormat& editor_current_paragraph(const App& app);

// Sets character format fields on the selection, or on what's typed next without one.
void editor_set_char_format(App& app, const CharFormat& value, uint32_t mask);
// Sets paragraph format fields on every paragraph the selection touches.
void editor_set_para_format(App& app, const ParaFormat& value, uint32_t mask);
void editor_indent(App& app, float delta);

void editor_select_all(App& app);
void editor_copy(App& app);
void editor_cut(App& app);
void editor_paste(App& app, bool plain);

// Find and replace with app.find's text. Return false if nothing was found.
bool editor_find(App& app, bool forward);
bool editor_replace(App& app);
int editor_replace_all(App& app);

// Keeps the caret on screen after a change.
void editor_reveal_caret(App& app);

// True if the selection is exactly one picture; at is where it is.
bool editor_selected_picture(const App& app, Position& at);

// Where the picture at `at` is drawn, in window coordinates. False if it isn't shown.
bool editor_picture_rect(App& app, Position at, Rect& rect);

// The corner handle that resizes a selected picture.
Rect editor_resize_handle(Rect picture);

bool contains_point(Rect rect, float x, float y);
