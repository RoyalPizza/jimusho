#include "tools.hpp"

#include "view.hpp"

#include <algorithm>
#include <cmath>

// At 100% scale, in window pixels.
constexpr float HANDLE_REACH = 7.0f;
constexpr float HIT_TOLERANCE = 4.0f;
constexpr float CANVAS_HANDLE_SIZE = 8.0f;
constexpr float SCROLLBAR_SIZE = 8.0f;
constexpr float SCROLLBAR_MIN_THUMB = 24.0f;
constexpr float CLOSE_POLYGON_REACH = 8.0f;
// A text box dragged wider than this wraps at its width; a click makes a growing box.
constexpr float TEXT_DRAG_MIN = 8.0f;
// The smallest shape kept when the mouse is released, in image pixels.
constexpr float MIN_SHAPE_SIZE = 1.0f;
constexpr int AIRBRUSH_INTERVAL_MS = 30;
constexpr int NUDGE = 1;
constexpr int NUDGE_FAR = 10;
constexpr float PI = 3.14159265358979f;
constexpr float SNAP_ANGLE = PI / 4.0f;

static float scale_now();
static Point event_image_point(const App& app, const PlatformEvent& event);
static bool is_painting_tool(Tool tool);
static uint32_t button_color(const App& app, MouseButton button);
static void pick_color(App& app, Point p, MouseButton button);
static int handle_at(const App& app, float x, float y, bool& point_handle);
static int canvas_handle_at(const App& app, float x, float y);
static bool start_scrollbar_drag(App& app, float x, float y);
static void start_paint(App& app, Point p, MouseButton button, bool shift);
static void start_select(App& app, Point p, bool ctrl);
static void start_move_object(App& app, int index, Point p);
static void start_resize_object(App& app, int handle, Point p);
static void start_move_point(App& app, int index, Point p);
static void start_shape(App& app, Point p, MouseButton button);
static void polygon_click(App& app, const PlatformEvent& event, Point p);
static void finish_polygon(App& app, bool keep);
static void start_text(App& app, Point p);
static void edit_text(App& app, int index, Point p);
static void update_drag(App& app, Point p, bool shift);
static void resize_box(App& app, Point p, bool shift);
static Point snap_to_pixel(Point p);
static Point constrain(Point anchor, Point p, bool square);
static void finish_drag(App& app);
static void nudge(App& app, int dx, int dy);
static void text_changed(App& app);
static size_t previous_char(const std::string& text, size_t index);
static size_t next_char(const std::string& text, size_t index);
static void append_utf8(std::string& text, size_t index, uint32_t codepoint);
static Object* selected_object(App& app);
static void object_box_array(const Object& object, float box[4]);

void tools_object_handles(const App& app, std::vector<Point>& handles, bool& point_handles)
{
    handles.clear();
    point_handles = false;
    int index = app.document.selected_object;
    if (index < 0 || index >= (int)app.document.objects.size() || app.editing_text == index)
    {
        return;
    }

    const Object& object = app.document.objects[(size_t)index];
    if (object_has_point_handles(object))
    {
        point_handles = true;
        for (const Point& point : object.points)
        {
            Point screen;
            view_to_screen(app.view, point, screen.x, screen.y);
            handles.push_back(screen);
        }
        // While a polygon is clicked out, its last point follows the mouse: no handle there.
        if (app.polygon_open && !handles.empty())
        {
            handles.pop_back();
        }
        return;
    }

    float box[4];
    object_box_array(object, box);
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    view_to_screen(app.view, Point{ box[0], box[1] }, left, top);
    view_to_screen(app.view, Point{ box[2], box[3] }, right, bottom);
    float middle_x = (left + right) * 0.5f;
    float middle_y = (top + bottom) * 0.5f;
    Point positions[8] = { { left, top },       { middle_x, top }, { right, top },
                           { right, middle_y }, { right, bottom }, { middle_x, bottom },
                           { left, bottom },    { left, middle_y } };
    handles.assign(positions, positions + 8);
}

void tools_canvas_handles(const App& app, Rect handles[3])
{
    float scale = scale_now();
    float size = CANVAS_HANDLE_SIZE * scale;
    Rect image = view_image_rect(app.view, app.document.image);
    float right = image.x + image.width;
    float bottom = image.y + image.height;
    handles[0] =
        Rect{ right + 2.0f * scale, image.y + image.height * 0.5f - size * 0.5f, size, size };
    handles[1] =
        Rect{ image.x + image.width * 0.5f - size * 0.5f, bottom + 2.0f * scale, size, size };
    handles[2] = Rect{ right + 2.0f * scale, bottom + 2.0f * scale, size, size };
}

void tools_scrollbars(const App& app, Rect& horizontal_thumb, bool& horizontal_visible,
                      Rect& vertical_thumb, bool& vertical_visible)
{
    float scale = scale_now();
    float size = SCROLLBAR_SIZE * scale;
    Rect area = app.view.area;
    Rect image = view_image_rect(app.view, app.document.image);

    horizontal_visible = image.width > area.width;
    if (horizontal_visible)
    {
        float share = area.width / image.width;
        float thumb = std::max(area.width * share, SCROLLBAR_MIN_THUMB * scale);
        float position = (area.x - image.x) / (image.width - area.width);
        position = std::clamp(position, 0.0f, 1.0f);
        horizontal_thumb = Rect{ area.x + (area.width - thumb) * position,
                                 area.y + area.height - size - 2.0f * scale, thumb, size };
    }

    vertical_visible = image.height > area.height;
    if (vertical_visible)
    {
        float share = area.height / image.height;
        float thumb = std::max(area.height * share, SCROLLBAR_MIN_THUMB * scale);
        float position = (area.y - image.y) / (image.height - area.height);
        position = std::clamp(position, 0.0f, 1.0f);
        vertical_thumb = Rect{ area.x + area.width - size - 2.0f * scale,
                               area.y + (area.height - thumb) * position, size, thumb };
    }
}

