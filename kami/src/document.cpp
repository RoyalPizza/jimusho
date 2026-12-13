#include "document.hpp"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <iterator>

// Undo keeps this many steps; text is small, so no byte limit is needed.
constexpr size_t MAX_UNDO_STEPS = 500;
// Changes the splice log holds before it restarts (readers then start over once).
constexpr size_t MAX_SPLICES = 4096;
constexpr float MIN_FONT_SIZE = 1.0f;
constexpr float MAX_FONT_SIZE = 1638.0f;

// Style looks (docs/design.md, section 10.2).
constexpr float QUOTE_INDENT_POINTS = 18.0f;
constexpr const char* CODE_FONT = "Consolas";

struct StyleLook
{
    Style style;
    float size;
    bool bold;
    uint32_t color;
    float space_before;
    float space_after;
};

// Colours stay automatic: the view gives each style its colour when drawing, from the page's
// palette, so they never go into files.
static const StyleLook STYLE_LOOKS[] = {
    { Style::NORMAL, 11.0f, false, COLOR_AUTOMATIC, 0.0f, 0.0f },
    { Style::HEADING_1, 20.0f, true, COLOR_AUTOMATIC, 12.0f, 6.0f },
    { Style::HEADING_2, 16.0f, true, COLOR_AUTOMATIC, 10.0f, 4.0f },
    { Style::HEADING_3, 13.0f, true, COLOR_AUTOMATIC, 8.0f, 4.0f },
    { Style::QUOTE, 11.0f, false, COLOR_AUTOMATIC, 0.0f, 0.0f },
    { Style::CODE, 10.0f, false, COLOR_AUTOMATIC, 0.0f, 0.0f },
    { Style::RAW, 10.0f, false, COLOR_AUTOMATIC, 0.0f, 0.0f },
};

static const std::vector<float> FONT_SIZES = { 8,  9,  10, 11, 12, 14, 16, 18,
                                               20, 22, 24, 26, 28, 36, 48, 72 };

enum class CharKind
{
    SPACE,
    WORD,
    PUNCTUATION,
};

static Paragraph make_paragraph(const ParaFormat& format, const CharFormat& char_format);
static const CharFormat& format_at_offset(const Paragraph& paragraph, size_t offset);
static void normalize(Paragraph& paragraph);
static Paragraph slice(const Paragraph& paragraph, size_t start, size_t end);
static void append(Paragraph& paragraph, const Paragraph& other);
static void split_runs(Paragraph& paragraph, size_t offset);
static void order(Position& a, Position& b);
static void replace(Document& document, int first, int last, std::vector<Paragraph>& with,
                    Position before_anchor, Position before_caret, Position after, bool typing);
static void stamp(Document& document, Paragraph& paragraph);
static void splice(Document& document, int first, int removed, std::vector<Paragraph>& with);
static int count_words(const std::string& text, size_t start, size_t end);
static void apply_para_format(ParaFormat& format, const ParaFormat& value, uint32_t mask);
static const StyleLook& style_look(Style style);
static bool is_heading(Style style);
static void forget_source(Paragraph& paragraph);
static size_t next_offset(const std::string& text, size_t offset);
static size_t previous_offset(const std::string& text, size_t offset);
static CharKind char_kind(uint32_t codepoint);
static bool equal_letters(char a, char b, bool match_case);
static bool matches_at(const std::string& text, size_t offset, const std::string& needle,
                       bool match_case);

void document_init(Document& document, const CharFormat& format, const ParaFormat& paragraph)
{
    Fragment content;
    content.paragraphs.push_back(make_paragraph(paragraph, format));
    document_set(document, content);
}

void document_set(Document& document, Fragment& content)
{
    std::vector<Paragraph>& paragraphs = content.paragraphs;
    if (paragraphs.empty())
    {
        paragraphs.push_back(make_paragraph(ParaFormat{}, CharFormat{}));
    }
    document.paragraphs.swap(paragraphs);
    document.pictures.swap(content.pictures);
    document.words = 0;
    for (Paragraph& paragraph : document.paragraphs)
    {
        normalize(paragraph);
        stamp(document, paragraph);
        document.words += count_words(paragraph.text, 0, paragraph.text.size());
    }
    document.splices.clear();
    document.splice_log++;
    document.changes++;
    document.undo.clear();
    document.undo_position = 0;
    document.saved_position = 0;
    document.merge_typing = false;
}

bool document_is_modified(const Document& document)
{
    return document.undo_position != document.saved_position;
}

void document_mark_saved(Document& document)
{
    document.saved_position = document.undo_position;
    document.merge_typing = false;
}

int document_compare(Position a, Position b)
{
    if (a.paragraph != b.paragraph)
    {
        return a.paragraph < b.paragraph ? -1 : 1;
    }
    if (a.offset != b.offset)
    {
        return a.offset < b.offset ? -1 : 1;
    }
    return 0;
}

Position document_start(const Document& document)
{
    (void)document;
    return Position{ 0, 0 };
}

Position document_end(const Document& document)
{
    int last = (int)document.paragraphs.size() - 1;
    return Position{ last, document.paragraphs[(size_t)last].text.size() };
}

Position document_clamp(const Document& document, Position p)
{
    int count = (int)document.paragraphs.size();
    p.paragraph = std::clamp(p.paragraph, 0, count - 1);
    const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
    p.offset = std::min(p.offset, text.size());
    // Never inside a UTF-8 sequence.
    while (p.offset > 0 && p.offset < text.size() &&
           ((unsigned char)text[p.offset] & 0xC0) == 0x80)
    {
        p.offset--;
    }
    return p;
}

