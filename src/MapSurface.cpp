#include "MapSurface.h"
#include "Turns.h"

#include "PluginProcessor.h"
#include "fjaru_ui/PixelFont.h"
#include "fjaru_ui/Style.h"
#include "fjaru_ui/Texture.h"

#include <cmath>
#include <numeric>

namespace st = fjaru::ui::style;
namespace tx = fjaru::ui::texture;

namespace
{
constexpr float kPi = 3.14159265f;
// The grid's steps as a fraction of a whole note (GRID's choices after FREE).
constexpr float kHitPx = 10.0f;

const char* const kGeneralHint =
    "THE MAP: the space around you seen from above. You are the square in the middle, facing up.\n"
    "The sound shoots out from the centre; when it reaches a dot, that dot echoes. Far = late (the rings are the\n"
    "grid), left / right / behind = where the echo comes from.\n"
    "Left click: a new dot. Drag a dot: move it (snaps to the rings; Shift: free). Right click a dot: delete it.\n"
    "Wheel on a dot: its level. Alt + wheel: hard / soft. Wheel on empty: STRETCH. Right drag on empty: ROTATE\n"
    "(right click: back to 0).";

juce::uint32 hash (juce::uint32 a, juce::uint32 b)
{
    juce::uint32 h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u + (a << 6) + (a >> 2));
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    return h;
}

/** Smooth value noise, about -1..1. */
float valueNoise (float x, float y, juce::uint32 seed)
{
    const float fx = std::floor (x), fy = std::floor (y);
    const int ix = int (fx), iy = int (fy);
    const float tx0 = x - fx, ty0 = y - fy;
    const float sx = tx0 * tx0 * (3.0f - 2.0f * tx0), sy = ty0 * ty0 * (3.0f - 2.0f * ty0);
    auto v = [&] (int a, int b) { return float (hash (juce::uint32 (a) * 73856093u ^ seed, juce::uint32 (b) * 19349663u) & 0xffff) / 32767.5f - 1.0f; };
    const float a = v (ix, iy) + sx * (v (ix + 1, iy) - v (ix, iy));
    const float b = v (ix, iy + 1) + sx * (v (ix + 1, iy + 1) - v (ix, iy + 1));
    return a + sy * (b - a);
}

float fbm (float x, float y, juce::uint32 seed)
{
    return 0.6f * valueNoise (x, y, seed) + 0.28f * valueNoise (2.1f * x + 5.3f, 2.1f * y - 1.7f, seed + 1u)
         + 0.12f * valueNoise (4.3f * x - 3.1f, 4.3f * y + 2.9f, seed + 2u);
}

/** A dashed straight line, pixel steps (the routes of a nav chart). */
void dashedLine (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, float dash, float gap, float thick)
{
    const float len = a.getDistanceFrom (b);
    if (len < 0.5f)
        return;
    const auto dir = (b - a) / len;
    for (float s = 0.0f; s < len; s += dash + gap)
        g.drawLine ({ a + dir * s, a + dir * std::min (len, s + dash) }, thick);
}
} // namespace

MapSurface::MapSurface (EkoProcessor& p) : proc (p), dots (p.getDots()), state (p.getCore().state())
{
    setComponentID ("map");
    setTooltip (kGeneralHint);
}

namespace
{
/** A sound parameter's unit (the host sees 0..1; Params.h), or null for the column's own. */
const fjaru::ui::params::Unit* unitOf (const juce::String& id)
{
    for (const auto& s : EkoProcessor::sounds())
        if (s.id == id)
            return &s.unit;
    return nullptr;
}
} // namespace

float MapSurface::param (const char* id) const
{
    auto* p = state.getParameter (id);
    if (p == nullptr)
        return 0.0f;
    if (const auto* u = unitOf (id))
        return u->kind == fjaru::ui::params::Unit::Kind::Choice ? float (u->index (p->getValue())) : u->toUnits (p->getValue());
    return p->convertFrom0to1 (p->getValue());
}

bool MapSurface::synced() const { return juce::roundToInt (param (EkoProcessor::kGridId)) != 0; }

void MapSurface::setParam (const char* id, float value)
{
    if (auto* p = state.getParameter (id))
    {
        const auto* u = unitOf (id);
        p->setValueNotifyingHost (u != nullptr ? u->toNorm (value) : p->convertTo0to1 (value));
    }
}

