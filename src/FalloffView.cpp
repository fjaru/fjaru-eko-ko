#include "FalloffView.h"

#include "PluginProcessor.h"
#include "fjaru_ui/PixelFont.h"
#include "fjaru_ui/Style.h"
#include "fjaru_ui/Texture.h"

#include <cmath>

namespace st = fjaru::ui::style;
namespace tx = fjaru::ui::texture;
using fjaru::ui::Curve;

namespace
{
constexpr float kHitPx = 7.0f;
const char* const kHint =
    "FALLOFF: how loud a dot is by its distance from the centre (left: the centre, right: the map's edge and past it).\n"
    "A flat top that drops off a cliff: echoes that stop dead at a distance. A slope: they fade out.\n"
    "Left click: a new point. Drag a point: move it. Right click a point: delete it (an end: the curve back to its start).\n"
    "Right click the curve: straighten it. Wheel on a point: up / down. Wheel on the curve: bend it. Wheel elsewhere:\n"
    "FALLOFF (how much of the curve applies; the lit area is what you hear). Ticks: the dots, lit while they echo.";
} // namespace

FalloffView::FalloffView (EkoProcessor& p) : proc (p), module (p.getFalloff())
{
    setComponentID ("falloffCurve");
    setTooltip (kHint);
    pts = module.points();
    seen = module.version();
}

float FalloffView::amount() const
{
    auto* prm = proc.getCore().state().getParameter ("falloff");
    return prm != nullptr ? prm->getValue() : 1.0f; // percent 0..100 maps 0..1
}

juce::Rectangle<float> FalloffView::plot() const
{
    // Below a one-block title plate; the curve's ends kept off the edges so they can be grabbed.
    return getLocalBounds().toFloat().withTrimmedTop (float (tx::step) + 6.0f).reduced (8.0f, 4.0f);
}

juce::Point<float> FalloffView::toPixels (float x, float y) const
{
    const auto p = plot();
    return { p.getX() + x * p.getWidth(), p.getBottom() - y * p.getHeight() };
}

juce::Point<float> FalloffView::fromPixels (juce::Point<float> s) const
{
    const auto p = plot();
    return { juce::jlimit (0.0f, 1.0f, (s.x - p.getX()) / p.getWidth()), juce::jlimit (0.0f, 1.0f, (p.getBottom() - s.y) / p.getHeight()) };
}

int FalloffView::pointAt (juce::Point<float> s) const
{
    for (int i = 0; i < int (pts.size()); ++i)
        if (toPixels (pts[size_t (i)].x, pts[size_t (i)].y).getDistanceFrom (s) <= kHitPx)
            return i;
    return -1;
}

int FalloffView::segmentAt (juce::Point<float> s) const
{
    const auto m = fromPixels (s);
    const float y = Curve::evaluate (pts, m.x);
    if (std::abs (toPixels (m.x, y).y - s.y) > kHitPx)
        return -1;
    for (int i = 0; i + 1 < int (pts.size()); ++i)
        if (m.x >= pts[size_t (i)].x && m.x <= pts[size_t (i + 1)].x)
            return i;
    return -1;
}

void FalloffView::setPoints (std::vector<Curve::Point> p)
{
    pts = Curve::tidy (std::move (p));
    module.setPoints (pts);
    seen = module.version();
    repaint();
}

void FalloffView::frame (const fjaru::ui::Frame& f)
{
    bool changed = false;
    if (module.version() != seen && dragIndex < 0)
    {
        pts = module.points();
        seen = module.version();
        changed = true;
    }
    if (amount() != shownAmount)
    {
        shownAmount = amount();
        changed = true;
    }
    // The dots: where they sit, how lit they are (the map's glow).
    juce::ignoreUnused (f);
    std::vector<std::pair<float, float>> now;
    for (const auto& d : proc.getDots().all())
        now.push_back ({ std::hypot (d.x, d.y), glowOf ? glowOf (d.id) : 0.0f });
    if (now != ticks)
    {
        ticks = std::move (now);
        changed = true;
    }
    if (changed)
        repaint();
}

