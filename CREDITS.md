# Credits

fjaru-eko-ko stands on other people's work. Thank you.

- **JUCE** (`libs/JUCE`), the framework: AGPLv3 or the JUCE licence (see below).
- **fjaru-ui** (https://github.com/fjaru/fjaru-ui), the shared interface kit (0BSD), and with it:
  - **Rajdhani** font by the Indian Type Foundry: SIL Open Font License 1.1.
  - **ArdourMono** font from the Ardour project, based on Droid Sans Mono (Google): Apache 2.0.
  - `fjaru_vst3_link_abi.h`, shared with fjarudaw (an Ardour fork), keeps Ardour's GPL-2.0-or-later
    header.
  - The VST3 format by Steinberg (its SDK, which JUCE includes): MIT.
- The sound example's plucked strings are the Karplus-Strong algorithm (Kevin Karplus and Alex
  Strong, 1983).

Each component's full licence text ships in its own folder (`libs/JUCE`, and fjaru-ui's
`LICENSES/`).

## What this means in practice

The code written for this project is under **0BSD** (`LICENSE`): do anything with it, no
conditions, no credit required, no rights reserved. Copy it, change it, sell it, relicense it.

The one string attached comes from JUCE, which the plugin is built on. JUCE is free to use under
the **AGPLv3** (or under a paid JUCE licence). So a plugin *built* from this code with free JUCE,
including the zips on the Releases page, is covered by the AGPLv3 as a whole: if you release a
modified build, publish its source too. Want no strings at all? Build it with a JUCE licence, or
take the parts you want (the DSP, the ideas) without JUCE: those are 0BSD.
