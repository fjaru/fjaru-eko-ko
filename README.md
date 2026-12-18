# fjaru-eko-ko

An experimental delay you **place** instead of dial (VST3, Windows). The plugin is a top-down map
of the space around you, with the sound in the centre. You drop dots on it; the sound shoots out
from the centre as traces, and when a trace reaches a dot, that dot echoes.

- **Distance from the centre = delay time**, on tempo rings (they snap; hold Shift to place freely).
- **Direction = where the echo comes from**: left / right, and in front of or behind you (a head
  model: echoes behind you sound behind you).
- Several dots make a multi-tap delay drawn as a constellation; moving a dot moves its echo in time
  and space at once.

![fjaru-eko-ko: the map with three dots echoing, the tiles and the falloff curve](docs/screenshot.png)

**Listen:** [eko-ko-example.mp3](docs/eko-ko-example.mp3) (44 s, headphones: echoes behind you sound
behind you). A plucked phrase dry for 2 bars, then through the default three dots (0:04), then six
dots taking TURNS clockwise, one per 1/8 (0:16), then RICOCHET, the echoes bouncing between the dots
(0:28). Rendered by `tests/RenderExample.cpp` through the plugin itself.

## Playing it

- **Map:** left click empty = new dot (up to 16), drag = move, right click = delete. Wheel on a dot =
  its level, Alt + wheel = its material (hard click to soft wash), double click = reset.
  Wheel on empty = STRETCH (every echo later / earlier), right drag on empty = ROTATE the whole map.
- **FALLOFF curve** (under the tiles): level by distance, drawn freely: a gentle fade or a plateau
  and a sudden wall.
- **TURNS:** dots take turns, one per STEP (1/16 to 1 bar, locked to the song), in an ORDER: around,
  out, in, bounce, or dice. 0 % = all together.
- **RICOCHET** (column): instead of repeating itself, each dot bounces its echo to the other dots,
  so the distance between dots matters: tight clusters ring metallic, scattered dots bounce long rhythms.
- **ECHOES / SPACE:** FEEDBACK, AIR (far echoes darker), BEHIND (echoes behind you muffled), HEAD,
  DIFFUSE, WIDTH; SIZE = time from the centre to the edge (1/2 to 4 bars).
- The map is alive: hits in the input send rings out, dots glow as they echo.

## Install

Download the zip from [Releases](../../releases), unzip `fjaru-eko-ko.vst3` into
`C:\Program Files\Common Files\VST3`. The number after the name in the plugin (e.g. 2612181) is
its version: year, month, day, and that day's build.

## Build

Needs the shared interface kit [fjaru-ui](https://github.com/fjaru/fjaru-ui) next to this folder, and JUCE (a submodule).

```bash
git submodule update --init                 # JUCE in libs/JUCE
scripts/build-win.sh                        # Windows VST3 (MSVC, from WSL), installs to Common Files\VST3
cmake -S . -B build-snap -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build-snap
build-snap/fjaru_editor_snapshot /some/dir  # renders the editor, checks the gestures
build-snap/eko_engine_test                  # checks the sound (exit code = failures)
```

## Releasing

Bump `FJARU_VERSION` in `CMakeLists.txt` (year month day + that day's count), commit, then
`scripts/release.sh "what changed"`: builds, zips, tags and creates the GitHub Release.

The design and its decisions: [DESIGN.md](DESIGN.md).

## Licence

The code is under **0BSD** ([LICENSE](LICENSE)): no rights reserved, use it any way you like. The
built plugin also includes JUCE, which is free under the AGPLv3; what that means, and the work this
builds on: [CREDITS.md](CREDITS.md).
