# Fude: design

Status: **v1 built** (2026-12-12). Every decision is final unless the owner reopens it; how v1
differs from this plan is in section 13. Decided by the owner: the name, that it replaces
Microsoft Paint, the main gripe (placed text and shapes stay editable while the image is open,
section 4), objects instead of layers, the tool column on the left (section 6) and the eraser
erasing to transparent (section 7). The rest (section 12) went with the recommendations when
the owner asked to just build it.

**Fude** (筆, brush): a small, fast, native replacement for Microsoft Paint. Paint is the
baseline; we keep what people use, drop what they don't, and fix what annoys.

Contents: 1 What it's for · 2 Principles · 3 Paint today, feature by feature · 4 Pixels and
objects · 5 Versions · 6 Window · 7 Tools in detail · 8 Keys · 9 Hard cases · 10 How it's
built · 11 Costs and risks · 12 Decisions · 13 As built

## 1. What it's for

What people actually open Paint for, most common first. Everything else follows from these:

1. **Mark up a screenshot.** Paste, crop, draw a box or an arrow, add a word of text,
   highlight, hide a password or a name, copy or save. Done in under a minute.
2. **Quick fix to an image.** Crop, resize, rotate, flip, turn a PNG into a JPEG, make a
   background transparent, pick a colour from it.
3. **Doodle and pixel art.** Draw with the mouse or a pen, fill areas, zoom far in and place
   single pixels, see a pixel grid.
4. **Make a simple graphic.** A sign, an icon, a diagram: shapes, text, a transparent
   background.

Not a job: photo retouching (levels, curves, filters), painting with textured brushes,
multi-layer compositions, vector drawing, animation. Those are GIMP, Krita, Paint.NET or
Inkscape. Fude stays out of their way.

## 2. Principles for this app

From `principles/principles.md`, applied to Fude:

- **Instant.** A blank canvas in under 150 ms. A 24-megapixel photo open in under half a
  second. A brush stroke shows up in the same frame as the mouse move.
- **Idle means idle.** No CPU use while nothing happens: no timers, no animation, unless a
  selection's marching ants or a text caret is on screen.
- **Small.** One exe, under 1 MB. About 15 MB of memory for a blank canvas on a 1080p screen
  (screen-sized buffers make it more on 4K), plus 4 bytes per pixel of image and the undo
  history.
- **Native, no third-party code.** Win32, Direct2D, DirectWrite and Windows Imaging
  Component (WIC, the image codecs that ship with Windows). No Dear ImGui: like Soroban, every
  pixel of the UI is drawn by us, in the Matsuri theme.
- **Honest pixels.** At 100% zoom one image pixel is one screen pixel. What you see is what
  gets saved. No hidden resampling, no surprise colour changes.
- **No AI, no account, no cloud.** Paint's Copilot features (Cocreator, generative fill and
  erase, sticker generator, restyle, colouring book) are out, permanently.
- **If it's not in this document, it doesn't get built.**

## 3. Paint today, feature by feature

Microsoft Paint as of late 2026 (Windows 11, version 11.2609). Every feature, and what Fude
does with it. "v1", "v2", "v3": the version that gets it (section 5). "Never": not planned.

### 3.1 Drawing tools

