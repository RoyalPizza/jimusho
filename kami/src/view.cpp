#include "view.hpp"

#include "theme.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <unordered_map>

constexpr float POINTS_TO_PIXELS = 96.0f / 72.0f;
// The narrowest a paragraph's text is ever laid out, however big its indents.
constexpr float MIN_TEXT_WIDTH_POINTS = 36.0f;
// Space around the page in the window, at 100% scale.
constexpr float PAGE_GAP = 24.0f;
// Bullets by nesting level: • ◦ ▪.
static const char* const BULLETS[3] = { "\xE2\x80\xA2", "\xE2\x97\xA6", "\xE2\x96\xAA" };
constexpr const char* CODE_FONT = "Consolas";
// On the dark page, chosen text colours darker than this (0-255) are lightened.
constexpr int DARK_PAGE_MIN_LUMINANCE = 110;
// A picture whose size isn't known yet (its file couldn't be read): this many points.
constexpr float MISSING_PICTURE_WIDTH = 96.0f;
constexpr float MISSING_PICTURE_HEIGHT = 72.0f;
// Paragraphs above and below the screen that are laid out too, so scrolling a little finds
// them ready.
constexpr int VISIBLE_MARGIN = 3;
// Layouts kept before those far from the screen are let go (their heights stay known).
constexpr int MAX_LAYOUTS = 2000;
constexpr int KEPT_MARGIN = 200; // paragraphs either side of the screen that keep theirs
// Estimates for paragraphs not laid out yet: a line's height and a character's width, as
// shares of the font size.
constexpr float LINE_HEIGHT_SHARE = 1.22f;
constexpr float CHAR_WIDTH_SHARE = 0.48f;

static float pixels_per_point(const View& view, float scale);
static void lay_out(View& view, const Document& document, int index);
static float paragraph_left(const View& view, const Paragraph& paragraph);
static float space_after(const View& view, const Paragraph& paragraph);
static int picture_handle(View& view, const Document& document, int picture);
static uint32_t text_color(const View& view, const ParaFormat& paragraph,
                           const CharFormat& format);
static uint32_t packed(Color color);
static std::string marker_text(const Document& document, int index);
static int paragraph_at_y(const View& view, float y);
static void sync(View& view, const Document& document);
static void rebuild(View& view, const Document& document);
static void apply_splice(View& view, const Splice& splice, int& low, int& high);
static void fill_entry(View& view, const Document& document, int index);
static void set_height(View& view, const Document& document, int index, float height);
static void update_tops(View& view);
static void drop_layout(View& view, LayoutEntry& entry);
static void drop_far_layouts(View& view, int first, int last);
static float estimate_height(const View& view, const Paragraph& paragraph);

void view_update(View& view, const Document& document, bool wrap_to_window, float scale)
{
    float ppp = pixels_per_point(view, scale);
    float gap = PAGE_GAP * scale;

    // The text width: the page's, or the window's when wrapping to the window.
    float page_width = PAGE_WIDTH_POINTS * ppp;
    if (wrap_to_window)
    {
        page_width = std::max(view.area.width - 2.0f * gap, 200.0f * scale);
    }
    float text_width =
        std::max(page_width - 2.0f * SIDE_MARGIN_POINTS * ppp, MIN_TEXT_WIDTH_POINTS * ppp);

    // A new scale, width or page colour invalidates every layout.
    if (ppp != view.pixels_per_point || text_width != view.text_width ||
        view.dark != view.laid_dark)
    {
        view_clear(view);
        view.pixels_per_point = ppp;
        view.text_width = text_width;
        view.laid_dark = view.dark;
    }

    // Bring the entries in step with the document, then lay out what's on screen with
    // positions from real heights where known and estimates elsewhere.
    sync(view, document);
    view.text_y = std::round(view.area.y + gap + TOP_MARGIN_POINTS * ppp - view.scroll_y);
    update_tops(view);
    int first = 0;
    int last = 0;
    view_visible(view, first, last);
    int count = (int)document.paragraphs.size();
    first = std::max(0, first - VISIBLE_MARGIN);
    last = std::min(count - 1, last + VISIBLE_MARGIN);
    for (int i = first; i <= last; i++)
    {
        if (view.entries[(size_t)i].layout == 0)
        {
            lay_out(view, document, i);
        }
    }
    update_tops(view);
    if (view.layouts > MAX_LAYOUTS)
    {
        drop_far_layouts(view, first, last);
    }

    // The page sits centred in the area, or at the left edge when wider than it.
    view.page_width = page_width;
    float free = view.area.width - page_width;
    float left = free > 2.0f * gap ? view.area.x + free * 0.5f : view.area.x + gap - view.scroll_x;
    view.page_x = std::round(left);
    view.text_x = view.page_x + std::round(SIDE_MARGIN_POINTS * ppp);
    if (wrap_to_window)
    {
        view.text_x = view.page_x + std::round((page_width - text_width) * 0.5f);
    }
}

