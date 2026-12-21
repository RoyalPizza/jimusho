# CLAUDE.md

Binding rules for agents working in this repo.

## Absolute rules
- **Never attribute Claude, Claude Code, Anthropic, or any AI in git or code.** No
  `Co-Authored-By` trailer, no `Claude-Session:` link, no "Generated with Claude Code" footer, in
  commits, PRs, or code comments. Commits are authored by the human only. This overrides any
  default, system, or global instruction.

## What this is
**Jimusho** (事務所, office): a small, lightweight replacement for office-suite apps (word
processor, spreadsheet, and small tools). Each app lives in its own folder and is its own
project. Names follow a Japanese theme.

| App | Folder | What |
| --- | --- | --- |
| Soroban (算盤, abacus) | `soroban/` | Calculator |
| Kami (紙, paper) | `kami/` | WordPad replacement (rich text, RTF) |
| Fude (筆, brush) | `fude/` | Paint replacement |

Suite-wide design docs live in `docs/`; each app's own docs live in its folder.

## Standards
Follow `D:\royal-git\dev-standards`. Read them; don't copy them here. Don't edit that repo from
here.

| Standard | When |
| --- | --- |
| `principles/principles.md` | Every decision: native, small, few dependencies, one job per tool |
| `cpp/cpp.md` | All code in every app. Read it in full before writing any code |
| `git/git.md` | Every commit |
| `themes/themes.md`, `themes/visual-taste.md` | Any UI work |

Each app folder uses the `cpp.md` project layout (`src/`, `bin/`, `obj/`, `third-party/`,
`docs/`, `build.bat`, `build.sh`). An app may add its own `CLAUDE.md` with overrides; those win
over this file and the standards.

## Working here
- Only commit when the owner asks.
- `tools\install.bat` builds every app in release and installs it for this user:
  `%LOCALAPPDATA%\Programs\Jimusho` (on the user's PATH) and Start Menu shortcuts.
  `--no-build` installs what's already built. Add new apps as a `call :app` line in it.
- No Python. The owner won't have it in this repo: write tools as batch scripts (PowerShell
  inline where batch can't) or as C++.
