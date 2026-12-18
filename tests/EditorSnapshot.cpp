// Renders the editor to PNG files and checks the map's gestures, without a host.
// usage: fjaru_editor_snapshot <out-dir>      (exit code = number of failures)
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "FalloffView.h"
#include "MapSurface.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "fjaru_ui/Editor.h"
#include "fjaru_ui/Texture.h"

#include <cmath>

namespace
{
int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}

void snap (juce::Component& c, const juce::File& dir, const char* name)
{
    const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    const auto f = dir.getChildFile (name);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

bool near (float a, float b, float tol = 1.0e-3f) { return std::abs (a - b) <= tol; }
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    const auto data = outDir.getChildFile ("fjaru-data");
    data.deleteRecursively();
#if JUCE_WINDOWS
    _putenv_s ("FJARU_DATA", data.getFullPathName().toRawUTF8());
#else
    setenv ("FJARU_DATA", data.getFullPathName().toRawUTF8(), 1);
#endif

    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    auto& ep = dynamic_cast<EkoProcessor&> (*proc);
    auto& apvts = ep.getCore().state();
    auto& dots = ep.getDots();
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);

    {
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        for (int i = 0; i < 512; ++i)
            buf.setSample (0, i, 0.5f * std::sin (0.05f * float (i))), buf.setSample (1, i, 0.25f);
        const auto before = buf.getSample (0, 100);
        proc->processBlock (buf, midi);
        check (near (buf.getSample (0, 100), before, 1.0e-6f), "phase 1: the audio passes through untouched");
    }

    check (dots.size() == 3, "a new instance has three dots");

    auto* ed = dynamic_cast<fjaru::ui::Editor*> (proc->createEditorAndMakeActive());
    check (ed != nullptr && ed->getWidth() == 912 && ed->getHeight() == 430, "editor is the tile grid, 912 x 430");
    snap (*ed, outDir, "main_idle.png");

    {
        namespace tx = fjaru::ui::texture;
        bool onGrid = true;
        for (auto* c : ed->getChildren())
        {
            const auto b = c->getBounds();
            if (! c->isVisible() || b.getY() < tx::originY || c->getComponentID() == "dice")
                continue;
            const bool ok = (b.getX() - tx::originX) % tx::step == 0 && (b.getY() - tx::originY) % tx::step == 0
                         && (b.getWidth() + tx::gutter) % tx::step == 0 && (b.getHeight() + tx::gutter) % tx::step == 0;
            if (! ok)
                std::printf ("   off grid: %s %s\n", c->getComponentID().toRawUTF8(), b.toString().toRawUTF8());
            onGrid &= ok;
        }
        check (onGrid, "every control sits on the texture grid");
    }

    auto* map = dynamic_cast<MapSurface*> (ed->getSurface (0));
    check (map != nullptr && map->getWidth() == map->getHeight() && map->getWidth() >= 370, "the map: a square surface top left");
    if (map == nullptr)
        return failures + 1;
    check (map->getBounds().getX() == fjaru::ui::texture::originX, "the map sits at the page's left edge");

    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto ev = [&] (juce::Point<float> pos, juce::ModifierKeys mods) {
        return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, map, map, juce::Time::getCurrentTime(), pos,
                                 juce::Time::getCurrentTime(), 1, false);
    };
    const auto L = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    const auto LS = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    const auto R = juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier);
    const auto c = map->getLocalBounds().toFloat().getCentre();
    const float rad = 0.5f * float (map->getWidth());
    auto dist = [] (const Dots::Dot& d) { return std::hypot (d.x, d.y); };

    // Default: GRID 1/16, SIZE 1/2 BAR: the edge is 8 sixteenths away.
    check (map->synced() && near (map->snapped (0.3f), 0.25f) && near (map->snapped (0.01f), 0.125f), "synced: distances snap to 1/16 rings (never to 0)");
    check (map->timeText (0.375f) == "3/16" && map->timeText (0.5f) == "1/4" && map->timeText (0.4f) == "~3/16", "time text in grid steps, ~ between rings");
    check (map->timeText (dist (dots.get (0))) == "1/8" && map->timeText (dist (dots.get (2))) == "1/4", "the default dots sit on 1/8 and 1/4");

    // ---- add, snap, Shift free ------------------------------------------------------------------
    {
        const auto at = c + juce::Point<float> (0.0f, -0.69f * rad); // straight ahead, between 5/16 and 6/16
        map->mouseDown (ev (at, L));
        map->mouseUp (ev (at, {}));
        check (dots.size() == 4, "left click on empty adds a dot");
        const auto d = dots.get (3);
        check (near (dist (d), 0.75f) && near (d.x, 0.0f) && d.y > 0.0f, "the new dot snaps to the nearest ring (6/16), direction kept");

        const auto at2 = c + juce::Point<float> (0.69f * rad, 0.0f);
        map->mouseDown (ev (at2, LS));
        map->mouseUp (ev (at2, {}));
        check (dots.size() == 5 && near (dots.get (4).x, 0.69f, 0.01f), "Shift: placed off the rings");

        // Drag the new dot: grabbed where it is (no jump), snaps while moving, Shift frees it.
        const auto from = map->screenOf (dots.get (4)) + juce::Point<float> (3.0f, 2.0f);
        map->mouseDown (ev (from, L));
        check (dots.size() == 5, "a click on a dot grabs it (no new dot)");
        map->mouseDrag (ev (from + juce::Point<float> (-40.0f, 0.0f), L));
        check (near (dist (dots.get (4)), map->snapped (dist (dots.get (4)))), "dragging snaps to the rings");
        map->mouseDrag (ev (from + juce::Point<float> (-41.0f, 0.0f), LS));
        check (! near (dist (dots.get (4)), map->snapped (dist (dots.get (4)))), "dragging with Shift: free");
        map->mouseUp (ev (from, {}));
    }

    // ---- wheel: level, material, STRETCH --------------------------------------------------------
    {
        const auto at = map->screenOf (dots.get (3));
        const juce::MouseWheelDetails down { 0.0f, -0.25f, false, false, false };
        map->mouseWheelMove (ev (at, {}), down);
        check (near (dots.get (3).level, 0.93f, 0.005f), "wheel on a dot: its level (7 % a tick)");
        const juce::MouseWheelDetails up { 0.0f, 0.25f, false, false, false };
        map->mouseWheelMove (ev (at, juce::ModifierKeys (juce::ModifierKeys::altModifier)), up);
        check (near (dots.get (3).material, 0.07f, 0.005f) && near (dots.get (3).level, 0.93f, 0.005f), "Alt + wheel on a dot: its material");
        map->mouseDoubleClick (ev (at, L));
        check (dots.get (3).level == 1.0f && dots.get (3).material == 0.0f, "double click a dot: full level, hard");

        const float stretch = map->param ("stretch");
        map->mouseWheelMove (ev (c + juce::Point<float> (-0.9f * rad, 0.9f * rad), {}), up);
        check (map->param ("stretch") > stretch + 20.0f, "wheel on the empty map: STRETCH");
        check (map->timeText (dist (dots.get (0))).startsWith ("~"), "stretched: the dots fall between the rings");
        apvts.getParameter ("stretch")->setValueNotifyingHost (apvts.getParameter ("stretch")->getDefaultValue());
    }

    // ---- right: delete, ROTATE ------------------------------------------------------------------
    {
        const auto empty = c + juce::Point<float> (-0.85f * rad, 0.85f * rad);
        const auto before = map->screenOf (dots.get (0));
        map->mouseDown (ev (empty, R));
        map->mouseDrag (ev (empty + juce::Point<float> (90.0f, 0.0f), R));
        map->mouseUp (ev (empty + juce::Point<float> (90.0f, 0.0f), {}));
        check (near (map->param ("rotate"), 90.0f, 0.5f), "right drag on empty: ROTATE (a degree a pixel)");
        const auto after = map->screenOf (dots.get (0));
        check (near (after.getDistanceFrom (c), before.getDistanceFrom (c), 0.5f) && after.getDistanceFrom (before) > 20.0f,
               "ROTATE turns the dots round the centre (distance kept)");
        // A rotated dot is still grabbed where it is drawn, and moved where the mouse goes.
        const auto grabbed = map->screenOf (dots.get (1));
        check (map->dotAt (grabbed) == 1, "rotated: the dot is hit where it is drawn");
        const auto m = map->mapAt (grabbed);
        check (near (m.x, dots.get (1).x, 0.01f) && near (m.y, dots.get (1).y, 0.01f), "mapAt undoes ROTATE");
        snap (*ed, outDir, "main_rotated.png");
        map->mouseDown (ev (empty, R));
        map->mouseUp (ev (empty, {}));
        check (near (map->param ("rotate"), 0.0f), "right click on empty: ROTATE back to 0");

        const int n = dots.size();
        map->mouseDown (ev (map->screenOf (dots.get (n - 1)), R));
        map->mouseUp (ev (map->screenOf (dots.get (0)), {}));
        check (dots.size() == n - 1, "right click a dot: deleted");
    }

    // ---- full map, save and load ----------------------------------------------------------------
    {
        for (int i = 0; i < 20; ++i)
        {
            const float a = 0.7f * float (i), r = 0.15f + 0.06f * float (i);
            const auto at = c + juce::Point<float> (std::sin (a), -std::cos (a)) * (r * rad);
            if (map->dotAt (at) < 0)
            {
                map->mouseDown (ev (at, LS));
                map->mouseUp (ev (at, {}));
            }
        }
        check (dots.size() == Dots::kMax, "at most 16 dots");
        for (int i = 0; i < dots.size(); i += 3)
        {
            auto d = dots.get (i);
            d.material = 0.3f * float (i % 4);
            d.level = 0.4f + 0.15f * float (i % 5);
            dots.set (i, d);
        }
        apvts.getParameter ("turns")->setValueNotifyingHost (1.0f);
        map->frame ({});
        map->mouseMove (ev (map->screenOf (dots.get (5)), {}));
        snap (*ed, outDir, "main_full.png");
        check (map->getTooltip().startsWith ("DOT 6:"), "hover a dot: its hint says its time and place");

        juce::MemoryBlock saved;
        proc->getStateInformation (saved);
        const auto before = dots.all();
        std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
        other->setStateInformation (saved.getData(), int (saved.getSize()));
        auto& od = dynamic_cast<EkoProcessor&> (*other).getDots();
        bool same = od.size() == int (before.size());
        for (int i = 0; same && i < od.size(); ++i)
            same = near (od.get (i).x, before[size_t (i)].x) && near (od.get (i).y, before[size_t (i)].y)
                && near (od.get (i).level, before[size_t (i)].level) && near (od.get (i).material, before[size_t (i)].material);
        check (same, "the dots are saved with the session and load back");

        dots.clear();
        proc->getStateInformation (saved);
        std::unique_ptr<juce::AudioProcessor> empty (createPluginFilter());
        empty->setStateInformation (saved.getData(), int (saved.getSize()));
        check (dynamic_cast<EkoProcessor&> (*empty).getDots().size() == 0, "an empty map stays empty after loading (no default dots)");
    }

    // ---- the falloff curve -----------------------------------------------------------------------
    {
        auto& fv = dynamic_cast<EkoEditor&> (*ed).getFalloffView();
        namespace tx = fjaru::ui::texture;
        check (fv.isVisible() && fv.getBounds() == tx::cells (12, 8, 12, 4), "FALLOFF's curve under the tiles (12 x 4 blocks)");
        auto& curve = ep.getFalloff();
        auto fev = [&] (juce::Point<float> pos, juce::ModifierKeys mods) {
            return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &fv, &fv, juce::Time::getCurrentTime(), pos,
                                     juce::Time::getCurrentTime(), 1, false);
        };
        const size_t n0 = curve.points().size();
        const auto at = fv.toPixels (0.5f, 0.9f);
        fv.mouseDown (fev (at, L));
        fv.mouseDrag (fev (fv.toPixels (0.55f, 0.95f), L));
        fv.mouseUp (fev (fv.toPixels (0.55f, 0.95f), {}));
        check (curve.points().size() == n0 + 1 && std::abs (fjaru::ui::Curve::evaluate (curve.points(), 0.55f) - 0.95f) < 0.02f,
               "left click on the curve's empty space: a new point, dragged");
        // A wall: full level, then a cliff.
        const auto at2 = fv.toPixels (0.6f, 0.02f);
        fv.mouseDown (fev (at2, L));
        fv.mouseUp (fev (at2, {}));
        snap (*ed, outDir, "main_falloff_wall.png");
        check (fjaru::ui::Curve::evaluate (curve.points(), 0.6f) < 0.1f && fjaru::ui::Curve::evaluate (curve.points(), 0.5f) > 0.8f,
               "a point dragged down after a high one: a sudden drop");
        fv.mouseDown (fev (fv.toPixels (1.0f, fjaru::ui::Curve::evaluate (curve.points(), 1.0f)), R));
        fv.mouseUp (fev (fv.toPixels (1.0f, 0.0f), {}));
        check (curve.points().size() == EkoProcessor::falloffHome().size(), "right click an end point: the curve back to its start");
        const float f0 = apvts.getParameter ("falloff")->getValue();
        apvts.getParameter ("falloff")->setValueNotifyingHost (0.5f);
        fv.mouseWheelMove (fev (fv.toPixels (0.9f, 0.95f), {}), { 0.0f, 0.25f, false, false, false });
        check (apvts.getParameter ("falloff")->getValue() > 0.55f, "wheel on the curve's empty space: FALLOFF");
        apvts.getParameter ("falloff")->setValueNotifyingHost (f0);
    }

    // ---- alive: a hit sends a ring out; a dot lights when it reaches it ----------------------------
    {
        dots.setDefaults();
        ep.pushDots();
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        auto run = [&] (int blocks, bool hit) {
            for (int b = 0; b < blocks; ++b)
            {
                buf.clear();
                if (hit && b == 0)
                    for (int i = 0; i < 200; ++i)
                        buf.setSample (0, i, 0.8f * std::sin (0.3f * float (i))), buf.setSample (1, i, 0.8f * std::sin (0.3f * float (i)));
                proc->processBlock (buf, midi);
            }
        };
        run (40, false);
        fjaru::ui::Frame f;
        f.dt = 1.0f / 60.0f;
        map->frame (f);
        const int before = map->ringsInFlight();
        run (1, true);
        map->frame (f);
        std::printf ("   rings before %d after %d\n", before, map->ringsInFlight());
        check (map->ringsInFlight() == before + 1, "a hit in the input: a ring leaves the centre");
        run (24, false); // ~0.26 s: the ring just past the 1/8 dot (0.25 of the way)
        map->frame (f);
        const int lit = dots.get (0).id;
        check (map->glowOf (lit) > 0.3f, "the 1/8 dot lights when its echo sounds");
        snap (*ed, outDir, "main_live.png");
        run (120, false);
        for (int k = 0; k < 60; ++k)
            map->frame (f);
        check (map->ringsInFlight() == 0 && map->glowOf (lit) == 0.0f, "silence: the rings are gone, nothing glows");
    }

    apvts.getParameter (EkoProcessor::kGridId)->setValueNotifyingHost (0.0f); // FREE
    map->frame ({});
    check (! map->synced() && near (map->snapped (0.33f), 0.33f) && map->timeText (0.25f) == "125 MS", "GRID FREE: no snapping, times in ms");
    dots.setDefaults();
    map->frame ({});
    snap (*ed, outDir, "main_free.png");

    ed->setPage (fjaru::ui::Editor::Page::Mod);
    snap (*ed, outDir, "mod.png");

    delete ed;
    std::printf ("%d failure(s)\n", failures);
    return failures;
}
