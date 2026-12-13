// Tests for Kami's core: the document and its edits, undo, RTF and plain text files.
// Runs without a window: bin\kami-test.exe. Prints each failure and exits non-zero if any.

#include "document.hpp"
#include "log.hpp"
#include "markdown.hpp"
#include "rtf.hpp"
#include "text_file.hpp"

#include <string>
#include <vector>

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what);
static std::string all_text(const Document& document);
static bool read_rtf(const std::string& data, std::vector<Paragraph>& out);
static Document make_document(const char* text);
static void test_insert_and_paragraphs();
static void test_delete_across_paragraphs();
static void test_undo_redo_and_typing_merge();
static void test_char_format();
static void test_para_format_and_indent();
static void test_copy_paste_fragment();
static void test_words_and_find();
static void test_running_count_and_splices();
static void test_positions_utf8();
static void test_rtf_round_trip();
static void test_rtf_read_wordpad();
static void test_rtf_read_word_extras();
static void test_rtf_garbage();
static void test_rtf_codepages();
static void test_text_encodings();
static void test_styles_and_lists();
static void test_pictures();
static void test_rtf_styles_links_code_pictures();
static void test_markdown_read();
static void test_markdown_unchanged();
static void test_markdown_write();
static void test_markdown_fresh_round_trip();
static void test_markdown_generated();

int main()
{
    test_insert_and_paragraphs();
    test_delete_across_paragraphs();
    test_undo_redo_and_typing_merge();
    test_char_format();
    test_para_format_and_indent();
    test_copy_paste_fragment();
    test_words_and_find();
    test_running_count_and_splices();
    test_positions_utf8();
    test_rtf_round_trip();
    test_rtf_read_wordpad();
    test_rtf_read_word_extras();
    test_rtf_garbage();
    test_rtf_codepages();
    test_text_encodings();
    test_styles_and_lists();
    test_pictures();
    test_rtf_styles_links_code_pictures();
    test_markdown_read();
    test_markdown_unchanged();
    test_markdown_write();
    test_markdown_fresh_round_trip();
    test_markdown_generated();

    if (failures > 0)
    {
        log_error("%d of %d checks failed", failures, checks);
        return 1;
    }
    log_output("ok: %d checks", checks);
    return 0;
}

static void check(bool ok, const char* what)
{
    checks++;
    if (!ok)
    {
        failures++;
        log_error("failed: %s", what);
    }
}

static std::string all_text(const Document& document)
{
    return document_text(document, document_start(document), document_end(document), "|");
}

static bool read_rtf(const std::string& data, std::vector<Paragraph>& out)
{
    Fragment fragment;
    bool ok = rtf_read(data, fragment);
    out = fragment.paragraphs;
    return ok;
}

static Document make_document(const char* text)
{
    Document document;
    document_init(document, CharFormat{});
    document_insert_text(document, Position{}, Position{}, text, CharFormat{}, false);
    // Start each test with no history, like a freshly opened file.
    document.undo.clear();
    document.undo_position = 0;
    document.saved_position = 0;
    return document;
}

static void test_insert_and_paragraphs()
{
    Document document = make_document("Hello world");
    check(all_text(document) == "Hello world", "insert into an empty document");

    Position end = document_insert_text(document, Position{ 0, 5 }, Position{ 0, 5 },
                                        ",\nnew\nline", CharFormat{}, false);
    check(document.paragraphs.size() == 3, "newlines make paragraphs");
    check(all_text(document) == "Hello,|new|line world", "text splits around the insert");
    check(end.paragraph == 2 && end.offset == 4, "insert returns where it ends");

    document_insert_text(document, Position{ 0, 0 }, Position{ 2, 4 }, "X", CharFormat{}, false);
    check(all_text(document) == "X world", "typing over a selection across paragraphs");
}

static void test_delete_across_paragraphs()
{
    Document document = make_document("one\ntwo\nthree");
    Position at = document_delete(document, Position{ 0, 2 }, Position{ 2, 1 });
    check(all_text(document) == "onhree", "delete joins the first and last paragraph");
    check(at.paragraph == 0 && at.offset == 2, "delete returns its start");
    document_delete(document, Position{ 0, 6 }, Position{ 0, 0 });
    check(document.paragraphs.size() == 1 && document.paragraphs[0].text.empty(),
          "delete in either order");
}

static void test_undo_redo_and_typing_merge()
{
    Document document = make_document("");
    Position caret = {};
    const char* letters[] = { "H", "e", "y", " ", "y", "o", "u" };
    for (const char* letter : letters)
    {
        caret = document_insert_text(document, caret, caret, letter, CharFormat{}, true);
    }
    check(all_text(document) == "Hey you", "typing");
    check(document.undo.size() == 2, "typing merges into one step per word");

    Position anchor;
    document_undo(document, anchor, caret);
    check(all_text(document) == "Hey ", "undo removes the last word");
    document_undo(document, anchor, caret);
    check(all_text(document).empty() && !document_is_modified(document),
          "undo back to the saved state is not modified");
    document_redo(document, anchor, caret);
    document_redo(document, anchor, caret);
    check(all_text(document) == "Hey you" && caret.offset == 7, "redo puts it back");

    document_stop_merging(document);
    caret = document_insert_text(document, caret, caret, "!", CharFormat{}, true);
    check(document.undo.size() == 3, "a moved caret starts a new step");
}

