#include "markdown.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

// Space after a block when read, in points (the look only).
constexpr float BLOCK_SPACE_POINTS = 8.0f;

// Blocks of the same kind written next to each other (docs/design.md, section 10.6).
enum class Group
{
    NONE,
    CODE,
    QUOTE,
    RAW,
    LIST,
};

// One line of the file: where it starts and ends (without its '\n').
struct Line
{
    size_t start = 0;
    size_t end = 0;
};

// A paragraph being read, with the bytes of the file it came from.
struct Block
{
    Paragraph paragraph;
    size_t start = 0;
    size_t end = 0;
};

struct MarkdownReader
{
    const std::string* text = nullptr;
    std::vector<Line> lines;
    std::vector<Block> blocks;
    std::vector<Picture> pictures;
    std::vector<int> list_columns; // marker columns of the open list levels
};

// Inline emphasis and links being written, innermost last.
enum class Mark
{
    LINK,
    STRIKE,
    BOLD,
    ITALIC,
};

struct InlineWriter
{
    const std::vector<Picture>* pictures = nullptr;
    std::string out;
    std::string prefix; // what each new line inside the paragraph starts with
    bool line_start = true;
    std::vector<Mark> open;
    std::string link; // the open link's address
    int dropped = 0;
};

static std::string line_text(const MarkdownReader& reader, size_t index);
static int indent_of(const std::string& line);
static bool is_blank(const std::string& line);
static bool fence_start(const std::string& line, char& fence, size_t& length);
static int heading_level(const std::string& line, std::string& content);
static bool is_rule(const std::string& line);
static bool list_marker(const std::string& line, int& column, ListKind& kind, size_t& content);
static bool is_table_separator(const std::string& line);
static bool starts_block(const std::string& line);
static void add_block(MarkdownReader& reader, const Paragraph& paragraph, size_t first_line,
                      size_t last_line);
static void add_raw_lines(MarkdownReader& reader, size_t first, size_t last);
static size_t read_fence(MarkdownReader& reader, size_t index);
static size_t read_quote(MarkdownReader& reader, size_t index);
static size_t read_list_item(MarkdownReader& reader, size_t index);
static size_t read_paragraph(MarkdownReader& reader, size_t index);
static Paragraph make_text_paragraph(MarkdownReader& reader, Style style, ListKind list, int level,
                                     const std::vector<std::string>& lines);
static void parse_inline(MarkdownReader& reader, const std::string& text, size_t begin, size_t end,
                         const CharFormat& format, Paragraph& out);
static void add_text(Paragraph& paragraph, const std::string& text, const CharFormat& format);
static bool find_closing_bracket(const std::string& text, size_t open, size_t end, size_t& close);
static bool parse_destination(const std::string& text, size_t open, size_t end,
                              std::string& destination, bool& titled, size_t& after);
static bool find_emphasis_close(const std::string& text, size_t from, size_t end, char mark,
                                size_t count, size_t& close);
static size_t skip_code_span(const std::string& text, size_t at, size_t end);
static bool is_punctuation(char c);
static bool is_space_char(char c);
static Group group_of(const ParaFormat& format);
static std::string context_key(const std::vector<const Paragraph*>& list, size_t index);
static std::string write_paragraph(const std::vector<const Paragraph*>& list, size_t index,
                                   const std::vector<Paragraph>& all,
                                   const std::vector<Picture>& pictures, int& dropped);
static void write_runs(InlineWriter& writer, const Paragraph& paragraph, bool heading);
static void close_marks(InlineWriter& writer, size_t keep);
static void emit_text(InlineWriter& writer, const std::string& text);
static std::string code_span(const std::string& text);
static std::string destination_text(const std::string& destination);
static std::string generated_gap(const Paragraph& a, const Paragraph& b);

