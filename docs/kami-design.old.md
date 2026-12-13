# Kami: design draft

Status: **draft for review**, second pass (2026-12-11). Decided so far: the name. Everything else
is a proposal. Open questions are at the end, most important first, each with a recommendation.

**Kami** (紙, paper): one small app that replaces Notepad and Word. Fude (筆, brush) is kept
for the future Paint replacement.

## 1. What it's for

The owner's words: Notepad and Word should be one thing, and it should be super simple. So
first, the jobs it has to do, because everything else follows from them:

1. **Jot something down.** Open, type, save. Must feel instant: open in well under half a
   second, no splash, no questions.
2. **Open any text file.** Logs, `.ini`, `.csv`, `README`s, files from Linux, files in other
   encodings. Never mangle them: save exactly what was there plus the edit.
3. **Write a simple document**: a letter, notes, a plan. Headings, bold, italic, lists. That is
   all the formatting most people use in Word.
4. **Give that document to someone else.** Print it, or send it to someone who will open it in
   Word or a PDF viewer.

Not a job: page design, reports with tables and charts, collaboration, coding. Those need other
tools.

Context: Microsoft removed WordPad from Windows 11 in 2024. Kami fills the same gap (more than
Notepad, far less than Word), with a better file format story.

## 2. Principles for this app

- **The file is plain text.** Kami never invents a file format. What's on disk is what you'd see
  in any other editor.
- **Nothing hidden.** Formatting is characters you can see and delete (Markdown). No invisible
  state that can go wrong.
- **Never lose text.** Safe saves, crash recovery, never rewrite bytes we didn't touch.
- **Fewer features, all solid.** Each version below is small. A feature that isn't on this list
  doesn't get built, however easy it looks.

## 3. The formatting model

A Markdown file (`.md`) is shown as a document; any other file is shown as plain text. The text
is identical either way; only the drawing differs.

**How Markdown is shown (proposal: "styled, nothing hidden").** Markers stay on screen but are
drawn faint, and the text they mark is styled:

```
# Shopping list          → drawn large and bold in the accent colour; "# " faint
Get **milk** and eggs    → "milk" bold; the "**" faint
- bread                  → "- " drawn as a bullet-coloured dash
```

Why not hide the markers until the caret reaches them (as Typora and Obsidian do)? It's the
single hardest part of such editors: the caret skips invisible characters, line heights change
as you move, and selections across hidden characters are confusing. Styled-but-visible gives
most of the look for a fraction of the code, and never surprises. It can be revisited later.

**The fixed set** (nothing else is recognised; anything else shows as plain text):

| Write | Shows as |
| --- | --- |
| `# `, `## `, `### ` at line start | Heading, three sizes |
| `**text**` | Bold |
| `*text*` | Italic |
| `- ` or `* ` at line start | Bullet item |
| `1. ` at line start | Numbered item |
| `> ` at line start | Quote (indented, faint bar) |
| `---` alone on a line | Horizontal rule |

Left out of the set on purpose: links, inline code, code blocks, tables, images, nested lists
(indent is kept as text but not styled). They're easy to add later; each one must earn it.