void FalloffView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds();
    const juce::Colour main = st::scheme().main, live = st::scheme().live;
    g.fillAll (st::canvas);

    // The title plate (a data probe): 3 px bar, the name.
    const auto title = b.withHeight (tx::block);
    g.setColour (st::button);
    g.fillRect (title);
    g.setColour (main);
    g.fillRect (title.withWidth (3));
    g.setColour (st::light);
    fjaru::ui::pixel::draw (g, "FALLOFF // LEVEL BY DISTANCE", title.withTrimmedLeft (10), juce::Justification::centredLeft, 2);

    const auto p = plot();
    const float amt = amount();
    // The plot: the grid's texture, quiet; lit under the curve as heard (FALLOFF applied).
    tx::paintFine (g, *this, b.withTrimmedTop (tx::step), [&] (int col, int row, juce::Rectangle<float> dot) {
        const float x = (dot.getCentreX() - p.getX()) / p.getWidth();
        const float y = (p.getBottom() - dot.getCentreY()) / p.getHeight();
        const float heard = 1.0f - amt * (1.0f - Curve::evaluate (pts, juce::jlimit (0.0f, 1.0f, x)));
        auto bl = tx::backdrop (col, row, 0);
        bl.colour = main;
        if (x >= 0.0f && x <= 1.0f && y >= 0.0f && y <= heard)
        {
            bl.level = 0.25f + 0.35f * heard;
            bl.alpha = 0.55f;
        }
        else
            bl.alpha *= 0.35f;
        return std::optional<tx::Block> (bl);
    });

    // Distance marks: the centre, half way, the edge.
    g.setColour (st::gridBar);
    for (float x : { 0.0f, 0.5f, 1.0f })
        g.fillRect (std::round (toPixels (x, 0.0f).x), p.getY(), 1.0f, p.getHeight());

    // The dots: a tick at each one's distance, up to the level it gets; lit while it echoes.
    for (const auto& [dist, glow] : ticks)
    {
        const float x = juce::jlimit (0.0f, 1.0f, dist);
        const float heard = 1.0f - amt * (1.0f - Curve::evaluate (pts, x));
        const auto top = toPixels (x, heard), bottom = toPixels (x, 0.0f);
        g.setColour (main.withAlpha (0.5f).interpolatedWith (live, glow));
        g.fillRect (juce::Rectangle<float> (std::round (top.x) - 1.0f, top.y, 2.0f, bottom.y - top.y));
        g.fillRect (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ std::round (top.x), std::round (top.y) }));
    }

    // The curve as drawn (2 px), its points.
    juce::Path path;
    for (int i = 0; i <= 160; ++i)
    {
        const float x = float (i) / 160.0f;
        const auto q = toPixels (x, Curve::evaluate (pts, x));
        if (i == 0)
            path.startNewSubPath (q);
        else
            path.lineTo (q);
    }
    if (hoverSegment >= 0 && hoverPoint < 0)
    {
        juce::Path seg;
        const float x0 = pts[size_t (hoverSegment)].x, x1 = pts[size_t (hoverSegment + 1)].x;
        for (int i = 0; i <= 40; ++i)
        {
            const float x = x0 + (x1 - x0) * float (i) / 40.0f;
            const auto q = toPixels (x, Curve::evaluate (pts, x));
            i == 0 ? seg.startNewSubPath (q) : seg.lineTo (q);
        }
        g.setColour (st::ionCyan);
        g.strokePath (seg, juce::PathStrokeType (3.0f));
    }
    g.setColour (main);
    g.strokePath (path, juce::PathStrokeType (2.0f));
    for (int i = 0; i < int (pts.size()); ++i)
    {
        const auto q = toPixels (pts[size_t (i)].x, pts[size_t (i)].y);
        const auto box = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ std::round (q.x), std::round (q.y) });
        g.setColour (st::canvas);
        g.fillRect (box);
        g.setColour (i == hoverPoint || i == dragIndex ? st::ionCyan : st::light);
        g.drawRect (box, 1.0f);
    }
}