void markdown_read(const std::string& text, Fragment& out)
{
    MarkdownReader reader;
    reader.text = &text;
    size_t start = 0;
    for (size_t i = 0; i <= text.size(); i++)
    {
        if (i == text.size() || text[i] == '\n')
        {
            reader.lines.push_back(Line{ start, i });
            start = i + 1;
        }
    }
    // A final '\n' doesn't start one more line.
    if (!text.empty() && text.back() == '\n')
    {
        reader.lines.pop_back();
    }

    size_t index = 0;
    // Front matter: a block between --- lines at the very start.
    if (!reader.lines.empty() && line_text(reader, 0) == "---")
    {
        for (size_t i = 1; i < reader.lines.size(); i++)
        {
            std::string line = line_text(reader, i);
            if (line == "---" || line == "...")
            {
                add_raw_lines(reader, 0, i);
                index = i + 1;
                break;
            }
        }
    }

    while (index < reader.lines.size())
    {
        std::string line = line_text(reader, index);
        if (is_blank(line))
        {
            index++;
            continue;
        }
        int indent = indent_of(line);
        char fence = 0;
        size_t fence_length = 0;
        std::string content;
        int column = 0;
        ListKind kind = ListKind::NONE;
        size_t item_content = 0;

        if (indent >= 4 && reader.list_columns.empty())
        {
            // Indented code: kept as written.
            size_t last = index;
            while (last + 1 < reader.lines.size() && indent_of(line_text(reader, last + 1)) >= 4 &&
                   !is_blank(line_text(reader, last + 1)))
            {
                last++;
            }
            add_raw_lines(reader, index, last);
            index = last + 1;
            continue;
        }
        if (indent >= 2 && !reader.list_columns.empty() &&
            !list_marker(line, column, kind, item_content) && index > 0 &&
            is_blank(line_text(reader, index - 1)))
        {
            // More of a list item after a blank line: kept as written.
            add_raw_lines(reader, index, index);
            index++;
            continue;
        }
        if (indent < 4 && fence_start(line, fence, fence_length))
        {
            reader.list_columns.clear();
            index = read_fence(reader, index);
            continue;
        }
        int level = indent < 4 ? heading_level(line, content) : 0;
        if (level > 0)
        {
            reader.list_columns.clear();
            if (level > 3)
            {
                add_raw_lines(reader, index, index);
            }
            else
            {
                Style style = level == 1   ? Style::HEADING_1
                              : level == 2 ? Style::HEADING_2
                                           : Style::HEADING_3;
                std::vector<std::string> lines(1, content);
                add_block(reader, make_text_paragraph(reader, style, ListKind::NONE, 0, lines),
                          index, index);
            }
            index++;
            continue;
        }
        if (indent < 4 && is_rule(line))
        {
            reader.list_columns.clear();
            add_raw_lines(reader, index, index);
            index++;
            continue;
        }
        if (indent < 4 && line[(size_t)indent] == '>')
        {
            reader.list_columns.clear();
            index = read_quote(reader, index);
            continue;
        }
        if (list_marker(line, column, kind, item_content))
        {
            index = read_list_item(reader, index);
            continue;
        }
        if (line.find('|') != std::string::npos && index + 1 < reader.lines.size() &&
            is_table_separator(line_text(reader, index + 1)))
        {
            reader.list_columns.clear();
            size_t last = index + 1;
            while (last + 1 < reader.lines.size() &&
                   line_text(reader, last + 1).find('|') != std::string::npos &&
                   !is_blank(line_text(reader, last + 1)))
            {
                last++;
            }
            add_raw_lines(reader, index, last);
            index = last + 1;
            continue;
        }
        if (indent < 4 && line[(size_t)indent] == '<' && (size_t)indent + 1 < line.size() &&
            (isalpha((unsigned char)line[(size_t)indent + 1]) || line[(size_t)indent + 1] == '/' ||
             line[(size_t)indent + 1] == '!' || line[(size_t)indent + 1] == '?'))
        {
            // HTML: kept as written up to a blank line.
            reader.list_columns.clear();
            size_t last = index;
            while (last + 1 < reader.lines.size() && !is_blank(line_text(reader, last + 1)))
            {
                last++;
            }
            add_raw_lines(reader, index, last);
            index = last + 1;
            continue;
        }
        if (indent < 4 && line[(size_t)indent] == '[' && line.find("]:") != std::string::npos)
        {
            // A link reference definition.
            add_raw_lines(reader, index, index);
            index++;
            continue;
        }
        reader.list_columns.clear();
        index = read_paragraph(reader, index);
    }

    // Only blank lines: one empty paragraph holds them.
    if (reader.blocks.empty() && !text.empty())
    {
        Block block;
        block.paragraph.runs.push_back(Run{ 0, CharFormat{} });
        reader.blocks.push_back(block);
    }

    // Each paragraph's source: its bytes, plus what follows up to the next one. Anything before
    // the first belongs to the first.
    for (size_t i = 0; i < reader.blocks.size(); i++)
    {
        Block& block = reader.blocks[i];
        if (i == 0)
        {
            block.start = 0;
        }
        size_t next = i + 1 < reader.blocks.size() ? reader.blocks[i + 1].start : text.size();
        block.paragraph.has_source = true;
        block.paragraph.source = text.substr(block.start, block.end - block.start);
        block.paragraph.source_gap = text.substr(block.end, next - block.end);
        block.paragraph.source_index = (int)i;
    }
    std::vector<const Paragraph*> list;
    for (const Block& block : reader.blocks)
    {
        list.push_back(&block.paragraph);
    }
    for (size_t i = 0; i < reader.blocks.size(); i++)
    {
        reader.blocks[i].paragraph.source_key = context_key(list, i);
    }

    // Space after each block, as Markdown is usually shown; none inside lists, quotes and
    // code. Only the look: it isn't written.
    for (size_t i = 0; i < reader.blocks.size(); i++)
    {
        ParaFormat& format = reader.blocks[i].paragraph.format;
        Group group = group_of(format);
        bool continues = group != Group::NONE && i + 1 < reader.blocks.size() &&
                         group_of(reader.blocks[i + 1].paragraph.format) == group;
        if (!continues && format.style != Style::HEADING_1 && format.style != Style::HEADING_2 &&
            format.style != Style::HEADING_3)
        {
            format.space_after = std::max(format.space_after, BLOCK_SPACE_POINTS);
        }
    }

    out.paragraphs.clear();
    for (Block& block : reader.blocks)
    {
        out.paragraphs.push_back(block.paragraph);
    }
    out.pictures.swap(reader.pictures);
}

void markdown_write(const std::vector<Paragraph>& paragraphs, const std::vector<Picture>& pictures,
                    std::string& out, int& dropped)
{
    out.clear();
    dropped = 0;
    // Markdown can't hold empty paragraphs: they're left out.
    std::vector<const Paragraph*> list;
    for (const Paragraph& paragraph : paragraphs)
    {
        if (paragraph.text.empty() && paragraph.format.style == Style::NORMAL &&
            paragraph.format.list == ListKind::NONE && !paragraph.has_source)
        {
            continue;
        }
        list.push_back(&paragraph);
    }

    // A paragraph is written as read if it's unchanged and in the same context; what follows
    // it as read if it (even edited in place) and the next one were neighbours in the file.
    std::vector<bool> same_context(list.size(), false);
    for (size_t i = 0; i < list.size(); i++)
    {
        same_context[i] =
            list[i]->source_index >= 0 && list[i]->source_key == context_key(list, i);
    }
    for (size_t i = 0; i < list.size(); i++)
    {
        const Paragraph& paragraph = *list[i];
        bool as_read = same_context[i] && paragraph.has_source;
        out +=
            as_read ? paragraph.source : write_paragraph(list, i, paragraphs, pictures, dropped);
        if (i + 1 < list.size())
        {
            bool neighbours = same_context[i] && same_context[i + 1] &&
                              list[i + 1]->source_index == paragraph.source_index + 1;
            out += neighbours ? paragraph.source_gap : generated_gap(paragraph, *list[i + 1]);
        }
        else
        {
            out += same_context[i] ? paragraph.source_gap : "\n";
        }
    }
}