Position document_next_char(const Document& document, Position p)
{
    const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
    if (p.offset < text.size())
    {
        return Position{ p.paragraph, next_offset(text, p.offset) };
    }
    if (p.paragraph + 1 < (int)document.paragraphs.size())
    {
        return Position{ p.paragraph + 1, 0 };
    }
    return p;
}

Position document_previous_char(const Document& document, Position p)
{
    if (p.offset > 0)
    {
        const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
        return Position{ p.paragraph, previous_offset(text, p.offset) };
    }
    if (p.paragraph > 0)
    {
        int previous = p.paragraph - 1;
        return Position{ previous, document.paragraphs[(size_t)previous].text.size() };
    }
    return p;
}

Position document_next_word(const Document& document, Position p)
{
    // To the start of the next word: past this word (or punctuation), then past spaces.
    const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
    if (p.offset >= text.size())
    {
        return document_next_char(document, p);
    }
    size_t length = 0;
    CharKind kind = char_kind(utf8_decode(text, p.offset, length));
    size_t offset = p.offset;
    while (offset < text.size() && kind != CharKind::SPACE &&
           char_kind(utf8_decode(text, offset, length)) == kind)
    {
        offset += length;
    }
    while (offset < text.size() && char_kind(utf8_decode(text, offset, length)) == CharKind::SPACE)
    {
        offset += length;
    }
    return Position{ p.paragraph, offset };
}

Position document_previous_word(const Document& document, Position p)
{
    if (p.offset == 0)
    {
        return document_previous_char(document, p);
    }
    const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
    size_t offset = p.offset;
    size_t length = 0;
    // Back over spaces, then over one word (or run of punctuation).
    while (offset > 0)
    {
        size_t before = previous_offset(text, offset);
        if (char_kind(utf8_decode(text, before, length)) != CharKind::SPACE)
        {
            break;
        }
        offset = before;
    }
    if (offset == 0)
    {
        return Position{ p.paragraph, 0 };
    }
    CharKind kind = char_kind(utf8_decode(text, previous_offset(text, offset), length));
    while (offset > 0)
    {
        size_t before = previous_offset(text, offset);
        if (char_kind(utf8_decode(text, before, length)) != kind)
        {
            break;
        }
        offset = before;
    }
    return Position{ p.paragraph, offset };
}

void document_word_at(const Document& document, Position p, Position& start, Position& end)
{
    const std::string& text = document.paragraphs[(size_t)p.paragraph].text;
    start = p;
    end = p;
    if (text.empty())
    {
        return;
    }
    size_t at = std::min(p.offset, previous_offset(text, text.size()));
    size_t length = 0;
    CharKind kind = char_kind(utf8_decode(text, at, length));
    size_t left = at;
    while (left > 0)
    {
        size_t before = previous_offset(text, left);
        if (char_kind(utf8_decode(text, before, length)) != kind)
        {
            break;
        }
        left = before;
    }
    size_t right = at;
    while (right < text.size() && char_kind(utf8_decode(text, right, length)) == kind)
    {
        right += length;
    }
    start.offset = left;
    end.offset = right;
}

CharFormat document_format_at(const Document& document, Position p)
{
    const Paragraph& paragraph = document.paragraphs[(size_t)p.paragraph];
    if (p.offset == 0)
    {
        return paragraph.runs[0].format;
    }
    return format_at_offset(paragraph, previous_offset(paragraph.text, p.offset));
}

Position document_insert_text(Document& document, Position a, Position b, const std::string& text,
                              const CharFormat& given, bool typing)
{
    // Text is never a picture, even typed right after one.
    CharFormat format = given;
    format.picture = 0;
    format.picture_width = 0.0f;
    format.picture_height = 0.0f;
    order(a, b);
    a = document_clamp(document, a);
    b = document_clamp(document, b);

    // Split into the pieces that make paragraphs.
    std::vector<std::string> pieces(1);
    std::string clean = text;
    size_t stray = 0;
    while ((stray = clean.find(PICTURE_CHAR, stray)) != std::string::npos)
    {
        clean.erase(stray, 3); // only document_insert_picture makes pictures
    }
    for (char c : clean)
    {
        if (c == '\r')
        {
            continue;
        }
        if (c == '\n')
        {
            pieces.emplace_back();
            continue;
        }
        pieces.back().push_back(c);
    }

    const Paragraph& first = document.paragraphs[(size_t)a.paragraph];
    const Paragraph& last = document.paragraphs[(size_t)b.paragraph];
    Paragraph head = slice(first, 0, a.offset);
    Paragraph tail = slice(last, b.offset, last.text.size());
    ParaFormat para_format = first.format;

    // A new paragraph after the end of a heading is Normal, as in Word.
    bool after_heading = is_heading(para_format.style) && pieces.size() > 1 && tail.text.empty();

    std::vector<Paragraph> result;
    for (size_t i = 0; i < pieces.size(); i++)
    {
        Paragraph piece = make_paragraph(para_format, format);
        if (after_heading && i + 1 == pieces.size())
        {
            piece = make_paragraph(para_format, style_char_format(Style::NORMAL, format));
            piece.format.style = Style::NORMAL;
            style_para_format(Style::NORMAL, piece.format);
        }
        piece.text = pieces[i];
        if (i == 0)
        {
            Paragraph joined = head;
            append(joined, piece);
            joined.format = para_format;
            result.push_back(joined);
        }
        else
        {
            result.push_back(piece);
        }
    }

    Position after = { a.paragraph + (int)pieces.size() - 1, result.back().text.size() };
    if (pieces.size() == 1)
    {
        after.offset = head.text.size() + pieces[0].size();
    }
    append(result.back(), tail);

    // A space ends the step after joining it, and a new paragraph is its own step, so undo
    // goes a word at a time.
    bool merge = typing && pieces.size() == 1;
    replace(document, a.paragraph, b.paragraph, result, a, b, after, merge);
    if (text == " ")
    {
        document.merge_typing = false;
    }
    return after;
}

