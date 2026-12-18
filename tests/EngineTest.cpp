// fjaru-eko-ko's sound, end to end through the processor (DESIGN.md §4, §6).
// usage: eko_engine_test        (exit code = number of failures)
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

#include <chrono>
#include <cmath>

namespace
{
int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}

constexpr double kFs = 48000.0;
constexpr int kBlock = 512;

struct FakeHead final : juce::AudioPlayHead
{
    juce::AudioPlayHead::PositionInfo info;
    bool playing = false;
    double bpm = 120.0;
    juce::int64 time = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (playing);
        p.setBpm (bpm);
        p.setTimeInSamples (time);
        p.setPpqPosition (double (time) / kFs * bpm / 60.0);
        return p;
    }
};

struct Rig
{
    std::unique_ptr<juce::AudioProcessor> proc { createPluginFilter() };
    EkoProcessor& ep = dynamic_cast<EkoProcessor&> (*proc);
    FakeHead head;

    Rig()
    {
        proc->setPlayConfigDetails (2, 2, kFs, kBlock);
        proc->setPlayHead (&head);
        proc->prepareToPlay (kFs, kBlock);
        // A clean slate: one known sound, no extras.
        set ("feedback", 0.0f);
        set ("air", 0.0f);
        set ("behind", 0.0f);
        set ("falloff", 0.0f);
        set ("diffuse", 0.0f);
    }

    void set (const char* id, float unitsValue)
    {
        for (const auto& s : EkoProcessor::sounds())
            if (s.id == id)
            {
                ep.getCore().state().getParameter (id)->setValueNotifyingHost (s.unit.toNorm (unitsValue));
                return;
            }
        auto* p = ep.getCore().state().getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (unitsValue));
    }

    void dots (std::initializer_list<Dots::Dot> list)
    {
        auto& d = ep.getDots();
        d.clear();
        for (auto dot : list)
            d.add (dot);
        ep.pushDots();
    }

    /** Runs input through, returns the output (stereo, interleaved per channel). */
    void run (const std::vector<float>& inL, const std::vector<float>& inR, std::vector<float>& outL, std::vector<float>& outR)
    {
        const int total = int (inL.size());
        outL.assign (size_t (total), 0.0f);
        outR.assign (size_t (total), 0.0f);
        juce::AudioBuffer<float> buf (2, kBlock);
        juce::MidiBuffer midi;
        for (int start = 0; start < total; start += kBlock)
        {
            const int n = std::min (kBlock, total - start);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                buf.setSample (0, i, inL[size_t (start + i)]);
                buf.setSample (1, i, inR[size_t (start + i)]);
            }
            proc->processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
            {
                outL[size_t (start + i)] = buf.getSample (0, i);
                outR[size_t (start + i)] = buf.getSample (1, i);
            }
            if (head.playing)
                head.time += n;
        }
    }

    /** Silence long enough for the parameter glides and the dots to settle. */
    void settle (double seconds = 0.3)
    {
        std::vector<float> z (size_t (seconds * kFs), 0.0f), a, b;
        run (z, z, a, b);
    }
};

std::vector<float> impulse (double seconds)
{
    std::vector<float> v (size_t (seconds * kFs), 0.0f);
    v[0] = 1.0f;
    return v;
}

std::vector<float> noise (double seconds, float amp, int seed = 1)
{
    juce::Random r (seed);
    std::vector<float> v (size_t (seconds * kFs));
    for (auto& x : v)
        x = amp * (2.0f * r.nextFloat() - 1.0f);
    return v;
}

int peakAt (const std::vector<float>& v, int from, int to)
{
    int at = from;
    for (int i = from; i < std::min (to, int (v.size())); ++i)
        if (std::abs (v[size_t (i)]) > std::abs (v[size_t (at)]))
            at = i;
    return at;
}