bool tools_mouse_down(App& app, const PlatformEvent& event)
{
    Document& document = app.document;
    Point p = event_image_point(app, event);
    app.mouse = p;

    if (app.drag.kind != DragKind::NONE)
    {
        return false;
    }

    if (app.polygon_open)
    {
        polygon_click(app, event, p);
        return true;
    }

    // Typing into a text object: a click elsewhere finishes it; a click inside moves the caret.
    if (app.editing_text >= 0)
    {
        const Object& text = document.objects[(size_t)app.editing_text];
        if (object_hit(text, p, HIT_TOLERANCE * scale_now() / app.view.zoom))
        {
            float box[4];
            object_box_array(text, box);
            app.caret = platform_text_hit(tools_text_request(text), p.x - box[0], p.y - box[1]);
            return true;
        }
        tools_finish_text(app);
        return true;
    }

    if (event.button == MouseButton::MIDDLE || app.space_down)
    {
        app.drag = Drag{};
        app.drag.kind = DragKind::PAN;
        app.drag.screen_x = event.x;
        app.drag.screen_y = event.y;
        app.drag.start_offset_x = app.view.offset_x;
        app.drag.start_offset_y = app.view.offset_y;
        return false;
    }

    if (start_scrollbar_drag(app, event.x, event.y))
    {
        return true;
    }

    int canvas_handle = canvas_handle_at(app, event.x, event.y);
    if (canvas_handle >= 0 && event.button == MouseButton::LEFT)
    {
        app.drag = Drag{};
        app.drag.kind = DragKind::CANVAS_RESIZE;
        app.drag.handle = canvas_handle;
        app.drag.start = p;
        app.drag.last = p;
        return true;
    }

    if (event.alt && is_painting_tool(app.tool))
    {
        pick_color(app, p, event.button);
        return true;
    }

    // A double-click on a text object edits it, whatever the tool.
    int under = document_object_at(document, p, HIT_TOLERANCE * scale_now() / app.view.zoom);
    if (event.clicks == 2 && under >= 0 &&
        document.objects[(size_t)under].kind == ObjectKind::TEXT)
    {
        edit_text(app, under, p);
        return true;
    }

    bool point_handle = false;
    int handle = handle_at(app, event.x, event.y, point_handle);
    if (handle >= 0 && event.button == MouseButton::LEFT)
    {
        if (point_handle)
        {
            start_move_point(app, handle, p);
        }
        else
        {
            start_resize_object(app, handle, p);
        }
        return true;
    }

    switch (app.tool)
    {
        case Tool::SELECT:
            if (event.button == MouseButton::LEFT)
            {
                start_select(app, p, event.ctrl);
            }
            return true;

        case Tool::PENCIL:
        case Tool::BRUSH:
        case Tool::CALLIGRAPHY:
        case Tool::AIRBRUSH:
        case Tool::HIGHLIGHTER:
        case Tool::ERASER:
            start_paint(app, p, event.button, event.shift);
            return true;

        case Tool::FILL:
            // A fill mask over the whole image, and undo for what it covers.
            if (app_enough_memory(app, (uint64_t)document.image.width * document.image.height * 5))
            {
                document_fill(document, (int)std::floor(p.x), (int)std::floor(p.y),
                              button_color(app, event.button), app.fill_tolerance);
            }
            return true;

        case Tool::PICKER:
            pick_color(app, p, event.button);
            app_select_tool(app, app.previous_tool);
            return true;

        case Tool::TEXT:
            if (under >= 0 && document.objects[(size_t)under].kind == ObjectKind::TEXT)
            {
                edit_text(app, under, p);
            }
            else
            {
                start_text(app, p);
            }
            return true;

        case Tool::SHAPE:
            if (app.shape == ShapeKind::POLYGON)
            {
                polygon_click(app, event, p);
            }
            else
            {
                start_shape(app, p, event.button);
            }
            return true;
    }
    return false;
}

bool tools_mouse_move(App& app, const PlatformEvent& event)
{
    Point p = event_image_point(app, event);
    Point previous = app.mouse;
    app.mouse = p;

    if (app.polygon_open)
    {
        Object& polygon = app.document.objects[(size_t)app.document.selected_object];
        PixelRect old_bounds = object_pixel_bounds(polygon);
        Point anchor = polygon.points[polygon.points.size() - 2];
        polygon.points.back() = snap_to_pixel(event.shift ? constrain(anchor, p, false) : p);
        polygon.cache_valid = false;
        document_object_changed(app.document, app.document.selected_object, old_bounds);
        return true;
    }

    switch (app.drag.kind)
    {
        case DragKind::NONE:
            // The brush outline follows the mouse.
            return is_painting_tool(app.tool) || previous.x != p.x || previous.y != p.y;

        case DragKind::PAN:
            app.view.offset_x = app.drag.start_offset_x + (event.x - app.drag.screen_x);
            app.view.offset_y = app.drag.start_offset_y + (event.y - app.drag.screen_y);
            view_clamp(app.view, app.document.image, scale_now());
            view_invalidate(app.view);
            return true;

        case DragKind::SCROLL_HORIZONTAL:
        case DragKind::SCROLL_VERTICAL:
        {
            // Moving the thumb by the whole track scrolls by the whole image.
            Rect image = view_image_rect(app.view, app.document.image);
            Rect area = app.view.area;
            if (app.drag.kind == DragKind::SCROLL_HORIZONTAL)
            {
                float ratio = image.width / area.width;
                app.view.offset_x =
                    app.drag.start_offset_x - (event.x - app.drag.screen_x) * ratio;
            }
            else
            {
                float ratio = image.height / area.height;
                app.view.offset_y =
                    app.drag.start_offset_y - (event.y - app.drag.screen_y) * ratio;
            }
            view_clamp(app.view, app.document.image, scale_now());
            view_invalidate(app.view);
            return true;
        }

        case DragKind::PAINT:
        case DragKind::SELECT_RECT:
        case DragKind::SELECT_LASSO:
        case DragKind::MOVE_SELECTION:
        case DragKind::MOVE_OBJECT:
        case DragKind::RESIZE_OBJECT:
        case DragKind::MOVE_POINT:
        case DragKind::DRAW_SHAPE:
        case DragKind::DRAW_TEXT_BOX:
        case DragKind::CANVAS_RESIZE:
            update_drag(app, p, event.shift);
            return true;
    }
    return false;
}

bool tools_mouse_up(App& app, const PlatformEvent& event)
{
    if (app.drag.kind == DragKind::NONE)
    {
        return false;
    }
    if (event.button != app.drag.button && app.drag.kind != DragKind::PAN)
    {
        return false;
    }
    if (app.drag.kind == DragKind::PAN && event.button != MouseButton::MIDDLE &&
        event.button != app.drag.button)
    {
        return false;
    }

    Point p = event_image_point(app, event);
    if (app.drag.kind != DragKind::PAN && app.drag.kind != DragKind::SCROLL_HORIZONTAL &&
        app.drag.kind != DragKind::SCROLL_VERTICAL)
    {
        update_drag(app, p, event.shift);
    }
    finish_drag(app);
    return true;
}

