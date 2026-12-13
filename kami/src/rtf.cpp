#include "rtf.hpp"

#include "platform.hpp"
#include "text_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <unordered_map>

constexpr float TWIPS_PER_POINT = 20.0f;
constexpr float SINGLE_LINE_TWIPS = 240.0f;
// RTF's size when a file sets none: 12 pt.
constexpr float DEFAULT_RTF_SIZE = 12.0f;
// A bullet's text starts this far right of the bullet (WordPad writes \fi-360).
constexpr int BULLET_HANG_TWIPS = 360;
constexpr const char* FALLBACK_FONT = "Calibri";
constexpr int DEFAULT_CODEPAGE = 1252;
// Inline code is written as Consolas on this highlight, and read back as code.
constexpr uint32_t CODE_HIGHLIGHT = 0xFFEDEDED;
constexpr const char* CODE_FONT = "Consolas";
constexpr uint32_t LINK_COLOR = 0xFF0563C1;
// Word's list level formats (\levelnfc) that are bullets rather than numbers.
constexpr int NFC_BULLET = 23;
constexpr int NFC_NONE = 255;
constexpr int HEX_LINE = 128; // picture data characters per line

// The style sheet Kami writes: number, Kami's style, the name Word knows.
struct StyleName
{
    int number;
    Style style;
    const char* name;
};

static const StyleName STYLE_NAMES[] = {
    { 1, Style::HEADING_1, "heading 1" }, { 2, Style::HEADING_2, "heading 2" },
    { 3, Style::HEADING_3, "heading 3" }, { 4, Style::QUOTE, "Quote" },
    { 5, Style::CODE, "Code" },
};

// Other names read as Kami's styles.
static const StyleName MORE_STYLE_NAMES[] = {
    { 0, Style::HEADING_3, "heading 4" },    { 0, Style::HEADING_3, "heading 5" },
    { 0, Style::HEADING_3, "heading 6" },    { 0, Style::HEADING_1, "title" },
    { 0, Style::QUOTE, "intense quote" },    { 0, Style::QUOTE, "block text" },
    { 0, Style::CODE, "html preformatted" }, { 0, Style::CODE, "source code" },
};

// A font's \fcharset and the Windows code page its \'hh bytes are in.
struct Charset
{
    int charset;
    int codepage;
};

static const Charset CHARSETS[] = {
    { 77, 10000 }, { 128, 932 },  { 129, 949 },  { 130, 1361 }, { 134, 936 },
    { 136, 950 },  { 161, 1253 }, { 162, 1254 }, { 163, 1258 }, { 177, 1255 },
    { 178, 1256 }, { 186, 1257 }, { 204, 1251 }, { 222, 874 },  { 238, 1250 },
};

enum class Destination
{
    TEXT,
    FONT_TABLE,
    COLOR_TABLE,
    BULLET, // WordPad's {\*\pn ...}: says the paragraph is a list item
    STYLESHEET,
    LIST_TABLE,
    LIST_OVERRIDES,
    FIELD_INSTRUCTION,
    PICTURE,
    SKIP,
};

// What a group sets; a group's end restores the outer one.
struct ReaderState
{
    Destination destination = Destination::TEXT;
    int font = -1; // font number; -1: the document's default
    float size = DEFAULT_RTF_SIZE;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
    int color = 0;     // colour table index; 0: automatic
    int highlight = 0; // colour table index; 0: none
    int uc = 1;        // fallback characters after \u
    Align align = Align::LEFT;
    int left_twips = 0;
    int right_twips = 0;
    int first_twips = 0;
    int after_twips = 0;
    int line_twips = 0;
    bool line_multiple = false;
    int list = 0;       // Word's \ls number; 0: not a list paragraph
    int list_level = 0; // Word's \ilvl
    int style = 0;      // \s: the paragraph's style sheet number
    int outline = -1;   // \outlinelevel; -1: none
    int before_twips = 0;
    std::string link; // inside a HYPERLINK field's result
};

struct Reader
{
    const std::string* data = nullptr;
    size_t position = 0;
    ReaderState state;
    std::vector<ReaderState> stack;
    bool ignorable = false;      // \* came before the next control word
    int skip = 0;                // fallback characters still to skip after \u
    uint32_t high_surrogate = 0; // the first half of a \u pair outside 16 bits

    int default_font = 0;
    std::unordered_map<int, std::string> fonts;
    std::unordered_map<int, int> font_codepages; // fonts whose \fcharset names a code page
    int font_entry = 0;
    std::string font_name;
    int codepage = DEFAULT_CODEPAGE; // \ansicpg

    // \'hh bytes waiting to be decoded together (one character may take two of them).
    std::string bytes;
    int bytes_codepage = DEFAULT_CODEPAGE;

    std::vector<uint32_t> colors; // index 0 is "automatic" when the table starts with ';'
    std::vector<bool> color_auto;
    int red = 0;
    int green = 0;
    int blue = 0;
    bool color_set = false;

    ListKind pn = ListKind::NONE; // WordPad's \pn on the paragraph being read

    // The style sheet: number to name.
    std::unordered_map<int, std::string> style_names;
    int style_entry = 0;
    std::string style_name;

    // Word's list table: each list's level formats, and \ls numbers to lists.
    std::unordered_map<int, std::vector<int>> list_formats;
    std::vector<int> levels; // of the list being read
    std::unordered_map<int, int> overrides;
    int override_list = 0;

    std::string field_instruction;

    // The picture being read.
    bool picture_ok = false; // PNG or JPEG
    bool picture_jpeg = false;
    int picture_width = 0; // \picw, \pich
    int picture_height = 0;
    int picture_goal_width = 0; // \picwgoal, \pichgoal: twips
    int picture_goal_height = 0;
    int picture_scale_x = 100;
    int picture_scale_y = 100;
    std::string picture_bytes;
    int picture_nibble = -1;