void MapSurface::nudgeParam (const char* id, float delta01)
{
    if (auto* p = state.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + delta01));
        p->endChangeGesture();
    }
}

Timing MapSurface::timing() const
{
    return Timing::make (juce::roundToInt (param (EkoProcessor::kGridId)), juce::roundToInt (param ("size")), double (param ("stretch")) / 100.0);
}

double MapSurface::stepBeats() const { return timing().stepBeats; }

double MapSurface::sizeUnits() const { return timing().sizeUnits; }

double MapSurface::timeAt (float distance) const { return timing().timeAt (distance); }

float MapSurface::snapped (float distance) const { return timing().snapped (distance, Dots::kMaxDistance); }

juce::String MapSurface::timeText (float distance) const
{
    const double t = timeAt (distance);
    if (! synced())
        return juce::String (juce::roundToInt (t * 1000.0)) + " MS";
    const int den = timing().gridDen;
    const double steps = t / stepBeats();
    const int n = std::max (1, juce::roundToInt (steps));
    const int g = std::gcd (n, den);
    const juce::String frac = juce::String (n / g) + "/" + juce::String (den / g);
    return (std::abs (steps - n) > 0.02 ? "~" : "") + frac;
}

juce::Point<float> MapSurface::screenOf (const Dots::Dot& d) const
{
    const float a = juce::degreesToRadians (param ("rotate"));
    const float qx = d.x * std::cos (a) + d.y * std::sin (a); // clockwise on screen
    const float qy = -d.x * std::sin (a) + d.y * std::cos (a);
    return centre() + juce::Point<float> (qx, -qy) * radius();
}

juce::Point<float> MapSurface::mapAt (juce::Point<float> screen) const
{
    const auto q = (screen - centre()) / radius();
    const float qx = q.x, qy = -q.y;
    const float a = juce::degreesToRadians (param ("rotate"));
    return { qx * std::cos (a) - qy * std::sin (a), qx * std::sin (a) + qy * std::cos (a) };
}

int MapSurface::dotAt (juce::Point<float> screen) const
{
    int best = -1;
    float bestD = kHitPx;
    for (int i = 0; i < dots.size(); ++i)
    {
        const float d = screenOf (dots.get (i)).getDistanceFrom (screen);
        if (d <= bestD)
        {
            best = i;
            bestD = d;
        }
    }
    return best;
}

juce::String MapSurface::dotText (int i) const
{
    const auto d = dots.get (i);
    const float dist = std::hypot (d.x, d.y);
    const auto s = screenOf (d) - centre();
    // The direction the echo comes from, after ROTATE: 0 = straight ahead, + = right.
    const float deg = juce::radiansToDegrees (std::atan2 (s.x, -s.y));
    juce::String where;
    if (std::abs (deg) < 5.0f)
        where = "STRAIGHT AHEAD";
    else if (std::abs (deg) > 175.0f)
        where = "STRAIGHT BEHIND";
    else
        where = juce::String (juce::roundToInt (std::abs (deg) > 90.0f ? 180.0f - std::abs (deg) : std::abs (deg))) + " DEG "
              + (deg < 0.0f ? "LEFT" : "RIGHT") + (std::abs (deg) > 90.0f ? ", BEHIND YOU" : ", IN FRONT");
    juce::String time = timeText (dist);
    if (synced())
        time << "  (" << juce::roundToInt (timeAt (dist) * 60000.0 / std::max (20.0f, bpm)) << " MS)";
    return "DOT " + juce::String (i + 1) + ":  " + time + "  //  " + where + "  //  LEVEL " + juce::String (juce::roundToInt (d.level * 100.0f))
         + " %  //  " + (d.material < 0.05f ? juce::String ("HARD") : d.material > 0.95f ? juce::String ("SOFT") : "SOFT " + juce::String (juce::roundToInt (d.material * 100.0f)) + " %")
         + "\nDrag: move (Shift: off the rings). Right click: delete. Wheel: level. Alt + wheel: hard / soft. Double click: full, hard.";
}

void MapSurface::updateHint (juce::Point<float> p)
{
    const int i = dragging >= 0 ? dragging : dotAt (p);
    if (i != hover)
    {
        hover = i;
        repaint();
    }
    setTooltip (i >= 0 ? dotText (i) : juce::String (kGeneralHint));
}

float MapSurface::glowOf (int id) const
{
    for (const auto& g : glows)
        if (g.id == id)
            return g.glow;
    return 0.0f;
}