Position document_delete(Document& document, Position a, Position b)
{
    order(a, b);
    if (document_compare(a, b) == 0)
    {
        return a;
    }
    std::vector<Paragraph> result;
    const Paragraph& first = document.paragraphs[(size_t)a.paragraph];
    const Paragraph& last = document.paragraphs[(size_t)b.paragraph];
    Paragraph joined = slice(first, 0, a.offset);
    append(joined, slice(last, b.offset, last.text.size()));
    joined.format = first.format;
    result.push_back(joined);
    replace(document, a.paragraph, b.paragraph, result, a, b, a, false);
    return a;
}

void document_set_char_format(Document& document, Position a, Position b, const CharFormat& value,
                              uint32_t mask)
{
    order(a, b);
    if (document_compare(a, b) == 0)
    {
        return;
    }

    std::vector<Paragraph> result;
    for (int i = a.paragraph; i <= b.paragraph; i++)
    {
        Paragraph paragraph = document.paragraphs[(size_t)i];
        size_t start = i == a.paragraph ? a.offset : 0;
        size_t end = i == b.paragraph ? b.offset : paragraph.text.size();
        if (start < end)
        {
            split_runs(paragraph, start);
            split_runs(paragraph, end);
            for (Run& run : paragraph.runs)
            {
                if (run.start >= start && run.start < end)
                {
                    char_format_apply(run.format, value, mask);
                }
            }
        }
        else if (paragraph.text.empty())
        {
            // An empty paragraph's one run is its format for new text.
            char_format_apply(paragraph.runs[0].format, value, mask);
        }
        normalize(paragraph);
        result.push_back(paragraph);
    }
    replace(document, a.paragraph, b.paragraph, result, a, b, b, false);
}

void document_set_para_format(Document& document, int first, int last, const ParaFormat& value,
                              uint32_t mask)
{
    if (first > last)
    {
        std::swap(first, last);
    }
    std::vector<Paragraph> result;
    for (int i = first; i <= last; i++)
    {
        Paragraph paragraph = document.paragraphs[(size_t)i];
        apply_para_format(paragraph.format, value, mask);
        result.push_back(paragraph);
    }
    Position start = { first, 0 };
    Position end = { last, document.paragraphs[(size_t)last].text.size() };
    replace(document, first, last, result, start, end, end, false);
}

void document_indent(Document& document, int first, int last, float delta)
{
    if (first > last)
    {
        std::swap(first, last);
    }
    std::vector<Paragraph> result;
    for (int i = first; i <= last; i++)
    {
        Paragraph paragraph = document.paragraphs[(size_t)i];
        paragraph.format.left_indent = std::max(0.0f, paragraph.format.left_indent + delta);
        result.push_back(paragraph);
    }
    Position start = { first, 0 };
    Position end = { last, document.paragraphs[(size_t)last].text.size() };
    replace(document, first, last, result, start, end, end, false);
}

void document_set_style(Document& document, int first, int last, Style style)
{
    if (first > last)
    {
        std::swap(first, last);
    }
    std::vector<Paragraph> result;
    for (int i = first; i <= last; i++)
    {
        Paragraph paragraph = document.paragraphs[(size_t)i];
        if (paragraph.format.style == Style::QUOTE && style != Style::QUOTE)
        {
            paragraph.format.left_indent = 0.0f;
        }
        paragraph.format.style = style;
        style_para_format(style, paragraph.format);
        for (Run& run : paragraph.runs)
        {
            if (run.format.picture == 0)
            {
                run.format = style_char_format(style, run.format);
            }
        }
        result.push_back(paragraph);
    }
    Position start = { first, 0 };
    Position end = { last, document.paragraphs[(size_t)last].text.size() };
    replace(document, first, last, result, start, end, end, false);
}

CharFormat style_char_format(Style style, const CharFormat& base)
{
    const StyleLook& look = style_look(style);
    CharFormat format = base;
    format.font = style == Style::CODE || style == Style::RAW ? CODE_FONT : CharFormat{}.font;
    format.size = look.size;
    format.bold = look.bold;
    format.color = look.color;
    return format;
}

void style_para_format(Style style, ParaFormat& format)
{
    const StyleLook& look = style_look(style);
    format.space_before = look.space_before;
    format.space_after = look.space_after;
    if (style == Style::QUOTE)
    {
        format.left_indent = std::max(format.left_indent, QUOTE_INDENT_POINTS);
        format.list = ListKind::NONE;
    }
    if (style == Style::CODE || style == Style::RAW || is_heading(style))
    {
        format.list = ListKind::NONE;
        format.line_spacing = 1.0f;
    }
}