static void test_char_format()
{
    Document document = make_document("plain bold plain");
    CharFormat bold;
    bold.bold = true;
    document_set_char_format(document, Position{ 0, 6 }, Position{ 0, 10 }, bold, CHAR_BOLD);
    const Paragraph& paragraph = document.paragraphs[0];
    check(paragraph.runs.size() == 3, "bolding the middle makes three runs");
    check(document_format_at(document, Position{ 0, 8 }).bold, "middle is bold");
    check(!document_format_at(document, Position{ 0, 12 }).bold, "after is not");
    check(document_format_at(document, Position{ 0, 10 }).bold,
          "format at a position is the character before it");

    CharFormat plain;
    document_set_char_format(document, Position{ 0, 0 }, Position{ 0, 16 }, plain, CHAR_BOLD);
    check(document.paragraphs[0].runs.size() == 1, "equal neighbours merge back to one run");

    document_set_char_format(document, Position{ 0, 0 }, Position{ 0, 5 }, plain, CHAR_GROW);
    check(document_format_at(document, Position{ 0, 3 }).size == 12.0f, "grow goes 11 to 12");
}

static void test_para_format_and_indent()
{
    Document document = make_document("a\nb\nc");
    ParaFormat centred;
    centred.align = Align::CENTER;
    centred.list = ListKind::BULLET;
    document_set_para_format(document, 0, 1, centred, PARA_ALIGN | PARA_LIST);
    check(document.paragraphs[0].format.align == Align::CENTER &&
              (document.paragraphs[1].format.list == ListKind::BULLET) &&
              !(document.paragraphs[2].format.list == ListKind::BULLET),
          "paragraph format on a range of paragraphs");
    document_indent(document, 0, 2, 36.0f);
    document_indent(document, 0, 0, -72.0f);
    check(document.paragraphs[0].format.left_indent == 0.0f &&
              document.paragraphs[2].format.left_indent == 36.0f,
          "indent moves and never goes below zero");

    Position caret = document_insert_text(document, Position{ 1, 1 }, Position{ 1, 1 }, "\n",
                                          CharFormat{}, false);
    check((document.paragraphs[2].format.list == ListKind::BULLET) && caret.paragraph == 2,
          "a new paragraph keeps the bullet");
}

static void test_copy_paste_fragment()
{
    Document document = make_document("first line\nsecond line");
    CharFormat red;
    red.color = 0xFFFF0000;
    document_set_char_format(document, Position{ 0, 6 }, Position{ 1, 6 }, red, CHAR_COLOR);
    Fragment fragment;
    document_copy(document, Position{ 0, 6 }, Position{ 1, 6 }, fragment);
    check(fragment.paragraphs.size() == 2 && fragment.paragraphs[0].text == "line" &&
              fragment.paragraphs[1].text == "second",
          "copy cuts partial paragraphs");

    Position end = document_insert_fragment(document, document_end(document),
                                            document_end(document), fragment);
    check(all_text(document) == "first line|second lineline|second", "paste a fragment");
    check(document_format_at(document, Position{ 1, 13 }).color == 0xFFFF0000,
          "pasted text keeps its colour");
    check(end.paragraph == 2 && end.offset == 6, "paste returns where it ends");
}

// The document keeps its word count and a log of changed paragraphs for the view.
static void test_running_count_and_splices()
{
    Document document = make_document("one two\nthree");
    check(document.words == 3, "running count after insert");
    size_t logged = document.splices.size();
    uint64_t log = document.splice_log;

    Position end = document_insert_text(document, Position{ 0, 3 }, Position{ 0, 3 }, " and\nnew",
                                        CharFormat{}, true);
    check(document.words == 5, "running count after inserting a paragraph");
    check(document.splices.size() == logged + 1 && document.splice_log == log,
          "an edit adds one splice");
    const Splice& splice = document.splices.back();
    check(splice.first == 0 && splice.removed == 1 && splice.inserted == 2,
          "the splice says one paragraph became two");

    document_delete(document, Position{ 0, 0 }, end);
    check(document.words == 2, "running count after a delete");
    Position anchor;
    Position caret;
    document_undo(document, anchor, caret);
    check(document.words == 5 && document.paragraphs.size() == 3, "running count after undo");
    document_redo(document, anchor, caret);
    check(document.words == 2, "running count after redo");
    check(document.words == document_word_count(document, Position{}, Position{}),
          "running count matches a full count");

    for (int i = 0; i < 5000; i++)
    {
        document_insert_text(document, Position{ 0, 0 }, Position{ 0, 0 }, "x", CharFormat{},
                             false);
    }
    check(document.splice_log != log && document.splices.size() < 5000,
          "a full splice log restarts");
}

