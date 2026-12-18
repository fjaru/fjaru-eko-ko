#include "Dots.h"

#include <cmath>

namespace
{
const juce::Identifier kDot ("DOT"), kX ("x"), kY ("y"), kLevel ("level"), kMaterial ("material"), kId ("id");
}

int Dots::size() const { return tree().getNumChildren(); }

Dots::Dot Dots::get (int i) const
{
    const auto c = tree().getChild (i);
    Dot d;
    d.x = float (c.getProperty (kX, 0.0f));
    d.y = float (c.getProperty (kY, 0.5f));
    d.level = float (c.getProperty (kLevel, 1.0f));
    d.material = float (c.getProperty (kMaterial, 0.0f));
    d.id = int (c.getProperty (kId, i + 1));
    return d;
}

std::vector<Dots::Dot> Dots::all() const
{
    std::vector<Dot> v;
    for (int i = 0; i < size(); ++i)
        v.push_back (get (i));
    return v;
}

Dots::Dot Dots::clamped (Dot d)
{
    const float r = std::hypot (d.x, d.y);
    if (r > kMaxDistance)
    {
        d.x *= kMaxDistance / r;
        d.y *= kMaxDistance / r;
    }
    d.level = juce::jlimit (0.0f, 1.0f, d.level);
    d.material = juce::jlimit (0.0f, 1.0f, d.material);
    return d;
}

int Dots::add (Dot d)
{
    if (size() >= kMax)
        return -1;
    int id = 1;
    for (int i = 0; i < size(); ++i)
        id = std::max (id, get (i).id + 1);
    juce::ValueTree child (kDot);
    child.setProperty (kId, id, nullptr);
    tree().appendChild (child, nullptr);
    set (size() - 1, d);
    return size() - 1;
}

void Dots::set (int i, Dot d)
{
    auto c = tree().getChild (i);
    if (! c.isValid())
        return;
    d = clamped (d);
    c.setProperty (kX, d.x, nullptr);
    c.setProperty (kY, d.y, nullptr);
    c.setProperty (kLevel, d.level, nullptr);
    c.setProperty (kMaterial, d.material, nullptr);
    if (! c.hasProperty (kId))
        c.setProperty (kId, d.id > 0 ? d.id : i + 1, nullptr);
}

void Dots::remove (int i) { tree().removeChild (i, nullptr); }

void Dots::clear() { tree().removeAllChildren (nullptr); }

void Dots::setDefaults()
{
    clear();
    // SIZE 1/2 BAR: the edge is 8 sixteenths, so 1/8 = 0.25, 3/16 = 0.375, 1/4 = 0.5 of the way out.
    const auto at = [] (float dist, float deg) {
        const float a = juce::degreesToRadians (deg);
        return Dot { dist * std::sin (a), dist * std::cos (a), 1.0f, 0.0f };
    };
    add (at (0.25f, -40.0f));
    add (at (0.375f, 70.0f));
    auto back = at (0.5f, 160.0f);
    back.level = 0.7f;
    back.material = 0.5f;
    add (back);
}