Position document_insert_picture(Document& document, Position a, Position b,
                                 const Picture& picture, float width, float height)
{
    Fragment fragment;
    fragment.pictures.push_back(picture);
    Paragraph paragraph;
    paragraph.text = PICTURE_CHAR;
    CharFormat format = document_format_at(document, document_clamp(document, a));
    format.picture = 1;
    format.picture_width = width;
    format.picture_height = height;
    format.link.clear();
    paragraph.runs.push_back(Run{ 0, format });
    fragment.paragraphs.push_back(paragraph);
    return document_insert_fragment(document, a, b, fragment);
}

void document_set_picture_size(Document& document, Position p, float width, float height)
{
    p = document_clamp(document, p);
    const Paragraph& paragraph = document.paragraphs[(size_t)p.paragraph];
    if (paragraph.text.compare(p.offset, 3, PICTURE_CHAR) != 0)
    {
        return;
    }
    Paragraph changed = paragraph;
    split_runs(changed, p.offset);
    split_runs(changed, p.offset + 3);
    for (Run& run : changed.runs)
    {
        if (run.start == p.offset)
        {
            run.format.picture_width = std::max(width, 4.0f);
            run.format.picture_height = std::max(height, 4.0f);
        }
    }
    std::vector<Paragraph> result;
    result.push_back(changed);
    Position end = { p.paragraph, p.offset + 3 };
    replace(document, p.paragraph, p.paragraph, result, p, end, end, false);
}

int document_list_number(const std::vector<Paragraph>& paragraphs, int index)
{
    const ParaFormat& format = paragraphs[(size_t)index].format;
    int number = 1;
    for (int i = index - 1; i >= 0; i--)
    {
        const ParaFormat& other = paragraphs[(size_t)i].format;
        if (other.list == ListKind::NONE || other.left_indent < format.left_indent - 0.5f)
        {
            break;
        }
        if (other.left_indent > format.left_indent + 0.5f)
        {
            continue; // a nested item
        }
        if (other.list != ListKind::NUMBER)
        {
            break;
        }
        number++;
    }
    return number;
}

int document_list_level(const ParaFormat& format)
{
    return std::max(0,
                    (int)((format.left_indent + LIST_LEVEL_POINTS * 0.25f) / LIST_LEVEL_POINTS));
}

const Picture* document_picture(const Document& document, const CharFormat& format)
{
    int index = format.picture - 1;
    if (index < 0 || index >= (int)document.pictures.size())
    {
        return nullptr;
    }
    return &document.pictures[(size_t)index];
}

void document_copy(const Document& document, Position a, Position b, Fragment& out)
{
    order(a, b);
    out.paragraphs.clear();
    out.pictures.clear();
    // The fragment's own picture table: each picture used, once, renumbered.
    std::vector<int> renumbered(document.pictures.size(), 0);
    for (int i = a.paragraph; i <= b.paragraph; i++)
    {
        const Paragraph& paragraph = document.paragraphs[(size_t)i];
        size_t start = i == a.paragraph ? a.offset : 0;
        size_t end = i == b.paragraph ? b.offset : paragraph.text.size();
        Paragraph piece = slice(paragraph, start, end);
        for (Run& run : piece.runs)
        {
            int index = run.format.picture - 1;
            if (index < 0 || index >= (int)document.pictures.size())
            {
                run.format.picture = 0;
                continue;
            }
            if (renumbered[(size_t)index] == 0)
            {
                out.pictures.push_back(document.pictures[(size_t)index]);
                renumbered[(size_t)index] = (int)out.pictures.size();
            }
            run.format.picture = renumbered[(size_t)index];
        }
        out.paragraphs.push_back(piece);
    }
}

Position document_insert_fragment(Document& document, Position a, Position b,
                                  const Fragment& fragment)
{
    order(a, b);
    a = document_clamp(document, a);
    b = document_clamp(document, b);
    if (fragment.paragraphs.empty())
    {
        return document_delete(document, a, b);
    }

    // The fragment's pictures join the document's table.
    int base = (int)document.pictures.size();
    document.pictures.insert(document.pictures.end(), fragment.pictures.begin(),
                             fragment.pictures.end());

    const Paragraph& first = document.paragraphs[(size_t)a.paragraph];
    const Paragraph& last = document.paragraphs[(size_t)b.paragraph];
    Paragraph head = slice(first, 0, a.offset);
    Paragraph tail = slice(last, b.offset, last.text.size());
    ParaFormat first_format = first.format;

    std::vector<Paragraph> result;
    size_t count = fragment.paragraphs.size();
    for (size_t i = 0; i < count; i++)
    {
        Paragraph piece = fragment.paragraphs[i];
        for (Run& run : piece.runs)
        {
            bool valid =
                run.format.picture > 0 && run.format.picture <= (int)fragment.pictures.size();
            run.format.picture = valid ? run.format.picture + base : 0;
        }
        if (i == 0)
        {
            // The first piece joins the paragraph it lands in, which keeps its format.
            // A whole pasted paragraph landing on an empty line brings its own format.
            Paragraph joined = head;
            append(joined, piece);
            joined.format = count > 1 && head.text.empty() ? piece.format : first_format;
            result.push_back(joined);
        }
        else
        {
            result.push_back(piece);
        }
    }

    Position after = { a.paragraph + (int)count - 1, result.back().text.size() };
    append(result.back(), tail);
    replace(document, a.paragraph, b.paragraph, result, a, b, after, false);
    return after;
}