**Fonts.** Plain text: monospaced (columns in logs and CSVs line up). Documents: the
textbook font (Matsuri's UD Digi Kyokasho), which reads like a page, not a terminal.

## 4. Versions

Each version is finished and usable on its own. Review after each before starting the next.

### v1: Notepad (plain text only)

The minimum that replaces Notepad for daily use. Must:

- **Files**: New, Open, Save, Save As. Open from the command line (`kami.exe file.txt`), so
  Explorer's "Open with" works, and by dropping a file on the window.
- **Encodings**: read UTF-8 (with or without BOM) and UTF-16 (with BOM). Bytes that aren't
  valid UTF-8 and have no BOM: read as the system code page (Windows-1252 on English Windows). Save in the
  encoding the file was read in. New files: UTF-8, no BOM.
- **Line endings**: CRLF or LF, detected from the file and kept. Enter inserts the file's
  kind. New files: CRLF.
- **Editing**: typing, selection with mouse and Shift+keys, double-click selects a word,
  cut/copy/paste (plain text only, in and out), undo/redo (typing grouped into words,
  unlimited within the session), the usual Windows keys (see section 6).
- **Find**: a find bar at the bottom (Ctrl+F), Enter/F3 for next, Shift+F3 for previous, match
  case. **Replace** (Ctrl+H) with Replace and Replace all.
- **Word wrap** on by default; Alt+Z toggles it.
- **Unsaved changes**: a dot in the title; asked before closing or opening another file.
- **Safe save**: write a temporary file in the same folder, then swap it in (`ReplaceFileW`),
  so a crash mid-save can't destroy the file.
- **Crash recovery**: unsaved text is written to a recovery file a few seconds after typing
  stops. On the next start, Kami offers to restore it. (See open question 5.)
- **Japanese input** through the Windows IME, composition shown in place.

Deliberately not in v1: zoom, status bar, go-to-line, change notification, print, spell check,
recent files, settings. Each is listed in a later version or in "maybe later".

### v2: Documents (Markdown)

- The formatting model in section 3, for `.md` files.
- Ctrl+B / Ctrl+I wrap the selection in `**` / `*` (or remove them). Ctrl+Alt+1/2/3 make the
  line a heading (Word's keys); Ctrl+Alt+0 makes it plain.
- Enter on a list item starts the next item (numbered lists count up); Enter on an empty item
  ends the list.
- **Export to PDF** (Ctrl+Shift+E), drawn by Kami with its formatting: the answer to "send it
  to someone". Through the print system's "Microsoft Print to PDF" or our own small PDF writer
  (open question 3).
- **Print** (Ctrl+P): same drawing as the PDF, through the Windows print dialog. Fixed layout:
  A4 or Letter from the printer, 2.5 cm margins, page numbers at the bottom. No page setup.

### v3: Comfort

Only what daily use shows is missing. Candidates, in rough order:

- Status bar: line and column, word count, encoding, line endings (click to change).
- Zoom: Ctrl+wheel, Ctrl+plus/minus, Ctrl+0.
- Spell check with Windows' own checker (ISpellChecker, nothing to ship): red underline,
  right-click for suggestions. Documents only, not plain text.
- Reload when another program changed the file (asked first if there are unsaved changes).
- Recent files and window position (needs settings; open question 4).
- Export to `.docx` (headings, bold, italic, lists): for people who want an editable Word file
  back. Writing `.docx` is much easier than reading it (open question 2).

### Maybe later, maybe never

Go to line. Reading `.docx`. Links and code in Markdown. A light theme. Tabs. Each needs a
reason from real use first.

## 5. Window

```
┌────────────────────────────────────────────────────────────┐
│ [icon] ☰   Kami · shopping-list.md •               ─  ▢  ✕ │  title row
├────────────────────────────────────────────────────────────┤
│                                                            │
│   # Shopping list                                          │  text, centred column
│                                                            │  (documents) or full
│   Get **milk** and eggs                                    │  width (plain text)
│   - bread                                                  │
│                                                          ▐ │  thin scrollbar
├────────────────────────────────────────────────────────────┤
│ Find [________]  Aa   ↑ ↓   Replace [________]  One  All ✕ │  only while finding
└────────────────────────────────────────────────────────────┘
```

- **Title row** as in Soroban (Matsuri, custom drawn): app icon, one ☰ menu button, the file
  name with a dot when unsaved, and minimize / maximize / close. Kami is resizable (unlike
  Soroban), so it needs maximize, edge resizing and Windows snap.
- **The ☰ menu** (also right-click in the text) is a short drawn list: New, Open, Save, Save As,
  Find, Replace, Word wrap, Export PDF, Print. No menu bar: menus are what made Word feel big.
  Every item shows its shortcut, so the menu teaches the keys.
- **Documents** are drawn in a centred column about 70 characters wide, like a page. Plain text
  uses the full width (logs need it).
- **No toolbar.** Formatting is typed or done with shortcuts.
- **Dialogs**: Open and Save As use Windows' own file dialog (it's what people know, and it
  handles network drives, OneDrive and search). "Save changes?" is drawn by Kami in the
  window, in Matsuri style.

## 6. Keys

Windows-standard, nothing to learn:

| Keys | Does |
| --- | --- |
| Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S | New, Open, Save, Save As |
| Ctrl+Z, Ctrl+Y (and Ctrl+Shift+Z) | Undo, Redo |
| Ctrl+X, Ctrl+C, Ctrl+V, Ctrl+A | Cut, Copy, Paste, Select all |
| Ctrl+F, Ctrl+H, F3, Shift+F3, Esc | Find, Replace, Next, Previous, close the find bar |
| Arrows, Home, End, Page Up/Down | Move; with Shift, select |
| Ctrl+Left/Right, Ctrl+Home/End | By word; to start/end of file |
| Ctrl+Backspace, Ctrl+Delete | Delete word |
| Alt+Z | Word wrap on/off (VS Code's key; Notepad uses a menu) |
| Ctrl+W | Close the window (asks if unsaved) |
| v2: Ctrl+B, Ctrl+I, Ctrl+Alt+1/2/3, Ctrl+Alt+0 | Bold, italic, heading levels, plain |
| v2: Ctrl+P, Ctrl+Shift+E | Print, Export PDF |
| v3: Ctrl+wheel, Ctrl+plus/minus, Ctrl+0 | Zoom in/out, reset |

## 7. Hard cases (decided up front)

- **Huge files**: v1 must open a 100 MB log in about a second and scroll smoothly. On load,
  Kami scans once for line breaks (a line index). Only lines on screen are laid out. With word
  wrap on, line heights are estimated until a line is first drawn, so the scrollbar can jump a
  little on very large files: an accepted trade-off.
- **Very long lines** (a 50 MB single-line JSON): text layout of one huge line would hang. Lines
  over 10,000 characters are drawn in 10,000-character pieces as if wrapped, regardless of the
  wrap setting. The file is unchanged.
- **Binary files** (no UTF-16 BOM, and NUL bytes in the first 64 KB): open read-only with a
  notice. Saving them
  could corrupt them.
- **Read-only, locked or no-permission files**: open read-only with a notice; Save becomes Save
  As.
- **Files over a hard limit** (proposal: 1 GB): refuse with a clear message rather than
  freezing.
- **Mixed line endings**: kept exactly as they are; Enter uses the most common one.
- **Paste**: always plain text, even from Word or a web page. Line endings converted to the
  file's.
- **Encoding not round-trippable**: if a character typed can't be saved in the file's code page
  (a kanji into a Windows-1252 file), Save asks to switch the file to UTF-8.

## 8. How it's built

Same standards as Soroban (`soroban/CLAUDE.md`): C-style C++20, platform layer with
`platform_win32.cpp`, Direct2D (software target) + DirectWrite, no third-party code. New parts:

- **Text buffer**: a piece table over two buffers: the file as read (converted to UTF-8 once,
  in memory) and an append-only buffer of everything typed. Edits never move existing text.
  Undo is a list of piece changes, so it's small even for huge files. Plus the line index.
- **Layout**: DirectWrite text layouts per visible line, cached, rebuilt when a line changes.
  Markdown styling (v2) is a per-line scan that marks ranges as heading / bold / italic / faint;
  the layout applies them. One line's style never depends on another line (true for the fixed
  set in section 3), which keeps editing fast.
- **Our own text control**: the caret, selection, hit testing, scrolling and the scrollbar are
  ours (DirectWrite gives hit testing per line). This is the biggest part of v1.
- **IME**: the classic IMM32 messages (`WM_IME_COMPOSITION`), not the larger Text Services
  Framework. Enough for Microsoft's Japanese IME; revisit if an IME misbehaves.
- **Caret blink without idle CPU**: the caret blinks for 10 seconds after the last input, then
  stays solid, so an idle Kami wakes up zero times (principles: no idle CPU).
- **Platform layer additions**, each only when its version starts: resizable window with edge
  hit-testing and snap, file dialogs, file read/write with safe replace, IME, timers, text
  layout objects, printing (v2), spell check (v3).
- **Testing**: buffer, undo, line index, encodings, find/replace, Markdown scan and the
  hard cases in section 7 are plain modules tested by `kami-test.exe`. The window gets
  `--screenshot` plus options to open a file, place the caret and select text, like Soroban.
- **Size target**: under 1 MB exe, under 20 MB memory with a small file open.

## 9. Known costs and risks

Said plainly, so nobody is surprised later:

- **Screen readers.** A custom-drawn text area is invisible to Narrator and other screen
  readers unless Kami implements UI Automation, which is a large job. v1–v3 won't have it.
- **IME details.** Candidate window placement, reconversion, and IMEs other than Microsoft's
  may need fixes found by use.
- **Everything is ours.** Menus, scrollbars, the find bar, dialogs: each one is small, but
  together they are most of the work. The look is the reason; it's a trade the owner has made
  for Soroban already.
- **PDF and print layout** (v2) means our own pagination: line breaking to a page width,
  headings not left alone at the bottom of a page. Kept simple; not typesetting.

## 10. Open questions

Most important first. Each changes what gets built.

1. **Is the scope right?** Jobs 1–4 in section 1, and the versions in section 4. Anything you
   use Notepad or Word for that's missing, or anything here you don't want? *Recommendation:
   as written.*
2. **Word interoperability.** People send Word files, and some people want Word files back.
   Options: (a) PDF export only; (b) plus export to `.docx` (v3, moderate work: zip without
   compression plus a few XML files); (c) plus reading `.docx` (large: zip decompression and
   much more XML, and every Word feature we drop is lost on save). *Recommendation: (b). Revisit
   (c) only if it's missed in real use.*
3. **PDF export: Windows' printer or our own writer?** "Microsoft Print to PDF" needs no code
   beyond printing, but asks for the file name in its own extra dialog and can't add bookmarks
   for headings. Our own PDF writer is more work but gives one Save dialog, bookmarks, and full
   control of the result. *Recommendation: printer first (v2), own writer only if the result disappoints.*
4. **Remember settings?** Recent files, window size and position, word wrap. Soroban remembers
   nothing. *Recommendation: none in v1 (matches Soroban); an INI in `%APPDATA%\kami\` in v3,
   when recent files arrive.*
5. **Crash recovery storage.** Recovery files must live somewhere: `%LOCALAPPDATA%\kami\`.
   That's writing to disk without being asked, which Soroban never does. *Recommendation: yes,
   it's worth it; only while there are unsaved changes, deleted on save or discard.*
6. **One window per file, or tabs?** *Recommendation: one window (one process, about 10–20 MB)
   per file. Tabs are a whole UI of their own; the taskbar already groups windows.*
7. **Markdown display.** Styled with markers visible but faint (section 3), or markers hidden
   until the caret reaches them? *Recommendation: visible but faint.*
8. **Theme.** Matsuri only, or also a light theme (Washi) for long writing sessions in
   daylight? *Recommendation: Matsuri only until v3; then decide with settings.*
9. **Shared code between apps.** Copy `platform_win32.cpp`, `log` and the theme colours from
   Soroban into Kami, or share one folder? The standard says finished code must not break when
   other code changes. *Recommendation: copy. Each app stands alone.*