float MapSurface::tapOf (int id, float fallback) const
{
    for (const auto& g : glows)
        if (g.id == id)
            return g.tap;
    return fallback;
}

std::vector<int> MapSurface::ranks() const
{
    const auto all = dots.all();
    const int n = std::min (int (all.size()), 32);
    std::vector<double> ang (static_cast<size_t> (n)), dist (static_cast<size_t> (n));
    std::vector<int> ids (static_cast<size_t> (n)), out (all.size(), 0);
    for (int i = 0; i < n; ++i)
    {
        const auto& d = all[size_t (i)];
        ang[size_t (i)] = turns::angleOf (d.x, d.y, param ("rotate"));
        dist[size_t (i)] = std::hypot (d.x, d.y);
        ids[size_t (i)] = d.id;
    }
    turns::rank (n, ang.data(), dist.data(), ids.data(), juce::roundToInt (param ("order")), out.data());
    return out;
}

float MapSurface::falloffGain (float distance) const
{
    const float c = fjaru::ui::Curve::evaluate (proc.getFalloff().points(), juce::jlimit (0.0f, 1.0f, distance));
    return 1.0f - param ("falloff") / 100.0f * (1.0f - juce::jlimit (0.0f, 1.0f, c));
}

void MapSurface::frame (const fjaru::ui::Frame& f)
{
    bpm = f.bpm;
    // ---- live: the clock between audio blocks, rings, glows, taps, the beam ------------------
    auto& lv = proc.live();
    fs = std::max (1.0, lv.sampleRate.load());
    spd = std::max (1.0e-4, lv.secondsPerDistance.load());
    stepSec = std::max (0.01, lv.stepSeconds.load());
    ricochet = lv.ricochet.load();
    const auto clock = lv.clock.load();
    const double ms = juce::Time::getMillisecondCounterHiRes();
    if (clock != lastClock)
    {
        lastClock = clock;
        lastClockMs = ms;
        lastStep = lv.stepPos.load();
    }
    const double ahead = std::min (0.05, (ms - lastClockMs) * 0.001) * fs; // between blocks: smooth
    nowClock = double (clock) + ahead;
    lv.pulses.popAll ([this] (const EkoProcessor::Live::Pulse& p) {
        if (rings.size() < 32)
            rings.push_back ({ p.at, p.level });
    });
    rings.erase (std::remove_if (rings.begin(), rings.end(), [this] (const Ring& r) { return (nowClock - double (r.at)) / fs / spd > 1.45; }),
                 rings.end());
    const float fall = std::exp (-f.dt / std::max (0.02f, 0.25f * f.beatSeconds()));
    bool glowing = false;
    for (int s = 0; s < int (glows.size()) && s < eko::Engine::kSlots; ++s)
    {
        auto& g = glows[size_t (s)];
        const int id = lv.id[size_t (s)].load();
        const float peak = lv.peak[size_t (s)].exchange (0.0f);
        if (id != g.id)
        {
            g.id = id;
            g.glow = 0.0f;
        }
        g.glow = std::max (g.glow * fall, fjaru::ui::Frame::level01 (peak));
        if (g.glow < 0.01f)
            g.glow = 0.0f;
        g.tap = lv.tap[size_t (s)].load();
        glowing |= g.glow > 0.0f;
    }
    // The turns step on while the song plays or echoes sound; silent and stopped, they rest.
    stepNow = (f.playing || glowing) ? lastStep + ahead / fs / stepSec : lastStep;
    const bool moving = ! rings.empty() || glowing || (param ("turns") > 0.5f && f.playing);

    const std::array<float, 8> now { param ("stretch"), param ("rotate"), param ("size"), param (EkoProcessor::kGridId),
                                     param ("turns"), param ("width"), param ("order"), float (std::floor (stepNow)) };
    auto d = dots.all();
    const int curveVersion = proc.getFalloff().version();
    if (moving || wasMoving || curveVersion != shownCurve || d != shownDots || now != shownParams || f.roll != roll)
    {
        wasMoving = moving;
        shownCurve = curveVersion;
        shownDots = std::move (d);
        shownParams = now;
        roll = f.roll;
        if (hover >= dots.size())
            hover = -1;
        repaint();
    }
}

