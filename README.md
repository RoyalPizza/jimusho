# Jimusho

Small, fast, native Windows replacements for office apps. *Jimusho* (事務所) means "office". Each
app is its own project in its own folder, with no third-party code: only the C/C++ standard library
and Windows' own APIs (Win32, Direct2D, DirectWrite, WIC). Every app is one small exe that opens
at once, uses no CPU while idle, and draws its own UI in the same dark theme. No accounts, no
cloud, no AI features.

| App | Replaces | |
| --- | --- | --- |
| [Soroban](#soroban) (算盤, abacus) | Calculator | A scientific calculator |
| [Kami](#kami) (紙, paper) | WordPad | A rich-text editor (RTF, Markdown) |
| [Fude](#fude) (筆, brush) | Paint | A paint program |

## Status

All three apps have their planned v1 feature set built (Kami also v1.1). Windows only for now; each app keeps its
platform code in one file so another OS can be added later.

## Soroban

A plain scientific calculator. Type an expression, press `=`, get the result. No history, and
nothing is saved between runs.

<img src="soroban/docs/screenshot.png" alt="Soroban evaluating 2(3+4)^2÷7+sin(30)" width="300">

- The whole expression is shown as you type and evaluated on `=` with normal precedence:
  `2 + 3 × 4 = 14`.
- `sin`, `cos`, `tan` (degrees or radians), `ln`, `log`, `√`, powers, `π`, `e`, postfix `%`.
- Implicit multiplication (`2π`, `3sin(30)`); missing closing parentheses are added on `=`.
- Results rounded to 15 significant digits, so `0.1 + 0.2` shows `0.3`.
- Full keyboard use: digits and operators as typed, Enter to evaluate, Esc to clear. Ctrl+C
  copies the result, Ctrl+V pastes an expression.
- About 260 KB, about 10 MB of memory while running.

Design: [soroban/docs/design.md](soroban/docs/design.md)

## Kami

A rich-text editor in the spirit of WordPad, which Microsoft removed from Windows in 2024. For
letters, notes and simple documents: fonts, bold, colours, alignment and lists, saved as a file
anyone can open. New documents are Markdown.

![Kami editing a short letter on the dark page](kami/docs/screenshot.png)

- Opens and saves RTF (its own reader and writer; WordPad and Word open the result), Markdown
  and plain text (UTF-8, UTF-16, Windows-1252).
- Markdown round-trips: opening and saving a Markdown file unchanged gives back the same bytes,
  and editing one paragraph changes only that paragraph.
- Font, size, bold, italic, underline, strikethrough, inline code, text and highlight colour.
- Paragraph styles (headings, quote), bullet and numbered lists, indent, line spacing,
  alignment.
- Links (Ctrl+K) and pictures.
- Paste from Word, a browser or Outlook keeps the formatting the file can hold. Controls a file
  kind can't hold are greyed out.
- Find and replace, insert date and time, zoom, word count of the document or the selection.
- Dark page by default; View > Dark page switches to white.
- Large files stay editable: a 1,000,000-line file opens in about 2 s and a key costs a few
  milliseconds.

Design: [kami/docs/design.md](kami/docs/design.md)

## Fude

A replacement for Microsoft Paint, for the things people open Paint for: marking up a
screenshot, a quick fix to an image, doodles and pixel art, a simple graphic. The main
difference from Paint: text, shapes and pasted images stay editable objects while the image is
open, and only the saved file is flattened to pixels.

![Fude with brush strokes, shapes and a text object, one shape selected](fude/docs/screenshot.png)

- Tools: rectangle and free-form select, pencil, brush, calligraphy, airbrush, highlighter,
  eraser (to transparent), fill, colour picker, text, and shapes (line, curve, rectangle,
  rounded rectangle, ellipse, polygon, arrow).
- Text, shapes and images are objects: select, move, resize, recolour, reorder, merge, delete.
- Pixelate a selection to hide a name or an email in a screenshot.
- Crop, resize, canvas size (dialog or edge handles), rotate, flip, invert.
- Smooth on or off for shapes, brushes and resize: off gives hard pixel edges for pixel art.
- Opens everything Windows' image codecs can read; saves PNG, JPEG (with a quality setting),
  BMP, GIF, TIFF and ICO. Drag and drop, and clipboard images in and out.
- Zoom, pan with Space or the middle mouse button, fit, 100%, pixel grid.
- One key per tool, `X` swaps colours, `[` and `]` change the size.
- Undo and redo, 100 steps or 512 MB.

Design: [fude/docs/design.md](fude/docs/design.md)

## Requirements

Windows, with Visual Studio or the Build Tools and the **Desktop development with C++** workload.

## Building

Each app builds on its own from its folder:

```
cd kami
build.bat           # debug
build.bat release   # optimized
```

The exe is written to that app's `bin\`, with a test program for its core (`kami-test.exe`,
`fude-test.exe`, `soroban-test.exe`).

## Installing

```
tools\install.bat             # build every app in release, then install
tools\install.bat --no-build  # install what is already built
```

This installs for the current user only (no admin rights): the programs go to
`%LOCALAPPDATA%\Programs\Jimusho`, that folder is added to your PATH (so `kami notes.md` works in
a new terminal), and Start Menu shortcuts are added. Run it again to update.

## Docs

Each app's design and decisions are in its `docs/design.md`, including a section on how the
built version differs from the plan.