static void test_words_and_find()
{
    Document document = make_document("The cat sat.\nOn the mat");
    check(document_word_count(document, Position{}, Position{}) == 6, "word count");

    Position start;
    Position end;
    check(document_find(document, "THE", Position{ 0, 1 }, true, false, start, end) &&
              start.paragraph == 1 && start.offset == 3,
          "find forward, any case");
    check(!document_find(document, "THE", Position{ 0, 1 }, true, true, start, end),
          "match case finds nothing");
    check(document_find(document, "at", Position{ 1, 0 }, false, false, start, end) &&
              start.paragraph == 0 && start.offset == 9,
          "find backward");
    check(document_find(document, "mat", Position{ 1, 10 }, true, false, start, end) &&
              start.paragraph == 1,
          "find wraps around");

    Position word_start;
    Position word_end;
    document_word_at(document, Position{ 0, 5 }, word_start, word_end);
    check(word_start.offset == 4 && word_end.offset == 7, "word under the caret");
    check(document_next_word(document, Position{ 0, 0 }).offset == 4, "next word");
    check(document_previous_word(document, Position{ 0, 7 }).offset == 4, "previous word");
}

static void test_positions_utf8()
{
    Document document = make_document("紙と筆");
    Position p = document_next_char(document, Position{ 0, 0 });
    check(p.offset == 3, "next character steps over three UTF-8 bytes");
    check(document_clamp(document, Position{ 0, 4 }).offset == 3,
          "clamp never lands inside a character");
    check(document_previous_char(document, Position{ 0, 9 }).offset == 6, "previous character");
}

static void test_rtf_round_trip()
{
    Document document = make_document("Title\nBody with ünïcode 紙 and {braces} \\ slash\n• item");
    CharFormat big;
    big.font = "Georgia";
    big.size = 20.0f;
    big.bold = true;
    big.color = 0xFF3366CC;
    document_set_char_format(document, Position{ 0, 0 }, Position{ 0, 5 }, big,
                             CHAR_FONT | CHAR_SIZE | CHAR_BOLD | CHAR_COLOR);
    CharFormat marked;
    marked.highlight = 0xFFFFFF00;
    marked.italic = true;
    document_set_char_format(document, Position{ 1, 0 }, Position{ 1, 4 }, marked,
                             CHAR_HIGHLIGHT | CHAR_ITALIC);
    ParaFormat format;
    format.align = Align::CENTER;
    format.line_spacing = 1.5f;
    format.space_after = 10.0f;
    document_set_para_format(document, 0, 0, format,
                             PARA_ALIGN | PARA_LINE_SPACING | PARA_SPACE_AFTER);
    format.list = ListKind::BULLET;
    format.left_indent = 36.0f;
    document_set_para_format(document, 2, 2, format, PARA_LIST | PARA_LEFT_INDENT);

    std::string rtf;
    rtf_write(document.paragraphs, document.pictures, rtf);
    std::vector<Paragraph> back;
    check(read_rtf(rtf, back), "reads its own RTF");
    check(back.size() == 3, "same number of paragraphs");
    if (back.size() == 3)
    {
        check(back[1].text == document.paragraphs[1].text, "text survives, Unicode included");
        const CharFormat& title = back[0].runs[0].format;
        check(title.font == "Georgia" && title.size == 20.0f && title.bold &&
                  title.color == 0xFF3366CC,
              "character format survives");
        check(back[1].runs[0].format.highlight == 0xFFFFFF00 && back[1].runs[0].format.italic,
              "highlight and italic survive");
        check(back[0].format.align == Align::CENTER && back[0].format.line_spacing == 1.5f &&
                  back[0].format.space_after == 10.0f,
              "paragraph format survives");
        check((back[2].format.list == ListKind::BULLET) && back[2].format.left_indent == 36.0f,
              "bullet and indent survive");
    }
}

static void test_rtf_read_wordpad()
{
    // What WordPad itself writes for a short letter.
    const char* wordpad =
        "{\\rtf1\\ansi\\ansicpg1252\\deff0\\nouicompat\\deflang1033{\\fonttbl{"
        "\\f0\\fnil\\fcharset0 "
        "Calibri;}{\\f1\\fnil\\fcharset2 Symbol;}}\r\n"
        "{\\colortbl ;\\red255\\green0\\blue0;}\r\n"
        "{\\*\\generator Riched20 10.0.19041}\\viewkind4\\uc1 \r\n"
        "\\pard\\sa200\\sl276\\slmult1\\qc\\b\\f0\\fs22\\lang9 Dear Hana,\\b0\\par\r\n"
        "\\pard\\sa200\\sl276\\slmult1 Caf\\'e9 \\cf1 red\\cf0  and \\u32025?\\par\r\n"
        "\\pard{\\pntext\\f1\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf1\\pnindent0{\\pntxtb\\'B7}}"
        "\\fi-360\\li720\\sa200\\sl276\\slmult1 point\\par\r\n}\r\n";
    std::vector<Paragraph> paragraphs;
    check(read_rtf(wordpad, paragraphs), "reads WordPad's RTF");
    check(paragraphs.size() == 3, "three paragraphs");
    if (paragraphs.size() == 3)
    {
        check(paragraphs[0].text == "Dear Hana," && paragraphs[0].runs[0].format.bold,
              "first paragraph bold");
        check(paragraphs[0].format.align == Align::CENTER &&
                  paragraphs[0].format.space_after == 10.0f,
              "centred, 10 pt after");
        check(paragraphs[0].format.line_spacing > 1.14f &&
                  paragraphs[0].format.line_spacing < 1.16f,
              "1.15 line spacing");
        check(paragraphs[1].text == "Caf\xC3\xA9 red and \xE7\xB4\x99", "\\'e9 and \\u decode");
        check(paragraphs[1].runs.size() == 3 && paragraphs[1].runs[1].format.color == 0xFFFF0000,
              "red run");
        check(paragraphs[2].text == "point" && (paragraphs[2].format.list == ListKind::BULLET) &&
                  paragraphs[2].format.left_indent == 18.0f,
              "bullet paragraph, pntext skipped");
    }
}