void MapSurface::buildTerrain (float scale)
{
    const int w = getWidth(), h = getHeight();
    terrain = juce::Image (juce::Image::ARGB, std::max (1, juce::roundToInt (float (w) * scale)), std::max (1, juce::roundToInt (float (h) * scale)), true);
    juce::Graphics g (terrain);
    g.addTransform (juce::AffineTransform::scale (scale));
    const auto c = centre();
    const float R = radius();
    const juce::Colour deep = st::scheme().deep, main = st::scheme().main;

    // The chart's lattice: faint dashed lines.
    g.setColour (deep.withAlpha (0.16f));
    const float cell = float (w) / 6.0f;
    for (int k = 1; k < 6; ++k)
    {
        dashedLine (g, { cell * float (k), 0.0f }, { cell * float (k), float (h) }, 6.0f, 6.0f, 1.0f);
        dashedLine (g, { 0.0f, cell * float (k) }, { float (w), cell * float (k) }, 6.0f, 6.0f, 1.0f);
    }

    // The sea floor: depth = distance from you, rippled by noise, each dot a seamount.
    const auto all = dots.all();
    std::vector<juce::Point<float>> at;
    for (const auto& d : all)
        at.push_back ((screenOf (d) - c) / R);
    const auto seed = juce::uint32 (roll * 7919 + 17);
    auto field = [&] (float x, float y) {
        const float r = std::hypot (x, y);
        // Big slow swells (ridges and basins) plus fine ripple; the depth still grows away from you.
        float f = 0.8f * r + 0.16f * fbm (1.6f * x + 9.0f, 1.6f * y, seed) + 0.05f * fbm (5.0f * x, 5.0f * y - 4.0f, seed + 9u);
        // A few seamounts of the sea itself (the dice moves them).
        for (juce::uint32 m = 0; m < 4; ++m)
        {
            const float mx = float (hash (seed, m) & 0xffff) / 32767.5f - 1.0f, my = float (hash (seed + 5u, m) & 0xffff) / 32767.5f - 1.0f;
            const float d2 = ((x - mx) * (x - mx) + (y - my) * (y - my)) / 0.03f;
            if (d2 < 9.0f)
                f += ((m & 1) ? 0.22f : -0.22f) * std::exp (-d2);
        }
        for (size_t i = 0; i < at.size(); ++i)
        {
            const float sig = 0.06f + 0.06f * all[i].level;
            const float d2 = ((x - at[i].x) * (x - at[i].x) + (y - at[i].y) * (y - at[i].y)) / (sig * sig);
            if (d2 < 9.0f)
                f -= 2.4f * sig * std::exp (-d2);
        }
        return f;
    };
    constexpr float kStep = 3.0f;       // pixels per field sample
    constexpr float kLevel = 0.03f;     // map units between contours
    const int nx = int (float (w) / kStep) + 2, ny = int (float (h) / kStep) + 2;
    std::vector<float> v (size_t (nx * ny));
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            v[size_t (j * nx + i)] = field ((float (i) * kStep - c.x) / R, (float (j) * kStep - c.y) / R);
    juce::Path thin, index;
    for (int j = 0; j + 1 < ny; ++j)
        for (int i = 0; i + 1 < nx; ++i)
        {
            const float a = v[size_t (j * nx + i)], b = v[size_t (j * nx + i + 1)];
            const float d = v[size_t ((j + 1) * nx + i)], e = v[size_t ((j + 1) * nx + i + 1)];
            const float lo = std::min ({ a, b, d, e }), hi = std::max ({ a, b, d, e });
            for (int k = int (std::ceil (lo / kLevel)); float (k) * kLevel <= hi; ++k)
            {
                const float L = float (k) * kLevel;
                const float x0 = float (i) * kStep, y0 = float (j) * kStep;
                juce::Point<float> pts[4];
                int n = 0;
                auto edge = [&] (float va, float vb, juce::Point<float> pa, juce::Point<float> pb) {
                    if ((va < L) != (vb < L) && n < 4)
                        pts[n++] = pa + (pb - pa) * ((L - va) / (vb - va));
                };
                edge (a, b, { x0, y0 }, { x0 + kStep, y0 });
                edge (b, e, { x0 + kStep, y0 }, { x0 + kStep, y0 + kStep });
                edge (e, d, { x0 + kStep, y0 + kStep }, { x0, y0 + kStep });
                edge (d, a, { x0, y0 + kStep }, { x0, y0 });
                auto& path = (k % 5 == 0) ? index : thin;
                for (int s = 0; s + 1 < n; s += 2)
                {
                    path.startNewSubPath (pts[s]);
                    path.lineTo (pts[s + 1]);
                }
            }
        }
    g.setColour (deep.withAlpha (0.26f));
    g.strokePath (thin, juce::PathStrokeType (1.0f));
    g.setColour (deep.withAlpha (0.55f));
    g.strokePath (index, juce::PathStrokeType (1.0f));
}

