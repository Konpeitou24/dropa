# Dropa

**Drop A Wave** — a free, open-source DAW (digital audio workstation) for Windows, built with C++ and WebView2. Work in progress.

Dropa は、Windows 向けの無料でオープンソースの DAW(作曲ソフト)です。開発中です。

**[Download / ダウンロード](https://github.com/Konpeitou24/dropa/releases)**

![Dropa: timeline and piano roll](https://raw.githubusercontent.com/Konpeitou24/dropa/issue-assets/readme-screenshot.png)

日本語の設計メモは [設計メモ.md](設計メモ.md) にあります。

## What it does today
- Instrument tracks with a simple built-in synth, and a piano roll without clips: drag across bars on the timeline and edit them below
- Drum sampler: built-in sounds, drag and drop your own files, hi-hat choke, cymbal stop, one-click parallel out
- Mixer, chord name estimation, ghost notes, undo/redo, autosave
- VST3 instruments: scanned in a separate process, played on tracks, saved with the project, with their own editor windows. Effects and VST2 are not supported yet

## Build and run
Requirements: Windows 10/11 and Visual Studio 2022 (or Build Tools) with *Desktop development with C++*.

```
build.bat
```

The first run downloads the libraries into `third_party/`, runs the C++ tests, builds `bin\Dropa.exe` and starts it.
`watch.bat` rebuilds whenever a file named `build.request` appears.

## Tests
| What | How |
|---|---|
| C++ (core, viewmodel) | runs as part of `build.bat` |
| Chord estimation | `node tests/chords_test.js` |
| UI in a real browser | `cd tests/ui`, `npm run setup` once, then `npm test` |

The last two need Node.js 22 or later. The UI tests replace the C++ side with a stub, so they run on any OS.

## Layout
| Folder | Role |
|---|---|
| `src/core` | Song data, playback, `.dropa` files. No OS or UI dependencies |
| `src/viewmodel` | Handles commands from the UI (`Commands.cpp` lists them all) |
| `src/audio` | Interface to the audio output |
| `src/view` | Window and WebView2 |
| `src/platform` | Windows integrations (WASAPI and ASIO audio, folders, logging, plugin hosting and updates) |
| `src/plugin` | VST3 instrument implementation |
| `src/tools` | Small helper executables |
| `packaging` | MSIX manifest, assets and packaging script |
| `ui` | The interface (plain HTML, CSS and JavaScript, no framework) |
| `tests` | Tests for core, viewmodel and chord estimation |

## How the pieces talk
The UI and C++ exchange JSON messages. The UI sends a command, the viewmodel changes the project and
sends the new state back, and the UI redraws from that state.

## Conventions
- Dependencies are injected in `src/main.cpp`; the viewmodel only sees interfaces
- UI text lives in `ui/lang.ja.js` (Japanese only for now)
- Keyboard shortcuts live in `ui/keymap.js`, the actions they run in `ui/commands.js`
- Code comments are currently written in Japanese
- External instruments plug in through `src/core/Instrument.h`

## File format
A `.dropa` file is a zip containing `project.json` (tracks and notes) and `samples/` (loaded drum sounds).

## Third-party
[WebView2 SDK](https://www.nuget.org/packages/Microsoft.Web.WebView2) ·
[miniz](https://github.com/richgel999/miniz) ·
[nlohmann/json](https://github.com/nlohmann/json) ·
[VST 3 interfaces](https://github.com/steinbergmedia/vst3_pluginterfaces) (MIT) ·
[Inter](https://github.com/rsms/inter) and [Noto Sans JP](https://github.com/notofonts/noto-cjk) (SIL OFL, bundled in `ui/fonts`)

VST is a trademark of Steinberg Media Technologies GmbH.

## License
Copyright (C) 2026 Konpeitou

Dropa is licensed under the [GNU General Public License v3.0](LICENSE), with an
[additional permission](LICENSE-EXCEPTION) to combine it with the WebView2 SDK.
Third-party notices are in [ui/licenses.txt](ui/licenses.txt).

ASIO support uses the [ASIO SDK](https://github.com/audiosdk/asio) under GPL-3.0.
ASIO is a trademark of Steinberg Media Technologies GmbH.