void view_clear(View& view)
{
    for (LayoutEntry& entry : view.entries)
    {
        drop_layout(view, entry);
    }
    view.entries.clear();
    view.steps.clear();
    view.tops.clear();
    view.tops_from = 0;
    view.splice_log = 0;
    view.splices_seen = 0;
}

void view_paragraph_origin(View& view, const Document& document, int index, float& x, float& y)
{
    sync(view, document);
    update_tops(view);
    const Paragraph& paragraph = document.paragraphs[(size_t)index];
    x = view.text_x + paragraph_left(view, paragraph);
    y = view.text_y + view.tops[(size_t)index] +
        std::round(paragraph.format.space_before * view.pixels_per_point);
}

int view_marker(View& view, const Document& document, int index)
{
    sync(view, document);
    const Paragraph& paragraph = document.paragraphs[(size_t)index];
    LayoutEntry& entry = view.entries[(size_t)index];
    if (paragraph.format.list == ListKind::NONE)
    {
        return 0;
    }
    std::string text = marker_text(document, index);
    if (entry.bullet != 0 && entry.marker == text)
    {
        return entry.bullet;
    }
    platform_layout_destroy(entry.bullet);
    entry.bullet = 0;
    float ppp = view.pixels_per_point;
    const CharFormat& format = paragraph.runs[0].format;
    LayoutRequest request;
    request.text = text;
    LayoutRun run;
    run.length = text.size();
    run.font = format.code ? CODE_FONT : format.font;
    run.size = format.size * ppp;
    run.bold = format.bold;
    run.italic = false;
    CharFormat plain = format;
    plain.link.clear();
    plain.highlight = NO_HIGHLIGHT;
    run.color = text_color(view, paragraph.format, plain);
    request.runs.push_back(run);
    bool number = paragraph.format.list == ListKind::NUMBER;
    request.width = std::max(BULLET_HANG_POINTS * ppp - (number ? 4.0f * ppp : 0.0f), 1.0f);
    request.align = number ? TextAlign::RIGHT : TextAlign::LEFT;
    request.line_spacing = paragraph.format.line_spacing;
    float height = 0.0f;
    entry.bullet = platform_layout_create(request, height);
    entry.marker = text;
    return entry.bullet;
}

void view_forget_pictures(View& view)
{
    for (int handle : view.picture_handles)
    {
        if (handle > 0)
        {
            platform_picture_destroy(handle);
        }
    }
    view.picture_handles.clear();
}

const LayoutEntry& view_entry(View& view, const Document& document, int index)
{
    sync(view, document);
    if (view.entries[(size_t)index].layout == 0)
    {
        lay_out(view, document, index);
    }
    return view.entries[(size_t)index];
}

Position view_hit(View& view, const Document& document, float x, float y)
{
    sync(view, document);
    update_tops(view);
    int index = paragraph_at_y(view, y - view.text_y);
    float origin_x = 0.0f;
    float origin_y = 0.0f;
    view_paragraph_origin(view, document, index, origin_x, origin_y);
    const LayoutEntry& entry = view_entry(view, document, index);
    float local_y = std::clamp(y - origin_y, 0.0f, std::max(entry.height - 1.0f, 0.0f));
    size_t offset = platform_layout_hit(entry.layout, x - origin_x, local_y);
    return document_clamp(document, Position{ index, offset });
}

bool view_caret(View& view, const Document& document, Position p, float& x, float& y,
                float& height)
{
    if (p.paragraph < 0 || p.paragraph >= (int)document.paragraphs.size())
    {
        return false;
    }
    float origin_x = 0.0f;
    float origin_y = 0.0f;
    view_paragraph_origin(view, document, p.paragraph, origin_x, origin_y);
    const LayoutEntry& entry = view_entry(view, document, p.paragraph);
    if (!platform_layout_caret(entry.layout, p.offset, x, y, height))
    {
        return false;
    }
    x += origin_x;
    y += origin_y;
    return true;
}

