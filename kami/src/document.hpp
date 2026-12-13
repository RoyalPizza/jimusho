#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The open document: paragraphs of UTF-8 text with character and paragraph formats, every edit
// to them, and the undo history (docs/design.md, section 6.1). No platform or UI code.

// A line break inside a paragraph (Shift+Enter), U+2028, in UTF-8.
constexpr const char* LINE_BREAK = "\xE2\x80\xA8";
// A picture's place in the text, U+FFFC, in UTF-8; its run's format says which picture.
constexpr const char* PICTURE_CHAR = "\xEF\xBF\xBC";
constexpr uint32_t PICTURE_CODEPOINT = 0xFFFC;

constexpr uint32_t COLOR_AUTOMATIC = 0xFF000000; // black text
constexpr uint32_t NO_HIGHLIGHT = 0;

enum class Align
{
    LEFT,
    CENTER,
    RIGHT,
    JUSTIFY,
};

// Paragraph styles (docs/design.md, section 10.2). RAW holds Markdown Kami doesn't show
// (tables, HTML), written back as it was.
enum class Style
{
    NORMAL,
    HEADING_1,
    HEADING_2,
    HEADING_3,
    QUOTE,
    CODE,
    RAW,
};

enum class ListKind
{
    NONE,
    BULLET,
    NUMBER,
};

struct CharFormat
{
    std::string font = "Calibri";
    float size = 11.0f; // points
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
    uint32_t color = COLOR_AUTOMATIC;  // 0xAARRGGBB
    uint32_t highlight = NO_HIGHLIGHT; // 0: none
    bool code = false;                 // inline code: Consolas on grey
    bool raw = false;                  // Markdown Kami doesn't show, written back as it was
    std::string link;                  // a web address; empty: not a link
    int picture = 0;                   // on PICTURE_CHAR: 1 + its index in the picture table
    float picture_width = 0.0f;        // points on the page; 0: the picture's own size
    float picture_height = 0.0f;
};

// A picture the document shows: the file's bytes as they are, and where it came from.
struct Picture
{
    std::string bytes;   // PNG or JPEG; empty if its file couldn't be read
    bool jpeg = false;   // else PNG
    int pixel_width = 0; // 0 until known
    int pixel_height = 0;
    std::string path; // Markdown: where the file is, as written; empty if embedded
    std::string alt;  // Markdown: the alternative text
};

// Which fields of a CharFormat an edit changes.
constexpr uint32_t CHAR_FONT = 1u << 0;
constexpr uint32_t CHAR_SIZE = 1u << 1;
constexpr uint32_t CHAR_BOLD = 1u << 2;
constexpr uint32_t CHAR_ITALIC = 1u << 3;
constexpr uint32_t CHAR_UNDERLINE = 1u << 4;
constexpr uint32_t CHAR_STRIKETHROUGH = 1u << 5;
constexpr uint32_t CHAR_COLOR = 1u << 6;
constexpr uint32_t CHAR_HIGHLIGHT = 1u << 7;
constexpr uint32_t CHAR_CODE = 1u << 10;
constexpr uint32_t CHAR_LINK = 1u << 11;
constexpr uint32_t CHAR_GROW = 1u << 8;   // each run one size step bigger (value ignored)
constexpr uint32_t CHAR_SHRINK = 1u << 9; // each run one size step smaller

struct ParaFormat
{
    Align align = Align::LEFT;
    float left_indent = 0.0f;  // points
    float right_indent = 0.0f; // points
    float line_spacing = 1.0f; // multiple of a single line
    float space_before = 0.0f; // points
    float space_after = 0.0f;  // points
    Style style = Style::NORMAL;
    ListKind list = ListKind::NONE;
};

constexpr uint32_t PARA_ALIGN = 1u << 0;
constexpr uint32_t PARA_LEFT_INDENT = 1u << 1;
constexpr uint32_t PARA_RIGHT_INDENT = 1u << 2;
constexpr uint32_t PARA_LINE_SPACING = 1u << 3;
constexpr uint32_t PARA_SPACE_AFTER = 1u << 4;
constexpr uint32_t PARA_LIST = 1u << 5;
constexpr uint32_t PARA_SPACE_BEFORE = 1u << 6;
// List nesting: each level is this much more left indent.
constexpr float LIST_LEVEL_POINTS = 36.0f;

// Where a character format starts; it lasts until the next run's start.
struct Run
{
    size_t start = 0;
    CharFormat format;
};

struct Paragraph
{
    std::string text;      // UTF-8, no paragraph marks
    std::vector<Run> runs; // never empty; the first starts at 0; starts strictly increasing
    ParaFormat format;
    uint64_t version = 0; // changes with every change, for the layout cache

    // Markdown read from a file: the exact text this paragraph came from, and what followed
    // it up to the next block, written back as they were while the paragraph is unchanged.
    // Any edit clears them (docs/design.md, section 10.6).
    bool has_source = false;
    std::string source;
    std::string source_gap;
    int source_index = -1;  // its place among the blocks read
    std::string source_key; // its context when read; written as read only in the same one
};

// A place between characters: paragraph index and byte offset in its text.
struct Position
{
    int paragraph = 0;
    size_t offset = 0;
};

// Formatted paragraphs cut out of a document (copy, paste, files), with the pictures their
// runs point to.
struct Fragment
{
    std::vector<Paragraph> paragraphs;
    std::vector<Picture> pictures;
};

// One edit: the paragraphs it replaced, and how many now stand in their place. Undo and redo
// both swap them back.
struct UndoStep
{
    int first = 0;
    int count = 0;
    std::vector<Paragraph> paragraphs;
    Position before_anchor;
    Position before_caret;
    Position after;
    bool typing = false;
};