static void test_rtf_read_word_extras()
{
    // Word adds styles, fields, pictures and lists.
    const char* word =
        "{\\rtf1\\adeflang1025\\ansi\\deff31507{\\fonttbl{\\f31507\\froman Times New "
        "Roman{\\*\\panose "
        "02020603050405020304};}}"
        "{\\stylesheet{\\ql Normal;}}{\\info{\\author Someone}}"
        "\\pard\\plain\\ls1\\ilvl0 {\\listtext\\f0 1.\\tab}item one\\par"
        "\\pard\\plain {\\field{\\*\\fldinst HYPERLINK \"http://x\"}{\\fldrslt link}} after"
        "{\\pict\\pngblip 89504e47}\\par"
        "\\pard\\plain \\u-10179?\\u-8700?\\'3f end}";
    std::vector<Paragraph> paragraphs;
    check(read_rtf(word, paragraphs), "reads Word-style RTF");
    check(paragraphs.size() == 3, "three paragraphs from Word");
    if (paragraphs.size() == 3)
    {
        check(paragraphs[0].text == "item one" && (paragraphs[0].format.list == ListKind::BULLET),
              "list item becomes a bullet, list text skipped");
        check(paragraphs[1].text == std::string("link after") + PICTURE_CHAR,
              "field result kept, picture read");
        check(paragraphs[1].runs[0].format.link == "http://x", "the field is a link");
        check(paragraphs[2].text == "\xF0\x9F\x98\x84? end",
              "surrogate pair joins into one character");
        check(paragraphs[0].runs[0].format.font == "Times New Roman", "nested font entry");
    }
}

static void test_rtf_garbage()
{
    std::vector<Paragraph> paragraphs;
    check(!read_rtf("hello", paragraphs), "plain text is not RTF");
    check(read_rtf("{\\rtf1 unclosed {group \\b bold", paragraphs) && !paragraphs.empty(),
          "unbalanced groups still read");
    check(read_rtf("{\\rtf1 }}}}} \\'zz \\u \\fs-5 x}", paragraphs), "nonsense doesn't crash");
}

static void test_text_encodings()
{
    std::string text;
    TextInfo info;
    text_decode("\xEF\xBB\xBFline1\r\nline2", text, info);
    check(info.encoding == TextEncoding::UTF8_BOM && info.crlf && text == "line1\nline2",
          "UTF-8 with BOM and CRLF");

    text_decode(std::string("\xFF\xFEh\0i\0\r\0\n\0", 10), text, info);
    check(info.encoding == TextEncoding::UTF16_LE && text == "hi\n", "UTF-16 LE");

    text_decode("caf\xE9\n", text, info);
    check(info.encoding == TextEncoding::WINDOWS_1252 && text == "caf\xC3\xA9\n" && !info.crlf,
          "invalid UTF-8 reads as Windows-1252, LF kept");

    std::string bytes;
    TextInfo utf16 = { TextEncoding::UTF16_LE, true };
    text_encode("a\n\xE7\xB4\x99", utf16, bytes);
    check(bytes == std::string("\xFF\xFE"
                               "a\0\r\0\n\0\x19\x7D",
                               10),
          "encode UTF-16 LE with CRLF");

    std::string round;
    TextInfo back;
    text_decode(bytes, round, back);
    check(round == "a\n\xE7\xB4\x99", "UTF-16 round trip");
}