std::string document_text(const Document& document, Position a, Position b, const char* separator)
{
    order(a, b);
    std::string out;
    for (int i = a.paragraph; i <= b.paragraph; i++)
    {
        const std::string& text = document.paragraphs[(size_t)i].text;
        size_t start = i == a.paragraph ? a.offset : 0;
        size_t end = i == b.paragraph ? b.offset : text.size();
        std::string part = text.substr(start, end - start);

        // Line breaks inside a paragraph become plain newlines; pictures have no text.
        size_t found = 0;
        while ((found = part.find(LINE_BREAK, found)) != std::string::npos)
        {
            part.replace(found, 3, "\n");
            found++;
        }
        found = 0;
        while ((found = part.find(PICTURE_CHAR, found)) != std::string::npos)
        {
            part.erase(found, 3);
        }
        out += part;
        if (i < b.paragraph)
        {
            out += separator;
        }
    }
    return out;
}

int document_word_count(const Document& document, Position a, Position b)
{
    order(a, b);
    if (document_compare(a, b) == 0)
    {
        a = document_start(document);
        b = document_end(document);
    }
    int words = 0;
    for (int i = a.paragraph; i <= b.paragraph; i++)
    {
        const std::string& text = document.paragraphs[(size_t)i].text;
        size_t start = i == a.paragraph ? a.offset : 0;
        size_t end = i == b.paragraph ? b.offset : text.size();
        words += count_words(text, start, end);
    }
    return words;
}

bool document_find(const Document& document, const std::string& needle, Position from,
                   bool forward, bool match_case, Position& start, Position& end)
{
    if (needle.empty())
    {
        return false;
    }
    int count = (int)document.paragraphs.size();
    from = document_clamp(document, from);

    // Every paragraph once, starting where the search starts, then around again to cover the
    // part of the first paragraph before (or after) the start.
    for (int step = 0; step <= count; step++)
    {
        int index = forward ? (from.paragraph + step) % count
                            : ((from.paragraph - step) % count + count) % count;
        const std::string& text = document.paragraphs[(size_t)index].text;
        if (text.size() < needle.size())
        {
            continue;
        }
        size_t last_start = text.size() - needle.size();
        if (forward)
        {
            size_t offset = step == 0 ? from.offset : 0;
            for (; offset <= last_start; offset++)
            {
                if (matches_at(text, offset, needle, match_case))
                {
                    start = Position{ index, offset };
                    end = Position{ index, offset + needle.size() };
                    return true;
                }
            }
        }
        else
        {
            size_t limit = last_start;
            if (step == 0)
            {
                if (from.offset < needle.size())
                {
                    continue;
                }
                limit = std::min(last_start, from.offset - needle.size());
            }
            for (size_t offset = limit + 1; offset-- > 0;)
            {
                if (matches_at(text, offset, needle, match_case))
                {
                    start = Position{ index, offset };
                    end = Position{ index, offset + needle.size() };
                    return true;
                }
            }
        }
    }
    return false;
}

void document_stop_merging(Document& document)
{
    document.merge_typing = false;
}

bool document_can_undo(const Document& document)
{
    return document.undo_position > 0;
}

bool document_can_redo(const Document& document)
{
    return document.undo_position < (int)document.undo.size();
}

void document_undo(Document& document, Position& anchor, Position& caret)
{
    if (!document_can_undo(document))
    {
        return;
    }
    document.undo_position--;
    UndoStep& step = document.undo[(size_t)document.undo_position];
    int count = (int)step.paragraphs.size();
    splice(document, step.first, step.count, step.paragraphs);
    step.count = count;
    anchor = document_clamp(document, step.before_anchor);
    caret = document_clamp(document, step.before_caret);
    document.merge_typing = false;
}

void document_redo(Document& document, Position& anchor, Position& caret)
{
    if (!document_can_redo(document))
    {
        return;
    }
    UndoStep& step = document.undo[(size_t)document.undo_position];
    int count = (int)step.paragraphs.size();
    splice(document, step.first, step.count, step.paragraphs);
    step.count = count;
    document.undo_position++;
    caret = document_clamp(document, step.after);
    anchor = caret;
    document.merge_typing = false;
}

const std::vector<float>& document_font_sizes()
{
    return FONT_SIZES;
}

float document_step_size(float size, bool bigger)
{
    if (bigger)
    {
        for (float step : FONT_SIZES)
        {
            if (step > size + 0.01f)
            {
                return step;
            }
        }
        return std::min(MAX_FONT_SIZE, size + 12.0f);
    }
    for (size_t i = FONT_SIZES.size(); i-- > 0;)
    {
        if (FONT_SIZES[i] < size - 0.01f)
        {
            return FONT_SIZES[i];
        }
    }
    return std::max(MIN_FONT_SIZE, size - 1.0f);
}