void MapSurface::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto c = centre();
    const float R = radius();
    const juce::Colour main = st::scheme().main;

    // Deep water: dark, a little light where you are.
    g.fillAll (st::canvas);
    g.setGradientFill (juce::ColourGradient (st::scheme().deep.withAlpha (0.10f), c, st::canvas.withAlpha (0.0f), c + juce::Point<float> (R * 1.1f, 0.0f), true));
    g.fillRect (bounds);

    // The sea floor (cached; rebuilt when the dots, the size, the rotation or the dice change).
    {
        const float scale = float (g.getInternalContext().getPhysicalPixelScaleFactor());
        juce::String key;
        key << getWidth() << "x" << getHeight() << "@" << scale << "/" << int (roll) << "/" << param ("rotate");
        for (const auto& d : dots.all())
            key << ";" << d.x << "," << d.y << "," << d.level;
        if (key != terrainKey)
        {
            buildTerrain (scale);
            terrainKey = key;
        }
        g.drawImage (terrain, bounds);
    }


    // The rings: the grid in time, drawn as pixel dots. Whole beats stronger, bars stronger still.
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (getLocalBounds());
        const bool sync = synced();
        const double perUnit = sizeUnits() * double (param ("stretch")) / 100.0; // time units per distance 1
        const double step = sync ? stepBeats() : 0.1;                           // FREE: every 100 ms
        const float spacing = float (step / perUnit) * R;
        int every = 1;
        while (spacing * float (every) < 6.0f)
            every *= 2;
        for (int k = every; ; k += every)
        {
            const float r = float (k * step / perUnit) * R;
            if (r > R * 1.42f)
                break;
            const double t = k * step;
            const bool bar = sync ? std::abs (t / 4.0 - std::round (t / 4.0)) < 1e-6 : std::abs (t - std::round (t)) < 1e-6;
            const bool beat = sync ? std::abs (t - std::round (t)) < 1e-6 : std::abs (t * 2.0 - std::round (t * 2.0)) < 1e-6;
            // The rings are the truth (the grid in time): exact circles over the sea floor.
            // Beats and bars: dashed (the chart's routes); the steps between: a faint dotted line.
            const float circ = 2.0f * kPi * r;
            const float dash = bar ? 9.0f : beat ? 6.0f : 2.0f, gap = bar ? 4.0f : beat ? 5.0f : 5.0f;
            const int pieces = std::max (8, int (circ / (dash + gap)));
            const float da = 2.0f * kPi / float (pieces), on = da * dash / (dash + gap);
            g.setColour (main.withAlpha (bar ? 0.75f : beat ? 0.5f : 0.4f));
            juce::Path ring;
            for (int q = 0; q < pieces; ++q)
                ring.addCentredArc (c.x, c.y, r, r, 0.0f, float (q) * da, float (q) * da + on, true);
            g.strokePath (ring, juce::PathStrokeType (bar ? 1.6f : beat ? 1.2f : 1.0f));
            // Depth marks on the beats and bars (FREE: half seconds), down right, like soundings.
            if (beat)
            {
                const juce::String label = sync ? (bar ? juce::String (juce::roundToInt (t / 4.0)) + "BAR" : timeText (r / R)) : timeText (r / R);
                const float a = 0.75f * kPi;
                const auto p = c + juce::Point<float> (r * std::sin (a), -r * std::cos (a));
                const int tw = 6 * label.length() + 3;
                const auto box = juce::Rectangle<int> (tw, 11).withCentre (p.toInt());
                g.setColour (st::canvas.withAlpha (0.85f));
                g.fillRect (box);
                g.setColour (main.withAlpha (0.75f));
                fjaru::ui::pixel::draw (g, label, box, juce::Justification::centred, 1);
            }
        }
    }

    // Where things are: front up, left and right, behind down.
    g.setColour (st::textDim.withAlpha (0.55f));
    namespace px = fjaru::ui::pixel;
    const auto b = getLocalBounds();
    px::draw (g, "FRONT", b.withHeight (24), juce::Justification::centred, 2);
    px::draw (g, "BACK", b.withTrimmedTop (b.getHeight() - 24), juce::Justification::centred, 2);
    px::draw (g, "L", b.withWidth (22), juce::Justification::centred, 2);
    px::draw (g, "R", b.withTrimmedLeft (b.getWidth() - 22), juce::Justification::centred, 2);

    const auto all = dots.all();
    const auto inner = bounds.reduced (6.0f);
    const juce::Colour live = st::scheme().live;

    // RICOCHET: the bounces between the dots, faint (brighter while either end sounds).
    if (ricochet)
        for (size_t i = 0; i < all.size(); ++i)
            for (size_t j = i + 1; j < all.size(); ++j)
            {
                const float lit = std::max (glowOf (all[i].id), glowOf (all[j].id));
                g.setColour (st::scheme().deep.withAlpha (0.18f + 0.4f * lit));
                dashedLine (g, inner.getConstrainedPoint (screenOf (all[i])), inner.getConstrainedPoint (screenOf (all[j])), 3.0f, 5.0f, 1.0f);
            }

    // TURNS: each dot's place in ORDER; whose turn it is now (what leaves the centre now goes there).
    const float turnsNow = param ("turns") / 100.0f;
    const int order = juce::roundToInt (param ("order"));
    const auto rk = ranks();
    const int n = int (all.size());
    auto dotOfTurn = [&] (double step) {
        const int who = turns::whoAt ((long long) std::floor (step), n, order);
        for (int i = 0; i < n; ++i)
            if (rk[size_t (i)] == who)
                return i;
        return -1;
    };
    const int upNow = turnsNow > 0.005f && n > 1 ? dotOfTurn (stepNow) : -1;

    // Rings in flight: each hit in the input, going out at the trace's speed. TURNS: the ring dims
    // and a bright arc aims at the dot whose turn it was when the sound left.
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (getLocalBounds());
        for (const auto& ring : rings)
        {
            const double age = (nowClock - double (ring.at)) / fs; // seconds
            const float rr = float (age / spd);                    // map units
            if (rr < 0.0f)
                continue;
            const float px = rr * R;
            const float alpha = ring.level * juce::jlimit (0.0f, 1.0f, 0.95f - 0.5f * rr / 1.42f);
            const int target = upNow >= 0 ? dotOfTurn (stepNow - age / stepSec) : -1;
            float aimAt = 0.0f;
            if (target >= 0)
            {
                const auto s = screenOf (all[size_t (target)]) - c;
                aimAt = std::atan2 (s.x, -s.y);
            }
            const int pts = std::max (16, int (2.0f * kPi * px / 3.0f));
            for (int k = 0; k < pts; ++k)
            {
                const float a = 2.0f * kPi * float (k) / float (pts);
                float aAlpha = alpha;
                if (target >= 0)
                {
                    float diff = std::fmod (std::abs (a - aimAt), 2.0f * kPi);
                    diff = std::min (diff, 2.0f * kPi - diff);
                    aAlpha = diff < 0.3f ? alpha : alpha * (1.0f - 0.85f * turnsNow);
                }
                g.setColour (live.withAlpha (aAlpha));
                g.fillRect (std::round (c.x + px * std::sin (a)) - 1.0f, std::round (c.y - px * std::cos (a)) - 1.0f, 2.0f, 2.0f);
            }
        }
    }

    // The traces: from the centre to each dot, lit while it echoes; the dot whose turn it is now
    // (TURNS) has a solid trace. A live square: where its tap really is while it moves there.
    for (int i = 0; i < n; ++i)
    {
        const auto& d = all[size_t (i)];
        const auto at = screenOf (d);
        const auto p = inner.getConstrainedPoint (at);
        const float lit = glowOf (d.id);
        // A route: dashed; lit while it echoes; solid while it is this dot's turn (TURNS).
        g.setColour (main.withAlpha (0.4f).interpolatedWith (live, 0.8f * lit).withAlpha (0.4f + 0.5f * lit));
        if (i == upNow)
        {
            g.setColour (main.withAlpha (0.4f + 0.5f * turnsNow).interpolatedWith (live, 0.8f * lit));
            g.drawLine ({ c, p }, 1.5f);
        }
        else
            dashedLine (g, c, p, 6.0f, 4.0f, 1.2f);
        const float dist = std::hypot (d.x, d.y);
        const float tap = tapOf (d.id, dist);
        if (dist > 1.0e-4f && std::abs (tap - dist) > 0.004f)
        {
            const auto q = c + (at - c) * (tap / dist);
            g.setColour (live);
            g.fillRect (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ std::round (q.x), std::round (q.y) }));
        }
    }

    // You: a reticle, the nose to the front.
    g.setColour (st::light);
    g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (c), 1.2f);
    g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (c));
    for (int k = 0; k < 4; ++k)
    {
        const float a = float (k) * 0.5f * kPi;
        const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
        g.drawLine ({ c + dir * 8.0f, c + dir * (k == 0 ? 16.0f : 12.0f) }, k == 0 ? 2.0f : 1.0f);
    }

    // The dots: size = level; soft ones carry a scatter of pixels (the smear).
    for (int i = 0; i < int (all.size()); ++i)
    {
        const auto& d = all[size_t (i)];
        const auto at = screenOf (d);
        const bool outside = ! inner.contains (at);
        const auto p = inner.getConstrainedPoint (at);
        const float side = 2.0f * std::round (3.0f + 4.0f * d.level);
        const auto box = juce::Rectangle<float> (side, side).withCentre ({ std::round (p.x), std::round (p.y) });
        if (d.material > 0.02f)
        {
            const int n = 4 + int (28.0f * d.material);
            const float reach = side * 0.5f + 3.0f + 14.0f * d.material;
            for (int k = 0; k < n; ++k)
            {
                const auto h = hash (juce::uint32 (i * 131 + 7), juce::uint32 (k));
                const float a = float (h & 0xffff) / 65535.0f * 2.0f * kPi;
                const float r = side * 0.5f + float ((h >> 16) & 0xff) / 255.0f * (reach - side * 0.5f);
                g.setColour (main.withAlpha (0.85f * (1.0f - (r - side * 0.5f) / std::max (1.0f, reach - side * 0.5f)) + 0.1f));
                g.fillRect (std::round (box.getCentreX() + r * std::cos (a)) - 1.0f, std::round (box.getCentreY() + r * std::sin (a)) - 1.0f, 2.0f, 2.0f);
            }
        }
        const float lit = glowOf (d.id);
        if (lit > 0.0f) // its echo sounding: a glow round it
        {
            g.setColour (live.withAlpha (0.25f + 0.6f * lit));
            g.drawEllipse (box.expanded (3.0f + 8.0f * lit), 1.0f);
            g.setColour (live.withAlpha (0.14f * lit));
            g.fillEllipse (box.expanded (3.0f + 8.0f * lit));
        }
        if (outside || d.level < 0.02f)
        {
            g.setColour (main);
            g.drawEllipse (box, 1.2f);
        }
        else
        {
            // How much the FALLOFF curve leaves of it: dim far down the curve.
            g.setColour (main.withAlpha (0.3f + 0.7f * falloffGain (std::hypot (d.x, d.y))).interpolatedWith (live, 0.7f * lit));
            g.fillEllipse (box);
            g.setColour (main);
            g.drawEllipse (box, 1.2f);
        }
        if (i == hover || i == dragging)
        {
            g.setColour (st::ionCyan);
            g.drawEllipse (box.expanded (4.0f), 1.2f);
        }
        // Its soundings, like a chart's coordinates: the time, then the bearing (and its turn).
        {
            const auto s = at - c;
            int brg = juce::roundToInt (juce::radiansToDegrees (std::atan2 (s.x, -s.y)));
            brg = (brg + 360) % 360;
            juce::String l2 = juce::String (brg).paddedLeft ('0', 3);
            if (turnsNow > 0.005f && n > 1)
                l2 << " T" << (rk[size_t (i)] + 1);
            const bool hot = i == hover || i == dragging || i == upNow || lit > 0.0f;
            const float alpha = hot ? 0.95f : (n > 8 ? 0.0f : 0.65f); // many dots: only the busy ones say where they are
            const int lx = int (box.getRight()) + 4, ly = int (box.getY()) - 14;
            g.setColour ((i == upNow ? st::light : main).withAlpha (alpha).interpolatedWith (live, 0.8f * lit));
            px::draw (g, timeText (std::hypot (d.x, d.y)), lx, ly, 1);
            px::draw (g, l2, lx, ly + 9, 1);
        }
    }

    // The dot under the mouse: its time, bottom left.
    const int shown = dragging >= 0 ? dragging : hover;
    if (shown >= 0 && shown < int (all.size()))
    {
        const auto& d = all[size_t (shown)];
        g.setColour (st::light);
        px::draw (g, timeText (std::hypot (d.x, d.y)), b.reduced (8, 6).withTrimmedTop (b.getHeight() - 30), juce::Justification::centredLeft, 2);
    }
}

