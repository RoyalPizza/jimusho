# Jimusho

Small, fast, native Windows replacements for office apps. *Jimusho* (事務所) means "office". Each
app is its own project in its own folder, with no third-party code: only the C/C++ standard library
and Windows' own APIs (Win32, Direct2D, DirectWrite, WIC).

| App | Replaces | |
| --- | --- | --- |
| [Soroban](soroban/) (算盤, abacus) | Calculator | A scientific calculator |
| [Kami](kami/) (紙, paper) | WordPad | A rich-text editor (RTF, Markdown) |
| [Fude](fude/) (筆, brush) | Paint | A paint program |

| | | |
| --- | --- | --- |
| ![Soroban](soroban/docs/screenshot.png) | ![Kami](kami/docs/screenshot.png) | ![Fude](fude/docs/screenshot.png) |

## Requirements

Windows, with Visual Studio or the Build Tools and the **Desktop development with C++** workload.

## Building

Each app builds on its own from its folder:

```
cd kami
build.bat           # debug
build.bat release   # optimized
```

The exe is written to that app's `bin\`.

## Installing

```
tools\install.bat             # build every app in release, then install
tools\install.bat --no-build  # install what is already built
```

This installs for the current user only (no admin rights): the programs go to
`%LOCALAPPDATA%\Programs\Jimusho`, that folder is added to your PATH (so `kami notes.md` works in
a new terminal), and Start Menu shortcuts are added. Run it again to update.

## Docs

Each app's design and decisions are in its `docs/design.md`.