void view_scroll_to(View& view, const Document& document, Position p, float scale)
{
    float x = 0.0f;
    float y = 0.0f;
    float height = 0.0f;
    if (!view_caret(view, document, p, x, y, height))
    {
        return;
    }
    float margin = 24.0f * scale;
    if (y < view.area.y + margin)
    {
        view.scroll_y -= view.area.y + margin - y;
    }
    else if (y + height > view.area.y + view.area.height - margin)
    {
        view.scroll_y += y + height - (view.area.y + view.area.height - margin);
    }
    if (x < view.area.x + margin)
    {
        view.scroll_x -= view.area.x + margin - x;
    }
    else if (x > view.area.x + view.area.width - margin)
    {
        view.scroll_x += x - (view.area.x + view.area.width - margin);
    }
    view_clamp_scroll(view, scale);
}

void view_clamp_scroll(View& view, float scale)
{
    float page_height = view_page_height(view, scale);
    float max_y = std::max(0.0f, page_height - view.area.height);
    view.scroll_y = std::clamp(view.scroll_y, 0.0f, max_y);
    float gap = PAGE_GAP * scale;
    float max_x = std::max(0.0f, view.page_width + 2.0f * gap - view.area.width);
    view.scroll_x = std::clamp(view.scroll_x, 0.0f, max_x);
}

float view_page_height(const View& view, float scale)
{
    float gap = PAGE_GAP * scale;
    float page = std::max(2.0f * TOP_MARGIN_POINTS * view.pixels_per_point + view.total_height,
                          PAGE_HEIGHT_POINTS * view.pixels_per_point);
    return 2.0f * gap + page;
}

void view_visible(const View& view, int& first, int& last)
{
    int count = (int)view.tops.size();
    first = paragraph_at_y(view, view.area.y - view.text_y);
    last = paragraph_at_y(view, view.area.y + view.area.height - view.text_y);
    first = std::clamp(first, 0, std::max(count - 1, 0));
    last = std::clamp(last, 0, std::max(count - 1, 0));
}

static float pixels_per_point(const View& view, float scale)
{
    return POINTS_TO_PIXELS * view.zoom * scale;
}

static void lay_out(View& view, const Document& document, int index)
{
    const Paragraph& paragraph = document.paragraphs[(size_t)index];
    LayoutEntry& entry = view.entries[(size_t)index];
    float ppp = view.pixels_per_point;
    LayoutRequest request;
    request.text = paragraph.text;
    for (size_t i = 0; i < paragraph.runs.size(); i++)
    {
        const Run& run = paragraph.runs[i];
        size_t end =
            i + 1 < paragraph.runs.size() ? paragraph.runs[i + 1].start : paragraph.text.size();
        const CharFormat& format = run.format;
        LayoutRun out;
        out.start = run.start;
        out.length = end - run.start;
        out.font = format.code ? CODE_FONT : format.font;
        out.size = format.size * ppp;
        out.bold = format.bold;
        out.italic = format.italic;
        out.underline = format.underline || !format.link.empty();
        out.strikethrough = format.strikethrough;
        out.color = text_color(view, paragraph.format, format);
        out.highlight = format.highlight;
        if (format.code && format.highlight == NO_HIGHLIGHT)
        {
            out.highlight = packed(view_palette(view).code);
        }
        if (format.picture > 0)
        {
            // Its own size, or the picture's, never wider than the text.
            const Picture* picture = document_picture(document, format);
            float width = format.picture_width;
            float height = format.picture_height;
            if (width <= 0.0f || height <= 0.0f)
            {
                bool known = picture != nullptr && picture->pixel_width > 0;
                width = known ? (float)picture->pixel_width * 0.75f : MISSING_PICTURE_WIDTH;
                height = known ? (float)picture->pixel_height * 0.75f : MISSING_PICTURE_HEIGHT;
            }
            width *= ppp;
            height *= ppp;
            float room = std::max(view.text_width - paragraph_left(view, paragraph), 8.0f);
            if (width > room)
            {
                height *= room / width;
                width = room;
            }
            out.is_picture = true;
            out.picture = picture_handle(view, document, format.picture - 1);
            out.picture_width = std::max(width, 1.0f);
            out.picture_height = std::max(height, 1.0f);
            out.underline = false;
            out.highlight = 0;
        }
        request.runs.push_back(out);
    }

    const ParaFormat& format = paragraph.format;
    float width = view.text_width - paragraph_left(view, paragraph) - format.right_indent * ppp;
    request.width = std::max(width, MIN_TEXT_WIDTH_POINTS * ppp);
    switch (format.align)
    {
        case Align::LEFT:
            request.align = TextAlign::LEFT;
            break;
        case Align::CENTER:
            request.align = TextAlign::CENTER;
            break;
        case Align::RIGHT:
            request.align = TextAlign::RIGHT;
            break;
        case Align::JUSTIFY:
            request.align = TextAlign::JUSTIFY;
            break;
    }
    request.line_spacing = format.line_spacing;
    request.tab_width = TAB_POINTS * ppp;
    float height = 0.0f;
    entry.layout = platform_layout_create(request, height);
    entry.estimated = false;
    view.layouts++;
    set_height(view, document, index, height);
}