    Paragraph current;
    std::vector<Paragraph> paragraphs;
    std::vector<Picture> pictures;
};

// Destinations skipped whole even without \*.
static const char* const SKIPPED[] = {
    "info",
    "object",
    "header",
    "headerl",
    "headerr",
    "headerf",
    "footer",
    "footerl",
    "footerr",
    "footerf",
    "footnote",
    "themedata",
    "colorschememapping",
    "datastore",
    "latentstyles",
    "rsidtbl",
    "generator",
    "xmlnstbl",
    "pntext",
    "listtext",
    "bkmkstart",
    "bkmkend",
    "shp",
    "shpinst",
    "nonshppict",
    "filetbl",
    "revtbl",
    "mmathPr",
    "author",
    "operator",
    "title",
    "subject",
    "keywords",
    "comment",
    "doccomm",
    "company",
    "template",
    "userprops",
    "tc",
    "xe",
    "atnid",
    "annotation",
    "pgdsctbl",
    "wgrffmtfilter",
    "nesttableprops",
    "fldtype",
    "docvar",
    "objdata",
    "blipuid",
};

static void read_control(Reader& reader);
static void add_byte(Reader& reader, uint8_t byte);
static void flush_bytes(Reader& reader);
static int current_codepage(const Reader& reader);
static void control_word(Reader& reader, const std::string& word, bool has_parameter,
                         int parameter);
static void text_char(Reader& reader, uint32_t codepoint);
static void end_group(Reader& reader);
static void finish_paragraph(Reader& reader);
static CharFormat current_format(const Reader& reader);
static uint32_t table_color(const Reader& reader, int index, bool& automatic);
static bool is_skipped(const std::string& word);
static void finish_picture(Reader& reader);
static Style style_for(const Reader& reader, const ReaderState& state);
static std::string hyperlink_target(const std::string& instruction);
static void write_paragraph_format(const std::vector<Paragraph>& paragraphs, size_t index,
                                   std::string& out);
static void write_picture(const Picture& picture, const CharFormat& format, std::string& out);
static void append_hex(std::string& out, const std::string& bytes);
static void write_text(const std::string& text, std::string& out);
static int add_unique(std::vector<std::string>& list, const std::string& value);
static int add_color(std::vector<uint32_t>& list, uint32_t color);
static void append_format(std::string& out, const char* format, int value);

bool rtf_detect(const std::string& data)
{
    return data.compare(0, 5, "{\\rtf") == 0;
}

bool rtf_read(const std::string& data, Fragment& out)
{
    if (!rtf_detect(data))
    {
        return false;
    }

    Reader reader;
    reader.data = &data;
    while (reader.position < data.size())
    {
        char c = data[reader.position];
        // Anything but another byte ends a run of bytes waiting to be decoded.
        bool hex_byte =
            c == '\\' && reader.position + 1 < data.size() && data[reader.position + 1] == '\'';
        if (!hex_byte && (uint8_t)c < 0x80)
        {
            flush_bytes(reader);
        }
        if (c == '{')
        {
            reader.stack.push_back(reader.state);
            reader.position++;
            continue;
        }
        if (c == '}')
        {
            end_group(reader);
            reader.position++;
            continue;
        }
        if (c == '\\')
        {
            read_control(reader);
            continue;
        }
        reader.position++;
        if (c == '\r' || c == '\n')
        {
            continue;
        }
        if (reader.skip > 0)
        {
            reader.skip--;
            continue;
        }
        if ((uint8_t)c >= 0x80)
        {
            add_byte(reader, (uint8_t)c);
            continue;
        }
        text_char(reader, (uint32_t)(uint8_t)c);
    }

    flush_bytes(reader);
    if (!reader.current.text.empty() || reader.paragraphs.empty())
    {
        finish_paragraph(reader);
    }
    out.paragraphs.swap(reader.paragraphs);
    out.pictures.swap(reader.pictures);
    return true;
}

