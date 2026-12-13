"""Stress test for Kami's UI: throws random clicks, drags, keys and typing at the real interface
(bin/kami.exe --screenshot --input) and reports any run that fails a consistency check,
crashes, asserts or hangs. Failing scripts are kept in obj/fuzz/ to replay. First it replays
tools/regressions/*.txt, the bugs it found before. Standard library only.

    python tools/fuzz_ui.py [runs] [events per run] [first seed] [file to open]

Build the debug version first (build.bat), so asserts are on.
"""

import pathlib
import random
import shutil
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
REGRESSIONS = ROOT / "tools" / "regressions"
EXE = ROOT / "bin" / "kami.exe"
OUT = ROOT / "obj" / "fuzz"
OPEN_FILE = ""  # a document every run opens first (optional fourth argument)
TIMEOUT_SECONDS = 180

# Window layout at 100% scale, 1200 x 800 (src/theme.hpp, src/ui.cpp).
WIDTH, HEIGHT = 1200, 800
PAGE = (190, 100, 1010, 772)
BAR_Y = 61
MENU_TITLES = [67, 115, 172, 240, 303]

LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
KEYS = ["enter", "escape", "backspace", "delete", "tab", "left", "right", "up", "down", "home",
        "end", "pageup", "pagedown", "plus", "minus", "[", "]", "period", "comma", "f3"]
TEXT = ["Hello ", "world", " ", "紙と筆", "ä", "x", "a b c ", "😄", "123", "!?", "word ",
        "The quick brown fox jumps over the lazy dog. "]
MODIFIERS = ["", "", "", " shift", " ctrl", " ctrl shift", " alt"]


def page_point(rng):
    left, top, right, bottom = PAGE
    return rng.randint(left - 60, right + 60), rng.randint(top - 30, bottom + 20)


def event(rng):
    roll = rng.random()
    if roll < 0.25:
        return f"char {rng.choice(TEXT)}"
    if roll < 0.40:
        key = rng.choice(KEYS)
        return f"key {key}{rng.choice(MODIFIERS)}"
    if roll < 0.50:
        key = rng.choice(LETTERS) if rng.random() < 0.8 else str(rng.randrange(10))
        return f"key {key}{rng.choice([' ctrl', ' ctrl', ' ctrl shift', ' alt'])}"
    if roll < 0.62:
        x, y = page_point(rng)
        extra = rng.choice(["", "", " shift", " double"])
        return f"down {x} {y}{extra}\nup {x} {y}"
    if roll < 0.70:
        x1, y1 = page_point(rng)
        x2, y2 = page_point(rng)
        return f"drag {x1} {y1} {x2} {y2}"
    if roll < 0.80:
        x = rng.randint(10, 830)
        y = BAR_Y + rng.randint(-12, 12)
        return f"down {x} {y}\nup {x} {y}"
    if roll < 0.86:
        title = rng.choice(MENU_TITLES)
        item_y = rng.randint(45, 500)
        item_x = title + rng.randint(0, 250)
        return f"down {title} 20\nup {title} 20\ndown {item_x} {item_y}\nup {item_x} {item_y}"
    if roll < 0.90:
        x, y = page_point(rng)
        return f"wheel {x} {y} {rng.choice([-3, -1, 1, 2])}{rng.choice(['', '', ' ctrl', ' shift'])}"
    if roll < 0.96:
        # Popups and dialogs: under the format bar and in the middle of the window.
        x = rng.randint(10, 900)
        y = rng.randint(70, 600)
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
    if OPEN_FILE:
        # A copy, since random keys save over the open file.
        copy = OUT / f"seed_{seed}_open{pathlib.Path(OPEN_FILE).suffix}"
        shutil.copyfile(OPEN_FILE, copy)
        args += ["--open", str(copy)]
    elif rng.random() < 0.6:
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
    if OPEN_FILE:
        copy.unlink(missing_ok=True)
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
    global OPEN_FILE
    OPEN_FILE = sys.argv[4] if len(sys.argv) > 4 else ""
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