// The text's left edge inside the margins: the indent, and room for a bullet.
static float paragraph_left(const View& view, const Paragraph& paragraph)
{
    float left = paragraph.format.left_indent;
    if (paragraph.format.list != ListKind::NONE)
    {
        left += BULLET_HANG_POINTS;
    }
    return std::round(left * view.pixels_per_point);
}

// The space a paragraph adds around its text: before and after.
static float space_after(const View& view, const Paragraph& paragraph)
{
    return (paragraph.format.space_before + paragraph.format.space_after) * view.pixels_per_point;
}

// The paragraph whose band contains y (pixels from the first paragraph's top).
static int paragraph_at_y(const View& view, float y)
{
    if (view.tops.empty())
    {
        return 0;
    }
    auto found = std::upper_bound(view.tops.begin(), view.tops.end(), y);
    int index = (int)(found - view.tops.begin()) - 1;
    return std::clamp(index, 0, (int)view.tops.size() - 1);
}

// Brings the entries in step with the document: applies the changes in its splice log since
// the last call, or starts over when the log restarted.
static void sync(View& view, const Document& document)
{
    if (view.splice_log != document.splice_log || view.splices_seen > document.splices.size())
    {
        rebuild(view, document);
        return;
    }
    if (view.splices_seen == document.splices.size())
    {
        return;
    }
    // The new entries end up somewhere in [low, high); fill them from the document as it is
    // now, after every change.
    int low = INT_MAX;
    int high = 0;
    for (size_t i = view.splices_seen; i < document.splices.size(); i++)
    {
        apply_splice(view, document.splices[i], low, high);
    }
    view.splices_seen = document.splices.size();
    if (view.entries.size() != document.paragraphs.size())
    {
        rebuild(view, document); // can't happen; start over rather than draw nonsense
        return;
    }
    for (int i = low; i < high; i++)
    {
        if (view.entries[(size_t)i].version != document.paragraphs[(size_t)i].version)
        {
            drop_layout(view, view.entries[(size_t)i]);
            fill_entry(view, document, i);
        }
    }
}

// Every entry again. Entries whose paragraph is unchanged keep their layout and height, so
// the page doesn't jump.
static void rebuild(View& view, const Document& document)
{
    std::unordered_map<uint64_t, LayoutEntry> known;
    for (LayoutEntry& entry : view.entries)
    {
        if (!entry.estimated)
        {
            known[entry.version] = entry;
        }
    }
    size_t count = document.paragraphs.size();
    view.entries.assign(count, LayoutEntry{});
    view.steps.assign(count, 0.0f);
    view.tops.resize(count);
    view.tops_from = 0;
    for (size_t i = 0; i < count; i++)
    {
        auto found = known.find(document.paragraphs[i].version);
        if (found != known.end())
        {
            view.entries[i] = found->second;
            known.erase(found);
            view.steps[i] = view.entries[i].height + space_after(view, document.paragraphs[i]);
        }
        else
        {
            fill_entry(view, document, (int)i);
        }
    }
    for (std::pair<const uint64_t, LayoutEntry>& item : known)
    {
        drop_layout(view, item.second);
    }
    view.splice_log = document.splice_log;
    view.splices_seen = document.splices.size();
}