void rtf_write(const std::vector<Paragraph>& paragraphs, const std::vector<Picture>& pictures,
               std::string& out)
{
    // Font and colour tables from what the paragraphs use. Colour 0 is "automatic".
    std::vector<std::string> fonts;
    std::vector<uint32_t> colors;
    fonts.push_back(paragraphs.empty() ? FALLBACK_FONT : paragraphs[0].runs[0].format.font);
    for (const Paragraph& paragraph : paragraphs)
    {
        for (const Run& run : paragraph.runs)
        {
            add_unique(fonts, run.format.code ? CODE_FONT : run.format.font);
            if (run.format.color != COLOR_AUTOMATIC)
            {
                add_color(colors, run.format.color);
            }
            if (run.format.highlight != NO_HIGHLIGHT)
            {
                add_color(colors, run.format.highlight);
            }
            if (run.format.code)
            {
                add_color(colors, CODE_HIGHLIGHT);
            }
            if (!run.format.link.empty())
            {
                add_color(colors, LINK_COLOR);
            }
        }
    }

    out = "{\\rtf1\\ansi\\ansicpg1252\\deff0\\nouicompat{\\fonttbl";
    for (size_t i = 0; i < fonts.size(); i++)
    {
        append_format(out, "{\\f%d\\fnil\\fcharset0 ", (int)i);
        write_text(fonts[i], out);
        out += ";}";
    }
    out += "}\r\n{\\colortbl ;";
    for (uint32_t color : colors)
    {
        append_format(out, "\\red%d", (int)((color >> 16) & 0xFF));
        append_format(out, "\\green%d", (int)((color >> 8) & 0xFF));
        append_format(out, "\\blue%d;", (int)(color & 0xFF));
    }
    out += "}\r\n{\\stylesheet{\\s0 Normal;}";
    for (const StyleName& name : STYLE_NAMES)
    {
        append_format(out, "{\\s%d", name.number);
        if (name.number <= 3)
        {
            append_format(out, "\\outlinelevel%d", name.number - 1);
        }
        out += " ";
        out += name.name;
        out += ";}";
    }
    out += "}\r\n\\viewkind4\\uc1\r\n";

    for (size_t p = 0; p < paragraphs.size(); p++)
    {
        const Paragraph& paragraph = paragraphs[p];
        write_paragraph_format(paragraphs, p, out);

        std::string open_link;
        for (size_t r = 0; r < paragraph.runs.size(); r++)
        {
            const Run& run = paragraph.runs[r];
            size_t end = r + 1 < paragraph.runs.size() ? paragraph.runs[r + 1].start
                                                       : paragraph.text.size();
            const CharFormat& chr = run.format;

            // A link is Word's HYPERLINK field around its runs.
            if (chr.link != open_link)
            {
                if (!open_link.empty())
                {
                    out += "}}}";
                }
                if (!chr.link.empty())
                {
                    out += "{\\field{\\*\\fldinst{HYPERLINK \"";
                    std::string target = chr.link;
                    size_t quote = 0;
                    while ((quote = target.find('"', quote)) != std::string::npos)
                    {
                        target.replace(quote, 1, "%22");
                    }
                    write_text(target, out);
                    out += "\"}}{\\fldrslt{";
                }
                open_link = chr.link;
            }

            append_format(out, "\\f%d", add_unique(fonts, chr.code ? CODE_FONT : chr.font));
            append_format(out, "\\fs%d", (int)std::lround(chr.size * 2.0f));
            out += chr.bold ? "\\b" : "\\b0";
            out += chr.italic ? "\\i" : "\\i0";
            out += chr.underline || !chr.link.empty() ? "\\ul" : "\\ulnone";
            out += chr.strikethrough ? "\\strike" : "\\strike0";
            uint32_t shown =
                !chr.link.empty() && chr.color == COLOR_AUTOMATIC ? LINK_COLOR : chr.color;
            int color = shown == COLOR_AUTOMATIC ? 0 : add_color(colors, shown) + 1;
            uint32_t back =
                chr.code && chr.highlight == NO_HIGHLIGHT ? CODE_HIGHLIGHT : chr.highlight;
            int highlight = back == NO_HIGHLIGHT ? 0 : add_color(colors, back) + 1;
            append_format(out, "\\cf%d", color);
            append_format(out, "\\highlight%d ", highlight);

            const Picture* picture = nullptr;
            int index = chr.picture - 1;
            if (index >= 0 && index < (int)pictures.size())
            {
                picture = &pictures[(size_t)index];
            }
            std::string text = paragraph.text.substr(run.start, end - run.start);
            if (picture != nullptr && !picture->bytes.empty())
            {
                for (size_t i = 0; i + 3 <= text.size(); i += 3)
                {
                    write_picture(*picture, chr, out);
                }
            }
            else if (chr.picture == 0)
            {
                write_text(text, out);
            }
        }
        if (!open_link.empty())
        {
            out += "}}}";
        }

        // The last paragraph has no \\par, or reading it back would add an empty one.
        if (p + 1 < paragraphs.size())
        {
            out += "\\par\r\n";
        }
    }
    out += "}\r\n";
}

static void read_control(Reader& reader)
{
    const std::string& data = *reader.data;
    size_t& position = reader.position;
    position++; // the backslash
    if (position >= data.size())
    {
        return;
    }

    char c = data[position];
    if (c == '\'')
    {
        // \'hh: a byte in the file's code page (Windows-1252).
        int value = 0;
        if (position + 2 < data.size())
        {
            char hex[3] = { data[position + 1], data[position + 2], 0 };
            value = (int)strtol(hex, nullptr, 16);
        }
        position = std::min(position + 3, data.size());
        if (reader.skip > 0)
        {
            reader.skip--;
            return;
        }
        add_byte(reader, (uint8_t)value);
        return;
    }

    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
    {
        // A control symbol.
        position++;
        switch (c)
        {
            case '\\':
            case '{':
            case '}':
                if (reader.skip > 0)
                {
                    reader.skip--;
                    return;
                }
                text_char(reader, (uint32_t)(unsigned char)c);
                return;
            case '~':
                text_char(reader, 0xA0);
                return;
            case '_':
                text_char(reader, 0x2011);
                return;
            case '*':
                reader.ignorable = true;
                return;
            case '\r':
            case '\n':
                control_word(reader, "par", false, 0);
                return;
            default:
                return;
        }
    }

    std::string word;
    while (position < data.size() &&
           ((data[position] >= 'a' && data[position] <= 'z') ||
            (data[position] >= 'A' && data[position] <= 'Z')) &&
           word.size() < 32)
    {
        word.push_back(data[position++]);
    }
    bool has_parameter = false;
    bool negative = false;
    long long parameter = 0;
    if (position < data.size() && data[position] == '-')
    {
        negative = true;
        position++;
    }
    while (position < data.size() && data[position] >= '0' && data[position] <= '9')
    {
        has_parameter = true;
        if (parameter < 100000000)
        {
            parameter = parameter * 10 + (data[position] - '0');
        }
        position++;
    }
    if (position < data.size() && data[position] == ' ')
    {
        position++; // the space ends the control word and is not text
    }
    int value = (int)(negative ? -parameter : parameter);
    control_word(reader, word, has_parameter, value);
}