double energy (const std::vector<float>& v, int from, int to)
{
    double e = 0.0;
    for (int i = std::max (0, from); i < std::min (to, int (v.size())); ++i)
        e += double (v[size_t (i)]) * v[size_t (i)];
    return e;
}

double hfShare (const std::vector<float>& v, int from, int to)
{
    double e = 0.0, h = 0.0;
    for (int i = std::max (1, from); i < std::min (to, int (v.size())); ++i)
    {
        e += double (v[size_t (i)]) * v[size_t (i)];
        const double d = double (v[size_t (i)]) - v[size_t (i - 1)];
        h += d * d;
    }
    return e > 0.0 ? h / e : 0.0;
}

double db (double ratio) { return 10.0 * std::log10 (std::max (1.0e-30, ratio)); }
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::vector<float> L, R;
    // At 120 BPM, SIZE 1/2 bar: distance 1 = 2 beats = 1 s = 48000 samples.

    {
        Rig rig;
        rig.dots ({ { 0.0f, 0.5f, 1.0f, 0.0f } });
        rig.settle();
        const auto in = impulse (1.5);
        rig.run (in, in, L, R);
        const int at = peakAt (L, 1000, int (L.size()));
        std::printf ("   echo at %d (expected 24000), peak %.3f\n", at, L[size_t (at)]);
        check (std::abs (at - 24000) < 60, "a dot at half the map's radius (1/4 note): its echo after 0.5 s");
        check (std::abs (L[size_t (at)]) > 0.3f && energy (L, 1000, 23000) < 1.0e-8, "one clean echo, nothing before it");
        check (std::abs (db (energy (L, 23000, 26000) / energy (R, 23000, 26000))) < 1.0, "straight ahead: as loud left as right");
    }
    {
        Rig rig;
        rig.dots ({ { -0.5f, 0.0f, 1.0f, 0.0f } });
        rig.settle();
        const auto in = impulse (1.0);
        rig.run (in, in, L, R);
        const double lr = db (energy (L, 23000, 26000) / energy (R, 23000, 26000));
        std::printf ("   left dot: L/R %.1f dB\n", lr);
        check (lr > 6.0, "a dot on the left: its echo comes from the left (head model)");
        rig.set ("head", 0.0f);
        rig.settle();
        rig.run (in, in, L, R);
        check (db (energy (L, 23000, 26000) / energy (R, 23000, 26000)) > 15.0, "HEAD 0: a plain pan, hard left");
    }
    {
        double share[2] {};
        for (int k = 0; k < 2; ++k)
        {
            Rig rig;
            rig.set ("behind", 100.0f);
            rig.dots ({ { 0.0f, k == 0 ? 0.5f : -0.5f, 1.0f, 0.0f } });
            rig.settle();
            const auto in = noise (0.2, 0.5f);
            auto padded = in;
            padded.resize (size_t (kFs), 0.0f);
            rig.run (padded, padded, L, R);
            share[k] = hfShare (L, 24000, 24000 + 9000);
        }
        std::printf ("   highs: front %.3f behind %.3f\n", share[0], share[1]);
        check (share[1] < 0.5 * share[0], "a dot behind you sounds duller (BEHIND)");
    }
    {
        Rig rig;
        rig.set ("feedback", 50.0f);
        rig.dots ({ { 0.0f, 0.5f, 1.0f, 0.0f } });
        rig.settle();
        const auto in = impulse (2.0);
        rig.run (in, in, L, R);
        const double first = energy (L, 23500, 25000), second = energy (L, 47500, 49000);
        const double ratio = std::sqrt (second / first);
        std::printf ("   ECHO repeat: %.3f of the first\n", ratio);
        check (ratio > 0.35 && ratio < 0.6, "ECHO, FEEDBACK 50 %: the dot repeats itself at half the level, one trip later");
        check (energy (L, 30000, 46000) < 1.0e-6 * first, "ECHO: nothing between the repeats");

        // A at 0.2 (9600), B at 0.55 (26400), 0.35 apart (16800). ECHO: A repeats on multiples of
        // 9600, B of 26400. RICOCHET: B's echo bounces to A, at 26400 + 16800 = 43200 (no multiple).
        rig.dots ({ { 0.0f, 0.2f, 1.0f, 0.0f }, { 0.0f, 0.55f, 1.0f, 0.0f } });
        rig.settle (3.0);
        rig.run (in, in, L, R);
        const double echoMid = energy (L, 42700, 43700);
        rig.set (EkoProcessor::kRicochetId, 1.0f);
        rig.settle (3.0);
        rig.run (in, in, L, R);
        const double ricMid = energy (L, 42700, 43700);
        std::printf ("   at 0.9 s: echo %.2e ricochet %.2e\n", echoMid, ricMid);
        check (ricMid > 100.0 * echoMid + 1.0e-6, "RICOCHET: the far dot's echo bounces on to the near one (the distance between them later)");
    }
    {
        Rig rig;
        rig.set ("falloff", 100.0f);
        rig.ep.getFalloff().setPoints ({ { 0.0f, 1.0f, 0.0f }, { 0.4f, 1.0f, 0.0f }, { 0.42f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } });
        rig.dots ({ { 0.0f, 0.3f, 1.0f, 0.0f }, { 0.0f, 0.6f, 1.0f, 0.0f } });
        rig.settle();
        const auto in = impulse (1.0);
        rig.run (in, in, L, R);
        const double nearE = energy (L, 14000, 15500), farE = energy (L, 28000, 30000);
        std::printf ("   falloff wall: near %.3e far %.3e\n", nearE, farE);
        check (nearE > 0.1 && farE < 1.0e-9, "FALLOFF curve as a wall: a dot before the cliff at full level, one past it silent");
        rig.set ("falloff", 0.0f);
        rig.settle();
        rig.run (in, in, L, R);
        check (energy (L, 28000, 30000) > 0.1, "FALLOFF 0: the curve does not apply");
    }
    for (int order = 0; order < 5; ++order)
    {
        // Two dots, OUT order: near (0.25: 1/8 note at 120 = 0.25 s) and far (0.5: 0.5 s). STEP 1/4
        // (0.5 s). A click in step 0 should echo only from the dot whose turn step 0 is, one in
        // step 1 only from the other.
        Rig rig;
        rig.set ("turns", 100.0f);
        rig.set ("step", 2.0f);
        rig.set ("order", float (order));
        rig.set (EkoProcessor::kGridId, 0.0f); // FREE: SIZE 1/2 = 0.5 s to distance 1
        rig.head.playing = true;
        rig.dots ({ { 0.0f, 0.5f, 1.0f, 0.0f }, { 0.0f, 1.0f, 1.0f, 0.0f } });
        rig.settle();
        rig.head.time = 0;
        std::vector<float> in (size_t (2 * kFs), 0.0f);
        in[size_t (0.1 * kFs)] = 1.0f; // step 0
        in[size_t (0.6 * kFs)] = 1.0f; // step 1
        rig.run (in, in, L, R);
        auto at = [&] (double s) { return energy (L, int (s * kFs) - 200, int (s * kFs) + 600) + energy (R, int (s * kFs) - 200, int (s * kFs) + 600); };
        // step 0's click: near at 0.35, far at 0.6 (+ the 0.6 click itself: dry, removed by looking at 0.35 / 0.85 / 1.1)
        const double n0 = at (0.35), n1 = at (0.85), f1 = at (1.1);
        std::printf ("   turns order %d: step0 near %.3f | step1 near %.3f far %.3f\n", order, n0, n1, f1);
        check ((n0 > 0.05) != (n1 > 0.05) && (n1 > 0.05) != (f1 > 0.05), "TURNS 100: each step only one dot echoes, the next step the other");
    }
    {
        Rig rig;
        rig.set ("feedback", 80.0f);
        rig.head.playing = true;
        rig.dots ({ { 0.0f, 0.3f, 1.0f, 0.0f }, { 0.4f, -0.2f, 1.0f, 0.5f } });
        rig.settle();
        const auto in = noise (0.5, 0.5f, 3);
        rig.run (in, in, L, R);
        rig.head.playing = false;
        std::vector<float> z (size_t (kFs), 0.0f);
        rig.run (z, z, L, R);
        check (energy (L, 0, 400) > 0.0 && energy (L, 1500, int (kFs)) + energy (R, 1500, int (kFs)) == 0.0,
               "STOP CUT: the echoes fade out in ~10 ms when the song stops, then nothing");
    }
    {
        Rig rig;
        rig.set ("feedback", 100.0f);
        rig.set (EkoProcessor::kRicochetId, 1.0f);
        juce::Random r (11);
        auto& d = rig.ep.getDots();
        d.clear();
        for (int i = 0; i < 16; ++i)
            d.add ({ r.nextFloat() * 1.6f - 0.8f, r.nextFloat() * 1.6f - 0.8f, 1.0f, r.nextFloat() });
        rig.ep.pushDots();
        rig.settle();
        const auto in = noise (10.0, 0.5f, 5);
        const auto t0 = std::chrono::steady_clock::now();
        rig.run (in, in, L, R);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        float peak = 0.0f;
        bool finite = true;
        for (size_t i = 0; i < L.size(); ++i)
        {
            finite &= std::isfinite (L[i]) && std::isfinite (R[i]);
            peak = std::max ({ peak, std::abs (L[i]), std::abs (R[i]) });
        }
        std::printf ("   16 dots, RICOCHET, FEEDBACK 100 %%: peak %.1f, CPU %.1f %% of one core\n", peak, 100.0 * secs / 10.0);
        check (finite && peak < 60.0f, "16 dots, RICOCHET at full FEEDBACK: stays finite and bounded");

        rig.set (EkoProcessor::kRicochetId, 0.0f);
        rig.set ("feedback", 30.0f);
        rig.settle();
        const auto t1 = std::chrono::steady_clock::now();
        rig.run (in, in, L, R);
        std::printf ("   16 dots, ECHO: CPU %.1f %% of one core\n",
                     100.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count() / 10.0);
    }
    {
        Rig rig;
        rig.dots ({ { 0.0f, 0.3f, 1.0f, 0.0f } });
        rig.settle();
        auto& d = rig.ep.getDots();
        const auto in = noise (0.05, 0.5f, 9);
        bool finite = true;
        for (int k = 0; k < 40; ++k)
        {
            auto dot = d.get (0);
            dot.y = 0.2f + 0.02f * float (k % 10);
            d.set (0, dot);
            rig.ep.pushDots();
            rig.run (in, in, L, R);
            for (auto x : L)
                finite &= std::isfinite (x) && std::abs (x) < 4.0f;
        }
        check (finite, "a dot moving every block crossfades cleanly");

        rig.dots ({ { 0.0f, 0.3f, 1.0f, 0.0f }, { 0.3f, 0.0f, 1.0f, 0.0f }, { 0.0f, -0.4f, 1.0f, 0.0f } });
        const auto before = d.all();
        rig.ep.getCore().macros().roll();
        const auto rolled = d.all();
        check (rolled != before && rolled.size() == before.size(), "the dice rolls a new constellation (as many dots)");
        rig.ep.getCore().macros().back();
        auto after = d.all();
        bool same = after.size() == before.size();
        for (size_t i = 0; same && i < after.size(); ++i)
            same = std::abs (after[i].x - before[i].x) < 1.0e-5f && std::abs (after[i].y - before[i].y) < 1.0e-5f;
        check (same, "back brings the dots back");
    }

    std::printf ("%d failure(s)\n", failures);
    return failures;
}
