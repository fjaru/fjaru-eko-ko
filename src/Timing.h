#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

/** How far a trace flies in how long (DESIGN.md §3): SIZE is the time from the centre to the map's
    edge (distance 1), STRETCH scales it, GRID gives the rings (a step in beats; FREE: none, SIZE in
    seconds). Shared by the map (rings, snapping, hints), the dice (new dots) and the engine. */
struct Timing
{
    bool synced = true;
    double stepBeats = 0.25;  // one grid step (FREE: 0)
    double sizeUnits = 2.0;   // SIZE: beats (FREE: seconds)
    double stretch = 1.0;     // STRETCH as a factor
    int gridDen = 16;         // the step as a fraction of a whole note (FREE: 0)

    static constexpr int kGridDen[] = { 0, 32, 16, 8, 4, 24, 12 };
    static constexpr double kSizeBeats[] = { 2.0, 4.0, 8.0, 16.0 };
    static constexpr double kSizeSeconds[] = { 0.5, 1.0, 2.0, 4.0 };

    static Timing make (int gridIndex, int sizeIndex, double stretchFactor)
    {
        Timing t;
        gridIndex = juce::jlimit (0, 6, gridIndex);
        sizeIndex = juce::jlimit (0, 3, sizeIndex);
        t.synced = gridIndex != 0;
        t.gridDen = kGridDen[gridIndex];
        t.stepBeats = t.synced ? 4.0 / t.gridDen : 0.0;
        t.sizeUnits = t.synced ? kSizeBeats[sizeIndex] : kSizeSeconds[sizeIndex];
        t.stretch = stretchFactor;
        return t;
    }

    /** Time units (beats; FREE: seconds) per distance 1. */
    double perDistance() const noexcept { return sizeUnits * stretch; }
    double timeAt (float distance) const noexcept { return double (distance) * perDistance(); }
    /** Seconds per distance 1 at a tempo. */
    double secondsPerDistance (double bpm) const noexcept { return synced ? perDistance() * 60.0 / std::max (20.0, bpm) : perDistance(); }

    /** The distance on the nearest ring (never the centre; FREE: unchanged). */
    float snapped (float distance, float maxDistance = 1.4142f) const noexcept
    {
        if (! synced)
            return distance;
        double n = std::max (1.0, std::round (distance * perDistance() / stepBeats));
        while (n > 1.0 && n * stepBeats / perDistance() > maxDistance)
            n -= 1.0;
        return float (n * stepBeats / perDistance());
    }
};