static void test_rtf_codepages()
{
    // Japanese RTF written with Shift-JIS bytes (code page 932) instead of \u escapes, and a
    // Cyrillic font with its own character set inside a Windows-1252 document.
    const char* japanese = "{\\rtf1\\ansi\\ansicpg932\\deff0{\\fonttbl{\\f0\\fnil\\fcharset128 "
                           "\\'82\\'6c\\'82\\'72 \\'83\\'53\\'83\\'56\\'83\\'62\\'83\\'4e;}}"
                           "\\f0 \\'8e\\'86\\'82\\'c6\\'95\\'4d}";
    std::vector<Paragraph> paragraphs;
    check(read_rtf(japanese, paragraphs) && paragraphs.size() == 1, "reads Shift-JIS RTF");
    if (paragraphs.size() == 1)
    {
        check(paragraphs[0].text == "\xE7\xB4\x99\xE3\x81\xA8\xE7\xAD\x86",
              "two-byte characters decode");
        check(paragraphs[0].runs[0].format.font ==
                  "\xEF\xBC\xAD\xEF\xBC\xB3 \xE3\x82\xB4\xE3\x82\xB7\xE3\x83\x83\xE3\x82\xAF",
              "font name in its own character set");
    }

    const char* cyrillic =
        "{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0 Arial;}{\\f1\\fcharset204 Arial;}}"
        "\\f0 caf\\'e9 \\f1 \\'cf\\'f0\\'e8}";
    check(read_rtf(cyrillic, paragraphs) && paragraphs.size() == 1 &&
              paragraphs[0].text == "caf\xC3\xA9 \xD0\x9F\xD1\x80\xD0\xB8",
          "per-font code page beside Windows-1252");
}

static void test_styles_and_lists()
{
    Document document = make_document("Title\nbody");
    document_set_style(document, 0, 0, Style::HEADING_1);
    const Paragraph& title = document.paragraphs[0];
    check(title.format.style == Style::HEADING_1 && title.runs[0].format.bold &&
              title.runs[0].format.size == 20.0f && title.format.space_before > 0.0f,
          "a heading style sets its look");
    Position caret = document_insert_text(document, Position{ 0, 5 }, Position{ 0, 5 }, "\n",
                                          title.runs[0].format, false);
    check(caret.paragraph == 1 && document.paragraphs[1].format.style == Style::NORMAL &&
              !document.paragraphs[1].runs[0].format.bold,
          "Enter at the end of a heading starts a Normal paragraph");

    Document list = make_document("one\ntwo\nnested\nthree\nafter");
    ParaFormat numbered;
    numbered.list = ListKind::NUMBER;
    document_set_para_format(list, 0, 3, numbered, PARA_LIST);
    document_indent(list, 2, 2, LIST_LEVEL_POINTS);
    check(document_list_number(list.paragraphs, 0) == 1 &&
              document_list_number(list.paragraphs, 1) == 2 &&
              document_list_number(list.paragraphs, 2) == 1 &&
              document_list_number(list.paragraphs, 3) == 3,
          "numbers count at their level and skip nested items");
    check(document_list_level(list.paragraphs[2].format) == 1, "nesting level from the indent");
}

static void test_pictures()
{
    Document document = make_document("ab");
    Picture picture;
    picture.bytes = "fake";
    picture.pixel_width = 40;
    picture.pixel_height = 20;
    Position end = document_insert_picture(document, Position{ 0, 1 }, Position{ 0, 1 }, picture,
                                           30.0f, 15.0f);
    const Paragraph& paragraph = document.paragraphs[0];
    check(paragraph.text == std::string("a") + PICTURE_CHAR + "b" && end.offset == 4,
          "a picture is one character");
    check(document_picture(document, paragraph.runs[1].format) != nullptr &&
              paragraph.runs[1].format.picture_width == 30.0f,
          "its run points into the picture table");
    check(document_text(document, document_start(document), document_end(document), "") == "ab",
          "plain text leaves pictures out");
    Position typed =
        document_insert_text(document, end, end, "c", document_format_at(document, end), true);
    check(document_format_at(document, typed).picture == 0, "text typed after it isn't a picture");
    Fragment fragment;
    document_copy(document, Position{ 0, 0 }, document_end(document), fragment);
    check(fragment.pictures.size() == 1 && fragment.paragraphs[0].runs[1].format.picture == 1,
          "a copy carries its pictures");
    document_set_picture_size(document, Position{ 0, 1 }, 60.0f, 30.0f);
    check(document_format_at(document, Position{ 0, 4 }).picture_width == 60.0f,
          "a picture can be resized");
}

