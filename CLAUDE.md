# fjaru-eko-ko

A fjaru plugin (JUCE, C++20) for one musician's own use, in fjarudaw (a personal Ardour fork).
A delay you place: dots on a top-down map of the space around you echo when the traces from the
centre reach them (distance = time, direction = where the echo comes from). Copied from `fjaru-template`.

## Where things are

- **Rules:** `~/projects/fjaru-ui/docs/plugin-rules.md`: what every new plugin does unless stated
  otherwise (in `DESIGN.md`'s "Breaks from the rules", or by the user). Read it first.
- **Design:** `DESIGN.md` here (from `~/projects/fjaru-ui/docs/design-template.md`). Read it first.
- **Style and the standard interface:** `~/projects/fjaru-ui/docs/plugin-style.md`. Re-read the parts
  you touch before any UI work: it changes. Colours only from it and fjarudaw's
  `~/projects/fjarudaw-win/docs/colors.md` (through the kit's `style::` names and this plugin's scheme).
- **The kit:** `~/projects/fjaru-ui` (its `README.md` says what each file does). The editor, pads,
  macros, dice, taste, likes, units, MPE, textures, probes all live there. A fix to the standard
  interface goes in the kit (every plugin gets it), not here.
- **Visual language:** fjaru-vis `~/projects/fjaru-vis/DESIGN.md` (the grid, dot matrices, probes,
  the pixel font).
- **The templates:** `~/projects/fjaru-template` (effect), `~/projects/fjaru-template-inst` (instrument)
  show every piece working; compare when unsure.
- **User data:** `%APPDATA%\fjaru\<plugin>\likes.json` and `taste.json`. Tests set `FJARU_DATA` to a
  scratch folder, never the user's files. The taste loop: when asked to learn from likes, read
  likes.json and edit taste.json (in units).

## Build and test

```sh
cmake -B build-snap -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build-snap
build-snap/fjaru_editor_snapshot <scratch-dir>   # checks + PNG snapshots (exit code = failures)
scripts/build-win.sh                             # Windows VST3 (MSVC), installed to Common Files\VST3
```
`build-win.sh` replaces the installed VST3: close fjarudaw.exe first (allowed without asking).
Look at the snapshots before reporting a UI change.

## Rules

- New plugin: set a new `PLUGIN_CODE` and `PRODUCT_NAME` in `CMakeLists.txt`, and a new Windows
  mirror folder in `scripts/build-win.sh`, before the first build.
- Parameter IDs are saved in sessions: never rename, only add.
- Fixed UI sizes: text is cut off, never resized to fit.
- Do not commit unless asked. GitHub: github.com/fjaru/fjaru-eko-ko (private); push / release only
  when asked, with `scripts/release.sh` (bump `FJARU_VERSION` first: year month day + count).
- Replies are read aloud (TTS): open with one or two plain sentences that make sense spoken.
