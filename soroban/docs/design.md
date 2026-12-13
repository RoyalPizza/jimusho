# Soroban design

A small native scientific calculator for Windows. Decisions below are the owner's (2026-12-11).

## Scope
- Plain scientific calculator. No abacus view.
- No history: only the current expression and its result.
- Nothing is saved between runs: no settings file, no registry.

## Keys
4 columns, 8 rows. Draft layout, top to bottom:

| | | | |
| --- | --- | --- | --- |
| DEG/RAD | sin | cos | tan |
| ln | log | √ | ^ |
| π | e | ( | ) |
| C | ⌫ | % | ÷ |
| 7 | 8 | 9 | × |
| 4 | 5 | 6 | − |
| 1 | 2 | 3 | + |
| ± | 0 | . | = |

- `sin`, `cos`, `tan`, `ln`, `log`, `√` insert the function name and an open parenthesis.
- `%` is postfix: `x%` means `x / 100`.
- `±` toggles the sign of the number being typed.
- `C` clears everything. `⌫` deletes the last token.
- DEG/RAD toggles the angle unit for `sin`, `cos`, `tan`. Starts in DEG. The unit is shown on
  the display.

## Keyboard
- Digits, `.`, `+ - * /`, `^`, `(`, `)`, `%`: insert as typed.
- Enter or `=`: evaluate. Esc: clear. Backspace: delete last token.
- Ctrl+C copies the result (or the expression if there is no result yet).
- Ctrl+V pastes a number or expression; characters that aren't valid input are dropped.

## Evaluation
- The whole expression is shown as it's typed and evaluated on `=`, with normal precedence:
  `2 + 3 × 4 = 14`.
- Precedence, high to low: function call / parentheses, postfix `%`, `^` (right-associative),
  unary minus, `× ÷`, `+ −`. So `-2^2 = -4`.
- Implicit multiplication: `2π`, `2(3)`, `(1)(2)`, `3sin(30)`.
- Missing closing parentheses are closed automatically on `=`.
- Recursive-descent parser in `calc.cpp`; no platform code.
- Numbers are `double`. Results are shown rounded to 15 significant digits (`0.1 + 0.2` shows
  `0.3`); very large or small values switch to exponent form.
- Errors show a short message in the display's top line ("Can't divide by zero", "Invalid
  input", "Too large", "Incomplete expression"). The expression stays so it can be fixed.
- After `=`, typing a digit starts a new expression; typing an operator continues from the
  result.

## Window
- Fixed size, scaled by the monitor's DPI (per-monitor DPI aware v2, via the manifest).
- Borderless with a custom title row: "Soroban" centred in the accent colour, our own minimize
  and close buttons, the row drags the window.
- Display at the top. Main line (large, right-aligned): the expression being typed, or the
  result after `=`. It shrinks to fit, then shows the end of the expression. Top line: DEG/RAD
  on the left; on the right the evaluated expression ("2+3×4 =") while a result is shown, or
  the error message.
- Keypad below. The `^` key is labelled `xʸ`.

## Look
- Matsuri theme (`dev-standards/themes/matsuri.md`), translated from Dear ImGui roles to our own
  drawing: navy `window`, `title_bar` row, `frame` keys with `frame_hover` on hover and
  `accent_soft` when pressed, cream `text`, vermilion `accent` for the title and `=`.
- Keys coloured by group with the Matsuri tool colours (exact mapping decided while building):
  digits in `text`, operators, functions, and clear each in their own colour.
- Faint shippo pattern behind the keypad.
- Rounding 8 px on keys and the display, scaled by DPI.
- Font: UD Digi Kyokasho NP-R (`UDDigiKyokashoN-R.ttc`, face index 1) everywhere, Segoe UI as
  fallback.

## Rendering
- `platform_win32.cpp` draws with **Direct2D + DirectWrite** (anti-aliased shapes, good text).
  No GDI drawing. The render target is Direct2D's software one: loading the GPU driver for a
  calculator cost about 39 MB private memory against 10 MB.
- Measured (2026-12-11): release exe 263 KB, about 10 MB private memory while running.
- App code draws only through `platform.hpp` functions (filled rounded rect, circle, line, text,
  text measure, begin/end frame). A future `platform_wayland.cpp` implements the same set.
- Redraw only on events; the app sleeps in `platform_wait_event` when idle.

## Testing
- `calc` is tested without a window: a separate console exe `bin\soroban-test.exe` built from
  `calc.cpp`, `log.cpp` and `src/test/calc_test.cpp`, plain `assert`-style checks, non-zero
  exit on failure. Run after every change.
- `soroban.exe --screenshot out.png` draws one frame off-screen (window never shown), saves it
  and exits, so the UI can be checked without a person. With it: `--input TEXT` types TEXT
  first (as if pasted), `--equals` presses `=`, `--hover N` shows keypad key N hovered.
  Messages go to stderr: `soroban.exe --screenshot a.png 2> log.txt`.

## Icon
- An abacus on a navy tile: vermilion frame and beam, cream rods, beads in marigold, mint and
  cornflower. `tools/make_icon.py` draws `assets/soroban.ico`; `draw_app_icon` in `ui.cpp`
  draws the same design in the title row.