bool tools_wheel(App& app, const PlatformEvent& event)
{
    const Image& image = app.document.image;
    if (event.ctrl)
    {
        float zoom = app.view.zoom;
        int steps = (int)std::lround(std::fabs(event.wheel));
        for (int i = 0; i < std::max(steps, 1); i++)
        {
            zoom = view_step_zoom(zoom, event.wheel > 0.0f);
        }
        view_zoom_at(app.view, image, zoom, event.x, event.y);
        return true;
    }

    float distance = event.wheel * 60.0f * scale_now();
    if (event.shift || event.wheel_horizontal)
    {
        app.view.offset_x += event.wheel_horizontal ? -distance : distance;
    }
    else
    {
        app.view.offset_y += distance;
    }
    view_clamp(app.view, image, scale_now());
    view_invalidate(app.view);
    return true;
}

bool tools_timer(App& app)
{
    if (app.drag.kind != DragKind::PAINT || app.drag.stroke.settings.kind != BrushKind::AIRBRUSH)
    {
        return false;
    }
    stroke_spray(app.drag.stroke);
    document_apply_stroke(app.document, app.drag.stroke, stroke_take_dirty(app.drag.stroke),
                          app.drag.color, false, 0);
    return true;
}

bool tools_key(App& app, const PlatformEvent& event)
{
    Document& document = app.document;

    if (app.editing_text >= 0)
    {
        Object& text = document.objects[(size_t)app.editing_text];
        switch (event.key)
        {
            case PlatformKey::ESCAPE:
                tools_finish_text(app);
                return true;
            case PlatformKey::ENTER:
                text.text.insert(app.caret, "\n");
                app.caret++;
                text_changed(app);
                return true;
            case PlatformKey::BACKSPACE:
                if (app.caret > 0)
                {
                    size_t start = previous_char(text.text, app.caret);
                    text.text.erase(start, app.caret - start);
                    app.caret = start;
                    text_changed(app);
                }
                return true;
            case PlatformKey::DELETE_KEY:
                if (app.caret < text.text.size())
                {
                    size_t end = next_char(text.text, app.caret);
                    text.text.erase(app.caret, end - app.caret);
                    text_changed(app);
                }
                return true;
            case PlatformKey::LEFT:
                app.caret = previous_char(text.text, app.caret);
                return true;
            case PlatformKey::RIGHT:
                app.caret = next_char(text.text, app.caret);
                return true;
            case PlatformKey::HOME:
                while (app.caret > 0 && text.text[app.caret - 1] != '\n')
                {
                    app.caret--;
                }
                return true;
            case PlatformKey::END:
                while (app.caret < text.text.size() && text.text[app.caret] != '\n')
                {
                    app.caret++;
                }
                return true;
            case PlatformKey::LETTER:
                if (event.ctrl &&
                    (event.letter == 'B' || event.letter == 'I' || event.letter == 'U'))
                {
                    bool& flag = event.letter == 'B'   ? text.style.bold
                                 : event.letter == 'I' ? text.style.italic
                                                       : text.style.underline;
                    flag = !flag;
                    app.text_style = text.style;
                    text_changed(app);
                    return true;
                }
                // Plain letters arrive as characters; other shortcuts finish typing first.
                return !event.ctrl && !event.alt;
            case PlatformKey::DIGIT:
            case PlatformKey::SPACE:
            case PlatformKey::PLUS:
            case PlatformKey::MINUS:
            case PlatformKey::LEFT_BRACKET:
            case PlatformKey::RIGHT_BRACKET:
            case PlatformKey::TAB:
                return !event.ctrl && !event.alt;
            case PlatformKey::OTHER:
            case PlatformKey::UP:
            case PlatformKey::DOWN:
            case PlatformKey::PAGE_UP:
            case PlatformKey::PAGE_DOWN:
            case PlatformKey::F4:
            case PlatformKey::F11:
            case PlatformKey::F12:
            case PlatformKey::ALT:
                return false;
        }
        return false;
    }

    if (app.polygon_open)
    {
        if (event.key == PlatformKey::ENTER)
        {
            finish_polygon(app, true);
            return true;
        }
        if (event.key == PlatformKey::ESCAPE)
        {
            finish_polygon(app, false);
            return true;
        }
    }

    if (app.drag.kind != DragKind::NONE && event.key == PlatformKey::ESCAPE)
    {
        if (document.step_open)
        {
            document_cancel_step(document);
        }
        platform_stop_timer(AIRBRUSH_TIMER);
        app.drag = Drag{};
        return true;
    }

    switch (event.key)
    {
        case PlatformKey::ESCAPE:
            if (document.selected_object >= 0)
            {
                PixelRect bounds =
                    object_pixel_bounds(document.objects[(size_t)document.selected_object]);
                document.selected_object = -1;
                document_mark_dirty(document, bounds);
                return true;
            }
            if (document.selection.active)
            {
                document_clear_selection(document);
                return true;
            }
            return false;

        case PlatformKey::LEFT:
            nudge(app, event.shift ? -NUDGE_FAR : -NUDGE, 0);
            return true;
        case PlatformKey::RIGHT:
            nudge(app, event.shift ? NUDGE_FAR : NUDGE, 0);
            return true;
        case PlatformKey::UP:
            nudge(app, 0, event.shift ? -NUDGE_FAR : -NUDGE);
            return true;
        case PlatformKey::DOWN:
            nudge(app, 0, event.shift ? NUDGE_FAR : NUDGE);
            return true;

        case PlatformKey::TAB:
        {
            int count = (int)document.objects.size();
            if (count == 0)
            {
                return true;
            }
            int index = document.selected_object;
            index = event.shift ? (index <= 0 ? count - 1 : index - 1) : (index + 1) % count;
            document.selected_object = index;
            document_clear_selection(document);
            document_mark_all_dirty(document);
            return true;
        }

        case PlatformKey::OTHER:
        case PlatformKey::ENTER:
        case PlatformKey::BACKSPACE:
        case PlatformKey::DELETE_KEY:
        case PlatformKey::SPACE:
        case PlatformKey::HOME:
        case PlatformKey::END:
        case PlatformKey::PAGE_UP:
        case PlatformKey::PAGE_DOWN:
        case PlatformKey::PLUS:
        case PlatformKey::MINUS:
        case PlatformKey::LEFT_BRACKET:
        case PlatformKey::RIGHT_BRACKET:
        case PlatformKey::F4:
        case PlatformKey::F11:
        case PlatformKey::F12:
        case PlatformKey::ALT:
        case PlatformKey::LETTER:
        case PlatformKey::DIGIT:
            return false;
    }
    return false;
}

bool tools_char(App& app, uint32_t codepoint)
{
    if (app.editing_text < 0)
    {
        return false;
    }
    Object& text = app.document.objects[(size_t)app.editing_text];
    size_t before = text.text.size();
    append_utf8(text.text, app.caret, codepoint);
    app.caret += text.text.size() - before;
    text_changed(app);
    return true;
}

void tools_end_drag(App& app)
{
    if (app.drag.kind != DragKind::NONE)
    {
        finish_drag(app);
    }
}