static void test_rtf_styles_links_code_pictures()
{
    Document document = make_document("Heading\nfirst\nsecond\nsee link and code\nquote");
    document_set_style(document, 0, 0, Style::HEADING_2);
    document_set_style(document, 4, 4, Style::QUOTE);
    ParaFormat numbered;
    numbered.list = ListKind::NUMBER;
    document_set_para_format(document, 1, 2, numbered, PARA_LIST);
    CharFormat link;
    link.link = "https://example.com/a";
    document_set_char_format(document, Position{ 3, 4 }, Position{ 3, 8 }, link, CHAR_LINK);
    CharFormat code;
    code.code = true;
    document_set_char_format(document, Position{ 3, 13 }, Position{ 3, 17 }, code, CHAR_CODE);
    Picture picture;
    picture.bytes = std::string("\x89PNG\r\n\x1a\n", 8) + "data";
    picture.pixel_width = 2;
    picture.pixel_height = 3;
    document_insert_picture(document, Position{ 2, 6 }, Position{ 2, 6 }, picture, 24.0f, 36.0f);

    std::string rtf;
    rtf_write(document.paragraphs, document.pictures, rtf);
    Fragment back;
    check(rtf_read(rtf, back) && back.paragraphs.size() == 5, "reads styles and lists back");
    if (back.paragraphs.size() != 5)
    {
        return;
    }
    check(back.paragraphs[0].format.style == Style::HEADING_2, "heading style survives");
    check(back.paragraphs[4].format.style == Style::QUOTE, "quote style survives");
    check(back.paragraphs[1].format.list == ListKind::NUMBER &&
              back.paragraphs[2].format.list == ListKind::NUMBER,
          "numbered list survives");
    const Paragraph& linked = back.paragraphs[3];
    bool found_link = false;
    bool found_code = false;
    for (const Run& run : linked.runs)
    {
        found_link = found_link || run.format.link == "https://example.com/a";
        found_code = found_code || run.format.code;
    }
    check(linked.text == "see link and code", "text around a link survives");
    check(found_link, "link survives");
    check(found_code, "inline code survives");
    check(back.pictures.size() == 1 && back.pictures[0].bytes == picture.bytes &&
              back.pictures[0].pixel_width == 2,
          "picture bytes survive");
    const Paragraph& with_picture = back.paragraphs[2];
    check(with_picture.text == std::string("second") + PICTURE_CHAR, "picture's place survives");
    bool sized = false;
    for (const Run& run : with_picture.runs)
    {
        sized = sized || (run.format.picture == 1 && run.format.picture_width == 24.0f &&
                          run.format.picture_height == 36.0f);
    }
    check(sized, "picture size survives");
}

static void test_markdown_read()
{
    const char* text = "# Title\n"
                       "\n"
                       "Some **bold**, *italic*, ~~gone~~, `code` and [a link](https://x.y).\n"
                       "Second line.\n"
                       "\n"
                       "- one\n"
                       "- two\n"
                       "    - nested\n"
                       "1. first\n"
                       "2. second\n"
                       "\n"
                       "> quoted\n"
                       "\n"
                       "```cpp\n"
                       "int x = 1;\n"
                       "```\n"
                       "\n"
                       "| a | b |\n"
                       "|---|---|\n"
                       "| 1 | 2 |\n"
                       "\n"
                       "![cat](images/cat.png) snake_case \\*not\\*\n";
    Fragment out;
    markdown_read(text, out);
    std::vector<Paragraph>& p = out.paragraphs;
    check(p.size() == 13, "Markdown blocks become paragraphs");
    if (p.size() != 13)
    {
        for (const Paragraph& paragraph : p)
        {
            log_error("  [%d] %s", (int)paragraph.format.style, paragraph.text.c_str());
        }
        return;
    }
    check(p[0].format.style == Style::HEADING_1 && p[0].text == "Title", "heading");
    std::string expected = "Some bold, italic, gone, code and a link. Second line.";
    check(p[1].text == expected, "inline marks go, a new line in a paragraph is a space");
    bool bold = false;
    bool italic = false;
    bool strike = false;
    bool code = false;
    bool link = false;
    for (const Run& run : p[1].runs)
    {
        bold = bold || run.format.bold;
        italic = italic || run.format.italic;
        strike = strike || run.format.strikethrough;
        code = code || run.format.code;
        link = link || run.format.link == "https://x.y";
    }
    check(bold && italic && strike && code && link, "inline formats are read");
    check(p[2].format.list == ListKind::BULLET && p[3].format.list == ListKind::BULLET &&
              document_list_level(p[4].format) == 1,
          "bullets and nesting");
    check(p[5].format.list == ListKind::NUMBER && p[6].format.list == ListKind::NUMBER,
          "numbered items");
    check(p[7].format.style == Style::QUOTE && p[7].text == "quoted", "quote");
    check(p[8].format.style == Style::CODE && p[8].text == "int x = 1;", "fenced code");
    check(p[9].format.style == Style::RAW && p[9].text == "| a | b |" &&
              p[11].format.style == Style::RAW,
          "a table is kept as raw lines");
    check(out.pictures.size() == 1 && out.pictures[0].path == "images/cat.png" &&
              out.pictures[0].alt == "cat",
          "picture path and alt");
    check(p[12].text == std::string(PICTURE_CHAR) + " snake_case *not*",
          "underscores inside words and escapes stay text");
}