int document_replace_all(Document& document, const std::string& needle,
                         const std::string& replacement, bool match_case)
{
    if (needle.empty())
    {
        return 0;
    }

    int count = 0;
    int first = -1;
    int last = -1;
    std::vector<Paragraph> changed;
    for (int i = 0; i < (int)document.paragraphs.size(); i++)
    {
        const Paragraph& paragraph = document.paragraphs[(size_t)i];
        Paragraph rebuilt = slice(paragraph, 0, 0);
        size_t copied = 0;
        bool any = false;
        for (size_t offset = 0; offset + needle.size() <= paragraph.text.size();)
        {
            if (!matches_at(paragraph.text, offset, needle, match_case))
            {
                offset++;
                continue;
            }
            append(rebuilt, slice(paragraph, copied, offset));
            Paragraph piece =
                make_paragraph(paragraph.format, format_at_offset(paragraph, offset));
            piece.text = replacement;
            append(rebuilt, piece);
            offset += needle.size();
            copied = offset;
            any = true;
            count++;
        }
        if (!any)
        {
            if (first >= 0)
            {
                changed.push_back(paragraph);
            }
            continue;
        }
        append(rebuilt, slice(paragraph, copied, paragraph.text.size()));
        rebuilt.format = paragraph.format;
        if (first < 0)
        {
            first = i;
        }
        last = i;
        changed.push_back(rebuilt);
    }
    if (first < 0)
    {
        return 0;
    }

    // Unchanged paragraphs after the last match aren't part of the step.
    changed.resize((size_t)(last - first + 1));
    Position start = { first, 0 };
    Position end = { last, 0 };
    replace(document, first, last, changed, start, start, end, false);
    return count;
}

void char_format_apply(CharFormat& format, const CharFormat& value, uint32_t mask)
{
    if ((mask & CHAR_FONT) != 0)
    {
        format.font = value.font;
    }
    if ((mask & CHAR_SIZE) != 0)
    {
        format.size = std::clamp(value.size, MIN_FONT_SIZE, MAX_FONT_SIZE);
    }
    if ((mask & CHAR_GROW) != 0)
    {
        format.size = document_step_size(format.size, true);
    }
    if ((mask & CHAR_SHRINK) != 0)
    {
        format.size = document_step_size(format.size, false);
    }
    if ((mask & CHAR_BOLD) != 0)
    {
        format.bold = value.bold;
    }
    if ((mask & CHAR_ITALIC) != 0)
    {
        format.italic = value.italic;
    }
    if ((mask & CHAR_UNDERLINE) != 0)
    {
        format.underline = value.underline;
    }
    if ((mask & CHAR_STRIKETHROUGH) != 0)
    {
        format.strikethrough = value.strikethrough;
    }
    if ((mask & CHAR_COLOR) != 0)
    {
        format.color = value.color;
    }
    if ((mask & CHAR_HIGHLIGHT) != 0)
    {
        format.highlight = value.highlight;
    }
    if ((mask & CHAR_CODE) != 0)
    {
        format.code = value.code;
    }
    if ((mask & CHAR_LINK) != 0)
    {
        format.link = value.link;
    }
}

uint32_t utf8_decode(const std::string& text, size_t index, size_t& length)
{
    unsigned char c = (unsigned char)text[index];
    size_t left = text.size() - index;
    if (c < 0x80)
    {
        length = 1;
        return c;
    }
    if (c >= 0xF0 && left >= 4)
    {
        length = 4;
        return ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(text[index + 1] & 0x3F) << 12) |
               ((uint32_t)(text[index + 2] & 0x3F) << 6) | (uint32_t)(text[index + 3] & 0x3F);
    }
    if (c >= 0xE0 && left >= 3)
    {
        length = 3;
        return ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(text[index + 1] & 0x3F) << 6) |
               (uint32_t)(text[index + 2] & 0x3F);
    }
    if (c >= 0xC0 && left >= 2)
    {
        length = 2;
        return ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(text[index + 1] & 0x3F);
    }
    length = 1;
    return 0xFFFD;
}

void utf8_append(std::string& text, uint32_t codepoint)
{
    if (codepoint < 0x80)
    {
        text.push_back((char)codepoint);
    }
    else if (codepoint < 0x800)
    {
        text.push_back((char)(0xC0 | (codepoint >> 6)));
        text.push_back((char)(0x80 | (codepoint & 0x3F)));
    }
    else if (codepoint < 0x10000)
    {
        text.push_back((char)(0xE0 | (codepoint >> 12)));
        text.push_back((char)(0x80 | ((codepoint >> 6) & 0x3F)));
        text.push_back((char)(0x80 | (codepoint & 0x3F)));
    }
    else
    {
        text.push_back((char)(0xF0 | (codepoint >> 18)));
        text.push_back((char)(0x80 | ((codepoint >> 12) & 0x3F)));
        text.push_back((char)(0x80 | ((codepoint >> 6) & 0x3F)));
        text.push_back((char)(0x80 | (codepoint & 0x3F)));
    }
}

bool char_format_equal(const CharFormat& a, const CharFormat& b)
{
    return a.font == b.font && a.size == b.size && a.bold == b.bold && a.italic == b.italic &&
           a.underline == b.underline && a.strikethrough == b.strikethrough &&
           a.color == b.color && a.highlight == b.highlight && a.code == b.code &&
           a.raw == b.raw && a.link == b.link && a.picture == b.picture &&
           a.picture_width == b.picture_width && a.picture_height == b.picture_height;
}

static Paragraph make_paragraph(const ParaFormat& format, const CharFormat& char_format)
{
    Paragraph paragraph;
    paragraph.format = format;
    Run run;
    run.format = char_format;
    paragraph.runs.push_back(run);
    return paragraph;
}

static const CharFormat& format_at_offset(const Paragraph& paragraph, size_t offset)
{
    const Run* found = &paragraph.runs[0];
    for (const Run& run : paragraph.runs)
    {
        if (run.start > offset)
        {
            break;
        }
        found = &run;
    }
    return found->format;
}