// One change: drops the removed entries and makes room for the inserted ones. low and high
// track where all the new entries are.
static void apply_splice(View& view, const Splice& splice, int& low, int& high)
{
    int removed_end = splice.first + splice.removed;
    int delta = splice.inserted - splice.removed;
    if (low < INT_MAX)
    {
        low = low < splice.first ? low : (low >= removed_end ? low + delta : splice.first);
        high = high <= splice.first
                   ? high
                   : (high >= removed_end ? high + delta : splice.first + splice.inserted);
    }
    low = std::min(low, splice.first);
    high = std::max(high, splice.first + splice.inserted);

    for (int i = splice.first; i < removed_end; i++)
    {
        drop_layout(view, view.entries[(size_t)i]);
    }
    auto entries = view.entries.begin() + splice.first;
    auto steps = view.steps.begin() + splice.first;
    view.entries.erase(entries, entries + splice.removed);
    view.steps.erase(steps, steps + splice.removed);
    view.entries.insert(view.entries.begin() + splice.first, (size_t)splice.inserted,
                        LayoutEntry{});
    view.steps.insert(view.steps.begin() + splice.first, (size_t)splice.inserted, 0.0f);
    view.tops.resize(view.entries.size());
    view.tops_from = std::min(view.tops_from, (size_t)splice.first);
}

// A fresh entry for paragraph index: an estimated height, no layout yet.
static void fill_entry(View& view, const Document& document, int index)
{
    const Paragraph& paragraph = document.paragraphs[(size_t)index];
    LayoutEntry& entry = view.entries[(size_t)index];
    entry = LayoutEntry{};
    entry.version = paragraph.version;
    entry.estimated = true;
    set_height(view, document, index, estimate_height(view, paragraph));
}

static void set_height(View& view, const Document& document, int index, float height)
{
    LayoutEntry& entry = view.entries[(size_t)index];
    entry.height = height;
    float step = height + space_after(view, document.paragraphs[(size_t)index]);
    if (step != view.steps[(size_t)index])
    {
        view.steps[(size_t)index] = step;
        view.tops_from = std::min(view.tops_from, (size_t)index + 1);
    }
}

// Works out the tops that are out of date: those below the first paragraph that changed.
static void update_tops(View& view)
{
    size_t count = view.steps.size();
    if (view.tops_from >= count)
    {
        view.tops_from = SIZE_MAX;
        view.total_height = count == 0 ? 0.0f : view.tops[count - 1] + view.steps[count - 1];
        return;
    }
    float y = view.tops_from == 0 ? 0.0f
                                  : view.tops[view.tops_from - 1] + view.steps[view.tops_from - 1];
    for (size_t i = view.tops_from; i < count; i++)
    {
        view.tops[i] = y;
        y += view.steps[i];
    }
    view.total_height = y;
    view.tops_from = SIZE_MAX;
}

static void drop_layout(View& view, LayoutEntry& entry)
{
    if (entry.layout != 0)
    {
        view.layouts--;
    }
    platform_layout_destroy(entry.layout);
    platform_layout_destroy(entry.bullet);
    entry.layout = 0;
    entry.bullet = 0;
}

// Lets go of the layouts of paragraphs far from the screen. Their real heights stay.
static void drop_far_layouts(View& view, int first, int last)
{
    int keep_first = first - KEPT_MARGIN;
    int keep_last = last + KEPT_MARGIN;
    for (int i = 0; i < (int)view.entries.size(); i++)
    {
        if (i < keep_first || i > keep_last)
        {
            drop_layout(view, view.entries[(size_t)i]);
        }
    }
}

// A paragraph's height without laying it out: its characters at an average width, wrapped at
// the paragraph's width, at its first run's size.
static float estimate_height(const View& view, const Paragraph& paragraph)
{
    float ppp = view.pixels_per_point;
    float size = paragraph.runs[0].format.size * ppp;
    float line = size * LINE_HEIGHT_SHARE * paragraph.format.line_spacing;
    float width =
        view.text_width - paragraph_left(view, paragraph) - paragraph.format.right_indent * ppp;
    float per_line = std::max(1.0f, width / std::max(size * CHAR_WIDTH_SHARE, 1.0f));
    size_t characters = 0;
    size_t breaks = 0;
    for (char c : paragraph.text)
    {
        characters += ((unsigned char)c & 0xC0) != 0x80 ? 1 : 0;
        breaks += (unsigned char)c == 0xA8 ? 1 : 0; // the last byte of U+2028
    }
    float lines = std::max(1.0f, std::ceil((float)characters / per_line)) + (float)breaks;
    return lines * line;
}