| Paint | What it does | Fude |
| --- | --- | --- |
| Pencil | Hard-edged line, a few sizes | v1, always hard-edged (pixel art) |
| Brush | Round soft-edged brush | v1 |
| Calligraphy brush 1 and 2 | Flat nib at 45° / 135° | v1, one calligraphy brush with an angle setting. It's the brush the app is named after |
| Airbrush | Spray of random dots, builds up while held | v1 |
| Oil brush, crayon, natural pencil, watercolour | Textured brushes | Never. Rarely used; textures are the slow, large part of brush engines |
| Marker | Semi-transparent, doesn't darken where it crosses itself | v1, as **Highlighter** |
| Eraser | Erases | v1, erases to transparent (section 7, decided) |
| Fill (bucket) | Flood fill, with a tolerance slider since Jan 2026 | v1, with tolerance |
| Colour picker | Takes a colour from the image | v1 |
| Text | Text box: font, size, bold, italic, underline, strikethrough, opaque or transparent background. Once placed it's pixels | v1, and it stays an editable object (section 4) |
| Magnifier | Click to zoom | Never as a tool: Ctrl+wheel and the zoom control do it |
| Brush size and opacity sliders | Opacity added in 2025 | v1 |
| Eraser transparency | Partial erase, added 2026 | v1 (the eraser's opacity slider) |

### 3.2 Shapes

Paint has 23 shapes, each with an outline style (none, solid, crayon, marker, oil, natural
pencil, watercolour) and a fill style (same list), and stays editable (move, resize) until you
click away.

| Paint | Fude |
| --- | --- |
| Line, curve (two bends), rectangle, rounded rectangle, oval, polygon | v1 |
| Arrow (right, left, up, down: four separate shapes) | v1, **one** arrow drawn from where you press to where you release, any direction. Annotation needs this most |
| Triangle, right triangle, diamond, pentagon, hexagon, stars (4, 5, 6 points), heart, lightning, callouts (3) | v3 |
| Textured outline and fill styles | Never. Fude has outline on/off, fill on/off, and solid colour |
| Editable until you click away, then pixels | v1, and they stay editable: shapes are objects (section 4) |

### 3.3 Selection

| Paint | Fude |
| --- | --- |
| Rectangle select | v1 |
| Free-form select (lasso) | v1 |
| Select all, invert selection, delete | v1 |
| Transparent selection (secondary colour becomes see-through when moving) | Never. With real transparency it's a workaround nobody needs; the magic wand does it properly |
| Move, resize (handles), rotate freely (arbitrary angles added Feb 2026). Once you click away the piece is welded in, and whatever it covered is gone | v1 move and resize, v2 free rotation. A moved piece becomes an image object and can be grabbed again any time (section 4) |
| Crop to selection | v1 |
| Object select / background removal (AI) | Never as AI. v2 gets a **magic wand** (select by colour, with tolerance) and that covers most "remove the white background" cases |
| Right-click menu on a selection (cut, copy, crop, rotate, flip, invert colours, delete) | v1, the same menu |

### 3.4 Image and canvas

| Paint | Fude |
| --- | --- |
| Resize by percent or pixels, keep aspect ratio | v1, plus a **Smooth** checkbox (off = nearest neighbour, for pixel art) |
| Skew (degrees) | Never. Almost nobody uses it |
| Rotate 90° left/right, 180°; flip horizontal/vertical | v1 |
| Rotate by any angle (2026) | v2 |
| Canvas size by dragging the edge handles | v1 |
| Canvas size dialog | v1, with an anchor (which side grows) |
| Invert colours | v1 |
| Image properties (units in/cm/px, colour or black-and-white) | Never. Fude is pixels only |
| Crop | v1 |
| Set as desktop background | v3 |

### 3.5 Layers and project files

| Paint | Fude |
| --- | --- |
| Layers panel: add, delete, duplicate, merge, hide, reorder (2023) | Never (decided). Objects (section 4) do what these four jobs use layers for |
| Transparent canvas, checkerboard background (2023) | v1 |
| Layer opacity (2025) | Never (with layers) |
| `.paint` project files keeping layers (2025) | v2, a `.fude` file keeping the objects (section 10.8) |

### 3.6 Colours

| Paint | Fude |
| --- | --- |
| Colour 1 (left mouse) and colour 2 (right mouse) | v1 |
| Palette of basic colours plus custom slots | v1: 20 fixed colours plus a row of 10 **recent** colours that fills itself as you use new ones |
| Edit colours dialog (colour spectrum, hue, RGB, HSV, hex) | v1, as a popup: HSV square, hue strip, alpha strip, hex and RGB fields |
| Alpha in colours | v1 |

### 3.7 Files

| Paint | Fude |
| --- | --- |
| Open PNG, JPEG, BMP, GIF, TIFF, ICO, HEIC, WebP | v1, everything WIC can decode on the machine (HEIC and WebP only if Windows has those codecs installed) |
| Save PNG, JPEG, BMP, GIF, TIFF | v1, same set |
| Save ICO | v1, written by us (a PNG inside an ICO wrapper, the same as Soroban's icon tool) |
| JPEG quality | v1, a Quality box in the Save As dialog (Paint has none) |
| New from clipboard, paste from file | v1 paste from file; "new from clipboard" is Ctrl+Alt+V |
| Print, page setup | v3 |
| Scanner and camera import | Never |
| Send in email, share | Never |
| Recent files | v3 |
| Drag a file onto the window | v1 |
| Bad or unsupported files show an error instead of crashing (fixed 2026) | v1, from day one |

### 3.8 View

| Paint | Fude |
| --- | --- |
| Zoom up to 800%, zoom slider, fit to window | v1, 10%–6400% (pixel art needs more than 800%), Ctrl+wheel zooms at the mouse |
| Rulers | Never. The status bar shows position and size exactly |
| Gridlines | v1, as a **pixel grid** that shows from 800% up (Ctrl+G turns it off) |
| Status bar: mouse position, selection size, image size, zoom | v1 |
| Full screen (F11) | v2 |
| Thumbnail window | Never |
| Dark mode | Matsuri, always (open question 5) |
| Collapsible toolbar (2026) | Never. The toolbar is one thin column |

### 3.9 What Paint lacks that Fude adds

Picked because they serve the four jobs, not to grow the feature list:

- **Text, shapes and pasted images stay editable** while the image is open (v1, section 4).
  The owner's gripe, and the biggest difference from Paint.
- **Pixelate** a selection (v1): hide a name, an email or a face in a screenshot. Paint users
  scribble over it today.
- **Arrow shape any direction** (v1, above).
- **Highlighter** that doesn't darken where strokes overlap within one stroke (v1).
- **Smooth on/off** for shapes, brushes and resize (v1): off gives hard pixel edges for pixel
  art and icons.
- **Magic wand** (v2).
- **Tool keys**: one letter per tool, `X` swaps colours, `[` and `]` change the size (v1).
- **Space or middle mouse to pan** (v1). Paint has scrollbars only.
- **JPEG quality** on save (v1).

## 4. Pixels and objects

The owner's gripe with Paint: placed text is just pixels. You can't click it to fix a typo,
move it or change its colour. The same goes for shapes, and for a moved selection: once you
click away it's welded into the image and whatever it covered is gone. Paint thinks only in
pixels. Fude keeps things as **objects** while the image is open, and only the saved file is
pure pixels.

### What's an object

| Object | Made by | Can be changed |
| --- | --- | --- |
| **Text** | The text tool | Text, font, size, style, colour, background, box size, position |
| **Shape** | The shape tool | Colours, line width, outline and fill on or off, smooth, its points (line ends, curve bends, polygon corners), position, size |
| **Image** | Paste, dropping an image file onto the canvas, or moving a selection (the pixels lift off into an object) | Position, size (with the smooth setting) |

Everything else (pencil, brushes, airbrush, highlighter, eraser, fill, pixelate) paints
**pixels**, as in Paint. Free-hand strokes don't become objects: that's vector drawing, and
it's out (section 1).

### The rules

- **Objects sit above the pixels**, newest on top. Right-click an object: bring to front,
  send to back, merge into image, copy, delete.
- **Clicking an object with the select tool selects it**: handles to move and resize, its
  settings appear in the options bar and can be changed there; a palette click recolours it.
  Double-click a text object (with any tool) to edit its text. Dragging on empty canvas makes
  a pixel selection as usual. Tab and Shift+Tab step through the objects.
- **You can see what's still editable**: with the select tool, an object under the mouse
  shows a thin dashed outline.
- **Painting goes onto the pixels, under the objects.** Brush across a text object and the
  stroke shows under the letters. The eraser and fill never touch objects (delete an object
  with Delete). The picker takes the colour you see, objects included.
- **Pixel actions touch only pixels**: delete, pixelate, invert, flood fill. Pixelating a
  region under a text label leaves the label readable on top, which is what you want for
  redacting a screenshot around a caption.
- **Whole-picture actions use what you see**: copying a pixel selection copies objects and
  pixels together (marking up a screenshot then copying it is job 1). Crop and canvas size
  move the objects with the image. Resize scales them (text by font size).
- **Rotate and flip of the whole image merge every object into the pixels first** (one undo
  step, said in the status bar). Rotated text is a feature of its own, not worth it here.
- **Merge into image** (`Ctrl+M`, or `Ctrl+Shift+M` for all) turns an object into pixels on
  purpose, for example to erase part of a shape.
- **Saving to PNG, JPEG, BMP, GIF, TIFF or ICO writes what you see.** The objects stay
  editable in the window afterwards. Closing the window after saving loses the objects but
  not the picture; the saved file is complete. There's no extra warning: the unsaved-changes
  question is enough. (v2's `.fude` file keeps them across sessions.)
- **Opening a PNG gives pixels only.** Fude can't turn pixels back into objects, and doesn't
  pretend to.
- **Copy and paste of an object** inside Fude pastes an editable object again (Fude
  remembers what it put on the clipboard and checks the clipboard hasn't changed since). Any
  other app gets a plain image.
- **Undo** covers object changes like everything else; each change stores the object's
  previous settings, which is tiny.

### Why objects instead of layers

Layers are how Photoshop, Krita and Paint answer "keep things separate". For the four jobs
here they're the wrong tool: a layers panel is extra UI to manage, and people use it mostly to
keep text and pasted pieces movable. Objects give exactly that with nothing to manage: each
thing you place is its own layer, automatically. Decided: no layers at all.

### What it costs

Less than it sounds: Paint already keeps a shape or text box editable until you click away,
so the handles, hit testing and live re-drawing were needed anyway. Objects just never get
committed. The additions are the object list, hit testing for objects under the mouse,
undo records for object changes, and keeping each object's picture cached (section 10.2).

## 5. Versions

Each version is usable on its own and ships when done.

### v1: the Paint baseline

Jobs 1–4 for one image at a time.

- Window, title bar, menus, tool column, options bar, status bar, all Matsuri.
- Tools: select (rectangle, free-form), pencil, brush, calligraphy, airbrush, highlighter,
  eraser, fill, picker, text, shapes (line, curve, rectangle, rounded rectangle, ellipse,
  polygon, arrow). Pixelate as a command on the selection.
- Colour 1 and 2, palette, recent colours, colour popup with alpha.
- Objects (section 4): text, shapes and images stay editable; select, move, resize, change,
  reorder, merge, delete.
- Selection: move (lifts into an image object), cut, copy, paste, delete, crop, flip,
  rotate 90°, invert colours, nudge with arrow keys.
- Image: resize, canvas size (dialog and edge handles), rotate, flip, invert.
- Undo and redo, 100 steps or 512 MB, whichever comes first.
- Files: open, save, save as, drag and drop, command-line file, clipboard images in and out.
- View: zoom, pan, fit, 100%, pixel grid.
- Asks before closing with unsaved changes.

### v2: keep work, and comfort

- `.fude` project files that keep the objects editable across sessions.
- Magic wand, free rotation of a selection and of the image.
- Full screen.
- Pen pressure for brush size and opacity (Windows Ink pointer messages).

### v3: everything else that earned a place

- The remaining Paint shapes.
- Print, recent files, set as desktop background.
- Remembered settings (tool sizes, colours, window size), if open question 2 says so.

### Maybe later (not planned)

A textured 筆 brush with pressure and speed taper; animated GIF frames; a light theme.

## 6. Window

```
┌────────────────────────────────────────────────────────────────────────┐
│ [筆] File  Edit  Image  View             Fude              ─   □   ✕   │ title row
├────────────────────────────────────────────────────────────────────────┤
│ Size ━━━●━━━ 12   Opacity ━━━━━━● 100%   Smooth ☑   │ Outline ☑ Fill ☐  │ options bar
├─────┬──────────────────────────────────────────────────────────────────┤
│ ⬚   │ ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○     │
│ ✎   │ · ○ · ○ ┌────────────────────────────────────┐ ○ · ○ · ○ · ○ ·   │
│ 筆  │ ○ · ○ · │                                    │▌· ○ · ○ · ○ · ○   │
│ ✿   │ · ○ · ○ │                                    │▌○ · ○ · ○ · ○ ·   │
│ ▤   │ ○ · ○ · │            the image               │▌· ○ · ○ · ○ · ○   │
│ ⌫   │ · ○ · ○ │                                    │▌○ · ○ · ○ · ○ ·   │
│ ▼   │ ○ · ○ · │                                    │▌· ○ · ○ · ○ · ○   │
│ ⊙   │ · ○ · ○ └────────────────────────────────────┘▌○ · ○ · ○ · ○ ·   │
│ T   │ ○ · ○ · ○ ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀ ○ · ○ · ○ · ○ · ○   │
│ ◇   │ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○ · ○   │
│─────│                                                                  │
│ ■◩  │                                                                  │
│ ▪▪  │                                                                  │
│ ▪▪  │                                                                  │
│ ... │                                                                  │
├─────┴──────────────────────────────────────────────────────────────────┤
│ ✛ 312, 88 px    ⬚ 40 × 20 px    ▣ 1920 × 1080 px          [−] 100% [+] │ status bar
└────────────────────────────────────────────────────────────────────────┘
```

- **Title row** (`title_bar` colour, 40 px): app icon, the menus File, Edit, Image, View, the
  name "Fude" centred in the accent colour (romaji, as with Soroban), then minimize, maximize
  and close. The window is **resizable and maximizable** (Soroban's isn't): edges resize,
  double-click the title row maximizes, Windows 11 snap layouts appear when hovering
  maximize. The taskbar title is "picture.png – Fude", with a `•` when unsaved.
- **Options bar** (`window`, 44 px): settings for the active tool only. Brush tools: size,
  opacity, smooth. Shapes: shape kind, line width, outline and fill on or off, smooth.
  Text: font, size, bold, italic, underline, strikethrough, background on or off. Fill:
  tolerance. Calligraphy: angle. Select: rectangle or free-form (the right-click menu has
  the actions).
- **Tool column** (`window`, about 52 px wide): one button per tool, top to bottom in the
  order of section 7. Each tool has its own colour from the Matsuri tool sequence (extended
  past 7, see section 10.7); the active tool fills its button with that colour and draws its
  icon in navy, exactly as in Hanko. Below a divider: the colour 1 and colour 2 swatches
  (overlapping squares, click to swap), then the palette in two columns, then the recent
  colours.
- **Canvas area** (`viewer` with the shippo pattern): the image in the middle with its drop
  shadow, edge handles to resize the canvas (right edge, bottom edge, corner), transparent
  parts shown as a checkerboard. Scrollbars appear only when the image is bigger than the
  area; thin, Matsuri-coloured.
- **Status bar** (`window`, 28 px): mouse position in image pixels, selection size, image
  size, zoom with − and + buttons. Click the zoom to type a value.
- **Mouse cursor over the canvas**: the brush outline at its real size (a dark and a light
  ring together, readable on any colour), with a small cross in the middle when the brush is
  small. A crosshair for shapes and selection, an I-beam for text, the picker for the picker.
- **Dialogs** (New, Resize, Canvas size, colour, unsaved changes, errors) are our own,
  drawn as `panel` popups over a 35% black dim, Matsuri styled. Exception: the Open and Save
  dialogs are Windows' own (`IFileDialog`): they can't be themed, and replacing them would
  lose everything people expect (favourites, search, OneDrive, network drives).
- **Minimum window size**: 1000 × 640 at 100% scale (section 13).

## 7. Tools in detail

Tool keys in brackets. Left mouse paints with colour 1, right mouse with colour 2. Shift
constrains (lines to 45° steps, shapes to squares and circles, selection to squares).
Escape cancels what's in progress.

1. **Select** `[S]`: click an object to select it (section 4). On empty canvas, drag a
   rectangle; press `S` again (or pick in the options bar) for free-form. Drag inside a pixel
   selection to move it: the pixels lift off into an image object, leaving transparency
   (matching the eraser). Ctrl+drag lifts a copy and leaves the pixels. Arrow keys nudge the
   selection or object 1 px, Shift + arrow 10 px. Right-click opens the selection or object
   menu.
2. **Pencil** `[P]`: hard-edged, no smoothing ever, size 1–100. Pixel-exact lines (Bresenham
   at size 1). Shift+click draws a straight line from the last point.
3. **Brush** `[B]`: round, size 1–200, opacity 1–100%. Smooth on: soft anti-aliased edge;
   off: hard edge. A stroke never darkens where it crosses itself (opacity is per stroke, not
   per dab; section 10.3).
4. **Calligraphy** `[C]`: a flat nib at the angle set in the options
   bar (default 45°). Thin when moving along the nib, thick across it. This is 筆.
5. **Airbrush** `[A]`: random dots inside the brush circle, more the longer you hold still.
   Uses a timer only while the mouse button is held.
6. **Highlighter** `[H]`: a flat, wide, 40% opacity stroke with smooth edges. The
   screenshot tool: drag over a line of text.
7. **Eraser** `[E]`: paints transparency, size and opacity like the brush. Saving to a format
   without transparency (JPEG, BMP) turns transparent pixels black, so on the default black
   image it behaves like Paint's eraser. Right-drag erases only pixels of colour 1 (Paint's colour
   eraser, which some people rely on).
8. **Fill** `[G]`: flood fill with colour 1 (right-click: colour 2) over connected pixels
   within the tolerance (0–100%, default 10%: enough to fill anti-aliased edges cleanly).
   Fills the selection only, if there is one.
9. **Picker** `[I]`: click to set colour 1, right-click colour 2. Goes back to the previous
   tool after one click (as in Paint). Alt+click with any painting tool picks without
   switching (Alt pressed and released with no click still opens the menus).
10. **Text** `[T]`: drag a box (or click for an auto-width box), type. Font, size and style
    from the options bar; the box can be moved and resized while editing. Enter makes a new
    line, Escape or clicking outside finishes editing. Japanese input through the IME works.
    The text stays a text object: double-click it later to edit it again.
11. **Shapes** `[U]`: pick the kind in the options bar. Drag to draw. The shape is an
    object: it stays selected with handles until you click outside, and can be selected and
    changed again later.
    Curve: drag the line, then click twice to bend it (Paint's way). Polygon: click points,
    double-click or click the first point to close. Arrow: from press to release, head size
    follows the line width.

Not a tool but listed here because it acts like one: **Pixelate** (Image menu, selection
right-click, `Ctrl+Shift+P`) turns the selection into blocks of 10 × 10 image pixels, each
the average of its block, so the original can't be read back. Pressing it again doubles the
block size. No dialog.

Zoom has no tool: Ctrl+wheel, Ctrl+plus/minus, Ctrl+PgUp/PgDn or the status bar.

## 8. Keys

Paint's own shortcuts where it has one, so people's habits work.

| Key | Action |
| --- | --- |
| Ctrl+N / Ctrl+O / Ctrl+S | New, open, save |
| Ctrl+Shift+S, F12 | Save as (F12 is Paint's) |
| Ctrl+Z / Ctrl+Y, Ctrl+Shift+Z | Undo, redo |
| Ctrl+X / Ctrl+C / Ctrl+V | Cut, copy, paste (paste lands at the top-left of the view, selected) |
| Ctrl+Alt+V | Paste as new image |
| Ctrl+A / Ctrl+Shift+I | Select all, invert selection |
| Delete | Delete the selected object, or the pixel selection (to transparent) |
| Ctrl+M / Ctrl+Shift+M | Merge the selected object / all objects into the pixels |
| Tab / Shift+Tab | Select the next / previous object |
| Double-click text | Edit a text object |
| Ctrl+Shift+X | Crop to selection (Paint's) |
| Ctrl+W | Resize image (Paint's "Resize and skew") |
| Ctrl+E | Canvas size (Paint uses it for image properties, which Fude doesn't have) |
| Ctrl+Shift+P | Pixelate selection |
| Ctrl+I | Invert colours (selection, or the whole image) |
| Ctrl+R / Ctrl+Shift+R | Rotate 90° right / left (Paint uses Ctrl+R for rulers, which Fude doesn't have) |
| Ctrl+wheel, Ctrl+plus, Ctrl+minus | Zoom at the mouse / in / out |
| Ctrl+0 / Ctrl+1 | Fit to window / 100% |
| Ctrl+PgUp / Ctrl+PgDn | Zoom in / out (Paint's) |
| Ctrl+G | Pixel grid on/off |
| Wheel / Shift+wheel | Scroll vertically / horizontally |
| Space+drag, middle drag | Pan |
| S P B C A H E G I T U | Tools (section 7) |
| X | Swap colour 1 and colour 2 |
| [ / ] | Smaller / bigger brush or line |
| Enter / Escape | Finish / cancel the current shape, text or selection; Escape again deselects |
| Arrows, Shift+arrows | Nudge selection 1 / 10 px |
| Ctrl+B / Ctrl+I / Ctrl+U | Bold, italic, underline while typing text (Ctrl+I means italic only inside a text box) |
| Alt+F4 | Close (asks if unsaved) |

Alt alone opens the File menu, and Alt+letter opens a menu, as in any Windows app.

## 9. Hard cases (decided up front)

- **Huge images.** Limit 16384 × 16384 (1 GB at 4 bytes per pixel). Larger files are refused
  with a message saying the size. Allocation failure is a message, never a crash. Only the
  part on screen is ever drawn, so a big image costs memory but not speed.
- **Damaged or unsupported file.** A message naming the file and what's wrong ("Not an image
  Fude can read", "The file is damaged"). The current image stays open.
- **Animated GIF, multi-page TIFF.** First frame only, said in the status bar ("Showing frame
  1 of 12"). Saving writes one frame, and Save asks before overwriting an animated file.
- **JPEG with a rotation flag** (phone photos). Shown upright. Saved upright, without the
  flag, so every viewer agrees.
- **Colour profiles.** Images with an embedded profile (wide-gamut phone photos) are converted
  to sRGB when opened (WIC colour transform). Saved as plain sRGB.
- **16-bit and HDR images.** Converted to 8 bits per channel on open. The first Save asks
  before overwriting, so the original isn't silently degraded.
- **Metadata** (EXIF, GPS location, camera). Dropped on save. Good for privacy, and stated
  in Fude's docs.
- **Saving transparency to JPEG/BMP.** Transparent areas become black (white before
  2026-12-13, when the default image turned black). No question asked: the PNG choice is
  right there. Copying to the clipboard does the same.
- **Saving GIF.** 256 colours, a palette WIC builds from the image; one transparent colour
  if the image has transparency.
- **Re-saving a JPEG.** Uses the Quality box (default 90). Repeated saves lose a little each
  time; that's JPEG, not Fude.
- **Pasting something bigger than the canvas.** The canvas grows to fit (as Paint does), as
  one undo step.
- **Clipboard formats.** Copy puts PNG (keeps transparency, for modern apps) and a DIB (for
  old apps) on the clipboard. Paste prefers PNG, then DIBV5 with alpha, then DIB, then an
  image file copied in Explorer (`CF_HDROP`). Anything else (text) does nothing.
- **File changed or deleted while open.** Not watched. Save overwrites; if the folder is gone
  it's a normal save error and Save As follows.
- **Read-only file.** Opens; Save goes straight to Save As with a note.
- **Saving safely.** Write to a temporary file in the same folder, then replace the original
  (`ReplaceFileW`), so a crash or a full disk never leaves a half-written image.
- **Mouse released outside the window.** The stroke ends cleanly (mouse capture).
- **Losing focus mid-stroke** (Alt+Tab, a notification). The stroke ends as drawn so far.
- **DPI change** (dragging to another monitor). The UI rescales; the image stays at the same
  zoom in image pixels per screen pixel.
- **Many objects.** No limit. Each one costs memory for its cached picture (its own size, not
  the image's), so a hundred labels are cheap and ten pasted full-screen screenshots cost
  about what ten layers would.
- **An object dragged partly off the canvas.** Allowed; the part outside isn't saved but stays
  in the object, so dragging it back brings it back. Crop doesn't cut objects either.
- **Two Fudes.** One window per image, one process per window, like Paint. Nothing shared.

## 10. How it's built

Same standards as Soroban (`soroban/CLAUDE.md`): C-style C++20, platform layer with
`platform_win32.cpp`, Direct2D (software target) + DirectWrite, no third-party code, Windows
only for now.

### 10.1 The one big decision: who draws the image

**Fude rasterizes the image itself, on the CPU, in portable code.** Direct2D only draws the
UI and copies a finished picture of the canvas area to the screen.

Why not let Direct2D draw strokes and shapes into the image? Because:

- The image's pixels must be exact and the same on every machine and every future platform.
  Direct2D's anti-aliasing and blending differ between software and hardware and aren't
  something we control.
- Our own brushes need things Direct2D doesn't do: per-stroke opacity, airbrush spray,
  calligraphy nibs, hard-edged pixel modes, flood fill, pixelate.
- Tests can check pixels without a window (section 10.10).
- A future `platform_wayland.cpp` stays small: it only needs to show a picture and draw the
  UI, not reimplement a paint engine.

The cost is that we write a rasterizer. It's a known, bounded piece of work (section 10.3).

### 10.2 Images and memory

- **Pixel format**: 8 bits per channel, BGRA order, **straight (not premultiplied) alpha**.
  Straight alpha keeps colour exact in nearly transparent pixels, so a PNG round-trips
  unchanged. It's also what WIC hands over and takes for PNG.
- `struct Image { int width; int height; std::vector<uint32_t> pixels; }`, rows top to
  bottom, no padding.
- A new image is 1280 × 720, opaque black (the owner's default, changed from white on
  2026-12-13; cyan foreground, black background colour). File > New asks for the size, with the clipboard
  image's size pre-filled if there is one.
- **Document**: the pixels (one `Image`), the object list, file path, file format, JPEG
  quality, modified flag, undo history, pixel selection, selected object.
- **Object**: a plain struct with a kind (`TEXT`, `SHAPE`, `IMAGE`), position and size, the
  settings for its kind (text and font; shape kind, points and colours; image pixels), and its
  cached picture: an `Image` of its own bounding box, drawn with Fude's rasterizer and redrawn
  only when the object changes. Merging an object blends that same cached picture into the
  pixels, so a merged object looks exactly as it did on screen.

### 10.3 Rasterizing: brushes, lines and shapes

All in `raster.cpp` and `brush.cpp`, plain functions on `Image`, no platform code.

- **Coverage, not colour, first.** Every tool computes a **coverage mask** (one byte per
  pixel, 0–255, how much of the pixel the stroke covers), then a blend step mixes it into
  the image: `out = blend(original, colour, coverage × opacity)`. Two blend modes cover every
  tool: paint (normal "over" with straight alpha) and erase (alpha reduced by coverage), so
  the alpha maths lives in one place.
- **Strokes**: while the mouse is down, coverage accumulates in a stroke mask as the
  **maximum** of each dab, not the sum, and the visible pixels are recomputed from the
  pixels as they were before the stroke (kept anyway for undo, section 10.5). That's how a
  50% brush or the highlighter crosses itself without getting darker. Only tiles the stroke
  touched are recomputed on each mouse move. The airbrush is the one exception: its dots
  add up (capped at full) instead of taking the maximum, which is what makes it build up.
- **Brush dabs**: the brush is stamped along each segment between mouse positions, spaced at
  a quarter of the brush size (at least 1 px), so fast moves never leave gaps. A round dab's
  coverage is computed from distance to its centre: smooth gives a 1-pixel soft edge, hard
  thresholds at half coverage.
- **Thick lines and outlines** (line, curve, arrow shaft, polygon outline): coverage from
  the distance to the nearest segment, which gives round ends and joins for free and exact
  anti-aliasing.
- **Filled shapes** (rectangle, ellipse, polygon, arrow head, rounded rectangle, text box
  background): a scanline polygon rasterizer that computes exact pixel area coverage (signed
  area accumulation, the method font rasterizers use), non-zero winding. Curves and ellipses
  are flattened to short segments first (error under 0.1 px).
- **Rectangle and ellipse outlines**: outer shape minus inner shape, so rectangle corners stay
  sharp instead of round.
- **Calligraphy**: the dab is a thin rotated rectangle (the nib); stamping it densely along
  the path gives the thick-thin stroke.
- **Airbrush**: random points inside the circle from a small, seeded generator (repeatable in
  tests), added on each mouse move and on a 30 ms timer while held still.
- **Pencil at size 1**: Bresenham, so pixel art gets exactly the pixels expected.
- **Smoothing of the mouse path**: none. Instead the input is read at full rate (Windows
  coalesces mouse moves; `GetMouseMovePointsEx` recovers the in-between points), so fast
  curves stay round.

### 10.4 Fill, transforms, pixelate

- **Flood fill**: scanline flood fill (fills runs, keeps a stack of runs, no recursion, so no
  stack overflow on big areas). Tolerance compares each pixel to the clicked pixel with the
  largest channel difference including alpha. Smooth on: pixels near the tolerance edge get
  partial coverage, which hides the halo around anti-aliased lines.
- **Resize**: smooth off: nearest neighbour. Smooth on, shrinking: box filter (averages every
  source pixel that falls in a target pixel, so no shimmer). Smooth on, growing: bilinear.
  Done in premultiplied space so transparent pixels don't leak black fringes, then converted
  back.
- **Rotate 90°/180°, flip**: exact pixel moves. **Free rotation** (v2): bilinear,
  premultiplied, canvas grows to fit.
- **Pixelate**: average each block (premultiplied), write it back to every pixel of the
  block.
- **Invert**: RGB inverted, alpha kept.

### 10.5 Undo

- Every pixel change (a stroke, a fill, a pixelate, a merge) records the **before** pixels of
  the 64 × 64 tiles it touched, plus the selection state. Whole-image changes (resize, rotate,
  canvas size, crop) record the whole image before, its size, and every object's previous
  position and size.
- Every object change (add, edit, move, reorder, delete) records the object's previous
  settings, or the whole object for add and delete. Lifting a selection into an object is one
  step: the tiles it cleared plus the new object.
- Undo swaps the stored tiles with the current ones, so the same record then serves redo.
  No second copy.
- Limits: 100 steps or 512 MB of tiles, whichever comes first; the oldest steps go. A
  single change bigger than the budget (resizing a 16k image) still works and becomes the only
  step.
- The modified flag compares the undo position with the position at the last save, so
  undoing back to the saved state clears the `•`.

### 10.6 The canvas on screen: the compositor

A plain function builds one picture of the visible canvas area, at screen resolution:

1. For each screen pixel, find the image pixel under it (zoom and scroll).
2. Zoom ≥ 100%: nearest neighbour, so pixels stay crisp squares. Zoom < 100%: average from a
   **mip chain** (the picture, objects included, at 1/2, 1/4, 1/8 … size, kept up to date
   tile by tile as you paint), so a zoomed-out photo looks clean, not jagged, and drawing it stays fast.
3. Blend over the checkerboard (8 × 8 screen pixels, cream `#ECE4D2` and a darker cream
   `#D6CDB8`: Matsuri's "paper for user content", easier on the eyes on navy than grey and
   white).
4. Add the objects (their cached pictures, in order), then the pixel grid (from 800%), the
   selection outline, object handles, the canvas handles and the brush cursor.

The result is an opaque buffer the size of the canvas area. The platform layer uploads only
the rectangle that changed into a Direct2D bitmap and draws it in one call; the UI (tool
column, bars, menus, dialogs) is drawn over and around it with Direct2D and DirectWrite as in
Soroban. Outside the image: `viewer`, the shippo pattern and the image's drop shadow, drawn by
Direct2D.

Big images never reach Direct2D (its bitmaps have size limits); only the screen-sized buffer
does. Memory for the compositor is one screen-sized buffer (33 MB on a 4K screen, 8 MB at
1080p) plus the mip chain (a third of the image size).

**Software or hardware Direct2D**: Soroban uses the software target to save about 30 MB.
Fude starts the same way. The risk is copying a full 4K window every frame while painting;
the first build measures stroke latency on a 4K screen, and if it's over one frame (16 ms)
the platform layer switches to the hardware target. One line, decided by measurement.

**Marching ants**: the selection outline is two dashed lines (dark and light) whose dash
offset moves on a 120 ms timer, only while a selection exists and the window is focused.

### 10.7 The UI layer

- **Immediate mode, our own**: each frame the UI code walks the layout and, per widget, both
  draws it and checks the mouse against it, as Soroban does with its keys. Widgets have ids;
  the UI state holds hover, pressed, focused and the open menu or dialog. No retained widget
  tree, no callbacks.
- **Widgets needed**: button, tool button, toggle, slider with a value, number field (typing,
  arrows, mouse wheel), text field (font name box, hex field), dropdown list, menu, popup
  panel, colour swatch, scrollbar, modal dialog. This set is most of the UI code and is the
  biggest single part of v1 after the rasterizer.
- **Icons**: drawn from small vector descriptions with Fude's own rasterizer into coverage
  masks at the current DPI, cached, and tinted with the tool's colour. No icon font, no image
  files, sharp at every scale. The tool colours extend Matsuri's sequence of 7 by starting it
  again from vermilion for tools 8–11, since neighbouring buttons still differ.
- **Font**: UD Digi Kyokasho NP for the UI, Segoe UI fallback, as Soroban.
- **Text tool fonts**: any installed font, listed through DirectWrite.

### 10.8 Files

- **Reading and writing images**: WIC through the platform layer:
  `platform_load_image(path, Image&, LoadInfo&)` and
  `platform_save_image(path, const Image&, ImageFormat, quality)`. WIC handles PNG, JPEG,
  BMP, GIF, TIFF, plus HEIC/WebP/AVIF where installed. ICO saving is our own few lines.
- **`.fude` project file** (v2): a small header (`FUDE`, version, size, object count), the
  pixels as an embedded PNG, then each object's kind and settings (image objects' pixels as
  embedded PNG). Little-endian, versioned, documented in `fude/docs/`.
- **Clipboard images**: platform functions to get and put an `Image`, handling PNG, DIBV5
  and DIB as in section 9.
- **Open and Save dialogs**: `IFileOpenDialog` / `IFileSaveDialog`, with a Quality box added
  to Save As through `IFileDialogCustomize` when JPEG is the chosen type.

### 10.9 Platform layer additions

Starting from a copy of Soroban's platform layer (open question 4), Fude adds:

| Area | Additions |
| --- | --- |
| Window | Resizable with edge hit-testing, maximize and restore (with the borderless-maximized inset), snap layouts on the maximize button, minimum size, set the taskbar title |
| Events | Right and middle buttons, mouse wheel (both axes), key up, modifier keys (Shift, Ctrl, Alt), more keys (arrows, letters, F-keys, Delete, PgUp/PgDn), resize, focus lost, file dropped, timer, IME text |
| Input | Mouse capture, high-rate mouse points, cursor shapes (arrow, cross, I-beam, move, resize arrows, hidden over the canvas) |
| Drawing | Create a bitmap, update a rectangle of it from pixels, draw it; dashed lines; text drawing with font, weight, style |
| Text to pixels | Rasterize text (font, size, style, wrap width) to a coverage mask, grayscale anti-aliasing, for the text tool |
| Files | Load and save images (WIC), Open and Save dialogs, safe file replace |
| Clipboard | Get and put images |
| Timers | Start and stop a repeating timer (ants, airbrush, caret) |

Rule from Soroban kept: a platform function is added only when the code that uses it is
written.

### 10.10 Files in `fude/src` and testing

```
main.cpp            portable entry: arguments, main loop, --screenshot
platform.hpp        the platform interface
platform_win32.cpp  window, input, Direct2D/DirectWrite, WIC, clipboard, dialogs
image.hpp/.cpp      Image, copy, sub-rectangles, premultiply helpers, blend
raster.hpp/.cpp     coverage rasterizer: polygons, distance-based lines, ellipses, curves
brush.hpp/.cpp      brush engines: pencil, brush, calligraphy, airbrush, highlighter, eraser
fill.hpp/.cpp       flood fill
transform.hpp/.cpp  resize, rotate, flip, crop, canvas size, pixelate, invert
undo.hpp/.cpp       tile-based undo history
selection.hpp/.cpp  selection mask, lasso polygon
objects.hpp/.cpp    text, shape and image objects: draw to cache, hit test, transform
document.hpp/.cpp   the document and every operation on it (what the menus call)
tools.hpp/.cpp      mouse and keys to document operations, per tool
view.hpp/.cpp       zoom, scroll, screen <-> image mapping, compositor, mip chain
ui.hpp/.cpp         layout, menus, tool column, bars, dialogs
widgets.hpp/.cpp    immediate-mode widgets
icons.hpp/.cpp      vector icon descriptions
theme.hpp           Matsuri colours
log.hpp/.cpp        same as Soroban
test/fude_test.cpp  tests
```

Everything above `tools` (image, raster, brush, fill, transform, undo, selection, objects,
document)
has no platform and no UI code, so `fude-test.exe` runs it without a window:

- Pixel-exact checks on small images: a 1-px pencil line hits exactly the Bresenham pixels; a
  filled 10 × 10 square has full coverage inside and none outside; a 50% stroke crossing
  itself has one opacity; flood fill stops at a 1-px wall and fills a 4000 × 4000 area without
  overflowing; resize of a uniform colour stays uniform; rotate four times is the original;
  undo then redo restores pixels bit for bit; PNG straight alpha round-trips; a merged
  object equals its cached picture; hit testing picks the topmost object; crop and resize
  move and scale objects as specified.
- The window: `--screenshot out.png` like Soroban, plus `--open file`, `--zoom N` and a
  scripted `--stroke x1,y1,x2,y2` so the UI and compositor can be checked as images.

Build: `build.bat` as Soroban (which already links `windowscodecs`, `ole32` and `shell32`,
enough for WIC and the file dialogs), adding `imm32` for IME. Release exe target under 1 MB.

## 11. Known costs and risks

- **It's not small work.** Paint looks simple, but a good Fude needs a rasterizer, a brush
  engine, selection with transforms, undo, a compositor, and a full set of hand-made widgets
  and dialogs. Rough size: three to four times Soroban. Easier than Kami in one way: no text
  layout engine to build. Harder in another: much more UI.
- **Brush feel** is judged in seconds and hard to specify. Expect a tuning round on spacing,
  edge softness and pen input after the first build.
- **Software Direct2D at 4K** may be too slow for painting (section 10.6). Measured early, one
  line to change.
- **Big images** use a lot of memory (a 16k × 16k image is 1 GB, plus undo). The limits keep
  it from crashing, not from being heavy.
- **The Open and Save dialogs** are Windows' own and won't match Matsuri.
- **No screen reader support** for the canvas or our widgets, same as Kami.
- **Portability**: WIC is Windows-only. A Wayland port would need its own PNG and JPEG code
  (or system libraries), which is a big piece. Keeping all codec calls behind
  `platform_load_image` / `platform_save_image` keeps that a contained job.
- **IME in the text tool**: the classic IMM32 messages, same plan and same risk as Kami.

## 12. Decisions

Asked one at a time; the owner answered the first three and then asked to build with the
recommendations for the rest.

| Question | Decision |
| --- | --- |
| The owner's gripes | Text, shapes and moved or pasted pictures stay editable objects (section 4) |
| Layers | None. Objects instead |
| Tool layout | Tool column on the left, options bar on top |
| Eraser | Erases to transparent |
| Brushes and shapes in v1 | As listed in section 5 |
| Remember settings | Nothing in v1 (like Soroban); maybe an INI in v3 |
| Pixelate | In v1 |
| Shared code with Soroban | Copied, not shared: each app stands alone |
| Theme | Matsuri only |

## 13. As built

Where v1 differs from the plan above, and why. Everything else is as written.

- **Icons** are drawn with Direct2D lines and polygons, not with Fude's own rasterizer (section
  10.7). Simpler, still sharp at every scale. The calligraphy tool's icon is the character 筆.
- **Marching ants don't march.** The selection edge is a dark line with light dashes over it,
  drawn once. Readable on any picture and keeps the app at zero CPU while idle (no timer).
- **The text caret doesn't blink**, for the same reason. Up and Down don't move it between
  lines yet; Left, Right, Home, End, Backspace, Delete and Enter do. No selecting part of the
  text.
- **Curves** are drawn as a line, then bent by dragging their two bend handles, instead of
  Paint's "click twice to bend".
- **Flood fill** has no partial coverage at the edge of the tolerance yet, so anti-aliased
  lines can keep a faint halo (as in Paint).
- **Fast mouse moves** use the mouse messages as they come; the in-between points
  (`GetMouseMovePointsEx`) aren't read yet. Each segment is a straight line, so very fast
  curves can look slightly polygonal.
- **Zoomed out** (below 100%) the picture is sampled bilinearly from the nearest mip level, so
  thin lines fade instead of breaking into dashes.
- **Palette clicks recolour the selected object** (left: its line or text, right: its fill or
  background), as in Paint. Picking a pixel tool deselects objects first, so choosing a colour
  for the brush never recolours a shape by surprise.
- **Saving safely** writes a temporary file next to the original and moves it over the
  original (`MoveFileExW`), rather than `ReplaceFileW`.
- **Memory**: about 28 MB private with a 1280 × 720 image open (the plan said about 15 MB). The
  extra is the software Direct2D target's buffers and the screen-sized canvas picture.
  Idle CPU is zero.
- **Measured** (release build, 1920 × 1080 screen): exe 527 KB; a frame on screen about 0.1 s
  after start; opening a 6000 × 3375 JPEG and drawing it about 0.3 s.

- **Minimum window** is 1000 × 640, not 640 × 480: the options bar and colours need the
  width. Below 1150 px the recent colours are left out, and an option that still doesn't fit
  is left out rather than drawn over the colours.
- **Out of memory**: every big operation (new, open, resize, canvas size, rotate, invert,
  pixelate, paste, fill, a stroke) first checks that its memory is free and shows a message if
  not. Anything missed ends with a plain "ran out of memory" message (a `new` handler) rather
  than a silent crash.

### Stress test (2026-12-12)

- **Fuzzing** (`tools/fuzz_ui.py`): random clicks, drags, keys, typing and wheel turns
  through the real UI, with consistency checks after every event (`check_app` in `main.cpp`).
  It found two real bugs, both fixed and kept as scripts in `tools/regressions/` that every
  fuzz run replays first: pressing Escape while still dragging out a text box left the drag
  pointing at the deleted box; and minimizing the window after rotating and zooming left a
  zero-width canvas picture that the drawing code still wrote into. A confirmation batch
  after the fixes was stopped early (59 runs passed; one run, seed 5000, still to look into).
- **Broken files**: empty, random bytes, text named `.jpg`, a truncated JPEG, a PNG wider than
  16384, a PNG whose header claims 100000 × 100000, a directory, a missing file. All give a
  message; a truncated JPEG opens as far as it goes.
- **Big images** (release build): 16384 × 16384 works; a new one takes about 2 s, a brush
  stroke about 0.13 s, inverting everything 3 s, a quarter turn 6 s, and peak memory reaches
  about 4.5 GB during a turn (image, undo copy, turned copy). Resizing 8192² to 16384² peaks
  at 1.9 GB.
- **Undo cap**: 150 whole-image changes on a 4000 × 2250 image stay at 589 MB peak.
- **Many objects**: 500 shapes and 200 text labels, moved and merged, take 4.5 s of scripted
  work and 71 MB.

### Checking it

- `bin\fude-test.exe`: 74 checks on the drawing core (blending, rasterizer, brushes, fill,
  transforms, undo, objects, selection, pixelate).
- `bin\fude.exe --screenshot out.png` draws one frame to a file. `--input FILE` replays mouse
  and key events through the real UI first, `--save FILE` saves the picture after them, and
  `--demo`, `--open`, `--tool`, `--menu`, `--dialog`, `--zoom` set up what's shown (see
  `src/main.cpp`).
- Not yet tried by hand: real mouse and pen input, the clipboard, the Open and Save dialogs,
  drag and drop, Japanese input, maximizing, snap layouts, resizing by the edges, moving
  between monitors with different scaling. Stroke speed on a 4K screen with the software
  Direct2D target (section 10.6) isn't measured yet either.