static void control_word(Reader& reader, const std::string& word, bool has_parameter,
                         int parameter)
{
    ReaderState& state = reader.state;
    bool on = !has_parameter || parameter != 0;

    // A destination starts a group's meaning; \* marks one Kami may not know.
    bool ignorable = reader.ignorable;
    reader.ignorable = false;
    if (state.destination == Destination::SKIP)
    {
        return;
    }
    if (word == "fonttbl")
    {
        state.destination = Destination::FONT_TABLE;
        return;
    }
    if (word == "colortbl")
    {
        state.destination = Destination::COLOR_TABLE;
        return;
    }
    if (word == "pn")
    {
        state.destination = Destination::BULLET;
        reader.pn = ListKind::BULLET;
        return;
    }
    if (word == "stylesheet")
    {
        state.destination = Destination::STYLESHEET;
        return;
    }
    if (word == "listtable")
    {
        state.destination = Destination::LIST_TABLE;
        return;
    }
    if (word == "listoverridetable")
    {
        state.destination = Destination::LIST_OVERRIDES;
        return;
    }
    if (word == "fldinst")
    {
        state.destination = Destination::FIELD_INSTRUCTION;
        reader.field_instruction.clear();
        return;
    }
    if (word == "fldrslt")
    {
        state.destination = Destination::TEXT;
        state.link = hyperlink_target(reader.field_instruction);
        return;
    }
    if (word == "shppict")
    {
        return; // Word's picture wrapper: what's inside is read
    }
    if (word == "pict" && state.destination == Destination::TEXT)
    {
        state.destination = Destination::PICTURE;
        reader.picture_ok = false;
        reader.picture_jpeg = false;
        reader.picture_width = 0;
        reader.picture_height = 0;
        reader.picture_goal_width = 0;
        reader.picture_goal_height = 0;
        reader.picture_scale_x = 100;
        reader.picture_scale_y = 100;
        reader.picture_bytes.clear();
        reader.picture_nibble = -1;
        return;
    }
    // Unknown \\* groups are skipped, except character and table styles in the style sheet.
    bool known_style = state.destination == Destination::STYLESHEET &&
                       (word == "cs" || word == "ds" || word == "ts");
    if (is_skipped(word) || (ignorable && !known_style))
    {
        state.destination = Destination::SKIP;
        return;
    }

    if (state.destination == Destination::FONT_TABLE)
    {
        if (word == "f")
        {
            reader.font_entry = parameter;
            reader.font_name.clear();
        }
        else if (word == "fcharset")
        {
            for (const Charset& charset : CHARSETS)
            {
                if (charset.charset == parameter)
                {
                    reader.font_codepages[reader.font_entry] = charset.codepage;
                }
            }
        }
        return;
    }
    if (state.destination == Destination::COLOR_TABLE)
    {
        if (word == "red")
        {
            reader.red = parameter;
            reader.color_set = true;
        }
        else if (word == "green")
        {
            reader.green = parameter;
            reader.color_set = true;
        }
        else if (word == "blue")
        {
            reader.blue = parameter;
            reader.color_set = true;
        }
        return;
    }
    if (state.destination == Destination::BULLET)
    {
        if (word == "pnlvlbody" || word == "pndec" || word == "pnucltr" || word == "pnlcltr" ||
            word == "pnucrm" || word == "pnlcrm")
        {
            reader.pn = ListKind::NUMBER;
        }
        else if (word == "pnlvlblt")
        {
            reader.pn = ListKind::BULLET;
        }
        return;
    }
    if (state.destination == Destination::STYLESHEET)
    {
        if (word == "s" || word == "cs" || word == "ds" || word == "ts")
        {
            reader.style_entry = word == "s" ? parameter : -1;
            reader.style_name.clear();
        }
        return;
    }
    if (state.destination == Destination::LIST_TABLE)
    {
        if (word == "list")
        {
            reader.levels.clear();
        }
        else if (word == "listlevel")
        {
            reader.levels.push_back(0);
        }
        else if (word == "levelnfc" && !reader.levels.empty())
        {
            reader.levels.back() = parameter;
        }
        else if (word == "listid")
        {
            reader.list_formats[parameter] = reader.levels;
        }
        return;
    }
    if (state.destination == Destination::LIST_OVERRIDES)
    {
        if (word == "listid")
        {
            reader.override_list = parameter;
        }
        else if (word == "ls")
        {
            reader.overrides[parameter] = reader.override_list;
        }
        return;
    }
    if (state.destination == Destination::FIELD_INSTRUCTION)
    {
        return;
    }
    if (state.destination == Destination::PICTURE)
    {
        if (word == "pngblip" || word == "jpegblip")
        {
            reader.picture_ok = true;
            reader.picture_jpeg = word == "jpegblip";
        }
        else if (word == "picw")
        {
            reader.picture_width = parameter;
        }
        else if (word == "pich")
        {
            reader.picture_height = parameter;
        }
        else if (word == "picwgoal")
        {
            reader.picture_goal_width = parameter;
        }
        else if (word == "pichgoal")
        {
            reader.picture_goal_height = parameter;
        }
        else if (word == "picscalex")
        {
            reader.picture_scale_x = parameter;
        }
        else if (word == "picscaley")
        {
            reader.picture_scale_y = parameter;
        }
        else if (word == "bin")
        {
            reader.picture_ok = false; // raw binary data: rare, not read
        }
        return;
    }

    // Text destination.
    if (word == "u" && has_parameter)
    {
        uint32_t codepoint = (uint32_t)(parameter < 0 ? parameter + 65536 : parameter);
        reader.skip = state.uc;
        if (codepoint >= 0xD800 && codepoint <= 0xDBFF)
        {
            reader.high_surrogate = codepoint;
            return;
        }
        if (codepoint >= 0xDC00 && codepoint <= 0xDFFF)
        {
            if (reader.high_surrogate != 0)
            {
                text_char(reader, 0x10000 + ((reader.high_surrogate - 0xD800) << 10) +
                                      (codepoint - 0xDC00));
            }
            reader.high_surrogate = 0;
            return;
        }
        reader.high_surrogate = 0;
        text_char(reader, codepoint);
    }
    else if (word == "uc")
    {
        state.uc = std::max(0, parameter);
    }
    else if (word == "deff")
    {
        reader.default_font = parameter;
    }
    else if (word == "ansicpg" && parameter > 0)
    {
        reader.codepage = parameter;
    }
    else if (word == "par" || word == "sect" || word == "page" || word == "row")
    {
        finish_paragraph(reader);
    }
    else if (word == "line")
    {
        text_char(reader, 0x2028);
    }
    else if (word == "tab" || word == "cell" || word == "nestcell")
    {
        text_char(reader, '\t');
    }
    else if (word == "emdash")
    {
        text_char(reader, 0x2014);
    }
    else if (word == "endash")
    {
        text_char(reader, 0x2013);
    }
    else if (word == "bullet")
    {
        text_char(reader, 0x2022);
    }
    else if (word == "lquote")
    {
        text_char(reader, 0x2018);
    }
    else if (word == "rquote")
    {
        text_char(reader, 0x2019);
    }
    else if (word == "ldblquote")
    {
        text_char(reader, 0x201C);
    }
    else if (word == "rdblquote")
    {
        text_char(reader, 0x201D);
    }
    else if (word == "plain")
    {
        int uc = state.uc;
        Destination destination = state.destination;
        ReaderState fresh;
        fresh.align = state.align;
        fresh.left_twips = state.left_twips;
        fresh.right_twips = state.right_twips;
        fresh.first_twips = state.first_twips;
        fresh.after_twips = state.after_twips;
        fresh.line_twips = state.line_twips;
        fresh.line_multiple = state.line_multiple;
        fresh.list = state.list;
        fresh.list_level = state.list_level;
        fresh.style = state.style;
        fresh.outline = state.outline;
        fresh.before_twips = state.before_twips;
        fresh.link = state.link;
        state = fresh;
        state.uc = uc;
        state.destination = destination;
    }
    else if (word == "pard")
    {
        state.align = Align::LEFT;
        state.left_twips = 0;
        state.right_twips = 0;
        state.first_twips = 0;
        state.after_twips = 0;
        state.line_twips = 0;
        state.line_multiple = false;
        state.list = 0;
        state.list_level = 0;
        state.style = 0;
        state.outline = -1;
        state.before_twips = 0;
        reader.pn = ListKind::NONE;
    }
    else if (word == "f")
    {
        state.font = parameter;
    }
    else if (word == "fs")
    {
        state.size = has_parameter && parameter > 0 ? (float)parameter / 2.0f : DEFAULT_RTF_SIZE;
    }
    else if (word == "b")
    {
        state.bold = on;
    }
    else if (word == "i")
    {
        state.italic = on;
    }
    else if (word == "strike" || word == "striked")
    {
        state.strikethrough = on;
    }
    else if (word == "ulnone")
    {
        state.underline = false;
    }
    else if (word.compare(0, 2, "ul") == 0 && word != "ulc")
    {
        state.underline = on;
    }
    else if (word == "cf")
    {
        state.color = parameter;
    }
    else if (word == "highlight" || word == "cb" || word == "chcbpat")
    {
        state.highlight = parameter;
    }
    else if (word == "ql")
    {
        state.align = Align::LEFT;
    }
    else if (word == "qc")
    {
        state.align = Align::CENTER;
    }
    else if (word == "qr")
    {
        state.align = Align::RIGHT;
    }
    else if (word == "qj")
    {
        state.align = Align::JUSTIFY;
    }
    else if (word == "li")
    {
        state.left_twips = parameter;
    }
    else if (word == "ri")
    {
        state.right_twips = parameter;
    }
    else if (word == "fi")
    {
        state.first_twips = parameter;
    }
    else if (word == "sa")
    {
        state.after_twips = parameter;
    }
    else if (word == "sl")
    {
        state.line_twips = parameter;
    }
    else if (word == "slmult")
    {
        state.line_multiple = parameter == 1;
    }
    else if (word == "ls")
    {
        state.list = std::max(1, parameter);
    }
    else if (word == "ilvl")
    {
        state.list_level = std::clamp(parameter, 0, 8);
    }
    else if (word == "s")
    {
        state.style = parameter;
    }
    else if (word == "outlinelevel")
    {
        state.outline = parameter;
    }
    else if (word == "sb")
    {
        state.before_twips = parameter;
    }
}