static std::string line_text(const MarkdownReader& reader, size_t index)
{
    const Line& line = reader.lines[index];
    return reader.text->substr(line.start, line.end - line.start);
}

// Leading spaces (a tab counts four).
static int indent_of(const std::string& line)
{
    int indent = 0;
    for (char c : line)
    {
        if (c == ' ')
        {
            indent++;
        }
        else if (c == '\t')
        {
            indent += 4;
        }
        else
        {
            break;
        }
    }
    return indent;
}

static bool is_blank(const std::string& line)
{
    for (char c : line)
    {
        if (c != ' ' && c != '\t' && c != '\r')
        {
            return false;
        }
    }
    return true;
}

static bool fence_start(const std::string& line, char& fence, size_t& length)
{
    size_t at = line.find_first_not_of(' ');
    if (at == std::string::npos || (line[at] != '`' && line[at] != '~'))
    {
        return false;
    }
    fence = line[at];
    length = 0;
    while (at + length < line.size() && line[at + length] == fence)
    {
        length++;
    }
    if (length < 3)
    {
        return false;
    }
    // A backtick fence's info string has no backticks.
    return fence == '~' || line.find('`', at + length) == std::string::npos;
}

static int heading_level(const std::string& line, std::string& content)
{
    size_t at = line.find_first_not_of(' ');
    if (at == std::string::npos || line[at] != '#')
    {
        return 0;
    }
    size_t level = 0;
    while (at + level < line.size() && line[at + level] == '#')
    {
        level++;
    }
    size_t after = at + level;
    if (level > 6 || (after < line.size() && line[after] != ' ' && line[after] != '\t'))
    {
        return 0;
    }
    content = after < line.size() ? line.substr(after + 1) : "";
    // Closing #s and spaces.
    size_t end = content.find_last_not_of(" \t");
    content = end == std::string::npos ? "" : content.substr(0, end + 1);
    size_t hashes = content.find_last_not_of('#');
    if (hashes != content.size() - 1 && (hashes == std::string::npos || content[hashes] == ' '))
    {
        content = hashes == std::string::npos ? "" : content.substr(0, hashes);
        end = content.find_last_not_of(" \t");
        content = end == std::string::npos ? "" : content.substr(0, end + 1);
    }
    size_t begin = content.find_first_not_of(" \t");
    content = begin == std::string::npos ? "" : content.substr(begin);
    return (int)level;
}

static bool is_rule(const std::string& line)
{
    char mark = 0;
    int count = 0;
    for (char c : line)
    {
        if (c == ' ' || c == '\t')
        {
            continue;
        }
        if (c != '-' && c != '*' && c != '_')
        {
            return false;
        }
        if (mark != 0 && c != mark)
        {
            return false;
        }
        mark = c;
        count++;
    }
    return count >= 3;
}

// A list item's marker: "- ", "* ", "+ ", "1. " or "1) ". column is where the marker starts,
// content where the item's text starts.
static bool list_marker(const std::string& line, int& column, ListKind& kind, size_t& content)
{
    size_t at = line.find_first_not_of(" \t");
    if (at == std::string::npos)
    {
        return false;
    }
    column = indent_of(line);
    size_t after = at;
    if (line[at] == '-' || line[at] == '*' || line[at] == '+')
    {
        kind = ListKind::BULLET;
        after = at + 1;
    }
    else
    {
        size_t digits = 0;
        while (at + digits < line.size() && isdigit((unsigned char)line[at + digits]) &&
               digits < 9)
        {
            digits++;
        }
        if (digits == 0 || at + digits >= line.size() ||
            (line[at + digits] != '.' && line[at + digits] != ')'))
        {
            return false;
        }
        kind = ListKind::NUMBER;
        after = at + digits + 1;
    }
    if (after < line.size() && line[after] != ' ' && line[after] != '\t')
    {
        return false;
    }
    content = after < line.size() ? after + 1 : after;
    return true;
}

static bool is_table_separator(const std::string& line)
{
    bool dash = false;
    for (char c : line)
    {
        if (c == '-')
        {
            dash = true;
        }
        else if (c != '|' && c != ':' && c != ' ' && c != '\t')
        {
            return false;
        }
    }
    return dash && line.find('|') != std::string::npos;
}

// Lines that end a paragraph by starting something else.
static bool starts_block(const std::string& line)
{
    if (is_blank(line))
    {
        return true;
    }
    int indent = indent_of(line);
    if (indent >= 4)
    {
        return false;
    }
    char fence = 0;
    size_t length = 0;
    std::string content;
    int column = 0;
    ListKind kind = ListKind::NONE;
    size_t item = 0;
    char first = line[(size_t)indent];
    return fence_start(line, fence, length) || heading_level(line, content) > 0 || is_rule(line) ||
           first == '>' || list_marker(line, column, kind, item) ||
           (first == '<' && (size_t)indent + 1 < line.size() &&
            (isalpha((unsigned char)line[(size_t)indent + 1]) || line[(size_t)indent + 1] == '/'));
}

static void add_block(MarkdownReader& reader, const Paragraph& paragraph, size_t first_line,
                      size_t last_line)
{
    Block block;
    block.paragraph = paragraph;
    block.start = reader.lines[first_line].start;
    block.end = reader.lines[last_line].end;
    reader.blocks.push_back(block);
}

// Lines kept exactly as written, one raw paragraph each.
static void add_raw_lines(MarkdownReader& reader, size_t first, size_t last)
{
    for (size_t i = first; i <= last; i++)
    {
        Paragraph paragraph;
        paragraph.format.style = Style::RAW;
        style_para_format(Style::RAW, paragraph.format);
        paragraph.text = line_text(reader, i);
        CharFormat format = style_char_format(Style::RAW, CharFormat{});
        format.raw = true;
        paragraph.runs.push_back(Run{ 0, format });
        add_block(reader, paragraph, i, i);
    }
}

