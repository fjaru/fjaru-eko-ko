#include "PluginEditor.h"

#include "MapSurface.h"
#include "FalloffView.h"
#include "fjaru_ui/Texture.h"

namespace st = fjaru::ui::style;

EkoEditor::EkoEditor (EkoProcessor& p)
    : Editor (p, p.getCore(), EkoProcessor::sounds(), "fjaru-eko-ko"), falloff (p)
{
    // fjaru-eko-ko's scheme: bone (the dots and traces), ultraviolet (modulation), deep bone, Volt.
    st::setScheme ({ juce::Colour (0xffe8e2d0), juce::Colour (0xff6542ff), juce::Colour (0xff8a8270), st::volt });
    fjaru::ui::texture::setCurrent (fjaru::ui::texture::codec());
    setTileGrid();
    setOnePage();
    auto map = std::make_unique<MapSurface> (p);
    falloff.glowOf = [m = map.get()] (int id) { return m->glowOf (id); };
    setSurface (0, std::move (map));
    setPageSurface (12);

    addSteppedSlider ("size");
    // Titled sections right of the map (columns 12..23): MAP | ECHOES, SPACE | MOVE, SIZE.
    using P = juce::Point<int>;
    const std::vector<P> six { { 0, 1 }, { 2, 1 }, { 4, 1 }, { 6, 1 }, { 8, 1 }, { 10, 1 } };
    addSection ({ { 12, 0, 12, 3 }, 0, 6, { { 0, "Map" }, { 3, "Echoes" } }, six, { { 0, 0, 6, 1 }, { 6, 0, 6, 1 } } });
    addSection ({ { 12, 3, 12, 3 }, 6, 6, { { 0, "Space" }, { 3, "Turns" } }, six, { { 0, 0, 6, 1 }, { 6, 0, 6, 1 } } });
    addSection ({ { 12, 6, 12, 2 }, 12, 1, { { 0, "Size // bars" } }, { P { 0, 1 } }, { { 0, 0, 6, 1 } } });

    addColumnChoice (EkoProcessor::kGridId, "GRID: the tempo rings on the map, and what the dots snap to (Shift while moving: free).\n"
                                            "FREE: no snapping, a ring every 100 ms, SIZE in seconds.");
    addColumnSwitch (EkoProcessor::kRicochetId, "Ricochet",
                     "RICOCHET: a dot sends its echo on to the other dots, so the distance between dots matters too\n"
                     "(a tight cluster rings, scattered dots bounce long rhythms). Off (ECHO): each dot repeats itself.");
    addColumnSwitch (EkoProcessor::kStopCutId, "Stop cut", "STOP CUT: the echoes stop when the song stops (no tails left hanging).");

    // FALLOFF's curve under the tiles (rows 8-11).
    addPageComponent (falloff, juce::Rectangle<int> (12, 8, 12, 4));

    hideLevelGraphs();
    hideProbe();
    // Phase 2 (2026-12-18): everything makes sound; no placeholders left.
}