static void text_char(Reader& reader, uint32_t codepoint)
{
    ReaderState& state = reader.state;
    switch (state.destination)
    {
        case Destination::SKIP:
        case Destination::BULLET:
        case Destination::LIST_TABLE:
        case Destination::LIST_OVERRIDES:
            return;

        case Destination::STYLESHEET:
            if (codepoint == ';')
            {
                if (reader.style_entry >= 0)
                {
                    reader.style_names[reader.style_entry] = reader.style_name;
                }
                reader.style_name.clear();
            }
            else if (codepoint >= ' ')
            {
                utf8_append(reader.style_name, codepoint);
            }
            return;

        case Destination::FIELD_INSTRUCTION:
            utf8_append(reader.field_instruction, codepoint);
            return;

        case Destination::PICTURE:
        {
            int nibble = -1;
            if (codepoint >= '0' && codepoint <= '9')
            {
                nibble = (int)(codepoint - '0');
            }
            else if (codepoint >= 'a' && codepoint <= 'f')
            {
                nibble = (int)(codepoint - 'a') + 10;
            }
            else if (codepoint >= 'A' && codepoint <= 'F')
            {
                nibble = (int)(codepoint - 'A') + 10;
            }
            if (nibble < 0)
            {
                return;
            }
            if (reader.picture_nibble < 0)
            {
                reader.picture_nibble = nibble;
            }
            else
            {
                reader.picture_bytes.push_back((char)((reader.picture_nibble << 4) | nibble));
                reader.picture_nibble = -1;
            }
            return;
        }

        case Destination::FONT_TABLE:
            if (codepoint == ';')
            {
                reader.fonts[reader.font_entry] = reader.font_name;
                reader.font_name.clear();
            }
            else if (codepoint >= ' ')
            {
                utf8_append(reader.font_name, codepoint);
            }
            return;

        case Destination::COLOR_TABLE:
            if (codepoint == ';')
            {
                uint32_t color = 0xFF000000u | ((uint32_t)(reader.red & 0xFF) << 16) |
                                 ((uint32_t)(reader.green & 0xFF) << 8) |
                                 (uint32_t)(reader.blue & 0xFF);
                reader.colors.push_back(color);
                reader.color_auto.push_back(!reader.color_set);
                reader.red = 0;
                reader.green = 0;
                reader.blue = 0;
                reader.color_set = false;
            }
            return;

        case Destination::TEXT:
            break;
    }

    // Control characters other than tab never reach the text, nor stray picture marks.
    if ((codepoint < 0x20 && codepoint != '\t') || codepoint == PICTURE_CODEPOINT)
    {
        return;
    }
    CharFormat format = current_format(reader);
    Paragraph& paragraph = reader.current;
    if (paragraph.runs.empty() || !char_format_equal(paragraph.runs.back().format, format))
    {
        Run run;
        run.start = paragraph.text.size();
        run.format = format;
        paragraph.runs.push_back(run);
    }
    utf8_append(paragraph.text, codepoint);
}