void tools_finish_text(App& app)
{
    if (app.editing_text < 0)
    {
        return;
    }

    Document& document = app.document;
    int index = app.editing_text;
    app.editing_text = -1;
    // Escape while the box is still being dragged out ends the drag too.
    if (app.drag.kind == DragKind::DRAW_TEXT_BOX)
    {
        app.drag = Drag{};
    }
    Object& text = document.objects[(size_t)index];
    if (text.text.empty())
    {
        // Nothing typed: the box goes away as if it was never made.
        document_mark_dirty(document, object_pixel_bounds(text));
        document_cancel_step(document);
        return;
    }
    document_mark_dirty(document, object_pixel_bounds(text));
    document_end_step(document);
    document.selected_object = index;
}

void tools_finish_all(App& app)
{
    if (app.polygon_open)
    {
        finish_polygon(app, true);
    }
    tools_finish_text(app);
    tools_end_drag(app);
}

PlatformCursor tools_cursor(const App& app, float x, float y)
{
    if (app.drag.kind == DragKind::PAN || app.space_down)
    {
        return PlatformCursor::MOVE;
    }

    bool point_handle = false;
    int handle = handle_at(app, x, y, point_handle);
    if (handle >= 0)
    {
        if (point_handle)
        {
            return PlatformCursor::HAND;
        }
        constexpr PlatformCursor HANDLE_CURSORS[8] = {
            PlatformCursor::SIZE_NWSE, PlatformCursor::SIZE_NS,   PlatformCursor::SIZE_NESW,
            PlatformCursor::SIZE_WE,   PlatformCursor::SIZE_NWSE, PlatformCursor::SIZE_NS,
            PlatformCursor::SIZE_NESW, PlatformCursor::SIZE_WE,
        };
        return HANDLE_CURSORS[handle];
    }

    int canvas_handle = canvas_handle_at(app, x, y);
    if (canvas_handle == 0)
    {
        return PlatformCursor::SIZE_WE;
    }
    if (canvas_handle == 1)
    {
        return PlatformCursor::SIZE_NS;
    }
    if (canvas_handle == 2)
    {
        return PlatformCursor::SIZE_NWSE;
    }

    Point p = view_to_image(app.view, x, y);
    float tolerance = HIT_TOLERANCE * scale_now() / app.view.zoom;
    switch (app.tool)
    {
        case Tool::SELECT:
        {
            int under = document_object_at(app.document, p, tolerance);
            bool in_selection = app.document.selection.active &&
                                mask_at(app.document.selection.mask, (int)std::floor(p.x),
                                        (int)std::floor(p.y)) != 0;
            return under >= 0 || in_selection ? PlatformCursor::MOVE : PlatformCursor::CROSS;
        }

        case Tool::PENCIL:
        case Tool::BRUSH:
        case Tool::CALLIGRAPHY:
        case Tool::AIRBRUSH:
        case Tool::HIGHLIGHTER:
        case Tool::ERASER:
            // The brush outline is drawn instead, when it's big enough to see.
            return PlatformCursor::NONE;

        case Tool::FILL:
        case Tool::PICKER:
        case Tool::SHAPE:
            return PlatformCursor::CROSS;

        case Tool::TEXT:
            return PlatformCursor::TEXT;
    }
    return PlatformCursor::ARROW;
}

TextRequest tools_text_request(const Object& object)
{
    TextRequest request;
    request.text = object.text;
    request.font = object.style.font;
    request.size = object.style.size;
    request.bold = object.style.bold;
    request.italic = object.style.italic;
    request.underline = object.style.underline;
    request.strikethrough = object.style.strikethrough;
    request.smooth = object.smooth;
    if (!object.auto_width && object.points.size() >= 2)
    {
        request.wrap_width = std::max(1.0f, std::fabs(object.points[1].x - object.points[0].x));
    }
    return request;
}

void tools_apply_options(App& app)
{
    Object* object = selected_object(app);
    if (object == nullptr)
    {
        return;
    }

    Document& document = app.document;
    PixelRect old_bounds = object_pixel_bounds(*object);
    // Typing text or clicking out a polygon keeps a step open: change the object inside it.
    bool editing = document.step_open;
    if (!editing)
    {
        document_begin_step(document);
        document_save_objects(document);
    }
    object = selected_object(app);

    switch (object->kind)
    {
        case ObjectKind::SHAPE:
        {
            object->line_width = app.shape_width;
            object->outline = app.shape_outline;
            object->fill = app.shape_fill;
            object->smooth = app.shape_smooth;
            // A box shape can become another box shape; lines and polygons keep their kind.
            bool box_now = !object_has_point_handles(*object);
            Object probe;
            probe.kind = ObjectKind::SHAPE;
            probe.shape = app.shape;
            if (box_now && !object_has_point_handles(probe))
            {
                object->shape = app.shape;
            }
            break;
        }
        case ObjectKind::TEXT:
            object->style = app.text_style;
            object->background = app.text_background;
            object->smooth = app.text_smooth;
            break;
        case ObjectKind::IMAGE:
            break;
    }
    object->cache_valid = false;

    if (!editing)
    {
        document_end_step(document);
    }
    document_object_changed(document, document.selected_object, old_bounds);
}

void tools_recolor_selection(App& app, int slot, uint32_t color)
{
    Object* object = selected_object(app);
    if (object == nullptr || object->kind == ObjectKind::IMAGE)
    {
        return;
    }

    Document& document = app.document;
    PixelRect old_bounds = object_pixel_bounds(*object);
    // Typing text or clicking out a polygon keeps a step open: change the object inside it.
    bool editing = document.step_open;
    if (!editing)
    {
        document_begin_step(document);
        document_save_objects(document);
    }
    object = selected_object(app);
    if (slot == 1)
    {
        object->color = color;
    }
    else
    {
        object->fill_color = color;
        if (object->kind == ObjectKind::SHAPE)
        {
            object->fill = true;
        }
    }
    object->cache_valid = false;
    if (!editing)
    {
        document_end_step(document);
    }
    document_object_changed(document, document.selected_object, old_bounds);
}

static float scale_now()
{
    return platform_window_scale();
}

static Point event_image_point(const App& app, const PlatformEvent& event)
{
    return view_to_image(app.view, event.x, event.y);
}

static bool is_painting_tool(Tool tool)
{
    switch (tool)
    {
        case Tool::PENCIL:
        case Tool::BRUSH:
        case Tool::CALLIGRAPHY:
        case Tool::AIRBRUSH:
        case Tool::HIGHLIGHTER:
        case Tool::ERASER:
        case Tool::FILL:
        case Tool::SHAPE:
        case Tool::TEXT:
            return true;
        case Tool::SELECT:
        case Tool::PICKER:
            return false;
    }
    return false;
}

