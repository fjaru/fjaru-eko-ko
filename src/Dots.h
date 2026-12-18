#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

/** The dots on the map (DESIGN.md §3): plugin state, the DOTS child of the parameter tree, so it is
    saved with the session. Map coordinates before ROTATE: x -1 (left) .. 1 (right), y -1 (behind)
    .. 1 (front); the source at 0, 0; distance 1 = the map's edge (SIZE). Message thread only (the
    engine gets a lock-free copy in phase 2). */
class Dots
{
public:
    static constexpr int kMax = 16;
    /** How far from the centre a dot may sit (the map's corner). */
    static constexpr float kMaxDistance = 1.4142f;

    struct Dot
    {
        float x = 0.0f, y = 0.5f;
        float level = 1.0f;    // 0..1: how loud its echo is (the dot's size)
        float material = 0.0f; // 0 hard (a sharp echo) .. 1 soft (smeared into a wash)
        int id = 0;            // stable while the dot lives (the engine follows a dot by it); set by add()
        bool operator== (const Dot&) const = default;
    };

    explicit Dots (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

    int size() const;
    Dot get (int i) const;
    std::vector<Dot> all() const;
    /** A new dot; its index, or -1 when the map is full (kMax). */
    int add (Dot);
    void set (int i, Dot);
    void remove (int i);
    void clear();
    /** A new instance's three dots: 1/8 front left, 3/16 right, 1/4 behind (at SIZE 1/2 BAR). */
    void setDefaults();

    static Dot clamped (Dot);

private:
    juce::ValueTree tree() const { return apvts.state.getOrCreateChildWithName ("DOTS", nullptr); }
    juce::AudioProcessorValueTreeState& apvts;
};