static void end_group(Reader& reader)
{
    // A font table entry that ended without its ';'.
    if (reader.state.destination == Destination::FONT_TABLE && !reader.font_name.empty())
    {
        reader.fonts[reader.font_entry] = reader.font_name;
        reader.font_name.clear();
    }
    reader.skip = 0;
    if (reader.stack.empty())
    {
        return;
    }
    // The document's own closing brace: the last paragraph (which has no \par) ends here,
    // in its own format, before the outer state comes back.
    if (reader.stack.size() == 1 && !reader.current.text.empty())
    {
        finish_paragraph(reader);
    }
    bool picture_ends = reader.state.destination == Destination::PICTURE &&
                        reader.stack.back().destination != Destination::PICTURE;
    reader.state = reader.stack.back();
    reader.stack.pop_back();
    if (picture_ends)
    {
        finish_picture(reader);
    }
}

static void finish_paragraph(Reader& reader)
{
    ReaderState& state = reader.state;
    Paragraph& paragraph = reader.current;
    if (paragraph.runs.empty())
    {
        Run run;
        run.format = current_format(reader);
        paragraph.runs.push_back(run);
    }

    ParaFormat& format = paragraph.format;
    format.align = state.align;
    format.list = reader.pn;
    if (state.list > 0)
    {
        // Word's list: bullet or number by its level's format in the list table.
        format.list = ListKind::BULLET;
        auto override_found = reader.overrides.find(state.list);
        if (override_found != reader.overrides.end())
        {
            auto list = reader.list_formats.find(override_found->second);
            if (list != reader.list_formats.end() && state.list_level < (int)list->second.size())
            {
                int nfc = list->second[(size_t)state.list_level];
                format.list =
                    nfc == NFC_BULLET || nfc == NFC_NONE ? ListKind::BULLET : ListKind::NUMBER;
            }
        }
    }
    format.style = style_for(reader, state);
    if (format.style != Style::NORMAL && format.style != Style::QUOTE)
    {
        format.list = ListKind::NONE;
    }
    format.space_before = std::max(0.0f, (float)state.before_twips / TWIPS_PER_POINT);
    int left = state.left_twips;
    if (format.list != ListKind::NONE && state.first_twips < 0)
    {
        // The bullet hangs into the indent; Kami's left indent is where the bullet sits.
        left += state.first_twips;
    }
    format.left_indent = std::max(0.0f, (float)left / TWIPS_PER_POINT);
    format.right_indent = std::max(0.0f, (float)state.right_twips / TWIPS_PER_POINT);
    format.space_after = std::max(0.0f, (float)state.after_twips / TWIPS_PER_POINT);
    format.line_spacing = 1.0f;
    if (state.line_multiple && state.line_twips > 0)
    {
        format.line_spacing = std::clamp((float)state.line_twips / SINGLE_LINE_TWIPS, 0.5f, 5.0f);
    }

    reader.paragraphs.push_back(paragraph);
    reader.current = Paragraph{};
}

static CharFormat current_format(const Reader& reader)
{
    const ReaderState& state = reader.state;
    CharFormat format;
    int font = state.font >= 0 ? state.font : reader.default_font;
    auto found = reader.fonts.find(font);
    if (found == reader.fonts.end())
    {
        found = reader.fonts.find(reader.default_font);
    }
    format.font =
        found != reader.fonts.end() && !found->second.empty() ? found->second : FALLBACK_FONT;
    format.size = state.size;
    format.bold = state.bold;
    format.italic = state.italic;
    format.underline = state.underline;
    format.strikethrough = state.strikethrough;

    bool automatic = true;
    uint32_t color = table_color(reader, state.color, automatic);
    format.color = automatic ? COLOR_AUTOMATIC : color;
    uint32_t highlight = table_color(reader, state.highlight, automatic);
    format.highlight = automatic || state.highlight == 0 ? NO_HIGHLIGHT : highlight;

    // Kami's own inline code: Consolas on the code highlight.
    if (format.highlight == CODE_HIGHLIGHT && format.font == CODE_FONT)
    {
        format.code = true;
        format.highlight = NO_HIGHLIGHT;
        format.font = FALLBACK_FONT;
    }
    format.link = state.link;
    if (!format.link.empty())
    {
        // A link's look comes from being a link.
        format.underline = false;
        if (format.color == LINK_COLOR)
        {
            format.color = COLOR_AUTOMATIC;
        }
    }
    return format;
}