static uint32_t button_color(const App& app, MouseButton button)
{
    return button == MouseButton::RIGHT ? app.color2 : app.color1;
}

static void pick_color(App& app, Point p, MouseButton button)
{
    int x = (int)std::floor(p.x);
    int y = (int)std::floor(p.y);
    const Image& image = app.document.image;
    if (x < 0 || y < 0 || x >= image.width || y >= image.height)
    {
        return;
    }
    uint32_t color = view_visible_pixel(app.view, app.document, x, y);
    app_set_color(app, button == MouseButton::RIGHT ? 2 : 1, color);
}

static int handle_at(const App& app, float x, float y, bool& point_handle)
{
    std::vector<Point> handles;
    tools_object_handles(app, handles, point_handle);
    float reach = HANDLE_REACH * scale_now();
    for (int i = (int)handles.size() - 1; i >= 0; i--)
    {
        if (std::fabs(handles[(size_t)i].x - x) <= reach &&
            std::fabs(handles[(size_t)i].y - y) <= reach)
        {
            return i;
        }
    }
    return -1;
}

static int canvas_handle_at(const App& app, float x, float y)
{
    Rect handles[3];
    tools_canvas_handles(app, handles);
    float grow = 3.0f * scale_now();
    for (int i = 2; i >= 0; i--)
    {
        const Rect& rect = handles[i];
        if (x >= rect.x - grow && x <= rect.x + rect.width + grow && y >= rect.y - grow &&
            y <= rect.y + rect.height + grow)
        {
            return i;
        }
    }
    return -1;
}

static bool start_scrollbar_drag(App& app, float x, float y)
{
    Rect horizontal;
    Rect vertical;
    bool has_horizontal = false;
    bool has_vertical = false;
    tools_scrollbars(app, horizontal, has_horizontal, vertical, has_vertical);
    DragKind kind = DragKind::NONE;
    if (has_horizontal && x >= horizontal.x && x <= horizontal.x + horizontal.width &&
        y >= horizontal.y && y <= horizontal.y + horizontal.height)
    {
        kind = DragKind::SCROLL_HORIZONTAL;
    }
    if (has_vertical && x >= vertical.x && x <= vertical.x + vertical.width && y >= vertical.y &&
        y <= vertical.y + vertical.height)
    {
        kind = DragKind::SCROLL_VERTICAL;
    }
    if (kind == DragKind::NONE)
    {
        return false;
    }

    app.drag = Drag{};
    app.drag.kind = kind;
    app.drag.screen_x = x;
    app.drag.screen_y = y;
    app.drag.start_offset_x = app.view.offset_x;
    app.drag.start_offset_y = app.view.offset_y;
    return true;
}

static void start_paint(App& app, Point p, MouseButton button, bool shift)
{
    BrushSettings* settings = app_brush_settings(app, app.tool);
    if (settings == nullptr)
    {
        return;
    }
    // The stroke's coverage mask covers the whole image, one byte a pixel, plus undo.
    const Image& image = app.document.image;
    if (!app_enough_memory(app, (uint64_t)image.width * image.height * 2))
    {
        return;
    }

    Document& document = app.document;
    app.drag = Drag{};
    app.drag.kind = DragKind::PAINT;
    app.drag.button = button;
    app.drag.start = p;
    app.drag.last = p;
    app.drag.color = button_color(app, button);
    // Right-dragging the eraser erases only colour 1 (Paint's colour eraser).
    if (app.tool == Tool::ERASER && button == MouseButton::RIGHT)
    {
        app.drag.match_only = true;
        app.drag.color = 0;
    }

    document_begin_step(document);
    Point first = shift && app.has_last_paint ? app.last_paint : p;
    stroke_begin(app.drag.stroke, *settings, document.image.width, document.image.height, first);
    if (first.x != p.x || first.y != p.y)
    {
        stroke_add_point(app.drag.stroke, p);
    }
    document_apply_stroke(document, app.drag.stroke, stroke_take_dirty(app.drag.stroke),
                          app.drag.color, app.drag.match_only, app.color1);

    if (app.tool == Tool::AIRBRUSH)
    {
        platform_start_timer(AIRBRUSH_TIMER, AIRBRUSH_INTERVAL_MS);
    }
}

static void start_select(App& app, Point p, bool ctrl)
{
    Document& document = app.document;
    float tolerance = HIT_TOLERANCE * scale_now() / app.view.zoom;

    // Dragging inside the pixel selection lifts it into an object and moves that.
    int px = (int)std::floor(p.x);
    int py = (int)std::floor(p.y);
    if (document.selection.active && mask_at(document.selection.mask, px, py) != 0)
    {
        app.drag = Drag{};
        app.drag.kind = DragKind::MOVE_SELECTION;
        app.drag.start = p;
        app.drag.last = p;
        app.drag.copy = ctrl;
        return;
    }

    int under = document_object_at(document, p, tolerance);
    if (under >= 0)
    {
        document_clear_selection(document);
        document.selected_object = under;
        document_mark_dirty(document, object_pixel_bounds(document.objects[(size_t)under]));
        start_move_object(app, under, p);
        return;
    }

    if (document.selected_object >= 0)
    {
        document_mark_dirty(
            document, object_pixel_bounds(document.objects[(size_t)document.selected_object]));
        document.selected_object = -1;
    }
    document_clear_selection(document);
    app.drag = Drag{};
    app.drag.kind = app.lasso ? DragKind::SELECT_LASSO : DragKind::SELECT_RECT;
    app.drag.start = p;
    app.drag.last = p;
    app.drag.lasso.push_back(p);
}

static void start_move_object(App& app, int index, Point p)
{
    Document& document = app.document;
    if (index < 0 || index >= (int)document.objects.size())
    {
        return;
    }

    app.drag = Drag{};
    app.drag.kind = DragKind::MOVE_OBJECT;
    app.drag.start = p;
    app.drag.last = p;
    app.drag.handle = index;
    document_begin_step(document);
    document_save_objects(document);
}

static void start_resize_object(App& app, int handle, Point p)
{
    Document& document = app.document;
    const Object& object = document.objects[(size_t)document.selected_object];
    app.drag = Drag{};
    app.drag.kind = DragKind::RESIZE_OBJECT;
    app.drag.start = p;
    app.drag.last = p;
    app.drag.handle = handle;
    object_box_array(object, app.drag.box);
    app.drag.start_points = object.points;
    document_begin_step(document);
    document_save_objects(document);
}

static void start_move_point(App& app, int index, Point p)
{
    Document& document = app.document;
    app.drag = Drag{};
    app.drag.kind = DragKind::MOVE_POINT;
    app.drag.start = p;
    app.drag.last = p;
    app.drag.handle = index;
    document_begin_step(document);
    document_save_objects(document);
}