const PagePalette& view_palette(const View& view)
{
    return view.dark ? PAGE_DARK : PAGE_LIGHT;
}

// The colour text is drawn in: automatic text and links in the page's colours by style; on
// the dark page, chosen colours too dark to read lightened, and text on a highlight kept dark.
static uint32_t text_color(const View& view, const ParaFormat& paragraph, const CharFormat& format)
{
    const PagePalette& palette = view_palette(view);
    if (format.color != COLOR_AUTOMATIC)
    {
        uint32_t color = format.color;
        if (!palette.dark || format.highlight != NO_HIGHLIGHT)
        {
            return color;
        }
        int r = (int)((color >> 16) & 0xFF);
        int g = (int)((color >> 8) & 0xFF);
        int b = (int)(color & 0xFF);
        int luminance = (r * 299 + g * 587 + b * 114) / 1000;
        if (luminance >= DARK_PAGE_MIN_LUMINANCE)
        {
            return color;
        }
        // Halfway to white keeps the hue and reads on the dark page.
        r += (255 - r) / 2;
        g += (255 - g) / 2;
        b += (255 - b) / 2;
        return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
    if (format.highlight != NO_HIGHLIGHT && palette.dark)
    {
        return 0xFF000000; // highlights are light: dark text on them
    }
    if (!format.link.empty())
    {
        return packed(palette.link);
    }
    if (format.raw || paragraph.style == Style::RAW)
    {
        return packed(palette.raw);
    }
    switch (paragraph.style)
    {
        case Style::HEADING_1:
        case Style::HEADING_2:
        case Style::HEADING_3:
            return packed(palette.heading);
        case Style::QUOTE:
            return packed(palette.quote);
        case Style::NORMAL:
        case Style::CODE:
        case Style::RAW:
            break;
    }
    return packed(palette.text);
}

static uint32_t packed(Color color)
{
    return 0xFF000000u | ((uint32_t)color.r << 16) | ((uint32_t)color.g << 8) | (uint32_t)color.b;
}

// The platform handle for picture table entry index, made the first time it's needed.
static int picture_handle(View& view, const Document& document, int picture)
{
    if (picture < 0 || picture >= (int)document.pictures.size())
    {
        return 0;
    }
    if ((int)view.picture_handles.size() <= picture)
    {
        view.picture_handles.resize(document.pictures.size(), 0);
    }
    int& handle = view.picture_handles[(size_t)picture];
    if (handle == 0)
    {
        int width = 0;
        int height = 0;
        const std::string& bytes = document.pictures[(size_t)picture].bytes;
        handle = bytes.empty() ? -1 : platform_picture_create(bytes, width, height);
        handle = handle == 0 ? -1 : handle;
    }
    return std::max(handle, 0);
}

// A list item's marker: a bullet, or its number as 1., a. or i. by nesting level.
static std::string marker_text(const Document& document, int index)
{
    const ParaFormat& format = document.paragraphs[(size_t)index].format;
    int level = document_list_level(format) % 3;
    if (format.list == ListKind::BULLET)
    {
        return BULLETS[level];
    }
    int number = document_list_number(document.paragraphs, index);
    char text[32];
    if (level == 1)
    {
        // a. ... z., aa. ...
        std::string letters;
        for (int n = number; n > 0; n = (n - 1) / 26)
        {
            letters.insert(letters.begin(), (char)('a' + (n - 1) % 26));
        }
        return letters + ".";
    }
    if (level == 2 && number < 4000)
    {
        static const int values[13] = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 };
        static const char* const numerals[13] = { "m",  "cm", "d",  "cd", "c",  "xc", "l",
                                                  "xl", "x",  "ix", "v",  "iv", "i" };
        std::string roman;
        int n = number;
        for (int i = 0; i < 13; i++)
        {
            while (n >= values[i])
            {
                roman += numerals[i];
                n -= values[i];
            }
        }
        return roman + ".";
    }
    snprintf(text, sizeof(text), "%d.", number);
    return text;
}
