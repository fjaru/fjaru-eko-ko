# fjaru-eko-ko — design (decisions 2026-12-18; phase 1, the concept, and phase 2, the engine, built 2026-12-18)

## 1. The idea
A delay you **place** instead of dial. The page is a top-down map of the space around you, the
sound source in the centre (you), front up the screen. You drop **dots**; the sound **shoots out
from the centre as traces**, and when a trace reaches a dot, that dot echoes. So where a dot sits is
the whole setting:
- **distance from the centre = delay time** (far = late), on **tempo rings** (snap; Shift: free),
- **the direction = where the echo comes from**: left / right, and in front / behind you, placed
  with fjaru-space's head model (user, 2026-12-18: reuse its HRTF code), so a dot behind you is
  heard behind you (duller, the head's shade and pinna cues).
Several dots = a multi-tap delay drawn as a constellation. Moving one dot moves one echo in time and
space at once; STRETCH and ROTATE move them all.

## 2. Kind
Effect (from `fjaru-template`), stereo in / out. Mod matrix on (rule 14, takes MIDI). Starting
routes: none (decided in phase 2).

## 3. The map (the page's surface, 12 x 12 blocks top left: `MapSurface`)
- **Left click on empty: a new dot** (up to 16). **Left drag a dot: move it.** **Right click a dot: delete it.**
- **Snap:** synced, a dot's distance snaps to the tempo rings (one ring per GRID step); **Shift while
  placing or moving: free** (user). FREE grid: no snap, rings every 100 ms.
- **Wheel over a dot: its level** (the dot grows / shrinks). **Alt + wheel (or the horizontal wheel):
  its material**, hard (a sharp, click-clear echo) to soft (a diffuse surface: the echo smeared into a
  short wash; extra D). Shift: fine. **Double click a dot:** full level, hard.
- **Wheel over empty: STRETCH** (every echo later / earlier at once: the traces fly slower / faster;
  the dots stay, the rings move). **Right drag on empty: ROTATE** the whole constellation round the
  centre (every echo's direction sweeps; front and behind swap). **Right click on empty** (no drag):
  ROTATE back to 0. (No double click on empty: its first click already adds a dot.)
- Hover hint on a dot: its time (in grid steps and ms), side, front / behind, level, material.
- Dots are plugin state (DOTS in the session; the dice will roll them, phase 2). STRETCH and ROTATE
  are host parameters (tiles), so they are what you automate.
- A new instance starts with three dots (1/8 front left, 3/16 right, 1/4 behind).
- Alive (phase 2/3): input transients launch traces from the centre; a dot flashes when its trace
  lands; the BEAM sweeps; silence is still.

## 4. The extras (user: all four, 2026-12-18)
- **A. RICOCHET** (column switch, off = ECHO): ECHO: each dot repeats itself (FEEDBACK, each repeat
  one more trip). RICOCHET: a dot **re-emits** its echo to the other dots, so the distance **between**
  dots matters: a tight cluster rings metallic, scattered dots bounce long rhythms. FEEDBACK = how
  much each bounce keeps.
- **B. BEAM**: the sound leaves in a turning beam, synced to the song; only dots the beam passes
  get the sound, so the echoes gate rhythmically by where the dots sit round the centre. BEAM = its
  width (100 % = all round: no beam, the default), B.RATE = one turn per 1/4 .. 8 bars.
- **C. DOPPLER**: moving a dot (by hand, automation, STRETCH, ROTATE) bends its echo's pitch like a
  moving reflector (100 %), or crossfades clean (0 %).
- **D. MATERIAL** per dot (above); DIFFUSE scales how far the soft dots smear.

## 5. Sound parameters (tiles beside the map, in titled sections)
| ID | Name | Unit, range | Default | Hint | Taste |
|---|---|---|---|---|---|
| stretch | STRETCH | %, 25..400 | 100 | every echo's time at once (wheel on the empty map) | rolls 50..200 |
| rotate | ROTATE | deg, -180..180 | 0 | turns the map round the centre (right drag on the map) | rolls |
| width | WIDTH | %, 0..200 | 100 | how far round the sides the echoes reach | rolls |
| feedback | FEEDBACK | %, 0..100 | 30 | how much each echo comes back (RICOCHET: each bounce) | rolls 0..70 |
| air | AIR | %, 0..100 | 30 | far echoes lose their highs | rolls |
| behind | BEHIND | %, 0..100 | 50 | how muffled echoes behind you are (on top of the head's own cues) | rolls |
| falloff | FALLOFF | %, 0..100 | 40 | far echoes are quieter | rolls |
| head | HEAD | %, 0..100 | 100 | how strongly the echoes are placed round your head (fjaru-space's head; 0 = plain pan, for speakers) | keep default |
| diffuse | DIFFUSE | %, 0..100 | 50 | how far the soft dots smear their echo | rolls |
| doppler | DOPPLER | %, 0..100 | 50 | a moving dot bends its echo's pitch (100) or crossfades clean (0) | rolls |
| beam | BEAM | %, 0..100 | 100 | the beam's width; 100 = all round (no beam) | keep default often |
| beamRate | B.RATE | 1/4, 1/2, 1BAR, 2BAR, 4BAR, 8BAR | 1BAR | one turn of the beam | rolls, not on pads |
| size | SIZE | 1/2, 1, 2, 4 bars (FREE: 0.5..4 s) | 1/2 | the time from the centre to the map's edge | keep default, not on pads |

Sections: MAP (STRETCH ROTATE WIDTH) · ECHOES (FEEDBACK AIR BEHIND) · SPACE (FALLOFF HEAD DIFFUSE) ·
MOVE (DOPPLER BEAM B.RATE) · SIZE as a stepped slider.

## 6. The engine (phase 2, built 2026-12-18: `src/dsp/Engine.h`)
- The input, summed to mono, goes into one delay line (8 s); each dot reads it at distance x SIZE x
  STRETCH (`Timing.h`, shared with the map and the dice). MIX: 0 = dry, 100 = dry + the echoes.
- **ECHO**: each dot repeats itself (its own echo line, FEEDBACK x 0.98 at most).
  **RICOCHET**: a dot's echo goes on to every other dot, delayed by the distance between them,
  weighted toward nearer and louder dots; each row of weights sums to 1, so the loop never runs away.
  Alone, a dot repeats itself.
- AIR (distance) and BEHIND (how far behind you) are one low-pass inside the loop: each repeat darker.
- Level x FALLOFF (-18 dB x FALLOFF at the edge) -> MATERIAL x DIFFUSE smear (4 allpasses, 5-21 ms)
  -> placed with fjaru-space's `Head` (copied into `src/dsp`, mono source, its own distance cues
  off), blended with a constant-power pan by HEAD. WIDTH squeezes / widens left-right before that.
- **DOPPLER** >= 10 %: a moving dot's delay glides (20..600 ms): the pitch bends. Below 10 %: a
  25 ms crossfade to the new place.
- **BEAM**: a dot's first hit is gated by where the beam pointed when that sound left the centre;
  one turn per B.RATE, starting at the front on the bar line (stopped: on its own clock).
- **STOP CUT** (fjaru-verb's TransportWatch): stop or a jump while playing fades the echoes in
  10 ms and clears every line; the input closes until 100 ms of quiet or play. A host reset clears too.
- Dots reach the audio thread through a triple buffer (30 Hz); each dot has a stable `id`, so
  deleting one never moves the others' echoes. 20 voice slots: 16 dots + a few fading out.
- The dice rolls the dots (as many as now, 3..6 from a new instance, on the rings); likes keep them.
- CPU (Linux Release, i7-12700K, `tests/EngineTest.cpp`): 16 dots ECHO ~5 % of a core, RICOCHET ~10 %.

## 7. The column
MIX, OUT, LIMIT (off), DELTA + **GRID** (FREE, 1/32, 1/16, 1/8, 1/4, 1/16T, 1/8T; default 1/16),
**RICOCHET** (off), **STOP CUT** (on: echoes cut on transport stop, like fjaru-verb).

## 8. Colours
Bone `e8e2d0` main (dots, traces), Ultraviolet `6542ff` second (modulation), deep bone `8a8270`,
Volt live. Bone is free since fjaru-simfinity was archived.

## 9. Not doing
No TIME / FEEDBACK knob delay, no ping-pong button (a left and a right dot is ping-pong), no reverb
engine (D only smears).

## 10. Breaks from the rules
- One page (MAIN + MOD), no PLAY pads: the map is the surface.
- (The user named it eko-ko; renamed fjaru-eko-ko on 2026-12-18 to follow the family. PLUGIN_CODE Fje1 kept, so sessions keep it.)


## Falloff curve and the live map (2026-12-18, the user)

- FALLOFF is a drawn curve under the tiles (rows 8-11): level by distance, centre to the map's edge
  (past the edge: its right end). Kit CurveModule "falloff" (saved, on the dice: gentle falls or a
  plateau and a cliff). The FALLOFF tile is how much of the curve applies (100 = as drawn). Old
  sessions: the start curve is about the old -18 dB slope.
- The map is alive: a hit in the input sends a ring out at the trace's speed (only the beam's sector);
  it reaches each dot as that dot echoes. Dots glow as loud as their echo; a live square on a trace
  shows where the tap really is while it glides (DOPPLER); the beam wedge turns with the song;
  RICOCHET draws the bounces between dots. A dot's fill shows how much the falloff leaves of it.

## TURNS replaces MOVE (2026-12-18, the user)

The user found DOPPLER / BEAM / B.RATE not musical; of six movement ideas (spiral, orbit, take
turns, hop, push, pull back) they picked "take turns". DOPPLER, BEAM and B.RATE are gone (moves
always crossfade, 25 ms).

- TURNS 0..100 %: each STEP only the dot whose turn it is echoes what leaves the centre (gated at
  emission time, 3 ms edges); 0 = all together, between = the others quieter.
- STEP 1/16 1/8 1/4 1/2 1BAR (locked to the song: step 0 at the song's start).
- ORDER AROUND (clockwise from the front, after ROTATE), OUT (near to far), IN, BOUNCE (out and
  back), DICE (a random dot each step, never twice in a row). src/Turns.h is shared by the engine
  and the map so the map shows what plays.
- Map: each dot's place in ORDER beside it; the dot whose turn it is now has a solid trace; a ring
  dims and a bright arc aims at the dot it will hit.

## The map as a sonar chart (2026-12-18, the user: "underwater navigation HUD")

- Sea floor: contour lines (marching squares over noise: big swells, ripple, four seamounts the dice
  moves; each dot a seamount of its own), deep colour, every 5th contour stronger; a faint dashed
  lattice; cached in an image, rebuilt only when the dots / rotate / size / dice change.
- The time rings stay exact: dashed circles (bars strongest, beats, dotted grid steps), beats and
  bars labelled down right ("1/4", "1BAR"; FREE: "500 MS").
- Routes (traces) dashed; solid while it is the dot's turn. Ricochet bounces short dashes.
- Dots are round markers with soundings beside them: the time, then the bearing (000-359, and
  T<n> = its turn). More than 8 dots: only the busy / hovered ones show soundings.
- You: a reticle with its nose to the front.
