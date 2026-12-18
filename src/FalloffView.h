#pragma once

#include "fjaru_ui/Curve.h"
#include "fjaru_ui/Surface.h"

class EkoProcessor;

/** FALLOFF's curve (DESIGN.md §5): how loud a dot is by its distance from the centre. Across: the
    centre (left) to the map's edge (right; past the edge, the right end's level). Up: level. A
    plateau that drops off a cliff = echoes that stop dead at a distance; a gentle slope = a fade.
    The FALLOFF tile is how much of it applies (the lit area is what you hear).

    Gestures (as the kit's curve, no modes):
      left click empty      a new point there, dragged (Shift: fine)
      drag a point          moves it between its neighbours; the end points only up / down
      right click a point   deletes it (an end point: the whole curve back to its start)
      right click the curve straightens that segment
      wheel on a point      nudges it up / down;   wheel on the curve: bends that segment
      wheel on empty        FALLOFF (how much of the curve applies)
    Alive: each dot is a tick at its distance, lit while its echo sounds. */
class FalloffView final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    explicit FalloffView (EkoProcessor&);

    void frame (const fjaru::ui::Frame&);
    void paint (juce::Graphics&) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Where the curve is drawn (public for the tests). */
    juce::Rectangle<float> plot() const;
    juce::Point<float> toPixels (float x01, float y01) const;
    /** A dot's glow by its id (the map's), set by the editor. */
    std::function<float (int)> glowOf;

private:
    juce::Point<float> fromPixels (juce::Point<float>) const;
    int pointAt (juce::Point<float>) const;
    int segmentAt (juce::Point<float>) const;
    void setPoints (std::vector<fjaru::ui::Curve::Point>);
    float amount() const; // FALLOFF, 0..1

    EkoProcessor& proc;
    fjaru::ui::CurveModule& module;
    std::vector<fjaru::ui::Curve::Point> pts;
    int seen = -1, hoverPoint = -1, hoverSegment = -1, dragIndex = -1;
    juce::Point<float> dragFrom;
    float shownAmount = -1.0f;
    std::vector<std::pair<float, float>> ticks; // (distance, glow)
};