void MapSurface::mouseMove (const juce::MouseEvent& e) { updateHint (e.position); }

void MapSurface::mouseExit (const juce::MouseEvent&)
{
    if (dragging < 0 && hover != -1)
    {
        hover = -1;
        repaint();
    }
}

void MapSurface::mouseDown (const juce::MouseEvent& e)
{
    const int hit = dotAt (e.position);
    if (e.mods.isRightButtonDown())
    {
        if (hit >= 0)
        {
            dots.remove (hit);
            hover = -1;
            repaint();
            return;
        }
        rotating = true;
        rotated = false;
        rotateFrom = param ("rotate");
        rotateStart = e.position;
        if (auto* p = state.getParameter ("rotate"))
            p->beginChangeGesture();
        return;
    }
    if (! e.mods.isLeftButtonDown())
        return;
    if (hit >= 0)
    {
        dragging = hit;
        grab = screenOf (dots.get (hit)) - e.position;
    }
    else
    {
        const auto m = mapAt (getLocalBounds().toFloat().getConstrainedPoint (e.position));
        Dots::Dot d { m.x, m.y, 1.0f, 0.0f };
        const float r = std::hypot (d.x, d.y);
        if (! e.mods.isShiftDown() && r > 1.0e-4f)
        {
            const float s = snapped (r) / r;
            d.x *= s;
            d.y *= s;
        }
        dragging = dots.add (d);
        grab = {};
    }
    hover = dragging;
    repaint();
}