static void start_shape(App& app, Point p, MouseButton button)
{
    Document& document = app.document;
    Point start = snap_to_pixel(p);

    Object object;
    object.kind = ObjectKind::SHAPE;
    object.shape = app.shape;
    // Right button swaps the colours, as in Paint.
    object.color = button == MouseButton::RIGHT ? app.color2 : app.color1;
    object.fill_color = button == MouseButton::RIGHT ? app.color1 : app.color2;
    object.outline = app.shape_outline || !app.shape_fill;
    object.fill = app.shape_fill;
    object.line_width = app.shape_width;
    object.smooth = app.shape_smooth;
    int point_count = app.shape == ShapeKind::CURVE ? 4 : 2;
    object.points.assign((size_t)point_count, start);

    if (document.selected_object >= 0)
    {
        document_mark_dirty(
            document, object_pixel_bounds(document.objects[(size_t)document.selected_object]));
    }
    document_clear_selection(document);
    document_begin_step(document);
    document_save_objects(document);
    document.objects.push_back(object);
    document.selected_object = (int)document.objects.size() - 1;

    app.drag = Drag{};
    app.drag.kind = DragKind::DRAW_SHAPE;
    app.drag.button = button;
    app.drag.start = start;
    app.drag.last = start;
}

static void polygon_click(App& app, const PlatformEvent& event, Point p)
{
    Document& document = app.document;
    Point point = snap_to_pixel(p);

    if (!app.polygon_open)
    {
        Object object;
        object.kind = ObjectKind::SHAPE;
        object.shape = ShapeKind::POLYGON;
        object.color = event.button == MouseButton::RIGHT ? app.color2 : app.color1;
        object.fill_color = event.button == MouseButton::RIGHT ? app.color1 : app.color2;
        object.outline = app.shape_outline || !app.shape_fill;
        object.fill = app.shape_fill;
        object.line_width = app.shape_width;
        object.smooth = app.shape_smooth;
        object.points = { point, point };

        document_clear_selection(document);
        document_begin_step(document);
        document_save_objects(document);
        document.objects.push_back(object);
        document.selected_object = (int)document.objects.size() - 1;
        app.polygon_open = true;
        return;
    }

    Object& polygon = document.objects[(size_t)document.selected_object];
    float sx = 0.0f;
    float sy = 0.0f;
    view_to_screen(app.view, polygon.points[0], sx, sy);
    bool near_first = std::hypot(sx - event.x, sy - event.y) <= CLOSE_POLYGON_REACH * scale_now();
    if (event.clicks == 2 || (near_first && polygon.points.size() > 3))
    {
        finish_polygon(app, true);
        return;
    }
    polygon.points.back() =
        event.shift ? snap_to_pixel(constrain(polygon.points[polygon.points.size() - 2], p, false))
                    : point;
    polygon.points.push_back(polygon.points.back());
    polygon.cache_valid = false;
}

static void finish_polygon(App& app, bool keep)
{
    Document& document = app.document;
    app.polygon_open = false;
    Object& polygon = document.objects[(size_t)document.selected_object];
    document_mark_dirty(document, object_pixel_bounds(polygon));

    // The last point was following the mouse.
    polygon.points.pop_back();
    while (polygon.points.size() >= 2 &&
           polygon.points.back().x == polygon.points[polygon.points.size() - 2].x &&
           polygon.points.back().y == polygon.points[polygon.points.size() - 2].y)
    {
        polygon.points.pop_back();
    }
    polygon.cache_valid = false;

    if (!keep || polygon.points.size() < 3)
    {
        document_cancel_step(document);
        return;
    }
    int index = document.selected_object;
    document_end_step(document);
    document.selected_object = index;
}

static void start_text(App& app, Point p)
{
    Document& document = app.document;
    Point start = Point{ std::floor(p.x), std::floor(p.y) };

    Object object;
    object.kind = ObjectKind::TEXT;
    object.color = app.color1;
    object.fill_color = app.color2;
    object.style = app.text_style;
    object.background = app.text_background;
    object.smooth = app.text_smooth;
    object.auto_width = true;
    object.points = { start, Point{ start.x + 1.0f, start.y + app.text_style.size } };

    if (document.selected_object >= 0)
    {
        document_mark_dirty(
            document, object_pixel_bounds(document.objects[(size_t)document.selected_object]));
    }
    document_clear_selection(document);
    document_begin_step(document);
    document_save_objects(document);
    document.objects.push_back(object);
    int index = (int)document.objects.size() - 1;
    document.selected_object = index;
    app.editing_text = index;
    app.caret = 0;

    app.drag = Drag{};
    app.drag.kind = DragKind::DRAW_TEXT_BOX;
    app.drag.start = start;
    app.drag.last = start;
}

static void edit_text(App& app, int index, Point p)
{
    Document& document = app.document;
    app_select_tool(app, Tool::TEXT);
    document_clear_selection(document);
    document_begin_step(document);
    document_save_objects(document);
    document.selected_object = index;
    app.editing_text = index;

    const Object& text = document.objects[(size_t)index];
    float box[4];
    object_box_array(text, box);
    app.caret = platform_text_hit(tools_text_request(text), p.x - box[0], p.y - box[1]);
    app.text_style = text.style;
    app.text_background = text.background;
    app.text_smooth = text.smooth;
    document_mark_dirty(document, object_pixel_bounds(text));
}

