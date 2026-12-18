#include "PluginProcessor.h"

#include "PluginEditor.h"

using namespace fjaru::ui::params;

const std::vector<Sound>& EkoProcessor::sounds()
{
    static const std::vector<Sound> s {
        // MAP
        linear ("stretch", "Stretch", 25.0f, 400.0f, 100.0f, "%",
                "Every echo's time at once: the traces fly slower (later echoes) or faster. The dots stay; the rings move. Also: the wheel on the empty map.")
            .rollsIn (50.0f, 200.0f).leansTo (100.0f, 0.4f),
        linear ("rotate", "Rotate", -180.0f, 180.0f, 0.0f, "deg",
                "Turns the whole map round the centre: every echo's direction sweeps, front and behind swap. Also: right drag on the empty map."),
        linear ("width", "Width", 0.0f, 200.0f, 100.0f, "%", "How far round the sides the echoes reach (0: all in the middle)."),
        // ECHOES
        percent ("feedback", "Feedback", 30.0f, "How much of each echo comes back (RICOCHET: how much each bounce keeps).").rollsIn (0.0f, 70.0f),
        percent ("air", "Air", 30.0f, "Far echoes lose their highs, like sound through air."),
        percent ("behind", "Behind", 50.0f, "How muffled echoes behind you are, on top of the head's own cues."),
        // SPACE
        percent ("falloff", "Falloff", 100.0f,
                 "How much of the FALLOFF curve (under the tiles) applies: 100 = as drawn, 0 = every dot as loud as its level."),
        percent ("head", "Head", 100.0f,
                 "How strongly the echoes are placed round your head (fjaru-space's head model: best on headphones). 0: plain panning, for speakers.")
            .keepsDefault (0.8f).notOnPads(),
        percent ("diffuse", "Diffuse", 50.0f, "How far the soft dots smear their echo into a wash (a dot's material: Alt + wheel on it)."),
        // TURNS
        percent ("turns", "Turns", 0.0f,
                 "The dots take turns: each STEP, only one dot (in ORDER) echoes what you play. 0: all echo together. 100: strictly "
                 "one at a time. Between: the others quieter."),
        choice ("step", "Step", { "1/16", "1/8", "1/4", "1/2", "1BAR" }, 1, "How long each dot's turn lasts, locked to the song.").notOnPads(),
        choice ("order", "Order", { "AROUND", "OUT", "IN", "BOUNCE", "DICE" }, 0,
                "Who goes next. AROUND: clockwise from the front. OUT: near to far. IN: far to near. BOUNCE: out and back. "
                "DICE: a random dot each step."),
        // SIZE
        choice ("size", "Size", { "1/2", "1", "2", "4" }, 0,
                "How long a trace takes from the centre to the map's edge, in bars (GRID FREE: in seconds).")
            .keepsDefault (0.8f).notOnPads(),
    };
    return s;
}

const juce::StringArray& EkoProcessor::gridNames()
{
    static const juce::StringArray n { "FREE", "1/32", "1/16", "1/8", "1/4", "1/16T", "1/8T" };
    return n;
}

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    addSound (layout, EkoProcessor::sounds());
    addOutput (layout);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { EkoProcessor::kGridId, 1 }, "Grid", EkoProcessor::gridNames(), 2));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { EkoProcessor::kRicochetId, 1 }, "Ricochet", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { EkoProcessor::kStopCutId, 1 }, "Stop cut", true));
    return layout;
}
} // namespace

EkoProcessor::EkoProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout()),
      core (*this, apvts, sounds(), kNumPads),
      falloffCurve (core.addCurve ("falloff", falloffHome(), [] (juce::Random& r) {
          // The dice: a fall from full level, sometimes gentle, sometimes a wall (flat, then a cliff).
          std::vector<fjaru::ui::Curve::Point> p { { 0.0f, 1.0f, 0.0f } };
          if (r.nextFloat() < 0.4f)
          {
              const float x = 0.25f + 0.6f * r.nextFloat();
              p.push_back ({ x, 0.85f + 0.15f * r.nextFloat(), 0.0f });
              p.push_back ({ std::min (1.0f, x + 0.02f + 0.08f * r.nextFloat()), 0.0f, 0.0f });
              p.push_back ({ 1.0f, 0.0f, 0.0f });
          }
          else
          {
              const int n = r.nextInt (3);
              float y = 1.0f;
              for (int k = 1; k <= n; ++k)
              {
                  y *= 0.4f + 0.5f * r.nextFloat();
                  p.push_back ({ float (k) / float (n + 1) + 0.1f * (r.nextFloat() - 0.5f), y, r.nextFloat() - 0.6f });
              }
              p.push_back ({ 1.0f, y * 0.5f * r.nextFloat(), 0.0f });
              p[0].tension = r.nextFloat() - 0.6f;
          }
          return fjaru::ui::Curve::tidy (p);
      }))
{
    core.enableModMatrix (5.0f);
    core.macros().addRollable (roller);
    gridParam = apvts.getRawParameterValue (kGridId);
    ricochetParam = apvts.getRawParameterValue (kRicochetId);
    stopCutParam = apvts.getRawParameterValue (kStopCutId);
    dots.setDefaults(); // a session's own dots replace these when it loads
    pushDots();
    startTimerHz (30);
}

