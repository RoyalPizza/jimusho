"""Stress test for Fude's UI: throws random clicks, drags, keys and typing at the real interface
(bin/fude.exe --screenshot --input) and reports any run that fails a consistency check,
crashes, asserts or hangs. Failing scripts are kept in obj/fuzz/ to replay. First it replays
tools/regressions/*.txt, the bugs it found before. Standard library only.

    python tools/fuzz_ui.py [runs] [events per run] [first seed]

Build the debug version first (build.bat), so asserts are on.
"""

import pathlib
import random
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
REGRESSIONS = ROOT / "tools" / "regressions"
EXE = ROOT / "bin" / "fude.exe"
OUT = ROOT / "obj" / "fuzz"
TIMEOUT_SECONDS = 180

# Window layout at 100% scale, 1200 x 800 (src/theme.hpp, src/ui.cpp).
WIDTH, HEIGHT = 1200, 800
CANVAS = (52, 84, 1200, 772)
TOOL_X, TOOL_Y, TOOL_STEP, TOOLS = 26, 108, 44, 11
OPTIONS_Y = 62
MENU_TITLES = [67, 115, 172, 232]

LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
KEYS = ["enter", "escape", "backspace", "delete", "tab", "space", "left", "right", "up",
        "down", "plus", "minus", "[", "]", "alt"]
TEXT = ["Hello", "筆", "ä", "x", "  ", "テスト", "123", "!?"]
MODIFIERS = ["", "", "", " shift", " ctrl", " alt", " ctrl shift"]


def canvas_point(rng):
    left, top, right, bottom = CANVAS
    # Mostly inside, sometimes just outside the image or the window's canvas area.
    return rng.randint(left - 20, right + 5), rng.randint(top - 10, bottom + 10)


def event(rng):
    roll = rng.random()
    if roll < 0.30:
        x1, y1 = canvas_point(rng)
        x2, y2 = canvas_point(rng)
        button = rng.choice(["", "", "", " right", " middle"])
        return f"drag {x1} {y1} {x2} {y2}{button}{rng.choice(MODIFIERS)}"
    if roll < 0.40:
        x, y = canvas_point(rng)
        verb = rng.choice(["down", "up", "move"])
        extra = rng.choice(["", "", " right", " double", " shift", " alt"])
        return f"{verb} {x} {y}{extra}"
    if roll < 0.50:
        tool = rng.randrange(TOOLS)
        return f"down {TOOL_X} {TOOL_Y + tool * TOOL_STEP}\nup {TOOL_X} {TOOL_Y + tool * TOOL_STEP}"
    if roll < 0.58:
        x = rng.randint(60, 1190)
        y = OPTIONS_Y + rng.randint(-12, 12)
        button = rng.choice(["", "", " right"])
        drag = rng.random() < 0.3
        if drag:
            return f"drag {x} {y} {x + rng.randint(-150, 150)} {y}"
        return f"down {x} {y}{button}\nup {x} {y}{button}"
    if roll < 0.64:
        title = rng.choice(MENU_TITLES)
        item_y = rng.randint(45, 480)
        item_x = title + rng.randint(0, 220)
        return f"down {title} 20\nup {title} 20\ndown {item_x} {item_y}\nup {item_x} {item_y}"
    if roll < 0.72:
        if rng.random() < 0.5:
            key = rng.choice(LETTERS)
        else:
            key = rng.choice(KEYS + [str(rng.randrange(10))])
        return f"key {key}{rng.choice(MODIFIERS)}"
    if roll < 0.78:
        return f"char {rng.choice(TEXT)}"
    if roll < 0.84:
        x, y = canvas_point(rng)
        notches = rng.choice([-3, -1, 1, 2])
        return f"wheel {x} {y} {notches}{rng.choice(['', ' ctrl', ' shift'])}"
    if roll < 0.92:
        # Dialogs sit in the middle of the window.
        x = rng.randint(400, 800)
        y = rng.randint(200, 600)
        return f"down {x} {y}\nup {x} {y}"
    x = rng.randint(0, WIDTH)
    y = rng.randint(0, HEIGHT)
    return f"down {x} {y}\nup {x} {y}"


def run(seed, count):
    rng = random.Random(seed)
    lines = [event(rng) for _ in range(count)]
    script = OUT / f"seed_{seed}.txt"
    script.write_text("\n".join(lines) + "\n", encoding="utf-8")
    shot = OUT / f"seed_{seed}.png"
    args = [str(EXE), "--screenshot", str(shot), "--input", str(script)]
    if rng.random() < 0.5:
        args.append("--demo")
    start = time.time()
    try:
        result = subprocess.run(args, capture_output=True, text=True, encoding="utf-8",
                                errors="replace", timeout=TIMEOUT_SECONDS)
    except subprocess.TimeoutExpired:
        return False, f"hang (over {TIMEOUT_SECONDS} s)", time.time() - start
    elapsed = time.time() - start
    errors = [line for line in result.stderr.splitlines()
              if not line.startswith("info:") and not line.startswith("warning:")]
    if result.returncode != 0 or errors:
        return False, f"exit {result.returncode}: " + " | ".join(errors[-3:]), elapsed
    script.unlink()
    shot.unlink(missing_ok=True)
    return True, "", elapsed


def replay(script):
    shot = OUT / "regression.png"
    try:
        result = subprocess.run([str(EXE), "--screenshot", str(shot), "--input", str(script)],
                                capture_output=True, text=True, encoding="utf-8",
                                errors="replace", timeout=TIMEOUT_SECONDS)
    except subprocess.TimeoutExpired:
        return False, "hang"
    errors = [line for line in result.stderr.splitlines()
              if not line.startswith("info:") and not line.startswith("warning:")]
    ok = result.returncode == 0 and not errors
    return ok, "" if ok else f"exit {result.returncode}: " + " | ".join(errors[-3:])


def main():
    runs = int(sys.argv[1]) if len(sys.argv) > 1 else 50
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 400
    first = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    OUT.mkdir(parents=True, exist_ok=True)
    failures = 0
    for script in sorted(REGRESSIONS.glob("*.txt")):
        ok, message = replay(script)
        print(f"{'ok  ' if ok else 'FAIL'} regression {script.name} {message}", flush=True)
        failures += 0 if ok else 1
    for seed in range(first, first + runs):
        ok, message, elapsed = run(seed, count)
        status = "ok  " if ok else "FAIL"
        print(f"{status} seed {seed} ({elapsed:.1f} s) {message}", flush=True)
        failures += 0 if ok else 1
    print(f"{runs - failures} of {runs} runs passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