// One change to the list of paragraphs: `removed` paragraphs from `first` on were replaced by
// `inserted` new ones. The view reads these to update only what changed.
struct Splice
{
    int first = 0;
    int removed = 0;
    int inserted = 0;
};

struct Document
{
    std::vector<Paragraph> paragraphs; // never empty
    std::vector<Picture> pictures;     // only grows until a new document
    std::vector<UndoStep> undo;
    int undo_position = 0;
    int saved_position = 0;
    bool merge_typing = false; // the next typed text may join the last undo step
    uint64_t next_version = 1;
    int words = 0;        // in the whole document, kept up to date by every change
    uint64_t changes = 0; // counts every change, undo and redo included

    // Every change since the log last restarted, oldest first. It restarts, with a new
    // splice_log, for a new document and when it fills up; a reader then starts over.
    std::vector<Splice> splices;
    uint64_t splice_log = 1;
};

// An empty document: one empty paragraph in format (and paragraph format).
void document_init(Document& document, const CharFormat& format,
                   const ParaFormat& paragraph = ParaFormat{});

// Replaces everything with a file's paragraphs and pictures and forgets the undo history.
void document_set(Document& document, Fragment& content);

bool document_is_modified(const Document& document);
void document_mark_saved(Document& document);

// Positions.
int document_compare(Position a, Position b);
Position document_start(const Document& document);
Position document_end(const Document& document);
Position document_clamp(const Document& document, Position p);
Position document_next_char(const Document& document, Position p);
Position document_previous_char(const Document& document, Position p);
Position document_next_word(const Document& document, Position p);
Position document_previous_word(const Document& document, Position p);
// The word around p (for double-click): start and end.
void document_word_at(const Document& document, Position p, Position& start, Position& end);

// The format of the character before p (at the start of a paragraph: of its first character).
CharFormat document_format_at(const Document& document, Position p);

// Replaces the text between a and b (in either order; empty for a plain insert) with text in
// format. '\n' starts a new paragraph with the same paragraph format; '\r' is dropped. typing
// lets consecutive typed text share one undo step. Returns where the inserted text ends.
Position document_insert_text(Document& document, Position a, Position b, const std::string& text,
                              const CharFormat& format, bool typing);

// Deletes between a and b. Returns the start.
Position document_delete(Document& document, Position a, Position b);

// Sets the fields in mask of the character format between a and b.
void document_set_char_format(Document& document, Position a, Position b, const CharFormat& value,
                              uint32_t mask);

// Sets the fields in mask of the paragraph format of paragraphs first to last.
void document_set_para_format(Document& document, int first, int last, const ParaFormat& value,
                              uint32_t mask);

// Moves the left indent of paragraphs first to last by delta points (never below 0).
void document_indent(Document& document, int first, int last, float delta);

// Gives paragraphs first to last a style, with its look (docs/design.md, section 10.2).
void document_set_style(Document& document, int first, int last, Style style);

// The character and paragraph look a style gives, starting from base.
CharFormat style_char_format(Style style, const CharFormat& base);
void style_para_format(Style style, ParaFormat& format);

// Inserts a picture (added to the picture table) in place of the text between a and b, at
// width x height points. Returns where it ends.
Position document_insert_picture(Document& document, Position a, Position b,
                                 const Picture& picture, float width, float height);

// Sets the size of the picture just after p.
void document_set_picture_size(Document& document, Position p, float width, float height);

// A numbered item's number: 1 + the numbered items at its indent just before it (nested
// items between don't count; anything else ends the list).
int document_list_number(const std::vector<Paragraph>& paragraphs, int index);

// How deep a list item is nested, from its left indent: 0 for the outermost level.
int document_list_level(const ParaFormat& format);

// The picture table entry for a run's format, or null.
const Picture* document_picture(const Document& document, const CharFormat& format);

// Copies the formatted text between a and b, with the pictures in it.
void document_copy(const Document& document, Position a, Position b, Fragment& out);

// Replaces the text between a and b with a fragment. Returns where it ends.
Position document_insert_fragment(Document& document, Position a, Position b,
                                  const Fragment& fragment);

// Plain text between a and b, paragraphs joined by separator, line breaks as '\n', pictures
// left out.
std::string document_text(const Document& document, Position a, Position b, const char* separator);

// Words between a and b (whole document if a == b).
int document_word_count(const Document& document, Position a, Position b);

// Finds needle in one paragraph, searching from `from` forward or backward, wrapping around.
// Returns false if it isn't anywhere.
bool document_find(const Document& document, const std::string& needle, Position from,
                   bool forward, bool match_case, Position& start, Position& end);

// Typed text after this starts a new undo step (the caret moved, a format changed).
void document_stop_merging(Document& document);

bool document_can_undo(const Document& document);
bool document_can_redo(const Document& document);
// Undo or redo; anchor and caret get the selection to show.
void document_undo(Document& document, Position& anchor, Position& caret);
void document_redo(Document& document, Position& anchor, Position& caret);

// The standard font sizes the size list offers, and the next one up or down from size.
const std::vector<float>& document_font_sizes();
float document_step_size(float size, bool bigger);

// Replaces every match of needle (within paragraphs) with replacement, as one undo step.
// Returns how many were replaced.
int document_replace_all(Document& document, const std::string& needle,
                         const std::string& replacement, bool match_case);

// Sets the fields in mask of format from value (CHAR_GROW and CHAR_SHRINK step the size).
void char_format_apply(CharFormat& format, const CharFormat& value, uint32_t mask);

// UTF-8 helpers shared with the editor and the file code.
uint32_t utf8_decode(const std::string& text, size_t index, size_t& length);
void utf8_append(std::string& text, uint32_t codepoint);
bool char_format_equal(const CharFormat& a, const CharFormat& b);