// A fenced code block: one code paragraph per line. The fences belong to the first and last.
static size_t read_fence(MarkdownReader& reader, size_t index)
{
    std::string open_line = line_text(reader, index);
    char fence = 0;
    size_t length = 0;
    fence_start(open_line, fence, length);
    int indent = indent_of(open_line);

    size_t close = reader.lines.size();
    for (size_t i = index + 1; i < reader.lines.size(); i++)
    {
        std::string line = line_text(reader, i);
        char other = 0;
        size_t other_length = 0;
        if (indent_of(line) < 4 && fence_start(line, other, other_length) && other == fence &&
            other_length >= length &&
            line.find_first_not_of(std::string(" \t") + fence) == std::string::npos)
        {
            close = i;
            break;
        }
    }

    size_t first = index + 1;
    size_t last_line = close < reader.lines.size() ? close : reader.lines.size() - 1;
    CharFormat format = style_char_format(Style::CODE, CharFormat{});
    if (first >= close)
    {
        // No lines: one empty code paragraph holds both fences.
        Paragraph paragraph;
        paragraph.format.style = Style::CODE;
        style_para_format(Style::CODE, paragraph.format);
        paragraph.runs.push_back(Run{ 0, format });
        add_block(reader, paragraph, index, last_line);
        return last_line + 1;
    }
    size_t content_end = std::min(close, reader.lines.size());
    for (size_t i = first; i < content_end; i++)
    {
        std::string line = line_text(reader, i);
        // As much of the fence's own indent as the line has.
        int strip = std::min(indent, indent_of(line));
        Paragraph paragraph;
        paragraph.format.style = Style::CODE;
        style_para_format(Style::CODE, paragraph.format);
        paragraph.text = line.substr((size_t)std::min((int)line.size(), strip));
        paragraph.runs.push_back(Run{ 0, format });
        size_t from = i == first ? index : i;
        size_t to = i + 1 == content_end ? last_line : i;
        add_block(reader, paragraph, from, to);
    }
    return last_line + 1;
}

// A block quote: one quote paragraph per paragraph inside it. Quotes holding other blocks
// (nested quotes, code, lists) are kept as written.
static size_t read_quote(MarkdownReader& reader, size_t index)
{
    size_t last = index;
    while (last + 1 < reader.lines.size())
    {
        std::string line = line_text(reader, last + 1);
        int indent = indent_of(line);
        if (indent >= 4 || is_blank(line) || line[(size_t)indent] != '>')
        {
            break;
        }
        last++;
    }

    std::vector<std::string> contents;
    bool plain = true;
    for (size_t i = index; i <= last; i++)
    {
        std::string line = line_text(reader, i);
        size_t at = line.find('>') + 1;
        if (at < line.size() && line[at] == ' ')
        {
            at++;
        }
        std::string content = line.substr(at);
        char fence = 0;
        size_t length = 0;
        int column = 0;
        ListKind kind = ListKind::NONE;
        size_t item = 0;
        std::string heading;
        if ((!content.empty() && content[0] == '>') || fence_start(content, fence, length) ||
            list_marker(content, column, kind, item) || heading_level(content, heading) > 0)
        {
            plain = false;
        }
        contents.push_back(content);
    }
    if (!plain)
    {
        add_raw_lines(reader, index, last);
        return last + 1;
    }

    size_t start = 0;
    while (start < contents.size())
    {
        if (is_blank(contents[start]))
        {
            start++;
            continue;
        }
        size_t end = start;
        while (end + 1 < contents.size() && !is_blank(contents[end + 1]))
        {
            end++;
        }
        std::vector<std::string> lines(contents.begin() + (ptrdiff_t)start,
                                       contents.begin() + (ptrdiff_t)end + 1);
        add_block(reader, make_text_paragraph(reader, Style::QUOTE, ListKind::NONE, 0, lines),
                  index + start, index + end);
        start = end + 1;
    }
    return last + 1;
}

static size_t read_list_item(MarkdownReader& reader, size_t index)
{
    std::string line = line_text(reader, index);
    int column = 0;
    ListKind kind = ListKind::NONE;
    size_t content = 0;
    list_marker(line, column, kind, content);

    // The item's level from the open levels' marker columns.
    std::vector<int>& columns = reader.list_columns;
    while (!columns.empty() && columns.back() > column + 1)
    {
        columns.pop_back();
    }
    if (columns.empty() || column >= columns.back() + 2)
    {
        columns.push_back(column);
    }
    int level = (int)columns.size() - 1;

    std::vector<std::string> lines(1, line.substr(std::min(content, line.size())));
    size_t last = index;
    while (last + 1 < reader.lines.size())
    {
        std::string next = line_text(reader, last + 1);
        int next_column = 0;
        ListKind next_kind = ListKind::NONE;
        size_t next_content = 0;
        if (is_blank(next) || list_marker(next, next_column, next_kind, next_content) ||
            (indent_of(next) < 2 && starts_block(next)))
        {
            break;
        }
        size_t begin = next.find_first_not_of(" \t");
        lines.push_back(next.substr(begin));
        last++;
    }
    add_block(reader, make_text_paragraph(reader, Style::NORMAL, kind, level, lines), index, last);
    return last + 1;
}

static size_t read_paragraph(MarkdownReader& reader, size_t index)
{
    size_t last = index;
    while (last + 1 < reader.lines.size() && !starts_block(line_text(reader, last + 1)))
    {
        std::string next = line_text(reader, last + 1);
        // A paragraph underlined with === or --- is a heading Kami keeps as written.
        if (next.find_first_not_of(" =") == std::string::npos ||
            next.find_first_not_of(" -") == std::string::npos)
        {
            add_raw_lines(reader, index, last + 1);
            return last + 2;
        }
        last++;
    }
    if (last + 1 < reader.lines.size())
    {
        std::string next = line_text(reader, last + 1);
        if (!is_blank(next) && next.find_first_not_of(" -") == std::string::npos)
        {
            add_raw_lines(reader, index, last + 1);
            return last + 2;
        }
    }
    std::vector<std::string> lines;
    for (size_t i = index; i <= last; i++)
    {
        std::string text = line_text(reader, i);
        size_t begin = text.find_first_not_of(" \t");
        lines.push_back(begin == std::string::npos ? "" : text.substr(begin));
    }
    add_block(reader, make_text_paragraph(reader, Style::NORMAL, ListKind::NONE, 0, lines), index,
              last);
    return last + 1;
}

