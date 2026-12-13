# Kami: design

Status: **v1 built** (2026-12-12). The owner's decision: Kami rebuilds **WordPad**, as
the middle ground between Notepad and Word, on the same architecture as Soroban and Fude. The
earlier draft (Notepad + Word as one app with Markdown formatting) is replaced; it's kept in
`docs/kami-design.old.md` for reference. Choices below were made without asking, by the owner's
standing preference; each is marked *(default)* so it's easy to reopen.

**Kami** (紙, paper): a small, fast, native rich-text editor in the spirit of WordPad, which
Microsoft removed from Windows in 2024.

## 1. What it's for

1. **Write a letter, notes or a simple document** with fonts, bold, colours, alignment and
   bullet lists, and save it as a file anyone can open.
2. **Open what WordPad opened**: `.rtf` files and plain text.
3. **Paste from Word, a browser or Outlook** and keep the formatting that matters.
4. **Stay small and instant**: open in a blink, idle at zero CPU.

Not a job: page layout, styles, tables, track changes, mail merge. That's Word.

## 2. WordPad, feature by feature

What WordPad has (Windows 7 to 11) and what Kami does with it.

| WordPad | Kami |
| --- | --- |
| Paste, cut, copy (text and rich text) | v1: plain text and RTF both ways |
| Font family and size | v1 |
| Grow and shrink font | v1 (Ctrl+Shift+> and <) |
| Bold, italic, underline, strikethrough | v1 |
| Subscript, superscript | v2 (DirectWrite needs a custom text renderer for raised text) |
| Text colour, highlight colour | v1 |
| Decrease and increase indent | v1 (half an inch per step) |
| Lists: bullets, numbers, letters, Roman numerals | v1 bullets; v2 numbered lists. Numbered lists pasted or opened show as bullets |
| Line spacing 1.0, 1.15, 1.5, 2.0; add 10 pt after paragraphs | v1 |
| Align left, centre, right, justify | v1 |
| Paragraph dialog: left, right, first-line indent; spacing; alignment | v1 without first-line indent (v2: DirectWrite has no first-line indent of its own) |
| Tabs dialog | Never: default tab stops every half inch |
| Insert picture | v2 |
| Insert Paint drawing, insert object (OLE) | Never |
| Insert date and time | v1 |
| Find, replace, select all | v1 |
| Zoom in, zoom out, 100% | v1, plus Ctrl+wheel |
| Ruler with indent markers | v2 |
| Status bar | v1: word count, zoom |
| Word wrap: none, to window, to ruler | v1: to the page (the ruler's width) or to the window; no "no wrap" |
| Measurement units | Never: inches in the paragraph dialog *(default)* |
| Open and save RTF | v1, Kami's own reader and writer |
| Open and save plain text (ANSI, UTF-8, Unicode) | v1: reads UTF-8, UTF-16 and Windows-1252; saves UTF-8 (UTF-16 if it was opened as UTF-16) |
| Open and save Word (.docx) and OpenDocument (.odt) | v3 for .docx (save first), .odt never |
| Print, print preview, page setup | v2 |
| Send in email | Never |
| Ribbon | Replaced by Fude's layout: menus in the title row and one formatting bar |

## 3. Principles for this app

Same as Fude and Soroban: native (Win32, Direct2D, DirectWrite), no third-party code, one exe
under 1 MB, zero CPU while idle, everything drawn by Kami in the Matsuri theme, Windows' own
Open and Save dialogs. If it's not in this document, it doesn't get built.

## 4. Window

```
┌──────────────────────────────────────────────────────────────────────────┐
│ [紙] File Edit Insert Format View          Kami              ─   □   ✕   │ title row
├──────────────────────────────────────────────────────────────────────────┤
│ [Calibri      ▾][11 ▾] B I U S  A▾ ▮▾ │ ≡▾ │ • ⇤ ⇥ │ 1.0▾ │ ¶             │ format bar
├──────────────────────────────────────────────────────────────────────────┤
│ ○ · ○ · ○ ┌──────────────────────────────────────┐ · ○ · ○ · ○ · ○ · ○   │
│ · ○ · ○ · │                                      │ ○ · ○ · ○ · ○ · ○ ·   │
│ ○ · ○ · ○ │   Dear Hana,                         │ · ○ · ○ · ○ · ○ · ○   │
│ · ○ · ○ · │                                      │ ○ · ○ · ○ · ○ · ○ ·   │
│ ○ · ○ · ○ │   Thank you for the lovely ...       │ · ○ · ○ · ○ · ○ · ○   │
│ · ○ · ○ · │     • first point                    │ ○ · ○ · ○ · ○ · ○ ·   │
│ ○ · ○ · ○ │                                      │ · ○ · ○ · ○ · ○ · ○   │
├──────────────────────────────────────────────────────────────────────────┤
│ 214 words                                                    [−] 100% [+]│ status bar
└──────────────────────────────────────────────────────────────────────────┘
```

- **Title row** as Fude's: icon, menus (File, Edit, Insert, Format, View), "Kami" in the
  accent colour, window buttons, snap layouts on maximize.
- **Format bar** (44 px): font list, size list, bold, italic, underline, strikethrough, text
  colour, highlight colour, alignment (one dropdown showing the current alignment's icon; it
  opens a menu of the four), bullets, decrease and increase indent, line spacing, paragraph
  dialog. Buttons show the format at the caret (or of the selection).
- **The page**: a white sheet 8.5 inches wide with 1.25-inch side margins (WordPad's defaults,
  so text wraps where it did in WordPad), centred on the shippo background, one long sheet (no
  page breaks until printing arrives). With "Wrap to window" the sheet fills the window.
- **Status bar**: word count (of the selection if there is one), zoom.
- **Find and replace** open as a bar under the format bar: find field, next, previous, match
  case, and with replace: replace field, replace, replace all.
- **Dialogs** in Matsuri: paragraph, unsaved changes, messages; menus and lists as Fude's.

## 5. Keys

Word's and WordPad's keys.

| Key | Action |
| --- | --- |
| Ctrl+N, O, S; Ctrl+Shift+S, F12 | New, open, save, save as |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+X, C, V | Cut, copy, paste |
| Ctrl+A | Select all |
| Ctrl+B, I, U; Ctrl+Shift+X | Bold, italic, underline; strikethrough *(default: WordPad has no key for it)* |
| Ctrl+L, E, R, J | Align left, centre, right, justify |
| Ctrl+Shift+L | Bullets |
| Ctrl+Shift+> and < | Bigger and smaller font |
| Ctrl+1, Ctrl+5, Ctrl+2 | Line spacing 1.0, 1.5, 2.0 (Word's keys) |
| Ctrl+F, Ctrl+H, F3, Shift+F3 | Find, replace, find next, find previous |
| Ctrl+plus, minus, 0; Ctrl+wheel | Zoom in, out, 100% |
| Arrows, Home, End, PgUp, PgDn, Ctrl+arrows, Ctrl+Home/End | Move; with Shift, select |
| Double-click, triple-click | Select word, paragraph |
| Tab, Shift+Tab | Tab character; in a bullet list, indent and outdent |
| Enter, Shift+Enter | New paragraph; line break inside the paragraph |
| Backspace, Delete, Ctrl+Backspace, Ctrl+Delete | Delete a character or a word |
| Alt+F4 | Close (asks if unsaved) |

## 6. How it's built

Same standards and shape as Fude (`fude/CLAUDE.md`): C-style C++20, `platform.hpp` with
`platform_win32.cpp`, Direct2D software target and DirectWrite, a portable core with tests,
the UI laid out per event, headless screenshot runs with input replay and consistency checks,
and a fuzzer.

### 6.1 The document

- A list of **paragraphs**. Each has its UTF-8 text (no paragraph marks inside; a line break
  is the character U+2028), a list of **runs** (where each character format starts) and a
  **paragraph format**.
- **Character format**: font family, size in points, bold, italic, underline, strikethrough,
  colour, highlight (none or a colour).
- **Paragraph format**: alignment, left and right indent (points), line spacing (multiple of a
  single line), space after (points), bullet on or off.
- **Positions** are (paragraph, byte offset), always on a character boundary.
- Every edit is a function on the document (insert text, delete a range, set a character format
  over a range, set a paragraph format over paragraphs, insert a fragment of formatted
  paragraphs). Each records an **undo step**: the paragraphs it replaced and how many it put
  back, so undo and redo swap them. Typing in one place merges into one step until the caret
  moves or a word ends.
- **Typing format**: the format new text gets is the one before the caret, or the one set with
  B/I/U and friends while nothing is selected (as in Word).

### 6.2 Layout and drawing

- Each paragraph gets a DirectWrite text layout through the platform layer, with its runs'
  fonts, sizes and styles, the paragraph's alignment, indents (as a narrower layout width),
  line spacing and default tab stops. Layouts are cached per paragraph and rebuilt only when
  that paragraph changes, or when the zoom or wrap width changes.
- Sizes are in points; on screen 1 pt = 96/72 px times zoom times the monitor's scale.
- **Colours** are set on the layout at draw time (as brushes for the current Direct2D
  target), so a layout draws on the window and on a screenshot alike. **Highlight** is drawn
  as rectangles behind the text (DirectWrite's hit testing gives the rectangles).
- **Bullets** are drawn by Kami in the left indent, not stored in the text.
- Only paragraphs on screen are drawn. Heights of all paragraphs are known from their layouts;
  very long documents (tens of thousands of paragraphs) lay out once when opened.
- Selection: rectangles from DirectWrite hit testing, in the plum `accent_soft` colour.
- **Caret**: solid (no blink, so idle stays at zero CPU, as in Fude), placed by DirectWrite.

### 6.3 Files

- **RTF**: Kami's own reader and writer (portable code, tested).
  - Reader: groups and control words; font table, colour table; `\b \i \ul \strike \f \fs
    \cf \highlight \cb \plain`; `\pard \par \line \tab \ql \qc \qr \qj \li \ri \sa \sl
    \slmult`; bullets from WordPad's `\pn...\pnlvlblt` and Word's `\ls`; text as `\u` with
    `\uc` fallbacks, `\'hh` in Windows-1252; everything else (pictures, styles, headers,
    fields' instructions, `{\* ...}`) skipped safely.
  - Writer: `\rtf1\ansi\ansicpg1252`, font and colour tables, paragraphs with their format,
    runs with their format, non-ASCII as `\u`. WordPad and Word open it.
- **Plain text**: UTF-8 (with or without BOM), UTF-16 LE/BE with BOM, else Windows-1252.
  Saved as UTF-8 without BOM, or UTF-16 LE if it came as UTF-16; line endings as they came
  (CRLF for new files). Saving formatted text as plain text asks first.
- Saving writes a temporary file and replaces the original (as Fude).

### 6.4 Clipboard

Copy puts plain text (`CF_UNICODETEXT`) and RTF ("Rich Text Format") on the clipboard. Paste
prefers RTF, then text; Ctrl+Shift+V pastes plain text *(default)*.

### 6.5 Modules (`kami/src`)

```
main.cpp            main loop, screenshot and test options
platform.hpp        platform interface
platform_win32.cpp  window, input, Direct2D/DirectWrite (text layouts), files, clipboard
document.hpp/.cpp   paragraphs, runs, formats, edits, undo
rtf.hpp/.cpp        RTF reader and writer
text_file.hpp/.cpp  plain text: encodings, line endings
app.hpp/.cpp        commands, files, find and replace, dialogs' state
view.hpp/.cpp       layout entries, page geometry, scrolling, zoom, hit testing
editor.hpp/.cpp     caret, selection, typing, keys and mouse in the text
ui.hpp/.cpp         title row, menus, format bar, find bar, status bar, dialogs, drawing
theme.hpp           Matsuri colours and sizes
log.hpp/.cpp        logging
test/kami_test.cpp  tests for document, RTF and text files
```

## 7. Hard cases

- **Huge plain-text files** (logs): opened and edited; see section 9 for how and how fast.
  One enormous paragraph (a megabyte with no line breaks) stays slow to edit, since DirectWrite
  lays a paragraph out whole.
- **RTF from Word** carries far more than Kami shows (styles, tables, fields). Kami keeps the
  text and the formatting it knows; saving writes only that. Tables become their cell text,
  one paragraph per row.
- **Fonts not installed**: kept in the document and saved back; shown with DirectWrite's
  fallback.
- **Invalid UTF-8 in a "UTF-8" file**: read as Windows-1252 instead, so nothing is lost.

## 8. Versions

- **v1**: everything marked v1 above.
- **v2**: subscript and superscript, numbered lists, first-line indent, ruler, pictures,
  printing and page setup.
- **v3**: save as .docx.

## 9. As built

Everything marked v1 above is in, with these differences and findings.

- **Layout is lazy.** The plan laid out every paragraph on open; a 100,000-line text file then
  took 13.6 s. Now only paragraphs on screen (and the caret's) get a DirectWrite layout; the
  rest have estimated heights until shown, kept until they change. The same file opens in
  about 0.3 s.
- **RTF code pages.** Japanese, Chinese, Korean, Cyrillic and other RTF written with `\'hh`
  bytes (not `\u`) is decoded in the file's code page (`\ansicpg`) or the font's
  (`\fcharset`), through Windows' converter (`platform_decode_codepage`). Windows' own
  Japanese licence RTF reads correctly.
- **The page** is drawn at least one sheet (11 inches) tall.
- **Selection colour** is a light tint of Matsuri's plum, so black text reads through it.
- **Insert > Date and time** lists six formats with today's date as the menu itself.
- **Word count** is of the selection when there is one. The document keeps the total up to
  date itself (each change subtracts the old paragraphs' words and adds the new ones'); the
  selection's count is cached until the selection or the document changes.
- **Edits cost what they change, not the document's size.** Every change to the paragraph
  list goes through one function in `document.cpp` that also appends a *splice* (first
  paragraph, how many removed, how many inserted) to a log. The view keeps one entry per
  paragraph (version, layout, height) and a flat list of heights, applies the new splices, and
  works positions out again only below the first paragraph that changed. The log restarts
  after 4,096 changes or with a new document; the view then rebuilds once, keeping the layouts
  and heights of unchanged paragraphs. Layouts far from the screen are let go once more than
  2,000 exist; their heights stay, so the page doesn't move. Before this, a key took about
  35 ms in a 100,000-line file and 900 ms in a 1,000,000-line one. Now (release build):

  | File | Opens | Typing | Enter | Undo |
  | --- | --- | --- | --- | --- |
  | 100,000 lines, 9 MB | 0.27 s | 0.4 ms | 3 ms | 1.5 ms |
  | 1,000,000 lines, 90 MB | 1.7 s | 4 ms | 33 ms | 3 ms |

  Enter costs most because a new paragraph moves every one after it in the list.

### Checked

- `bin\kami-test.exe`: 80 checks: editing, the running word count and splice log, paragraphs, undo and typing merges, character and
  paragraph formats, copy and paste of formatted fragments, find, words, UTF-8 positions, RTF
  round trips, RTF as WordPad writes it, RTF as Word writes it (styles, fields, pictures,
  lists, surrogate pairs), Shift-JIS and Cyrillic code pages, broken RTF, text encodings.
- Real files: Windows' licence (128 KB, written by Word), SQL Server's licence, Windows'
  Japanese licence: open in 0.15-0.2 s; saved and reopened, the text is identical (Word's
  style tables and revision data are dropped, as designed).
- Fuzzing (`tools/fuzz_ui.py`): 200 runs of 1,000 random keys, typing, clicks, drags, menu and
  format bar picks, plus 30 runs on Windows' licence RTF: all passed, with consistency checks
  after every event. After the splice log: 120 runs on small documents, 10 on the licence and
  40 on a 3,000-paragraph file with the limits shrunk (16 splices, 40 layouts) so restarts and
  dropped layouts happened constantly: all passed. The checks compare every view entry with its
  paragraph, every position with a fresh sum, and the word count with a full count.
- Release build: exe 488 KB; 18.5 MB of memory with the licence open; zero CPU while idle.
- Not yet tried by hand: real typing and mouse, the clipboard with Word and browsers, Open and
  Save dialogs, Japanese input, maximize and snap, moving between monitors.

## 10. Styles, lists, code, links, pictures and Markdown (v1.1)

Asked for after v1: keep RTF as Kami's own format, and also edit plain text and Markdown, with
whatever a file can't hold switched off. Tables come later, after their own discussion.

### 10.1 What a file can hold

The open file's kind sets what Kami offers. Commands a file can't hold are greyed out in the
format bar and menus, and their shortcuts do nothing. Paste keeps only what the file can hold.
**Save As RTF** turns everything back on; saving in a simpler kind warns first, then reloads
the window from what was written, so it shows what the file holds.

| | RTF | Markdown | Text |
| --- | --- | --- | --- |
| Bold, italic, strikethrough, code | yes | yes | no |
| Headings, quote, code block | yes | yes | no |
| Bullets, numbered lists, nesting | yes | yes | no |
| Links, pictures | yes | yes (pictures by path) | no |
| Underline, fonts, sizes, colours, highlight | yes | no | no |
| Alignment, indents, spacing, Paragraph dialog | yes | no | no |

The status bar names the kind when it isn't RTF ("Markdown", "Plain text").

### 10.2 Paragraph styles

- A paragraph has a style: **Normal, Heading 1, Heading 2, Heading 3, Quote, Code**, picked in
  a style list at the left of the format bar (Word's keys: Ctrl+Alt+1/2/3 for headings,
  Ctrl+Shift+N for Normal).
- Picking a style sets the paragraph's look in its runs (font, size, bold, colour, spacing),
  so it can still be changed by hand in RTF. Looks (default): Heading 1 20 pt, Heading 2 16 pt,
  Heading 3 13 pt, all bold in dark plum with space before and after; Quote indented with a
  plum bar on its left, in grey; Code in Consolas 10 pt on a light grey band, no space between
  its lines.
- Enter at the end of a heading starts a Normal paragraph. Enter on an empty Quote or Code line
  turns it Normal (like ending a list).
- RTF: written as Word writes styles (a style sheet with "heading 1"... and `\outlinelevel`),
  so Word and LibreOffice show real headings; read back from the style sheet's names.
- New: **space before** a paragraph (RTF `\sb`), for headings.

### 10.3 Lists

- A paragraph is a bullet item, a numbered item, or neither. The format bar has a button for
  each, one press to turn it on or off (Ctrl+Shift+L bullets as before).
- Numbers count themselves: consecutive numbered items at the same indent; an item at a
  deeper indent nests (1. / a. / i. by level, bullets • ◦ ▪ by level); anything else restarts.
  Tab and Shift+Tab at the start of an item nest and un-nest it.
- RTF: WordPad's `\pn` markup (`\pnlvlblt` bullets, `\pnlvlbody\pndec` numbers); Word's
  `\ls`/`\ilvl` lists are read through the list table (bullet or number per level).

### 10.4 Code, links

- **Code** is a character format (Consolas on light grey), a format bar button.
  RTF: Consolas with a grey highlight, which reads back as code.
- **Links**: text can carry a web address; shown blue and underlined. Ctrl+click opens it;
  hovering shows the address in the status bar. Insert > Link (Ctrl+K) asks for the text and
  the address, and edits or removes the link the caret is in. Typing at a link's end doesn't
  extend it. RTF: Word's `HYPERLINK` field, so links from Word stay links.

### 10.5 Pictures

- A picture is one character (U+FFFC) in the text that points into the document's picture
  table (the file's PNG or JPEG bytes, kept as they are), with its own size on the page. It
  moves, copies and undoes like a letter.
- Drawn inline on its line: the platform sizes an invisible placeholder character to the
  picture (no COM objects of Kami's own) and draws the picture over it. Never wider than the
  text. Decoded once by Windows' codecs (WIC).
- Insert > Picture (PNG, JPEG, GIF, BMP; others than PNG and JPEG are stored as PNG), and paste
  a picture from the clipboard. Click a picture to select it; drag its corner handle to resize
  it (keeping its shape). No cropping or rotating: that's Fude's job.
- RTF: `{\pict\pngblip ...}` / `\jpegblip`, inside Word's `\shppict` too. Pictures only as
  Windows metafiles (old WMF/EMF) are dropped.
- Markdown: `![alt](path)`, loaded relative to the file; inserting writes a path. A pasted
  picture has no file, so paste and Save As Markdown leave pasted pictures out (with a warning).

### 10.6 Markdown

- **Read**: `#`-`###` headings, paragraphs (a new line inside one is a space; two trailing
  spaces or a backslash make a line break), `>` quotes,
  fenced code blocks, `-`/`*`/`+` and `1.` lists with nesting; inline `**bold**`, `*italic*`,
  `~~strike~~`, `` `code` ``, `[links](url)`, `![pictures](path)` and backslash escapes.
- **Everything else stays as written**: tables, HTML, `####` and deeper headings, rules,
  footnotes, reference links, front matter. Unknown blocks become raw paragraphs and unknown
  inline pieces raw runs, shown in grey Consolas and written back exactly.
- **Unchanged paragraphs are written back byte for byte.** Each paragraph remembers the exact
  text it was read from (and what separated it from the next); any edit forgets that, and the
  paragraph is written fresh. Opening and saving a file without editing gives back the same
  file; editing one paragraph changes only that paragraph in the file.
- **Write** (fresh paragraphs): `#` headings, `- ` bullets and `1. ` numbers (4 spaces per
  level), `> ` quotes, ```` ``` ```` fences, `**`/`*`/`~~`/`` ` `` with spaces kept outside the
  markers, `[text](url)`, `![alt](path)`, line breaks as a backslash at the line's end, and
  backslashes before characters that would otherwise turn into markup. An edited paragraph is
  written on one line (its old wrapping is gone). Empty paragraphs are left out (Markdown
  can't hold them).
- **Shown** with a little space after each block (lists, quotes and code blocks as one block),
  as Markdown usually is; that space is only the look and isn't written.
- Text encoding and line endings are kept as for plain text.

### 10.7 As built (v1.1)

All of 10.1-10.6 is in. Differences and findings:

- **The format bar** now starts with the style list; bullets and numbers are a button each
  (the owner uses them a lot); Code is a button after strikethrough. The font list is narrower
  (140 px) so everything fits the 900 px minimum window. Controls a file can't hold are greyed
  out, not hidden, so the bar doesn't jump between files.
- **Insert** has Picture... and Link... (Ctrl+K) after the dates. **Format** lists Code,
  Numbered list and the six styles.
- **A paragraph edited in place** (typing, formatting) keeps what separated it from the next
  one in the Markdown file, so editing a word doesn't change the blank lines around it.
- **Pictures** are placed with a no-break space set to the picture's height (its font size)
  and width (DirectWrite character spacing), then drawn over it: no COM object of Kami's own.
  Selected pictures are tinted with a corner handle; dragging it shows the new size as dashed
  edges and resizes on release (one undo step).
- **The demo letter** uses Heading 1, paragraph spacing, a numbered list, code and a real link.
- **Size and speed**: the release exe is 663 KB. Opening the 1,000,000-line file takes 2.4 s
  (was 1.7 s): each paragraph now carries its Markdown source and the larger formats.

#### Checked

- `kami-test`: 119 checks, adding styles and Enter after a heading, list numbering and levels,
  pictures (one character, copied with the fragment, resized, never inherited by typing), RTF
  round trips of headings, quotes, numbered lists, links, inline code and PNG pictures (bytes
  and size), Word's HYPERLINK fields and pictures, Markdown reading (every block and inline
  kind, tables kept raw), unchanged files written back byte for byte, one edited paragraph
  changing only itself, fresh Markdown (escapes, spaces outside marks, addresses with spaces
  in `<>`) reading back the same document.
- All 36 Markdown files on this machine (the dev standards and every design doc in this repo)
  open and save back byte for byte.
- Screenshots: the demo, a Markdown file (headings, marks, nested and numbered lists, quote,
  code block, raw table, picture), a selected picture, the style menu, the Insert menu, the
  Link dialog, plain text with the controls greyed out.
- Short fuzz runs (35 runs of 400 events, on the demo and on a Markdown file): all passed.
- Bug hunt after v1.1 (owner asked while away):
  - 1,000 random Markdown files (headings, lists, quotes, fences, tables, HTML, emphasis,
    escapes, emoji, odd spacing) open and save back byte for byte. Found: a file of only
    blank lines came back empty (fixed). A lone carriage return inside a line becomes a line
    break (kept: plain text does the same, and real files don't have them).
  - 5,000 generated documents written fresh as Markdown read back the same (1,000 stay in
    `kami-test`, now 120 checks). Found: text right after `> ` or `- ` that looked like a
    list or heading wasn't escaped; emphasis around double-backtick code closed on a `*`
    inside the code (both fixed).
  - Up and Down got stuck in the space after a paragraph or before a heading (also in v1 with
    "Add 10 pt after"): they now go on to the next or previous paragraph.
  - 550 mutated RTF files (Windows' licence, a link, a picture with lists and code). Found:
    a broken picture spilled its hex data into the text as one 114,000-character word, and a
    format change inside a word that long makes DirectWrite or Direct2D fail, so the page
    didn't draw. Paragraphs with a word over 16,000 characters are now laid out in one format.
  - Scripted UI runs: Ctrl+K link dialog to RTF and Markdown; edit a Markdown file many ways
    and undo everything gives back the exact bytes; a one-word edit changes only its line.
- Not tried by hand: real Ctrl+click on links, Insert > Picture's dialog, pasting a screenshot
  or a picture from Word or a browser, dragging a picture's handle with a real mouse, opening
  Kami's RTF with pictures and links in WordPad and Word.

### 10.8 Dark page (the default)

- **The page is dark by default** (owner, 2026-12-13); **View > Dark page** turns it white for
  this run (nothing is remembered between runs; `--light` for test screenshots). The dark
  page: a sheet a shade deeper than the window, Matsuri's warm white text, vermilion headings,
  a dark band behind code (`PAGE_DARK` in `theme.hpp`; `PAGE_LIGHT` is the white page).
- Styles no longer write colours into the text: headings, quotes and raw Markdown are drawn in
  the palette's colours, and "automatic" text in its text colour, so neither page's look goes
  into files.
- Colours someone chose (RTF) stay theirs. On the dark page, those too dark to read are drawn
  halfway to white, and text on a highlight stays dark; files keep the real colours.

### 10.9 New documents are Markdown

The owner writes in Markdown most of the time (2026-12-13), so File > New (and starting Kami
without a file) gives a Markdown document: the format bar offers what Markdown holds, and the
first Save suggests `Document.md`. Save As can still pick RTF or plain text; saving as RTF
turns everything else on.