void FalloffView::mouseMove (const juce::MouseEvent& e)
{
    const int pt = pointAt (e.position), seg = pt < 0 ? segmentAt (e.position) : -1;
    if (pt != hoverPoint || seg != hoverSegment)
    {
        hoverPoint = pt;
        hoverSegment = seg;
        repaint();
    }
    if (pt >= 0)
    {
        const auto& q = pts[size_t (pt)];
        setTooltip ("POINT: distance " + juce::String (juce::roundToInt (q.x * 100.0f)) + " % of the way to the edge, level "
                    + juce::String (juce::Decibels::gainToDecibels (q.y, -60.0f), 1) + " DB.\nDrag: move. Right click: delete. Wheel: up / down.");
    }
    else
        setTooltip (kHint);
}

void FalloffView::mouseExit (const juce::MouseEvent&)
{
    hoverPoint = hoverSegment = -1;
    repaint();
}

void FalloffView::mouseDown (const juce::MouseEvent& e)
{
    const int pt = pointAt (e.position);
    if (e.mods.isRightButtonDown())
    {
        if (pt >= 0)
        {
            if (pt == 0 || pt == int (pts.size()) - 1)
                setPoints (module.home()); // an end point: back to the start
            else
            {
                auto p = pts;
                p.erase (p.begin() + pt);
                setPoints (p);
            }
        }
        else if (const int seg = segmentAt (e.position); seg >= 0)
        {
            auto p = pts;
            p[size_t (seg)].tension = 0.0f;
            setPoints (p);
        }
        hoverPoint = hoverSegment = -1;
        return;
    }
    if (pt >= 0)
        dragIndex = pt;
    else if (plot().expanded (4.0f).contains (e.position) && int (pts.size()) < Curve::kMaxPoints)
    {
        const auto m = fromPixels (e.position);
        auto p = pts;
        p.push_back ({ m.x, m.y, 0.0f });
        std::sort (p.begin(), p.end(), [] (const auto& a, const auto& b) { return a.x < b.x; });
        for (int i = 0; i < int (p.size()); ++i)
            if (p[size_t (i)].x == m.x && p[size_t (i)].y == m.y)
                dragIndex = i;
        pts = p;
        module.setPoints (pts);
        seen = module.version();
    }
    dragFrom = e.position;
    repaint();
}

void FalloffView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragIndex < 0 || dragIndex >= int (pts.size()))
        return;
    auto target = e.position;
    if (e.mods.isShiftDown())
        target = dragFrom + (e.position - dragFrom) * 0.2f;
    auto m = fromPixels (target);
    auto p = pts;
    auto& q = p[size_t (dragIndex)];
    const bool end = dragIndex == 0 || dragIndex == int (p.size()) - 1;
    if (! end)
    {
        const float lo = p[size_t (dragIndex - 1)].x + 0.001f, hi = p[size_t (dragIndex + 1)].x - 0.001f;
        q.x = juce::jlimit (lo, hi, m.x);
    }
    q.y = m.y;
    pts = p;
    module.setPoints (pts);
    seen = module.version();
    repaint();
}

void FalloffView::mouseUp (const juce::MouseEvent& e)
{
    dragIndex = -1;
    mouseMove (e);
}

void FalloffView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    float delta = w.isReversed ? -w.deltaY : w.deltaY;
    const float step = delta * (e.mods.isShiftDown() ? 0.04f : 0.28f);
    if (step == 0.0f)
        return;
    if (const int pt = pointAt (e.position); pt >= 0)
    {
        auto p = pts;
        p[size_t (pt)].y = juce::jlimit (0.0f, 1.0f, p[size_t (pt)].y + step * 0.5f);
        setPoints (p);
        return;
    }
    if (const int seg = segmentAt (e.position); seg >= 0)
    {
        auto p = pts;
        p[size_t (seg)].tension = juce::jlimit (-1.0f, 1.0f, p[size_t (seg)].tension + step);
        setPoints (p);
        return;
    }
    if (auto* prm = proc.getCore().state().getParameter ("falloff"))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, prm->getValue() + step));
        prm->endChangeGesture();
    }
}