// Keeps the run invariants: the first run starts at 0, starts strictly increase, none starts
// at or past the end (unless it's the only one), neighbours differ.
static void normalize(Paragraph& paragraph)
{
    if (paragraph.runs.empty())
    {
        paragraph.runs.push_back(Run{});
    }
    std::vector<Run> runs;
    for (const Run& run : paragraph.runs)
    {
        size_t start = std::min(run.start, paragraph.text.size());
        if (!runs.empty() && start <= runs.back().start)
        {
            // Two runs at one place: the later one wins.
            runs.back().format = run.format;
            continue;
        }
        if (!runs.empty() && start >= paragraph.text.size())
        {
            continue;
        }
        runs.push_back(Run{ start, run.format });
    }
    runs[0].start = 0;

    std::vector<Run> merged;
    for (const Run& run : runs)
    {
        if (!merged.empty() && char_format_equal(merged.back().format, run.format))
        {
            continue;
        }
        merged.push_back(run);
    }
    paragraph.runs.swap(merged);
}

// The part of a paragraph from start to end, with its formats. An empty slice keeps the
// format at start, so an emptied paragraph types on in the same format.
static Paragraph slice(const Paragraph& paragraph, size_t start, size_t end)
{
    Paragraph out;
    out.format = paragraph.format;
    out.text = paragraph.text.substr(start, end - start);
    out.runs.push_back(Run{ 0, format_at_offset(paragraph, start) });
    for (const Run& run : paragraph.runs)
    {
        if (run.start > start && run.start < end)
        {
            out.runs.push_back(Run{ run.start - start, run.format });
        }
    }
    normalize(out);
    return out;
}

static void append(Paragraph& paragraph, const Paragraph& other)
{
    if (other.text.empty())
    {
        return;
    }
    if (paragraph.text.empty())
    {
        // Nothing to keep from the empty part but its paragraph format.
        ParaFormat format = paragraph.format;
        paragraph = other;
        paragraph.format = format;
        return;
    }
    size_t base = paragraph.text.size();
    paragraph.text += other.text;
    for (const Run& run : other.runs)
    {
        paragraph.runs.push_back(Run{ base + run.start, run.format });
    }
    normalize(paragraph);
}

// Makes a run start exactly at offset (if it's inside the text).
static void split_runs(Paragraph& paragraph, size_t offset)
{
    if (offset == 0 || offset >= paragraph.text.size())
    {
        return;
    }
    for (size_t i = 0; i < paragraph.runs.size(); i++)
    {
        if (paragraph.runs[i].start == offset)
        {
            return;
        }
        bool last = i + 1 == paragraph.runs.size();
        if (last || paragraph.runs[i + 1].start > offset)
        {
            Run run = { offset, paragraph.runs[i].format };
            paragraph.runs.insert(paragraph.runs.begin() + (ptrdiff_t)i + 1, run);
            return;
        }
    }
}

static void order(Position& a, Position& b)
{
    if (document_compare(a, b) > 0)
    {
        std::swap(a, b);
    }
}

// Puts `with` in place of paragraphs first to last and records the undo step.
static void replace(Document& document, int first, int last, std::vector<Paragraph>& with,
                    Position before_anchor, Position before_caret, Position after, bool typing)
{
    for (Paragraph& paragraph : with)
    {
        normalize(paragraph);
        stamp(document, paragraph);
        forget_source(paragraph);
    }
    // Changed in place (typing, formatting): what separated each paragraph from the next in
    // a Markdown file still holds.
    if ((int)with.size() == last - first + 1)
    {
        for (size_t i = 0; i < with.size(); i++)
        {
            const Paragraph& old = document.paragraphs[(size_t)first + i];
            with[i].source_gap = old.source_gap;
            with[i].source_index = old.source_index;
            with[i].source_key = old.source_key;
        }
    }

    // Typing that continues right where the last typing step ended joins that step: its saved
    // paragraphs are still the ones from before the typing began.
    bool join = typing && document.merge_typing && document.undo_position > 0 &&
                document.undo_position == (int)document.undo.size() &&
                document.saved_position != document.undo_position;
    if (join)
    {
        UndoStep& step = document.undo.back();
        join = step.typing && step.first == first && step.count == 1 && first == last &&
               with.size() == 1 && document_compare(step.after, before_caret) == 0 &&
               document_compare(before_anchor, before_caret) == 0;
    }

    if (join)
    {
        UndoStep& step = document.undo.back();
        splice(document, first, 1, with);
        step.after = after;
        document.merge_typing = true;
        return;
    }

    UndoStep step;
    step.first = first;
    step.count = (int)with.size();
    step.paragraphs.assign(document.paragraphs.begin() + first,
                           document.paragraphs.begin() + last + 1);
    step.before_anchor = before_anchor;
    step.before_caret = before_caret;
    step.after = after;
    step.typing = typing;

    splice(document, first, last - first + 1, with);

    document.undo.resize((size_t)document.undo_position);
    if (document.saved_position > document.undo_position)
    {
        document.saved_position = -1;
    }
    document.undo.push_back(step);
    document.undo_position++;
    if (document.undo.size() > MAX_UNDO_STEPS)
    {
        document.undo.erase(document.undo.begin());
        document.undo_position--;
        document.saved_position = document.saved_position > 0 ? document.saved_position - 1 : -1;
    }
    document.merge_typing = typing;
}