static uint32_t table_color(const Reader& reader, int index, bool& automatic)
{
    automatic = true;
    if (index < 0 || index >= (int)reader.colors.size())
    {
        return COLOR_AUTOMATIC;
    }
    automatic = reader.color_auto[(size_t)index];
    return reader.colors[(size_t)index];
}

static bool is_skipped(const std::string& word)
{
    for (const char* skipped : SKIPPED)
    {
        if (word == skipped)
        {
            return true;
        }
    }
    return false;
}

static void write_text(const std::string& text, std::string& out)
{
    size_t length = 0;
    for (size_t i = 0; i < text.size(); i += length)
    {
        uint32_t codepoint = utf8_decode(text, i, length);
        if (codepoint == '\\' || codepoint == '{' || codepoint == '}')
        {
            out.push_back('\\');
            out.push_back((char)codepoint);
        }
        else if (codepoint == '\t')
        {
            out += "\\tab ";
        }
        else if (codepoint == 0x2028)
        {
            out += "\\line ";
        }
        else if (codepoint >= 0x20 && codepoint < 0x80)
        {
            out.push_back((char)codepoint);
        }
        else if (codepoint >= 0x10000)
        {
            // Outside the 16-bit range: as a UTF-16 surrogate pair, each with a '?' fallback.
            uint32_t value = codepoint - 0x10000;
            append_format(out, "\\u%d?", (int)(int16_t)(0xD800 + (value >> 10)));
            append_format(out, "\\u%d?", (int)(int16_t)(0xDC00 + (value & 0x3FF)));
        }
        else if (codepoint >= 0x80)
        {
            append_format(out, "\\u%d?", (int)(int16_t)codepoint);
        }
    }
}

static int add_unique(std::vector<std::string>& list, const std::string& value)
{
    auto found = std::find(list.begin(), list.end(), value);
    if (found != list.end())
    {
        return (int)(found - list.begin());
    }
    list.push_back(value);
    return (int)list.size() - 1;
}

static int add_color(std::vector<uint32_t>& list, uint32_t color)
{
    color |= 0xFF000000u;
    auto found = std::find(list.begin(), list.end(), color);
    if (found != list.end())
    {
        return (int)(found - list.begin());
    }
    list.push_back(color);
    return (int)list.size() - 1;
}

static void append_format(std::string& out, const char* format, int value)
{
    char buffer[64];
    snprintf(buffer, sizeof(buffer), format, value);
    out += buffer;
}

// Bytes from \'hh (or raw bytes over 127) are kept until something else comes, so a
// character that takes two bytes (Japanese, Chinese, Korean) is decoded whole.
static void add_byte(Reader& reader, uint8_t byte)
{
    int codepage = current_codepage(reader);
    if (!reader.bytes.empty() && codepage != reader.bytes_codepage)
    {
        flush_bytes(reader);
    }
    reader.bytes_codepage = codepage;
    reader.bytes.push_back((char)byte);
}

static void flush_bytes(Reader& reader)
{
    if (reader.bytes.empty())
    {
        return;
    }
    std::string bytes;
    bytes.swap(reader.bytes);
    std::string utf8;
    if (reader.bytes_codepage != DEFAULT_CODEPAGE &&
        platform_decode_codepage(reader.bytes_codepage, bytes, utf8))
    {
        size_t length = 0;
        for (size_t i = 0; i < utf8.size(); i += length)
        {
            text_char(reader, utf8_decode(utf8, i, length));
        }
        return;
    }
    for (char c : bytes)
    {
        text_char(reader, windows_1252_to_unicode((uint8_t)c));
    }
}

// The code page of the font in use, or the document's.
static int current_codepage(const Reader& reader)
{
    int font = reader.state.font >= 0 ? reader.state.font : reader.default_font;
    if (reader.state.destination == Destination::FONT_TABLE)
    {
        font = reader.font_entry; // a font's own name is in its own character set
    }
    auto found = reader.font_codepages.find(font);
    return found != reader.font_codepages.end() ? found->second : reader.codepage;
}

// The picture that just ended: into the picture table, and its character into the text.
static void finish_picture(Reader& reader)
{
    if (!reader.picture_ok || reader.picture_bytes.empty())
    {
        return;
    }
    Picture picture;
    picture.bytes.swap(reader.picture_bytes);
    picture.jpeg = reader.picture_jpeg;
    picture.pixel_width = std::max(0, reader.picture_width);
    picture.pixel_height = std::max(0, reader.picture_height);
    reader.pictures.push_back(picture);

    CharFormat format = current_format(reader);
    format.picture = (int)reader.pictures.size();
    float width = (float)reader.picture_goal_width / TWIPS_PER_POINT;
    float height = (float)reader.picture_goal_height / TWIPS_PER_POINT;
    format.picture_width = std::max(0.0f, width * (float)reader.picture_scale_x / 100.0f);
    format.picture_height = std::max(0.0f, height * (float)reader.picture_scale_y / 100.0f);
    Paragraph& paragraph = reader.current;
    paragraph.runs.push_back(Run{ paragraph.text.size(), format });
    paragraph.text += PICTURE_CHAR;
}

