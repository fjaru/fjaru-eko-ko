#pragma once

#include "Dots.h"
#include "Timing.h"
#include "fjaru_ui/Surface.h"

/** The map (DESIGN.md §3): the space around you seen from above, the source in the centre, front up
    the screen. Dots echo when the traces from the centre reach them: distance = time (on the
    tempo rings), direction = where the echo comes from.

    - Left click on empty: a new dot. Left drag a dot: move it (snaps to the rings; Shift: free).
    - Right click a dot: delete it. Double click a dot: full level, hard.
    - Wheel over a dot: its level. Alt + wheel (or the horizontal wheel): its material. Shift: fine.
    - Wheel over empty: STRETCH. Right drag on empty: ROTATE; a right click there: ROTATE back to 0.

    Alive (one source, one look; silence is still):
    - a hit in the input sends a ring out from the centre at the trace's speed; it reaches each dot
      exactly when that dot echoes (TURNS: a bright arc aims at the dot whose turn it was);
    - a dot lights up (live colour, a glow round it, its trace line) as loud as its echo, falling
      over a quarter beat;
    - TURNS: each dot's place in ORDER beside it; the dot whose turn it is now has a lit trace;
    - RICOCHET: faint lines between the dots (the bounces);
    - a dot's fill: how much the FALLOFF curve leaves of it (dim = far down the curve). */
class MapSurface final : public fjaru::ui::Surface,
                         public juce::SettableTooltipClient
{
public:
    explicit MapSurface (class EkoProcessor&);

    void frame (const fjaru::ui::Frame&) override;
    void paint (juce::Graphics&) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // ---- geometry and time, public for the tests ---------------------------------------------
    /** Where a dot is drawn (ROTATE applied), in this component's pixels. */
    juce::Point<float> screenOf (const Dots::Dot&) const;
    /** The map point (before ROTATE) under a pixel. */
    juce::Point<float> mapAt (juce::Point<float> screen) const;
    /** The dot under a pixel, or -1. */
    int dotAt (juce::Point<float> screen) const;
    /** The distance on the nearest ring (synced grid; FREE: unchanged). */
    float snapped (float distance) const;
    /** How long the trace takes to reach this distance, in beats (FREE: in seconds). */
    double timeAt (float distance) const;
    /** The time as the grid says it ("3/16", "~3/16" between rings; FREE: "375 MS"). */
    juce::String timeText (float distance) const;
    /** How lit a dot is now (its echo, falling over a quarter beat), by its id. */
    float glowOf (int id) const;
    /** Rings in flight (the tests). */
    int ringsInFlight() const noexcept { return int (rings.size()); }
    float param (const char* id) const;
    bool synced() const;

private:
    void setParam (const char* id, float value);
    void nudgeParam (const char* id, float delta01);
    void updateHint (juce::Point<float>);
    juce::String dotText (int index) const;
    Timing timing() const;
    double stepBeats() const;  // one grid step in beats
    double sizeUnits() const;  // SIZE in beats (FREE: seconds)
    float radius() const { return 0.5f * float (getWidth()); }
    juce::Point<float> centre() const { return getLocalBounds().toFloat().getCentre(); }

    class EkoProcessor& proc;
    Dots& dots;
    juce::AudioProcessorValueTreeState& state;
    // Live (frame): rings in flight, each dot's glow and tap, the clock between audio blocks.
    struct Ring
    {
        juce::int64 at = 0;
        float level = 0.0f;
    };
    std::vector<Ring> rings;
    struct Glow
    {
        int id = 0;
        float glow = 0.0f, tap = 0.0f;
    };
    std::array<Glow, 20> glows {};
    float tapOf (int id, float fallback) const;
    double nowClock = 0.0, fs = 48000.0, spd = 1.0, stepNow = 0.0, stepSec = 0.25;
    juce::int64 lastClock = -1;
    double lastClockMs = 0.0, lastStep = 0.0;
    bool ricochet = false;
    /** The sea floor: decorative contour lines (marching squares over a noise field, each dot a
        seamount), drawn once into an image and kept until the dots, the size or the dice change. */
    void buildTerrain (float scale);
    juce::Image terrain;
    juce::String terrainKey;
    /** How much of a dot the FALLOFF curve leaves (0..1). */
    float falloffGain (float distance) const;
    float bpm = 120.0f;
    juce::uint32 roll = 0;
    int hover = -1, dragging = -1;
    juce::Point<float> grab; // a grabbed dot's offset from the mouse: no jump
    bool rotating = false, rotated = false;
    float rotateFrom = 0.0f;
    juce::Point<float> rotateStart;
    std::vector<Dots::Dot> shownDots;
    std::array<float, 8> shownParams {};
    /** TURNS: each dot's place in ORDER (by index in dots.all()), and how many take turns. */
    std::vector<int> ranks() const;
    int shownCurve = -1;
    bool wasMoving = false;
};