static void stamp(Document& document, Paragraph& paragraph)
{
    paragraph.version = document.next_version++;
}

// Puts `with` in place of `removed` paragraphs from first on; `with` gets the removed ones.
// Keeps the word count and the splice log up to date.
static void splice(Document& document, int first, int removed, std::vector<Paragraph>& with)
{
    std::vector<Paragraph>& paragraphs = document.paragraphs;
    int inserted = (int)with.size();
    for (int i = first; i < first + removed; i++)
    {
        const std::string& text = paragraphs[(size_t)i].text;
        document.words -= count_words(text, 0, text.size());
    }
    for (const Paragraph& paragraph : with)
    {
        document.words += count_words(paragraph.text, 0, paragraph.text.size());
    }

    // Swap where the counts overlap, so a one-paragraph change moves nothing else.
    int common = std::min(removed, inserted);
    for (int i = 0; i < common; i++)
    {
        std::swap(paragraphs[(size_t)(first + i)], with[(size_t)i]);
    }
    auto at = paragraphs.begin() + first + common;
    if (inserted > removed)
    {
        paragraphs.insert(at, std::make_move_iterator(with.begin() + common),
                          std::make_move_iterator(with.end()));
        with.erase(with.begin() + common, with.end());
    }
    else if (removed > inserted)
    {
        auto end = paragraphs.begin() + first + removed;
        with.insert(with.end(), std::make_move_iterator(at), std::make_move_iterator(end));
        paragraphs.erase(at, end);
    }

    document.changes++;
    if (document.splices.size() >= MAX_SPLICES)
    {
        document.splices.clear();
        document.splice_log++;
        return;
    }
    document.splices.push_back(Splice{ first, removed, inserted });
}

// Words in text between two byte offsets: runs of anything but spaces.
static int count_words(const std::string& text, size_t start, size_t end)
{
    int words = 0;
    bool in_word = false;
    size_t length = 0;
    for (size_t offset = start; offset < end; offset += length)
    {
        bool word = char_kind(utf8_decode(text, offset, length)) != CharKind::SPACE;
        if (word && !in_word)
        {
            words++;
        }
        in_word = word;
    }
    return words;
}

static void apply_para_format(ParaFormat& format, const ParaFormat& value, uint32_t mask)
{
    if ((mask & PARA_ALIGN) != 0)
    {
        format.align = value.align;
    }
    if ((mask & PARA_LEFT_INDENT) != 0)
    {
        format.left_indent = std::max(0.0f, value.left_indent);
    }
    if ((mask & PARA_RIGHT_INDENT) != 0)
    {
        format.right_indent = std::max(0.0f, value.right_indent);
    }
    if ((mask & PARA_LINE_SPACING) != 0)
    {
        format.line_spacing = std::clamp(value.line_spacing, 0.5f, 5.0f);
    }
    if ((mask & PARA_SPACE_AFTER) != 0)
    {
        format.space_after = std::max(0.0f, value.space_after);
    }
    if ((mask & PARA_LIST) != 0)
    {
        format.list = value.list;
    }
    if ((mask & PARA_SPACE_BEFORE) != 0)
    {
        format.space_before = std::max(0.0f, value.space_before);
    }
}

static const StyleLook& style_look(Style style)
{
    for (const StyleLook& look : STYLE_LOOKS)
    {
        if (look.style == style)
        {
            return look;
        }
    }
    return STYLE_LOOKS[0];
}

static bool is_heading(Style style)
{
    return style == Style::HEADING_1 || style == Style::HEADING_2 || style == Style::HEADING_3;
}

static void forget_source(Paragraph& paragraph)
{
    paragraph.has_source = false;
    paragraph.source.clear();
    paragraph.source_gap.clear();
    paragraph.source_index = -1;
    paragraph.source_key.clear();
}

static size_t next_offset(const std::string& text, size_t offset)
{
    size_t length = 0;
    utf8_decode(text, offset, length);
    return std::min(text.size(), offset + length);
}

static size_t previous_offset(const std::string& text, size_t offset)
{
    if (offset == 0)
    {
        return 0;
    }
    offset--;
    while (offset > 0 && ((unsigned char)text[offset] & 0xC0) == 0x80)
    {
        offset--;
    }
    return offset;
}

static CharKind char_kind(uint32_t codepoint)
{
    if (codepoint == ' ' || codepoint == '\t' || codepoint == 0x2028 || codepoint == 0xA0 ||
        codepoint == 0x3000 || codepoint == PICTURE_CODEPOINT)
    {
        return CharKind::SPACE;
    }
    if (codepoint >= 0x80 || codepoint == '_' || isalnum((int)codepoint) != 0 || codepoint == '\'')
    {
        return CharKind::WORD;
    }
    return CharKind::PUNCTUATION;
}

static bool equal_letters(char a, char b, bool match_case)
{
    if (match_case)
    {
        return a == b;
    }
    return tolower((unsigned char)a) == tolower((unsigned char)b);
}

static bool matches_at(const std::string& text, size_t offset, const std::string& needle,
                       bool match_case)
{
    for (size_t i = 0; i < needle.size(); i++)
    {
        if (!equal_letters(text[offset + i], needle[i], match_case))
        {
            return false;
        }
    }
    // Never stop in the middle of a character.
    return offset == 0 || ((unsigned char)text[offset] & 0xC0) != 0x80;
}