// The paragraph's style from its style sheet entry's name, or its outline level.
static Style style_for(const Reader& reader, const ReaderState& state)
{
    auto found = reader.style_names.find(state.style);
    if (found != reader.style_names.end() && state.style != 0)
    {
        std::string name;
        for (char c : found->second)
        {
            name.push_back((char)tolower((unsigned char)c));
        }
        for (const StyleName& known : STYLE_NAMES)
        {
            std::string lower;
            for (const char* c = known.name; *c != 0; c++)
            {
                lower.push_back((char)tolower((unsigned char)*c));
            }
            if (name == lower)
            {
                return known.style;
            }
        }
        for (const StyleName& known : MORE_STYLE_NAMES)
        {
            if (name == known.name)
            {
                return known.style;
            }
        }
    }
    if (state.outline == 0)
    {
        return Style::HEADING_1;
    }
    if (state.outline == 1)
    {
        return Style::HEADING_2;
    }
    if (state.outline >= 2 && state.outline <= 8)
    {
        return Style::HEADING_3;
    }
    return Style::NORMAL;
}

// The address in a field instruction like HYPERLINK "https://..."; empty for anything else
// (and for links inside the document, \\l "bookmark").
static std::string hyperlink_target(const std::string& instruction)
{
    size_t at = instruction.find("HYPERLINK");
    if (at == std::string::npos || instruction.find("\\l", at) != std::string::npos)
    {
        return "";
    }
    size_t open = instruction.find('"', at);
    if (open == std::string::npos)
    {
        return "";
    }
    size_t close = instruction.find('"', open + 1);
    if (close == std::string::npos)
    {
        return "";
    }
    return instruction.substr(open + 1, close - open - 1);
}

static void write_paragraph_format(const std::vector<Paragraph>& paragraphs, size_t index,
                                   std::string& out)
{
    const ParaFormat& format = paragraphs[index].format;
    out += "\\pard";
    for (const StyleName& name : STYLE_NAMES)
    {
        if (name.style == format.style)
        {
            append_format(out, "\\s%d", name.number);
            if (name.number <= 3)
            {
                append_format(out, "\\outlinelevel%d", name.number - 1);
            }
        }
    }
    switch (format.align)
    {
        case Align::LEFT:
            break;
        case Align::CENTER:
            out += "\\qc";
            break;
        case Align::RIGHT:
            out += "\\qr";
            break;
        case Align::JUSTIFY:
            out += "\\qj";
            break;
    }

    int left = (int)std::lround(format.left_indent * TWIPS_PER_POINT);
    switch (format.list)
    {
        case ListKind::NONE:
            break;
        case ListKind::BULLET:
            // WordPad's own list markup, which Word reads too.
            out += "{\\pntext\\f0\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf0\\pnindent0{\\pntxtb\\'B7}}";
            append_format(out, "\\fi-%d", BULLET_HANG_TWIPS);
            left += BULLET_HANG_TWIPS;
            break;
        case ListKind::NUMBER:
        {
            int number = document_list_number(paragraphs, (int)index);
            append_format(out, "{\\pntext\\f0 %d.\\tab}", number);
            append_format(
                out, "{\\*\\pn\\pnlvlbody\\pnf0\\pnindent0\\pnstart%d\\pndec{\\pntxta.}}", number);
            append_format(out, "\\fi-%d", BULLET_HANG_TWIPS);
            left += BULLET_HANG_TWIPS;
            break;
        }
    }
    if (left != 0)
    {
        append_format(out, "\\li%d", left);
    }
    if (format.right_indent > 0.0f)
    {
        append_format(out, "\\ri%d", (int)std::lround(format.right_indent * TWIPS_PER_POINT));
    }
    if (format.space_before > 0.0f)
    {
        append_format(out, "\\sb%d", (int)std::lround(format.space_before * TWIPS_PER_POINT));
    }
    if (format.space_after > 0.0f)
    {
        append_format(out, "\\sa%d", (int)std::lround(format.space_after * TWIPS_PER_POINT));
    }
    if (format.line_spacing != 1.0f)
    {
        append_format(out, "\\sl%d\\slmult1",
                      (int)std::lround(format.line_spacing * SINGLE_LINE_TWIPS));
    }
}

static void write_picture(const Picture& picture, const CharFormat& format, std::string& out)
{
    out += picture.jpeg ? "{\\pict\\jpegblip" : "{\\pict\\pngblip";
    float width =
        format.picture_width > 0.0f ? format.picture_width : (float)picture.pixel_width * 0.75f;
    float height =
        format.picture_height > 0.0f ? format.picture_height : (float)picture.pixel_height * 0.75f;
    append_format(out, "\\picw%d", picture.pixel_width);
    append_format(out, "\\pich%d", picture.pixel_height);
    append_format(out, "\\picwgoal%d", (int)std::lround(width * TWIPS_PER_POINT));
    append_format(out, "\\pichgoal%d\r\n", (int)std::lround(height * TWIPS_PER_POINT));
    append_hex(out, picture.bytes);
    out += "}";
}

static void append_hex(std::string& out, const std::string& bytes)
{
    const char* digits = "0123456789abcdef";
    out.reserve(out.size() + bytes.size() * 2 + bytes.size() / (HEX_LINE / 2) * 2 + 2);
    for (size_t i = 0; i < bytes.size(); i++)
    {
        unsigned char byte = (unsigned char)bytes[i];
        out.push_back(digits[byte >> 4]);
        out.push_back(digits[byte & 0x0F]);
        if ((i + 1) % (HEX_LINE / 2) == 0)
        {
            out += "\r\n";
        }
    }
}