static void test_markdown_unchanged()
{
    // Odd spacing, a loose list, HTML, a deep heading and odd markers: all must come back
    // exactly when nothing changed.
    const char* text = "\n# Title #\n"
                       "\n\n"
                       "Text with  double  spaces and a <br> tag\n"
                       "* star bullet\n"
                       "\n"
                       "* loose item\n"
                       "\n"
                       "#### Deep heading\n"
                       "<div>\n"
                       "html\n"
                       "</div>\n"
                       "\n"
                       "3) three\n"
                       "Setext\n"
                       "======\n"
                       "> a\n"
                       ">\n"
                       "> b\n"
                       "Final line without newline";
    Fragment out;
    markdown_read(text, out);
    std::string written;
    int dropped = 0;
    markdown_write(out.paragraphs, out.pictures, written, dropped);
    check(written == text, "an unchanged Markdown file is written back byte for byte");

    // Editing one paragraph changes only that one.
    Document document;
    document_set(document, out);
    int index = -1;
    for (int i = 0; i < (int)document.paragraphs.size(); i++)
    {
        if (document.paragraphs[(size_t)i].text == "star bullet")
        {
            index = i;
        }
    }
    check(index >= 0, "finds the bullet");
    if (index < 0)
    {
        return;
    }
    document_insert_text(document, Position{ index, 4 }, Position{ index, 4 }, "ry", CharFormat{},
                         false);
    markdown_write(document.paragraphs, document.pictures, written, dropped);
    std::string expected = text;
    expected.replace(expected.find("* star bullet"), 13, "- starry bullet");
    check(written == expected, "an edited paragraph is written fresh, the rest as read");
    if (written != expected)
    {
        log_error("got:\n%s|", written.c_str());
    }
}

static void test_markdown_write()
{
    Document document = make_document("Heading\nA *star* and 1. not a list\nitem\ncode line\n");
    document_set_style(document, 0, 0, Style::HEADING_2);
    document_set_style(document, 3, 3, Style::CODE);
    ParaFormat bullet;
    bullet.list = ListKind::BULLET;
    document_set_para_format(document, 2, 2, bullet, PARA_LIST);
    CharFormat bold;
    bold.bold = true;
    document_set_char_format(document, Position{ 1, 2 }, Position{ 1, 9 }, bold, CHAR_BOLD);
    CharFormat link;
    link.link = "https://k.am/i (x)";
    document_set_char_format(document, Position{ 1, 0 }, Position{ 1, 1 }, link, CHAR_LINK);
    std::string written;
    int dropped = 0;
    markdown_write(document.paragraphs, document.pictures, written, dropped);
    const char* expected = "## Heading\n"
                           "\n"
                           "[A](<https://k.am/i (x)>) **\\*star\\*** and 1. not a list\n"
                           "\n"
                           "- item\n"
                           "\n"
                           "```\n"
                           "code line\n"
                           "```\n";
    check(written == expected, "fresh Markdown: marks outside spaces, escapes, blocks");
    if (written != expected)
    {
        log_error("got:\n%s", written.c_str());
    }

    Fragment back;
    markdown_read(written, back);
    check(back.paragraphs.size() == 4 && back.paragraphs[1].text == "A *star* and 1. not a list",
          "and it reads back the same");
}

// Every paragraph written fresh (as if all were edited) reads back as the same document.
static void test_markdown_fresh_round_trip()
{
    const char* text = "# Title with `code`\n\n"
                       "A [link with **bold**](https://a.b/c) and *it_alic* text, 2 * 3 = 6, "
                       "a_b_c, <not html, [brackets] and \\ backslash.\n"
                       "Line two # not a heading\\\n"
                       "after a hard break\n\n"
                       "- item *one*\n"
                       "    - nested `x`\n"
                       "        - deeper\n"
                       "- item two\n\n"
                       "1. first\n"
                       "2. second\n\n"
                       "> quote **bold**\n>\n> second quote\n\n"
                       "```\ncode *not bold*\n  indented\n```\n\n"
                       "| raw | table |\n|---|---|\n\n"
                       "![alt text](<pics/a b.png>)\n";
    Fragment first;
    markdown_read(text, first);
    for (Paragraph& paragraph : first.paragraphs)
    {
        paragraph.has_source = false;
        paragraph.source_index = -1;
    }
    std::string written;
    int dropped = 0;
    markdown_write(first.paragraphs, first.pictures, written, dropped);
    Fragment second;
    markdown_read(written, second);
    bool same = first.paragraphs.size() == second.paragraphs.size();
    for (size_t i = 0; same && i < first.paragraphs.size(); i++)
    {
        const Paragraph& a = first.paragraphs[i];
        const Paragraph& b = second.paragraphs[i];
        same = a.text == b.text && a.format.style == b.format.style &&
               a.format.list == b.format.list && a.runs.size() == b.runs.size();
        for (size_t r = 0; same && r < a.runs.size(); r++)
        {
            same = a.runs[r].start == b.runs[r].start &&
                   char_format_equal(a.runs[r].format, b.runs[r].format);
        }
        if (!same)
        {
            log_error("paragraph %d differs: [%s] / [%s]", (int)i, a.text.c_str(), b.text.c_str());
        }
    }
    check(same, "Markdown written fresh reads back the same");
    if (!same)
    {
        log_error("written:\n%s", written.c_str());
    }
    check(dropped == 0 && second.pictures.size() == 1 && second.pictures[0].path == "pics/a b.png",
          "a picture path with a space survives");
}