// A paragraph from its lines: joined by line breaks, then read for inline formatting.
static Paragraph make_text_paragraph(MarkdownReader& reader, Style style, ListKind list, int level,
                                     const std::vector<std::string>& lines)
{
    // A new line inside a paragraph is a space; two trailing spaces or a backslash make it a
    // line break.
    std::string text;
    bool hard_break = false;
    for (size_t i = 0; i < lines.size(); i++)
    {
        std::string line = lines[i];
        size_t end = line.find_last_not_of(" \t");
        bool spaces = end != std::string::npos && line.size() - end - 1 >= 2;
        line = end == std::string::npos ? "" : line.substr(0, end + 1);
        bool backslash = !line.empty() && line.back() == '\\';
        if (i + 1 < lines.size() && backslash)
        {
            line.pop_back();
        }
        if (i > 0)
        {
            text += hard_break ? LINE_BREAK : " ";
        }
        text += line;
        hard_break = spaces || backslash;
    }

    Paragraph paragraph;
    paragraph.format.style = style;
    style_para_format(style, paragraph.format);
    paragraph.format.list = list;
    if (list != ListKind::NONE)
    {
        paragraph.format.left_indent = (float)level * LIST_LEVEL_POINTS;
    }
    CharFormat format = style_char_format(style, CharFormat{});
    parse_inline(reader, text, 0, text.size(), format, paragraph);
    if (paragraph.runs.empty())
    {
        paragraph.runs.push_back(Run{ 0, format });
    }
    return paragraph;
}

// Inline Markdown between begin and end of text, in format, onto the end of out.
static void parse_inline(MarkdownReader& reader, const std::string& text, size_t begin, size_t end,
                         const CharFormat& format, Paragraph& out)
{
    CharFormat raw = format;
    raw.raw = true;
    size_t i = begin;
    std::string literal;
    while (i < end)
    {
        char c = text[i];
        bool special = c == '\\' || c == '`' || c == '!' || c == '[' || c == '<' || c == '*' ||
                       c == '_' || c == '~';
        if (!special)
        {
            literal.push_back(c);
            i++;
            continue;
        }

        if (c == '\\' && i + 1 < end && is_punctuation(text[i + 1]))
        {
            literal.push_back(text[i + 1]);
            i += 2;
            continue;
        }
        if (c == '`')
        {
            size_t count = 0;
            while (i + count < end && text[i + count] == '`')
            {
                count++;
            }
            size_t search = i + count;
            size_t close = std::string::npos;
            while (search < end)
            {
                size_t found = text.find(std::string(count, '`'), search);
                if (found == std::string::npos || found >= end)
                {
                    break;
                }
                size_t run = 0;
                while (found + run < end && text[found + run] == '`')
                {
                    run++;
                }
                if (run == count)
                {
                    close = found;
                    break;
                }
                search = found + run;
            }
            if (close == std::string::npos)
            {
                literal.append(count, '`');
                i += count;
                continue;
            }
            add_text(out, literal, format);
            literal.clear();
            std::string code = text.substr(i + count, close - i - count);
            if (code.size() >= 2 && code.front() == ' ' && code.back() == ' ' &&
                code.find_first_not_of(' ') != std::string::npos)
            {
                code = code.substr(1, code.size() - 2);
            }
            CharFormat code_format = format;
            code_format.code = true;
            add_text(out, code, code_format);
            i = close + count;
            continue;
        }
        if ((c == '!' && i + 1 < end && text[i + 1] == '[') || c == '[')
        {
            bool picture = c == '!';
            size_t open = picture ? i + 1 : i;
            size_t close = 0;
            std::string destination;
            bool titled = false;
            size_t after = 0;
            bool ok = find_closing_bracket(text, open, end, close);
            if (ok && close + 1 < end && text[close + 1] == '(')
            {
                ok = parse_destination(text, close + 1, end, destination, titled, after);
            }
            else if (ok && close + 1 < end && (text[close + 1] == '[' || text[close + 1] == ':'))
            {
                // A reference link: kept as written.
                size_t ref_close = 0;
                if (text[close + 1] == '[' &&
                    find_closing_bracket(text, close + 1, end, ref_close))
                {
                    add_text(out, literal, format);
                    literal.clear();
                    add_text(out, text.substr(i, ref_close + 1 - i), raw);
                    i = ref_close + 1;
                    continue;
                }
                ok = false;
            }
            else
            {
                ok = false;
            }
            bool footnote = open + 1 < end && text[open + 1] == '^';
            if (footnote && find_closing_bracket(text, open, end, close))
            {
                add_text(out, literal, format);
                literal.clear();
                add_text(out, text.substr(i, close + 1 - i), raw);
                i = close + 1;
                continue;
            }
            if (!ok)
            {
                literal.push_back(c);
                i++;
                continue;
            }
            add_text(out, literal, format);
            literal.clear();
            if (titled)
            {
                add_text(out, text.substr(i, after - i), raw);
            }
            else if (picture)
            {
                Picture entry;
                entry.path = destination;
                entry.alt = text.substr(open + 1, close - open - 1);
                reader.pictures.push_back(entry);
                CharFormat picture_format = format;
                picture_format.picture = (int)reader.pictures.size();
                out.runs.push_back(Run{ out.text.size(), picture_format });
                out.text += PICTURE_CHAR;
            }
            else
            {
                CharFormat link_format = format;
                link_format.link = destination;
                parse_inline(reader, text, open + 1, close, link_format, out);
            }
            i = after;
            continue;
        }
        if (c == '<')
        {
            size_t close = text.find('>', i + 1);
            bool tag = close != std::string::npos && close < end && i + 1 < end &&
                       (isalpha((unsigned char)text[i + 1]) || text[i + 1] == '/' ||
                        text[i + 1] == '!' || text[i + 1] == '?');
            if (tag)
            {
                add_text(out, literal, format);
                literal.clear();
                add_text(out, text.substr(i, close + 1 - i), raw);
                i = close + 1;
                continue;
            }
            literal.push_back(c);
            i++;
            continue;
        }
        if (c == '~')
        {
            size_t close = 0;
            if (i + 1 < end && text[i + 1] == '~' && i + 2 < end && !is_space_char(text[i + 2]) &&
                find_emphasis_close(text, i + 2, end, '~', 2, close))
            {
                add_text(out, literal, format);
                literal.clear();
                CharFormat strike = format;
                strike.strikethrough = true;
                parse_inline(reader, text, i + 2, close, strike, out);
                i = close + 2;
                continue;
            }
            literal.push_back(c);
            i++;
            continue;
        }

        // * and _: emphasis.
        size_t count = 0;
        while (i + count < end && text[i + count] == c)
        {
            count++;
        }
        bool before_word = i > begin && isalnum((unsigned char)text[i - 1]);
        bool can_open =
            i + count < end && !is_space_char(text[i + count]) && !(c == '_' && before_word);
        size_t use = std::min(count, (size_t)3);
        size_t close = 0;
        if (!can_open || !find_emphasis_close(text, i + count, end, c, use, close))
        {
            literal.append(count, c);
            i += count;
            continue;
        }
        add_text(out, literal, format);
        literal.clear();
        if (count > use)
        {
            add_text(out, std::string(count - use, c), format);
        }
        CharFormat emphasis = format;
        emphasis.bold = format.bold || use >= 2;
        emphasis.italic = format.italic || use != 2;
        parse_inline(reader, text, i + count, close, emphasis, out);
        i = close + use;
    }
    add_text(out, literal, format);
}

