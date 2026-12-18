# fjaru-template

A silent fjaru plugin (VST3 + Standalone): audio passes through untouched, and the whole standard
interface works. It is the reference for what a fjaru plugin looks like, and the starting point of
a new one. Built on the shared kit in `../fjaru-ui`; the rules are in the kit's `docs/plugin-style.md`.

- **PLAY:** two XY pads (pad A, pad B). The four axes are what you automate in fjarudaw.
- **EDIT:** eight placeholder sound parameters, P1-P8, as square fill tiles.
- **Dice** (header, both pages): new homes and a new routing of what the pads move. Right click: back.
- **Column** (right, both pages): MIX, OUT, LIMIT, DELTA.

## Setup and build

```bash
git submodule update --init          # JUCE 9.0.6 in libs/JUCE
scripts/build-win.sh                 # Windows VST3 (MSVC, from WSL), installs to Common Files\VST3
scripts/build-win.sh --no-install
```

`../fjaru-ui` must sit next to this folder (the script mirrors both to `C:\dev`).

Fast check on Linux (renders the editor to PNGs and checks the gestures, the dice, saving):

```bash
cmake -S . -B build-snap -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build-snap fjaru_editor_snapshot
build-snap/fjaru_editor_snapshot /some/dir
```

## A new plugin from the template

1. Copy the folder (without `build*`), rename it, and in `CMakeLists.txt` set a new `PLUGIN_CODE`
   (4 chars, exactly one capital, unused by the other fjaru plugins), `PRODUCT_NAME`, the target
   name, and in `scripts/build-win.sh` the names.
2. Pick a colour scheme (plugin-style.md, "Each plugin has its own colour scheme"), set it in
   `PluginEditor.cpp`, and add the plugin to the guide's table.
3. Name the sound parameters in `PluginProcessor.cpp` (`sounds()`): ID, name, default, one line
   of description. 0..1 each; the DSP maps them to real units.
4. Write the sound in `processBlock()`, between `core.begin()` and `core.end()`. Sound parameter i
   is `core.macros().value (i)`, already moved by the pads and glided.
5. If a pad is not the right interface for a slot, write a `fjaru::ui::Surface` and put it there:
   `setSurface (1, ...)` in the editor (fewer pads: `kNumPads`).
6. Set-and-forget switches go in the column: their parameter in `createLayout()`, then
   `addColumnSwitch` / `addColumnChoice` in the editor.