// Generated documents: formats Kami can hold, written fresh, read back the same.
static void test_markdown_generated()
{
    const char* words[] = {
        "word",  "two words", "a*b",  "x_y",         "[br]", "`tick`", "<tag>",
        "1. no", "# no",      "- no", "back\\slash", "~~",   "紙",     "end."
    };
    uint32_t seed = 12345;
    int failed = 0;
    for (int run = 0; run < 1000 && failed < 3; run++)
    {
        Document document;
        document_init(document, CharFormat{});
        int paragraphs = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 6;
        for (int p = 0; p < paragraphs; p++)
        {
            int pieces = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 5;
            for (int k = 0; k < pieces; k++)
            {
                seed = seed * 1103515245u + 12345u;
                CharFormat format;
                format.bold = (seed >> 20) & 1;
                format.italic = (seed >> 21) & 1;
                format.strikethrough = ((seed >> 22) & 3) == 0;
                format.code = ((seed >> 24) & 7) == 0;
                if (((seed >> 27) & 7) == 0)
                {
                    format.link = "https://a.b/c";
                }
                std::string text = words[(seed >> 8) % (sizeof(words) / sizeof(words[0]))];
                text += ((seed >> 30) & 1) ? " " : "";
                Position end = document_end(document);
                document_insert_text(document, end, end, text, format, false);
            }
            seed = seed * 1103515245u + 12345u;
            int last = (int)document.paragraphs.size() - 1;
            Style styles[4] = { Style::NORMAL, Style::HEADING_2, Style::QUOTE, Style::NORMAL };
            document_set_style(document, last, last, styles[(seed >> 16) % 4]);
            if (((seed >> 20) & 3) == 0 &&
                document.paragraphs[(size_t)last].format.style == Style::NORMAL)
            {
                ParaFormat list;
                list.list = ((seed >> 22) & 1) ? ListKind::NUMBER : ListKind::BULLET;
                document_set_para_format(document, last, last, list, PARA_LIST);
            }
            if (p + 1 < paragraphs)
            {
                Position end = document_end(document);
                document_insert_text(document, end, end, "\n", CharFormat{}, false);
                int added = (int)document.paragraphs.size() - 1;
                document_set_style(document, added, added, Style::NORMAL);
                ParaFormat none;
                document_set_para_format(document, added, added, none, PARA_LIST);
            }
        }
        std::string written;
        int dropped = 0;
        markdown_write(document.paragraphs, document.pictures, written, dropped);
        Fragment back;
        markdown_read(written, back);
        // Compare text and the marks Markdown holds.
        std::vector<const Paragraph*> mine;
        for (const Paragraph& paragraph : document.paragraphs)
        {
            if (!paragraph.text.empty() || paragraph.format.list != ListKind::NONE ||
                paragraph.format.style != Style::NORMAL)
            {
                mine.push_back(&paragraph);
            }
        }
        bool same = mine.size() == back.paragraphs.size();
        std::string why = same ? "" : "paragraph count";
        for (size_t i = 0; same && i < mine.size(); i++)
        {
            const Paragraph& a = *mine[i];
            const Paragraph& b = back.paragraphs[i];
            // Markdown can't hold spaces at a paragraph's ends.
            std::string trimmed = a.text;
            size_t lead = trimmed.find_first_not_of(' ');
            trimmed = lead == std::string::npos ? "" : trimmed.substr(lead);
            size_t tail = trimmed.find_last_not_of(' ');
            trimmed = tail == std::string::npos ? "" : trimmed.substr(0, tail + 1);
            std::string other = b.text;
            size_t other_tail = other.find_last_not_of(' ');
            other = other_tail == std::string::npos ? "" : other.substr(0, other_tail + 1);
            same = trimmed == other && a.format.style == b.format.style &&
                   a.format.list == b.format.list;
            if (!same)
            {
                why = "paragraph " + std::to_string(i) + " [" + a.text + "] read as [" + b.text +
                      "]";
                break;
            }
            for (size_t c = 0; same && c < trimmed.size(); c++)
            {
                // Spaces at the edge of a mark are written outside it, on purpose.
                if (trimmed[c] == ' ')
                {
                    continue;
                }
                CharFormat fa = document_format_at(
                    document,
                    Position{ (int)(mine[i] - document.paragraphs.data()), c + lead + 1 });
                const CharFormat* fb = &b.runs[0].format;
                for (const Run& piece : b.runs)
                {
                    if (piece.start <= c)
                    {
                        fb = &piece.format;
                    }
                }
                bool heading = a.format.style == Style::HEADING_2;
                same = (fa.bold == fb->bold || heading) && fa.italic == fb->italic &&
                       fa.strikethrough == fb->strikethrough && fa.code == fb->code &&
                       fa.link == fb->link;
                if (!same)
                {
                    why = "paragraph " + std::to_string(i) + " [" + a.text + "] format at " +
                          std::to_string(c);
                }
            }
        }
        if (!same)
        {
            failed++;
            log_error("generated document %d: %s\n%s", run, why.c_str(), written.c_str());
        }
    }
    check(failed == 0, "generated documents written as Markdown read back the same");
}