static void add_text(Paragraph& paragraph, const std::string& text, const CharFormat& format)
{
    if (text.empty())
    {
        return;
    }
    if (paragraph.runs.empty() || !char_format_equal(paragraph.runs.back().format, format))
    {
        paragraph.runs.push_back(Run{ paragraph.text.size(), format });
    }
    paragraph.text += text;
}

// The ']' matching the '[' at open, skipping escapes, code and nested brackets.
static bool find_closing_bracket(const std::string& text, size_t open, size_t end, size_t& close)
{
    int depth = 0;
    for (size_t i = open; i < end; i++)
    {
        char c = text[i];
        if (c == '\\')
        {
            i++;
            continue;
        }
        if (c == '`')
        {
            i = skip_code_span(text, i, end) - 1;
            continue;
        }
        if (c == '[')
        {
            depth++;
        }
        else if (c == ']')
        {
            depth--;
            if (depth == 0)
            {
                close = i;
                return true;
            }
        }
    }
    return false;
}

// A link destination in "(...)" starting at open: the address, whether it has a title, and
// where it ends.
static bool parse_destination(const std::string& text, size_t open, size_t end,
                              std::string& destination, bool& titled, size_t& after)
{
    size_t i = open + 1;
    destination.clear();
    titled = false;
    if (i < end && text[i] == '<')
    {
        size_t close = text.find('>', i + 1);
        if (close == std::string::npos || close >= end)
        {
            return false;
        }
        destination = text.substr(i + 1, close - i - 1);
        i = close + 1;
    }
    else
    {
        int depth = 0;
        while (i < end && !is_space_char(text[i]))
        {
            char c = text[i];
            if (c == '\\' && i + 1 < end)
            {
                destination.push_back(text[i + 1]);
                i += 2;
                continue;
            }
            if (c == '(')
            {
                depth++;
            }
            else if (c == ')')
            {
                if (depth == 0)
                {
                    break;
                }
                depth--;
            }
            destination.push_back(c);
            i++;
        }
    }
    while (i < end && is_space_char(text[i]))
    {
        i++;
    }
    if (i < end && (text[i] == '"' || text[i] == '\'' || text[i] == '('))
    {
        char quote = text[i] == '(' ? ')' : text[i];
        size_t close = text.find(quote, i + 1);
        if (close == std::string::npos || close >= end)
        {
            return false;
        }
        titled = true;
        i = close + 1;
        while (i < end && is_space_char(text[i]))
        {
            i++;
        }
    }
    if (i >= end || text[i] != ')')
    {
        return false;
    }
    after = i + 1;
    return true;
}

// The closing run of count marks (or at least count for 3) after from: not after a space, and
// for _ not inside a word.
static bool find_emphasis_close(const std::string& text, size_t from, size_t end, char mark,
                                size_t count, size_t& close)
{
    for (size_t i = from; i < end; i++)
    {
        char c = text[i];
        if (c == '\\')
        {
            i++;
            continue;
        }
        if (c == '`')
        {
            i = skip_code_span(text, i, end) - 1;
            continue;
        }
        if (c != mark)
        {
            continue;
        }
        size_t run = 0;
        while (i + run < end && text[i + run] == mark)
        {
            run++;
        }
        bool after_space = i == from || is_space_char(text[i - 1]);
        bool before_word = i + run < end && isalnum((unsigned char)text[i + run]);
        bool fits = run == count || (count == 3 && run > 3);
        if (fits && !after_space && !(mark == '_' && before_word))
        {
            close = i;
            return true;
        }
        i += run - 1;
    }
    return false;
}

