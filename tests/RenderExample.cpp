// Renders the README's sound example through the processor: a dry phrase, then the same phrase
// through eko-ko's default dots, then TURNS (dice) with more dots, then RICOCHET.
// usage: eko_render_example <out.wav>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

#include <cmath>

namespace
{
constexpr double kFs = 48000.0, kBpm = 120.0;
constexpr int kBlock = 512;
constexpr double kBeat = 60.0 / kBpm;

struct Head final : juce::AudioPlayHead
{
    juce::int64 time = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (true);
        p.setBpm (kBpm);
        p.setTimeInSamples (time);
        p.setPpqPosition (double (time) / kFs / kBeat);
        return p;
    }
};

/** A plucked string (Karplus-Strong), added into out at t seconds. */
void pluck (std::vector<float>& out, double t, double hz, float amp, juce::Random& rnd)
{
    const int n = int (kFs / hz);
    std::vector<float> line (static_cast<size_t> (n));
    for (auto& s : line)
        s = rnd.nextFloat() * 2.0f - 1.0f;
    const int start = int (t * kFs), len = int (0.9 * kFs);
    float prev = 0.0f;
    for (int i = 0; i < len && start + i < int (out.size()); ++i)
    {
        auto& s = line[size_t (i % n)];
        const float y = 0.5f * (s + prev) * 0.996f;
        prev = s;
        s = y;
        out[size_t (start + i)] += amp * y;
    }
}

/** A short noise tick. */
void tick (std::vector<float>& out, double t, float amp, juce::Random& rnd)
{
    const int start = int (t * kFs);
    for (int i = 0; i < int (0.02 * kFs) && start + i < int (out.size()); ++i)
        out[size_t (start + i)] += amp * (rnd.nextFloat() * 2.0f - 1.0f) * std::exp (-float (i) / 250.0f);
}

/** One two-bar phrase, sparse so the echoes have room. */
void phrase (std::vector<float>& out, double t0, juce::Random& rnd)
{
    // (beat, midi note)
    const std::pair<double, int> notes[] { { 0.0, 57 }, { 1.5, 64 }, { 3.0, 62 }, { 4.0, 60 }, { 5.5, 67 }, { 6.5, 64 } };
    for (auto [b, m] : notes)
        pluck (out, t0 + b * kBeat, 440.0 * std::pow (2.0, (m - 69) / 12.0), 0.45f, rnd);
    for (double b : { 0.0, 2.0, 4.0, 6.0, 7.0 })
        tick (out, t0 + b * kBeat, 0.25f, rnd);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outFile (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])
                                       : juce::File::getCurrentWorkingDirectory().getChildFile ("eko-ko-example.wav"));
    std::unique_ptr<juce::AudioProcessor> proc { createPluginFilter() };
    auto& ep = dynamic_cast<EkoProcessor&> (*proc);
    Head head;
    proc->setPlayConfigDetails (2, 2, kFs, kBlock);
    proc->setPlayHead (&head);
    proc->prepareToPlay (kFs, kBlock);

    auto set = [&] (const char* id, float units) {
        for (const auto& s : EkoProcessor::sounds())
            if (s.id == id)
            {
                ep.getCore().state().getParameter (id)->setValueNotifyingHost (s.unit.toNorm (units));
                return;
            }
        auto* p = ep.getCore().state().getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (units));
    };
    auto dots = [&] (std::initializer_list<Dots::Dot> list) {
        ep.getDots().clear();
        for (auto d : list)
            ep.getDots().add (d);
        ep.pushDots();
    };

    // Sections, in bars (2 s each): dry 2, default dots 6, TURNS 6, RICOCHET 6, then the tail.
    const double bar = 4.0 * kBeat;
    const int dryBars = 2, secBars = 6;
    const double total = (dryBars + 3 * secBars) * bar + 4.0;
    juce::Random rnd (7);
    std::vector<float> dry (size_t (total * kFs), 0.0f);
    for (int b = 0; b + 2 <= dryBars + 3 * secBars; b += 2)
        phrase (dry, b * bar, rnd);

    std::vector<float> outL (dry.size()), outR (dry.size());
    juce::AudioBuffer<float> buf (2, kBlock);
    juce::MidiBuffer midi;
    auto run = [&] (int from, int to) {
        for (int start = from; start < to; start += kBlock)
        {
            const int n = std::min (kBlock, to - start);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
                buf.setSample (0, i, dry[size_t (start + i)]), buf.setSample (1, i, dry[size_t (start + i)]);
            proc->processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
                outL[size_t (start + i)] = buf.getSample (0, i), outR[size_t (start + i)] = buf.getSample (1, i);
            head.time += n;
        }
    };
    auto at = [&] (double bars) { return int (bars * bar * kFs); };

    // Dry: the phrase alone.
    for (int i = 0; i < at (dryBars); ++i)
        outL[size_t (i)] = outR[size_t (i)] = dry[size_t (i)];
    head.time = at (dryBars);

    // 1. The default three dots (1/8 front left, 3/16 right, 1/4 behind), some feedback.
    ep.getDots().setDefaults();
    ep.pushDots();
    ep.getCore().state().getParameter ("mix")->setValueNotifyingHost (1.0f); // the echoes at full level
    set ("feedback", 35.0f);
    run (at (dryBars), at (dryBars + secBars));

    // 2. TURNS: six dots round the map take turns, clockwise, one each 1/8.
    dots ({ { -0.6f, 0.4f, 1.0f, 0.0f }, { 0.5f, 0.5f, 0.9f, 0.0f }, { 0.2f, -0.7f, 0.8f, 0.5f },
            { -0.3f, -0.3f, 1.0f, 0.0f }, { 0.8f, -0.1f, 0.9f, 0.3f }, { 0.0f, 0.85f, 0.8f, 0.0f } });
    set ("turns", 100.0f);
    set ("step", 1.0f);  // 1/8
    set ("order", 0.0f); // AROUND
    set ("feedback", 45.0f);
    run (at (dryBars + secBars), at (dryBars + 2 * secBars));

    // 3. RICOCHET: the echoes bounce between the dots.
    set ("turns", 0.0f);
    ep.getCore().state().getParameter (EkoProcessor::kRicochetId)->setValueNotifyingHost (1.0f);
    set ("feedback", 60.0f);
    run (at (dryBars + 2 * secBars), int (dry.size()));

    // Normalise to -1 dBFS, fade the last second.
    float peak = 1.0e-6f;
    for (size_t i = 0; i < outL.size(); ++i)
        peak = std::max ({ peak, std::abs (outL[i]), std::abs (outR[i]) });
    const float g = std::pow (10.0f, -1.0f / 20.0f) / peak;
    const int fade = int (kFs);
    juce::AudioBuffer<float> wav (2, int (outL.size()));
    for (int i = 0; i < wav.getNumSamples(); ++i)
    {
        const float f = std::min (1.0f, float (wav.getNumSamples() - i) / float (fade));
        wav.setSample (0, i, outL[size_t (i)] * g * f);
        wav.setSample (1, i, outR[size_t (i)] * g * f);
    }
    outFile.deleteFile();
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::OutputStream> os (outFile.createOutputStream().release());
    auto writer = fmt.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (kFs).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr)
        return 1;
    writer->writeFromAudioSampleBuffer (wav, 0, wav.getNumSamples());
    std::printf ("wrote %s (%.1f s, peak gain %.2f)\n", outFile.getFullPathName().toRawUTF8(), double (wav.getNumSamples()) / kFs, double (g));
    return 0;
}