EkoProcessor::~EkoProcessor() { stopTimer(); }

void EkoProcessor::setStateInformation (const void* data, int size)
{
    core.loadState (data, size);
    pushDots();
}

std::vector<fjaru::ui::Curve::Point> EkoProcessor::falloffHome()
{
    return { { 0.0f, 1.0f, -0.45f }, { 1.0f, 0.125f, 0.0f } };
}

Timing EkoProcessor::timingNow() const
{
    const auto& s = sounds();
    auto value = [&] (int i) { return apvts.getParameter (s[size_t (i)].id)->getValue(); };
    return Timing::make (juce::roundToInt (gridParam->load()), s[Size].unit.index (value (Size)), s[Stretch].unit.toUnits (value (Stretch)) / 100.0);
}

void EkoProcessor::pushDots()
{
    auto now = dots.all();
    if (now == lastPushed)
        return;
    eko::DotSet set;
    set.count = std::min (int (now.size()), eko::Engine::kMaxDots);
    for (int i = 0; i < set.count; ++i)
    {
        const auto& d = now[size_t (i)];
        set.dots[size_t (i)] = { d.x, d.y, d.level, d.material, d.id };
    }
    dotFeed.write (set);
    lastPushed = std::move (now);
}

juce::var EkoProcessor::DotsRoller::save() const
{
    juce::Array<juce::var> list;
    for (const auto& d : proc.dots.all())
        list.add (juce::Array<juce::var> { d.x, d.y, d.level, d.material });
    return list;
}

void EkoProcessor::DotsRoller::restore (const juce::var& v)
{
    if (! v.isArray())
        return;
    proc.dots.clear();
    for (const auto& item : *v.getArray())
        if (item.isArray() && item.size() >= 4)
            proc.dots.add ({ float (item[0]), float (item[1]), float (item[2]), float (item[3]) });
    proc.pushDots();
}

void EkoProcessor::DotsRoller::roll (juce::Random& r)
{
    // As many dots as now (a new instance's few: 3..6), anywhere, on the rings.
    const int count = proc.dots.size() >= 2 ? proc.dots.size() : 3 + r.nextInt (4);
    const auto timing = proc.timingNow();
    proc.dots.clear();
    for (int k = 0; k < count; ++k)
    {
        const float a = r.nextFloat() * juce::MathConstants<float>::twoPi;
        const float dist = timing.snapped (0.08f + r.nextFloat() * 0.95f);
        const float material = r.nextFloat() < 0.6f ? 0.0f : r.nextFloat();
        proc.dots.add ({ dist * std::sin (a), dist * std::cos (a), 0.45f + 0.55f * r.nextFloat(), material });
    }
    proc.pushDots();
}

void EkoProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    core.prepare (sampleRate, samplesPerBlock);
    maxBlock = std::max (1, samplesPerBlock);
    engine.prepare (sampleRate, maxBlock);
    transport.reset();
    lastPushed.clear();
    pushDots();
}

bool EkoProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

float EkoProcessor::units (int sound) const noexcept { return sounds()[size_t (sound)].unit.toUnits (core.modValue (sound)); }

int EkoProcessor::choiceIndex (int sound) const noexcept { return sounds()[size_t (sound)].unit.index (core.modValue (sound)); }

void EkoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    core.begin (buffer, midi);
    const int n = buffer.getNumSamples();
    const double fs = getSampleRate();
    const bool cutOn = stopCutParam->load() > 0.5f;

    // A host reset (fjarudaw's clean stop resets its plugins): silent now, input closed.
    if (pendingClear.exchange (false))
    {
        engine.reset();
        if (cutOn)
            engine.closeInput();
    }

    eko::TransportInfo t;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            t.valid = true;
            t.playing = pos->getIsPlaying();
            if (const auto ts = pos->getTimeInSamples())
            {
                t.hasTime = true;
                t.timeSamples = *ts;
            }
            if (const auto ppq = pos->getPpqPosition())
            {
                t.hasPpq = true;
                t.ppq = *ppq;
            }
            if (const auto bpm = pos->getBpm())
                t.bpm = *bpm;
            t.looping = pos->getIsLooping();
            if (const auto loop = pos->getLoopPoints())
            {
                t.loopStartPpq = loop->ppqStart;
                t.loopEndPpq = loop->ppqEnd;
            }
            else
                t.looping = false;
        }
    // STOP CUT: the song stopped (or jumped): the echoes fade out and the input closes (a synth's
    // release must not start new ones); it opens when the input goes quiet or the song plays.
    if (transport.update (t, n, fs) && cutOn)
    {
        engine.cut();
        if (! transport.playing())
            engine.closeInput();
    }
    if (transport.playing() || ! cutOn)
        engine.openInput();

    if (dotFeed.update())
        engine.setDots (dotFeed.latest());
    falloffCurve.pull();

    const double bpm = std::clamp (t.bpm, 20.0, 999.0);
    const auto timing = Timing::make (juce::roundToInt (gridParam->load()), choiceIndex (Size), units (Stretch) / 100.0);
    static constexpr double kStepBeats[] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
    const double stepBeats = kStepBeats[juce::jlimit (0, 4, choiceIndex (Step))];

    eko::EngineParams ep;
    ep.secondsPerDistance = timing.secondsPerDistance (bpm);
    ep.rotateDeg = units (Rotate);
    ep.width = units (Width) / 100.0;
    ep.feedback = units (Feedback) / 100.0;
    ep.air = units (Air) / 100.0;
    ep.behind = units (Behind) / 100.0;
    ep.falloff = units (Falloff) / 100.0;
    ep.head = units (Head) / 100.0;
    ep.diffuse = units (Diffuse) / 100.0;
    ep.turns = units (Turns) / 100.0;
    ep.stepSeconds = stepBeats * 60.0 / bpm;
    ep.order = choiceIndex (Order);
    ep.ricochet = ricochetParam->load() > 0.5f;
    for (int k = 0; k < eko::EngineParams::kFalloffPoints; ++k)
        ep.falloffCurve[size_t (k)] = falloffCurve.shape (float (k) / float (eko::EngineParams::kFalloffPoints - 1));

    // The turns follow the song (step 0 on the song's start); stopped, their own clock.
    if (transport.playing() && t.hasPpq)
        freePhase = t.ppq / stepBeats;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = std::min (maxBlock, n - start);
        ep.stepPos = freePhase;
        // Hits in the input: each one sends a ring out on the map (only while the input is open).
        const juce::int64 clock = liveState.clock.load (std::memory_order_relaxed);
        const float fastUp = 1.0f - std::exp (-1.0f / (0.001f * float (fs))), fastDown = 1.0f - std::exp (-1.0f / (0.03f * float (fs)));
        const float slowUp = 1.0f - std::exp (-1.0f / (0.005f * float (fs))), slowDown = 1.0f - std::exp (-1.0f / (0.3f * float (fs)));
        for (int i = 0; i < len; ++i)
        {
            const float x = std::abs (R != nullptr ? 0.5f * (L[start + i] + R[start + i]) : L[start + i]);
            envFast += (x - envFast) * (x > envFast ? fastUp : fastDown);
            envSlow += (x - envSlow) * (x > envSlow ? slowUp : slowDown);
            if (++sinceHit > int (0.08 * fs) && envFast > 0.003f && envFast > 1.8f * envSlow + 0.001f && engine.isInputOpen())
            {
                liveState.pulses.push ({ clock + i, juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (envFast, -60.0f) / 60.0f) });
                sinceHit = 0;
            }
        }
        engine.process (L + start, R != nullptr ? R + start : nullptr, len, ep);
        freePhase += double (len) / fs / ep.stepSeconds;
        liveState.clock.store (clock + len, std::memory_order_relaxed);
    }

    // The map's live view: where each tap is, how loud its echo, the trace's speed, the beam.
    for (int s = 0; s < eko::Engine::kSlots; ++s)
    {
        const auto tv = engine.tap (s);
        liveState.id[size_t (s)].store (tv.live ? tv.id : 0, std::memory_order_relaxed);
        liveState.tap[size_t (s)].store (tv.distance, std::memory_order_relaxed);
        const float was = liveState.peak[size_t (s)].load (std::memory_order_relaxed);
        liveState.peak[size_t (s)].store (std::max (was, tv.peak), std::memory_order_relaxed); // the editor takes it
    }
    liveState.secondsPerDistance.store (ep.secondsPerDistance, std::memory_order_relaxed);
    liveState.stepPos.store (freePhase, std::memory_order_relaxed);
    liveState.stepSeconds.store (ep.stepSeconds, std::memory_order_relaxed);
    liveState.sampleRate.store (fs, std::memory_order_relaxed);
    liveState.ricochet.store (ep.ricochet, std::memory_order_relaxed);

    core.end (buffer); // MIX (0: dry, 100: dry + the echoes), DELTA, OUT, LIMIT
}

juce::AudioProcessorEditor* EkoProcessor::createEditor() { return new EkoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EkoProcessor(); }