// Past the code span whose backticks start at `at`, or past those backticks if it never
// closes (then they're plain text).
static size_t skip_code_span(const std::string& text, size_t at, size_t end)
{
    size_t count = 0;
    while (at + count < end && text[at + count] == '`')
    {
        count++;
    }
    size_t search = at + count;
    while (search < end)
    {
        size_t found = text.find('`', search);
        if (found == std::string::npos || found >= end)
        {
            break;
        }
        size_t run = 0;
        while (found + run < end && text[found + run] == '`')
        {
            run++;
        }
        if (run == count)
        {
            return found + run;
        }
        search = found + run;
    }
    return at + count;
}

static bool is_punctuation(char c)
{
    return c > ' ' && c < 0x7F && !isalnum((unsigned char)c);
}

static bool is_space_char(char c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

static Group group_of(const ParaFormat& format)
{
    switch (format.style)
    {
        case Style::CODE:
            return Group::CODE;
        case Style::QUOTE:
            return Group::QUOTE;
        case Style::RAW:
            return Group::RAW;
        case Style::NORMAL:
        case Style::HEADING_1:
        case Style::HEADING_2:
        case Style::HEADING_3:
            break;
    }
    return format.list != ListKind::NONE ? Group::LIST : Group::NONE;
}

// What a paragraph's Markdown depends on besides itself: its kind, and whether it continues
// or ends a group of its kind.
static std::string context_key(const std::vector<const Paragraph*>& list, size_t index)
{
    const ParaFormat& format = list[index]->format;
    Group group = group_of(format);
    bool after = group != Group::NONE && index > 0 && group_of(list[index - 1]->format) == group;
    bool before = group != Group::NONE && index + 1 < list.size() &&
                  group_of(list[index + 1]->format) == group;
    char key[64];
    snprintf(key, sizeof(key), "%d/%d/%d/%d%d", (int)format.style, (int)format.list,
             format.list != ListKind::NONE ? document_list_level(format) : 0, after ? 1 : 0,
             before ? 1 : 0);
    return key;
}

static std::string write_paragraph(const std::vector<const Paragraph*>& list, size_t index,
                                   const std::vector<Paragraph>& all,
                                   const std::vector<Picture>& pictures, int& dropped)
{
    const Paragraph& paragraph = *list[index];
    const ParaFormat& format = paragraph.format;
    Group group = group_of(format);
    bool after = index > 0 && group_of(list[index - 1]->format) == group;
    bool before = index + 1 < list.size() && group_of(list[index + 1]->format) == group;

    if (format.style == Style::RAW || format.style == Style::CODE)
    {
        std::string text = paragraph.text;
        size_t found = 0;
        while ((found = text.find(LINE_BREAK, found)) != std::string::npos)
        {
            text.replace(found, 3, "\n");
        }
        found = 0;
        while ((found = text.find(PICTURE_CHAR, found)) != std::string::npos)
        {
            text.erase(found, 3);
        }
        if (format.style == Style::RAW)
        {
            return text;
        }
        return (after ? "" : "```\n") + text + (before ? "" : "\n```");
    }

    InlineWriter writer;
    writer.pictures = &pictures;
    std::string start;
    bool heading = false;
    switch (format.style)
    {
        case Style::HEADING_1:
            start = "# ";
            heading = true;
            break;
        case Style::HEADING_2:
            start = "## ";
            heading = true;
            break;
        case Style::HEADING_3:
            start = "### ";
            heading = true;
            break;
        case Style::QUOTE:
            start = "> ";
            writer.prefix = "> ";
            break;
        case Style::NORMAL:
        case Style::CODE:
        case Style::RAW:
            break;
    }
    if (format.list != ListKind::NONE && !heading)
    {
        std::string indent((size_t)document_list_level(format) * 4, ' ');
        if (format.list == ListKind::BULLET)
        {
            start = indent + "- ";
        }
        else
        {
            // The index in the full list, for the number.
            int full = (int)(list[index] - all.data());
            char number[32];
            snprintf(number, sizeof(number), "%d. ", document_list_number(all, full));
            start = indent + number;
        }
        writer.prefix = std::string(start.size(), ' ');
    }
    // Text right after "> " or "- " can still start a block, so it's escaped like a line's start.
    writer.out = start;
    writer.line_start = true;
    write_runs(writer, paragraph, heading);
    dropped += writer.dropped;
    return writer.out;
}

// The runs as inline Markdown: emphasis and links opened and closed as formats change, with
// spaces kept outside the marks so they still count as marks.
static void write_runs(InlineWriter& writer, const Paragraph& paragraph, bool heading)
{
    std::string pending; // spaces waiting to be written after the next marks close
    for (size_t r = 0; r < paragraph.runs.size(); r++)
    {
        const Run& run = paragraph.runs[r];
        size_t end =
            r + 1 < paragraph.runs.size() ? paragraph.runs[r + 1].start : paragraph.text.size();
        std::string text = paragraph.text.substr(run.start, end - run.start);
        const CharFormat& format = run.format;

        size_t lead = 0;
        while (lead < text.size() && (text[lead] == ' ' || text[lead] == '\t'))
        {
            lead++;
        }
        size_t trail = text.size();
        while (trail > lead && (text[trail - 1] == ' ' || text[trail - 1] == '\t'))
        {
            trail--;
        }
        if (format.code || format.raw)
        {
            lead = 0;
            trail = text.size();
        }
        pending += text.substr(0, lead);
        std::string core = text.substr(lead, trail - lead);
        if (core.empty())
        {
            pending += text.substr(trail);
            continue;
        }

        // Which marks this run wants, outermost first.
        std::vector<Mark> wanted;
        if (!format.link.empty() && format.picture == 0)
        {
            wanted.push_back(Mark::LINK);
        }
        if (format.strikethrough)
        {
            wanted.push_back(Mark::STRIKE);
        }
        if (format.bold && !heading)
        {
            wanted.push_back(Mark::BOLD);
        }
        if (format.italic)
        {
            wanted.push_back(Mark::ITALIC);
        }
        // Keep the open marks this run still wants, up to the first one it doesn't.
        size_t keep = 0;
        while (keep < writer.open.size())
        {
            Mark mark = writer.open[keep];
            bool still = std::find(wanted.begin(), wanted.end(), mark) != wanted.end() &&
                         (mark != Mark::LINK || writer.link == format.link);
            if (!still)
            {
                break;
            }
            keep++;
        }
        close_marks(writer, keep);
        emit_text(writer, pending);
        pending.clear();
        for (Mark mark : wanted)
        {
            if (std::find(writer.open.begin(), writer.open.end(), mark) != writer.open.end())
            {
                continue;
            }
            switch (mark)
            {
                case Mark::LINK:
                    writer.out += "[";
                    writer.link = format.link;
                    break;
                case Mark::STRIKE:
                    writer.out += "~~";
                    break;
                case Mark::BOLD:
                    writer.out += "**";
                    break;
                case Mark::ITALIC:
                    writer.out += "*";
                    break;
            }
            writer.open.push_back(mark);
            writer.line_start = false;
        }

        if (format.picture > 0)
        {
            int index = format.picture - 1;
            const Picture* picture = index < (int)writer.pictures->size()
                                         ? &(*writer.pictures)[(size_t)index]
                                         : nullptr;
            for (size_t i = 0; i + 3 <= core.size(); i += 3)
            {
                if (picture == nullptr || picture->path.empty())
                {
                    writer.dropped++;
                    continue;
                }
                std::string alt = picture->alt;
                writer.out += "![";
                bool line_start = writer.line_start;
                writer.line_start = false;
                emit_text(writer, alt);
                writer.line_start = line_start;
                writer.out += "](" + destination_text(picture->path) + ")";
                writer.line_start = false;
            }
        }
        else if (format.raw)
        {
            writer.out += core;
            writer.line_start = false;
        }
        else if (format.code)
        {
            writer.out += code_span(core);
            writer.line_start = false;
        }
        else
        {
            emit_text(writer, core);
        }
        pending = text.substr(trail);
    }
    close_marks(writer, 0);
    emit_text(writer, pending);
}

// Closes open marks down to the first keep of them.
static void close_marks(InlineWriter& writer, size_t keep)
{
    while (writer.open.size() > keep)
    {
        Mark mark = writer.open.back();
        writer.open.pop_back();
        switch (mark)
        {
            case Mark::LINK:
                writer.out += "](" + destination_text(writer.link) + ")";
                writer.link.clear();
                break;
            case Mark::STRIKE:
                writer.out += "~~";
                break;
            case Mark::BOLD:
                writer.out += "**";
                break;
            case Mark::ITALIC:
                writer.out += "*";
                break;
        }
    }
}

// Text with backslashes before anything that would turn into markup, and line breaks as
// backslash breaks with the paragraph's prefix on the next line.
static void emit_text(InlineWriter& writer, const std::string& text)
{
    std::string& out = writer.out;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text.compare(i, 3, LINE_BREAK) == 0)
        {
            out += "\\\n" + writer.prefix;
            writer.line_start = true;
            i += 2;
            continue;
        }
        if (text.compare(i, 3, PICTURE_CHAR) == 0)
        {
            i += 2;
            continue;
        }
        char c = text[i];
        if (writer.line_start)
        {
            writer.line_start = false;
            // What would start a block at the start of a line.
            if (c == '#' || c == '>' || c == '-' || c == '+' || c == '=' || c == '|')
            {
                out.push_back('\\');
                out.push_back(c);
                continue;
            }
            size_t digits = 0;
            while (i + digits < text.size() && isdigit((unsigned char)text[i + digits]))
            {
                digits++;
            }
            if (digits > 0 && i + digits < text.size() &&
                (text[i + digits] == '.' || text[i + digits] == ')'))
            {
                out += text.substr(i, digits);
                out.push_back('\\');
                out.push_back(text[i + digits]);
                i += digits;
                continue;
            }
        }
        bool escape = c == '\\' || c == '`' || c == '*' || c == '[' || c == ']' || c == '~';
        if (c == '_')
        {
            bool word_before = i > 0 && isalnum((unsigned char)text[i - 1]);
            bool word_after = i + 1 < text.size() && isalnum((unsigned char)text[i + 1]);
            escape = !(word_before && word_after);
        }
        if (c == '<' && i + 1 < text.size())
        {
            char next = text[i + 1];
            escape = isalpha((unsigned char)next) || next == '/' || next == '!' || next == '?';
        }
        if (escape)
        {
            out.push_back('\\');
        }
        out.push_back(c);
    }
}