void MapSurface::mouseDrag (const juce::MouseEvent& e)
{
    if (rotating)
    {
        const float dx = e.position.x - rotateStart.x;
        rotated |= e.position.getDistanceFrom (rotateStart) > 2.0f;
        float a = rotateFrom + dx * (e.mods.isShiftDown() ? 0.25f : 1.0f);
        a = std::fmod (a + 540.0f, 360.0f) - 180.0f;
        setParam ("rotate", a);
        return;
    }
    if (dragging < 0 || dragging >= dots.size())
        return;
    auto d = dots.get (dragging);
    const auto m = mapAt (getLocalBounds().toFloat().getConstrainedPoint (e.position + grab));
    d.x = m.x;
    d.y = m.y;
    const float r = std::hypot (d.x, d.y);
    if (! e.mods.isShiftDown() && r > 1.0e-4f)
    {
        const float s = snapped (r) / r;
        d.x *= s;
        d.y *= s;
    }
    dots.set (dragging, d);
    updateHint (e.position);
    repaint();
}

void MapSurface::mouseUp (const juce::MouseEvent& e)
{
    if (rotating)
    {
        if (! rotated)
            setParam ("rotate", 0.0f); // a right click on the empty map: ROTATE back to 0
        if (auto* p = state.getParameter ("rotate"))
            p->endChangeGesture();
        rotating = false;
        return;
    }
    dragging = -1;
    updateHint (e.position);
    repaint();
}

void MapSurface::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int hit = dotAt (e.position);
    if (hit < 0 || ! e.mods.isLeftButtonDown())
        return;
    auto d = dots.get (hit);
    d.level = 1.0f;
    d.material = 0.0f;
    dots.set (hit, d);
    updateHint (e.position);
    repaint();
}

void MapSurface::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // The kit's wheel: 0..100 % in ~14 ticks (a tick is 0.25), Shift ~1 % a tick.
    const bool across = e.mods.isAltDown() || std::abs (w.deltaX) > std::abs (w.deltaY);
    float delta = across ? (std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY) : w.deltaY;
    if (w.isReversed)
        delta = -delta;
    const float amount = delta * (e.mods.isShiftDown() ? 0.04f : 0.28f);
    if (amount == 0.0f)
        return;
    const int hit = dotAt (e.position);
    if (hit >= 0)
    {
        auto d = dots.get (hit);
        if (across)
            d.material += amount;
        else
            d.level += amount;
        dots.set (hit, d);
        updateHint (e.position);
        repaint();
        return;
    }
    nudgeParam ("stretch", amount);
}