static void update_drag(App& app, Point p, bool shift)
{
    Document& document = app.document;
    Drag& drag = app.drag;
    Point previous = drag.last;
    drag.last = p;

    // A drag on an object that's gone (undone, cancelled) just stops.
    bool on_selected = drag.kind == DragKind::RESIZE_OBJECT || drag.kind == DragKind::MOVE_POINT ||
                       drag.kind == DragKind::DRAW_SHAPE || drag.kind == DragKind::DRAW_TEXT_BOX;
    int count = (int)document.objects.size();
    bool missing =
        (on_selected && (document.selected_object < 0 || document.selected_object >= count)) ||
        (drag.kind == DragKind::MOVE_OBJECT && (drag.handle < 0 || drag.handle >= count));
    if (missing)
    {
        drag = Drag{};
        return;
    }

    switch (drag.kind)
    {
        case DragKind::PAINT:
            stroke_add_point(drag.stroke, p);
            document_apply_stroke(document, drag.stroke, stroke_take_dirty(drag.stroke),
                                  drag.color, drag.match_only, app.color1);
            drag.changed = true;
            return;

        case DragKind::SELECT_RECT:
        case DragKind::CANVAS_RESIZE:
            drag.changed = true;
            return;

        case DragKind::SELECT_LASSO:
            if (previous.x != p.x || previous.y != p.y)
            {
                drag.lasso.push_back(p);
            }
            drag.changed = true;
            return;

        case DragKind::MOVE_SELECTION:
        {
            if (std::round(p.x - drag.start.x) == 0.0f && std::round(p.y - drag.start.y) == 0.0f)
            {
                return;
            }
            // Moving for real: lift the pixels into an object, then move that.
            Point start = drag.start;
            document_lift_selection(document, drag.copy);
            start_move_object(app, document.selected_object, start);
            update_drag(app, p, shift);
            return;
        }

        case DragKind::MOVE_OBJECT:
        {
            // Whole pixels only, so moved pictures stay sharp.
            float dx = std::round(p.x - drag.start.x) - drag.moved.x;
            float dy = std::round(p.y - drag.start.y) - drag.moved.y;
            if (dx == 0.0f && dy == 0.0f)
            {
                return;
            }
            Object& object = document.objects[(size_t)drag.handle];
            PixelRect old_bounds = object_pixel_bounds(object);
            object_move(object, dx, dy);
            drag.moved.x += dx;
            drag.moved.y += dy;
            drag.changed = true;
            document_object_changed(document, drag.handle, old_bounds);
            return;
        }

        case DragKind::RESIZE_OBJECT:
            resize_box(app, p, shift);
            drag.changed = true;
            return;

        case DragKind::MOVE_POINT:
        {
            Object& object = document.objects[(size_t)document.selected_object];
            PixelRect old_bounds = object_pixel_bounds(object);
            Point target = p;
            if (shift && object.points.size() >= 2)
            {
                size_t neighbour = drag.handle == 0 ? 1 : (size_t)drag.handle - 1;
                target = constrain(object.points[neighbour], p, false);
            }
            object.points[(size_t)drag.handle] = snap_to_pixel(target);
            object.cache_valid = false;
            drag.changed = true;
            document_object_changed(document, document.selected_object, old_bounds);
            return;
        }

        case DragKind::DRAW_SHAPE:
        {
            Object& object = document.objects[(size_t)document.selected_object];
            PixelRect old_bounds = object_pixel_bounds(object);
            bool square = object.shape != ShapeKind::LINE && object.shape != ShapeKind::ARROW &&
                          object.shape != ShapeKind::CURVE;
            Point end = snap_to_pixel(shift ? constrain(drag.start, p, square) : p);
            if (object.shape == ShapeKind::CURVE)
            {
                // Bends start a third of the way along; drag their handles afterwards.
                object.points[1] = Point{ drag.start.x + (end.x - drag.start.x) / 3.0f,
                                          drag.start.y + (end.y - drag.start.y) / 3.0f };
                object.points[2] = Point{ drag.start.x + (end.x - drag.start.x) * 2.0f / 3.0f,
                                          drag.start.y + (end.y - drag.start.y) * 2.0f / 3.0f };
                object.points[3] = end;
            }
            else
            {
                object.points[1] = end;
            }
            object.cache_valid = false;
            drag.changed = true;
            document_object_changed(document, document.selected_object, old_bounds);
            return;
        }

        case DragKind::DRAW_TEXT_BOX:
        {
            Object& object = document.objects[(size_t)document.selected_object];
            float drag_width = (p.x - drag.start.x) * app.view.zoom;
            if (drag_width > TEXT_DRAG_MIN * scale_now())
            {
                PixelRect old_bounds = object_pixel_bounds(object);
                object.auto_width = false;
                object.points[1].x = std::floor(p.x);
                object.cache_valid = false;
                document_object_changed(document, document.selected_object, old_bounds);
            }
            return;
        }

        case DragKind::NONE:
        case DragKind::PAN:
        case DragKind::SCROLL_HORIZONTAL:
        case DragKind::SCROLL_VERTICAL:
            return;
    }
}

static void resize_box(App& app, Point p, bool shift)
{
    Document& document = app.document;
    Drag& drag = app.drag;
    Object& object = document.objects[(size_t)document.selected_object];
    PixelRect old_bounds = object_pixel_bounds(object);

    float left = drag.box[0];
    float top = drag.box[1];
    float right = drag.box[2];
    float bottom = drag.box[3];
    float dx = std::round(p.x - drag.start.x);
    float dy = std::round(p.y - drag.start.y);
    int handle = drag.handle;
    bool moves_left = handle == 0 || handle == 6 || handle == 7;
    bool moves_right = handle == 2 || handle == 3 || handle == 4;
    bool moves_top = handle == 0 || handle == 1 || handle == 2;
    bool moves_bottom = handle == 4 || handle == 5 || handle == 6;
    if (object.kind == ObjectKind::TEXT)
    {
        // Text sets its own height; only the width (where it wraps) changes.
        moves_top = false;
        moves_bottom = false;
    }

    left += moves_left ? dx : 0.0f;
    right += moves_right ? dx : 0.0f;
    top += moves_top ? dy : 0.0f;
    bottom += moves_bottom ? dy : 0.0f;

    // Shift on a corner keeps the proportions.
    bool corner = handle == 0 || handle == 2 || handle == 4 || handle == 6;
    float old_width = drag.box[2] - drag.box[0];
    float old_height = drag.box[3] - drag.box[1];
    if (shift && corner && old_width > 0.0f && old_height > 0.0f &&
        object.kind != ObjectKind::TEXT)
    {
        float scale =
            std::max(std::fabs(right - left) / old_width, std::fabs(bottom - top) / old_height);
        float width = std::round(old_width * scale);
        float height = std::round(old_height * scale);
        if (moves_left)
        {
            left = right - width;
        }
        else
        {
            right = left + width;
        }
        if (moves_top)
        {
            top = bottom - height;
        }
        else
        {
            bottom = top + height;
        }
    }

    if (std::fabs(right - left) < MIN_SHAPE_SIZE)
    {
        right = left + MIN_SHAPE_SIZE;
    }
    if (std::fabs(bottom - top) < MIN_SHAPE_SIZE && object.kind != ObjectKind::TEXT)
    {
        bottom = top + MIN_SHAPE_SIZE;
    }

    object.points = drag.start_points;
    object_map_box(object, drag.box[0], drag.box[1], drag.box[2], drag.box[3], left, top, right,
                   bottom);
    if (object.kind == ObjectKind::TEXT)
    {
        object.auto_width = false;
    }
    document_object_changed(document, document.selected_object, old_bounds);
}

// Shapes sit on pixel centres, so 1-pixel lines and rectangle edges come out crisp.
static Point snap_to_pixel(Point p)
{
    return Point{ std::floor(p.x) + 0.5f, std::floor(p.y) + 0.5f };
}