// Inline code in enough backticks that none inside closes it.
static std::string code_span(const std::string& text)
{
    size_t longest = 0;
    size_t run = 0;
    for (char c : text)
    {
        run = c == '`' ? run + 1 : 0;
        longest = std::max(longest, run);
    }
    std::string fence(longest + 1, '`');
    bool pad = !text.empty() && (text.front() == '`' || text.back() == '`' ||
                                 (text.front() == ' ' && text.back() == ' '));
    return fence + (pad ? " " : "") + text + (pad ? " " : "") + fence;
}

// A link or picture address as Markdown: in <> if it has spaces or parentheses.
static std::string destination_text(const std::string& destination)
{
    if (destination.find_first_of(" ()<>") != std::string::npos)
    {
        std::string out = "<";
        for (char c : destination)
        {
            if (c == '<' || c == '>')
            {
                out.push_back('\\');
            }
            out.push_back(c);
        }
        return out + ">";
    }
    return destination.empty() ? "<>" : destination;
}

// Between two paragraphs written fresh: a new line inside a group, a blank line otherwise.
static std::string generated_gap(const Paragraph& a, const Paragraph& b)
{
    Group first = group_of(a.format);
    Group second = group_of(b.format);
    if (first == second && first == Group::QUOTE)
    {
        return "\n>\n";
    }
    if (first == second && first != Group::NONE)
    {
        return "\n";
    }
    return "\n\n";
}
