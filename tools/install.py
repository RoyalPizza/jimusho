"""Installs Jimusho's apps for this Windows user: builds each app in release, copies the
programs into %LOCALAPPDATA%\\Programs\\Jimusho, puts that folder on the user's PATH (so
`kami notes.md` works in any new terminal) and adds Start Menu shortcuts. Run it again to
update. No admin rights needed. Standard library only.

    python tools/install.py            build, then install
    python tools/install.py --no-build install what's already built
"""

import ctypes
import os
import pathlib
import shutil
import subprocess
import sys
import winreg

ROOT = pathlib.Path(__file__).resolve().parent.parent
APPS = [
    ("soroban", "Soroban", "Calculator"),
    ("fude", "Fude", "Paint"),
    ("kami", "Kami", "WordPad"),
]
INSTALL = pathlib.Path(os.environ["LOCALAPPDATA"]) / "Programs" / "Jimusho"
START_MENU = (pathlib.Path(os.environ["APPDATA"]) / "Microsoft" / "Windows" / "Start Menu" /
              "Programs" / "Jimusho")


def build(folder):
    script = ROOT / folder / "build.bat"
    result = subprocess.run(["cmd", "/c", str(script), "release"], cwd=ROOT / folder,
                            capture_output=True, text=True, errors="replace")
    if result.returncode != 0:
        print(result.stdout[-2000:], result.stderr[-2000:])
        sys.exit(f"building {folder} failed")


def copy_program(folder):
    source = ROOT / folder / "bin" / f"{folder}.exe"
    if not source.exists():
        sys.exit(f"{source} isn't built; run without --no-build")
    target = INSTALL / source.name
    try:
        shutil.copy2(source, target)
    except PermissionError:
        sys.exit(f"{target.name} is running: close it and run this again")
    return target


def add_to_path(folder):
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Environment", 0,
                        winreg.KEY_READ | winreg.KEY_WRITE) as key:
        try:
            value, kind = winreg.QueryValueEx(key, "Path")
        except FileNotFoundError:
            value, kind = "", winreg.REG_EXPAND_SZ
        entries = [entry for entry in value.split(";") if entry]
        if any(os.path.normcase(entry.rstrip("\\")) == os.path.normcase(str(folder))
               for entry in entries):
            return False
        entries.append(str(folder))
        winreg.SetValueEx(key, "Path", 0, kind, ";".join(entries))
    # Tell running programs (Explorer, new terminals) that the environment changed.
    HWND_BROADCAST = 0xFFFF
    WM_SETTINGCHANGE = 0x001A
    SMTO_ABORTIFHUNG = 0x0002
    result = ctypes.c_ulong()
    ctypes.windll.user32.SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, "Environment",
                                             SMTO_ABORTIFHUNG, 2000, ctypes.byref(result))
    return True


def add_shortcut(name, description, target):
    START_MENU.mkdir(parents=True, exist_ok=True)
    link = START_MENU / f"{name}.lnk"
    script = (f"$s = (New-Object -ComObject WScript.Shell).CreateShortcut('{link}'); "
              f"$s.TargetPath = '{target}'; $s.Description = '{description}'; "
              f"$s.WorkingDirectory = '{target.parent}'; $s.Save()")
    subprocess.run(["powershell", "-NoProfile", "-Command", script], check=True)


def main():
    INSTALL.mkdir(parents=True, exist_ok=True)
    for folder, name, description in APPS:
        if "--no-build" not in sys.argv:
            print(f"building {name}...", flush=True)
            build(folder)
        target = copy_program(folder)
        add_shortcut(name, f"{name}: {description} (Jimusho)", target)
        print(f"installed {target}")
    if add_to_path(INSTALL):
        print(f"added {INSTALL} to your PATH: open a new terminal to use it")
    else:
        print(f"{INSTALL} is already on your PATH")
    print(f"Start Menu: {START_MENU}")


if __name__ == "__main__":
    main()