// Shift: lines to 45-degree steps, boxes to squares.
static Point constrain(Point anchor, Point p, bool square)
{
    float dx = p.x - anchor.x;
    float dy = p.y - anchor.y;
    if (square)
    {
        float size = std::max(std::fabs(dx), std::fabs(dy));
        return Point{ anchor.x + (dx < 0.0f ? -size : size),
                      anchor.y + (dy < 0.0f ? -size : size) };
    }

    float length = std::hypot(dx, dy);
    float angle = std::round(std::atan2(dy, dx) / SNAP_ANGLE) * SNAP_ANGLE;
    return Point{ anchor.x + std::cos(angle) * length, anchor.y + std::sin(angle) * length };
}

static void finish_drag(App& app)
{
    Document& document = app.document;
    Drag& drag = app.drag;

    switch (drag.kind)
    {
        case DragKind::PAINT:
            platform_stop_timer(AIRBRUSH_TIMER);
            document_end_step(document);
            app.last_paint = drag.stroke.last;
            app.has_last_paint = true;
            break;

        case DragKind::MOVE_SELECTION:
            // A click inside the selection without moving keeps it as it is.
            break;

        case DragKind::SELECT_RECT:
        {
            int x0 = (int)std::floor(std::min(drag.start.x, drag.last.x));
            int y0 = (int)std::floor(std::min(drag.start.y, drag.last.y));
            int x1 = (int)std::ceil(std::max(drag.start.x, drag.last.x));
            int y1 = (int)std::ceil(std::max(drag.start.y, drag.last.y));
            if (drag.changed && x1 > x0 && y1 > y0)
            {
                document_select_rect(document, PixelRect{ x0, y0, x1 - x0, y1 - y0 });
            }
            break;
        }

        case DragKind::SELECT_LASSO:
            if (drag.lasso.size() >= 3)
            {
                document_select_polygon(document, drag.lasso);
            }
            break;

        case DragKind::MOVE_OBJECT:
        case DragKind::RESIZE_OBJECT:
        case DragKind::MOVE_POINT:
        {
            int selected = document.selected_object;
            if (!drag.changed)
            {
                document_cancel_step(document);
                document.selected_object =
                    drag.kind == DragKind::MOVE_OBJECT ? drag.handle : selected;
                break;
            }
            if (selected >= 0)
            {
                object_normalize_box(document.objects[(size_t)selected]);
            }
            document_end_step(document);
            document.selected_object = drag.kind == DragKind::MOVE_OBJECT ? drag.handle : selected;
            break;
        }

        case DragKind::DRAW_SHAPE:
        {
            int selected = document.selected_object;
            const Object& object = document.objects[(size_t)selected];
            float left = 0.0f;
            float top = 0.0f;
            float right = 0.0f;
            float bottom = 0.0f;
            object_box(object, left, top, right, bottom);
            bool too_small = right - left < MIN_SHAPE_SIZE && bottom - top < MIN_SHAPE_SIZE;
            if (too_small)
            {
                document_mark_dirty(document, object_pixel_bounds(object));
                document_cancel_step(document);
                break;
            }
            object_normalize_box(document.objects[(size_t)selected]);
            document_end_step(document);
            document.selected_object = selected;
            break;
        }

        case DragKind::DRAW_TEXT_BOX:
            // The step stays open while the user types; tools_finish_text closes it.
            break;

        case DragKind::CANVAS_RESIZE:
        {
            const Image& image = document.image;
            int width = image.width;
            int height = image.height;
            if (drag.handle == 0 || drag.handle == 2)
            {
                width = std::max(1, (int)std::lround(drag.last.x));
            }
            if (drag.handle == 1 || drag.handle == 2)
            {
                height = std::max(1, (int)std::lround(drag.last.y));
            }
            if (drag.changed && (width != image.width || height != image.height))
            {
                document_canvas_size(document, width, height, 0, 0, app.color2);
                view_clamp(app.view, document.image, scale_now());
            }
            break;
        }

        case DragKind::NONE:
        case DragKind::PAN:
        case DragKind::SCROLL_HORIZONTAL:
        case DragKind::SCROLL_VERTICAL:
            break;
    }

    drag = Drag{};
}

static void nudge(App& app, int dx, int dy)
{
    Document& document = app.document;
    if (document.step_open)
    {
        return;
    }
    if (document.selection.active)
    {
        document_lift_selection(document, false);
    }
    int index = document.selected_object;
    if (index < 0)
    {
        return;
    }

    Object& object = document.objects[(size_t)index];
    PixelRect old_bounds = object_pixel_bounds(object);
    document_begin_step(document);
    document_save_objects(document);
    object_move(document.objects[(size_t)index], (float)dx, (float)dy);
    document_end_step(document);
    document.selected_object = index;
    document_object_changed(document, index, old_bounds);
}

static void text_changed(App& app)
{
    Document& document = app.document;
    Object& text = document.objects[(size_t)app.editing_text];
    document_mark_dirty(document, object_pixel_bounds(text));
    text.cache_valid = false;
}

static size_t previous_char(const std::string& text, size_t index)
{
    if (index == 0)
    {
        return 0;
    }
    index--;
    while (index > 0 && ((unsigned char)text[index] & 0xC0) == 0x80)
    {
        index--;
    }
    return index;
}

static size_t next_char(const std::string& text, size_t index)
{
    if (index >= text.size())
    {
        return text.size();
    }
    index++;
    while (index < text.size() && ((unsigned char)text[index] & 0xC0) == 0x80)
    {
        index++;
    }
    return index;
}

static void append_utf8(std::string& text, size_t index, uint32_t codepoint)
{
    char bytes[4];
    int count = 0;
    if (codepoint < 0x80)
    {
        bytes[count++] = (char)codepoint;
    }
    else if (codepoint < 0x800)
    {
        bytes[count++] = (char)(0xC0 | (codepoint >> 6));
        bytes[count++] = (char)(0x80 | (codepoint & 0x3F));
    }
    else if (codepoint < 0x10000)
    {
        bytes[count++] = (char)(0xE0 | (codepoint >> 12));
        bytes[count++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        bytes[count++] = (char)(0x80 | (codepoint & 0x3F));
    }
    else
    {
        bytes[count++] = (char)(0xF0 | (codepoint >> 18));
        bytes[count++] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
        bytes[count++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        bytes[count++] = (char)(0x80 | (codepoint & 0x3F));
    }
    text.insert(index, bytes, (size_t)count);
}

static Object* selected_object(App& app)
{
    int index = app.document.selected_object;
    if (index < 0 || index >= (int)app.document.objects.size())
    {
        return nullptr;
    }
    return &app.document.objects[(size_t)index];
}

static void object_box_array(const Object& object, float box[4])
{
    object_box(object, box[0], box[1], box[2], box[3]);
}
