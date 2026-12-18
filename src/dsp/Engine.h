#pragma once

#include "dsp/Allpass.h"
#include "dsp/DspUtil.h"
#include "dsp/FracDelay.h"
#include "dsp/Head.h"
#include "Turns.h"

#include <array>
#include <vector>

/** fjaru-eko-ko's echoes (DESIGN.md §4, §6). The input (summed to mono) goes into one delay line; each
    dot reads it as far back as its trace takes, so a dot's distance is its delay.

      first hit   in(t - T_i) x TURNS' gate: was it this dot's turn when that sound left the centre
      ECHO        e_i = LP_i (hit + fb x e_i(t - T_i))                     each dot repeats itself
      RICOCHET    e_i = LP_i (hit + fb x sum_j w_ij e_j(t - D_ij))         echoes bounce between dots
                  (D_ij: the distance between dots i and j; w_ij: nearer and louder dots bounce more,
                  each row sums to 1, so the loop gain is FEEDBACK < 1 and it never runs away)
      LP_i        AIR (far = darker) and BEHIND (behind you = darker), in the loop: each repeat darker
      out         level x FALLOFF -> the material's smear (4 allpasses) -> placed round the head
                  (fjaru-space's Head, mono) blended with a plain pan by HEAD

    A dot that moves crossfades (25 ms) to its new place. Real-time safe: allocates only in prepare(). */
namespace eko
{

using fjaru::dsp::FracDelay;
using fjaru::dsp::ParamSmoother;
using fjaru::dsp::Ramp;

struct DotIn
{
    float x = 0.0f, y = 0.0f, level = 0.0f, material = 0.0f;
    int id = 0;
};

struct DotSet
{
    int count = 0;
    std::array<DotIn, 16> dots {};
};

struct EngineParams
{
    double secondsPerDistance = 1.0; // SIZE x STRETCH at the tempo: the trace's time to distance 1
    double rotateDeg = 0.0;
    double width = 1.0;              // 0..2
    double feedback = 0.3, air = 0.3, behind = 0.5, falloff = 0.4, head = 1.0, diffuse = 0.5;
    /** The falloff curve (level by distance, 0 = the centre .. 1 = the map's edge; past the edge:
        its last value), as a table, and how much of it applies (FALLOFF). */
    static constexpr int kFalloffPoints = 65;
    std::array<float, kFalloffPoints> falloffCurve {};
    double turns = 0.0;              // 0: every dot echoes; 1: only the one whose turn it is
    double stepSeconds = 0.25;       // one turn
    double stepPos = 0.0;            // the song's position in steps at the block's start
    int order = turns::Around;
    bool ricochet = false;
};

class Engine
{
public:
    static constexpr int kMaxDots = 16;
    static constexpr int kSlots = 20; // dots plus a few fading out
    static constexpr double kMaxSeconds = 8.0;

    void prepare (double sampleRate, int maxBlock);
    /** Everything silent (lines, filters, heads). */
    void reset() noexcept;
    void setDots (const DotSet&) noexcept;
    /** Adds the echoes to L and R (R null: mono), n <= maxBlock. L / R hold the input. */
    void process (float* L, float* R, int n, const EngineParams&) noexcept;

    /** STOP CUT: the echoes fade out (~10 ms), then everything is cleared. */
    void cut() noexcept { fadeLeft = fadeLen; }
    /** The input closes (after a stop: leftovers must not start new echoes); it opens again when
        openInput() is called or the input stays quiet for 100 ms. */
    void closeInput() noexcept { inputOpen = false; quietFor = 0; }
    void openInput() noexcept { inputOpen = true; }
    bool isInputOpen() const noexcept { return inputOpen; }

    /** The longest delay a dot can have, seconds. */
    double maxSeconds() const noexcept { return maxDelay / fs; }

    /** What a voice slot is doing (for the map: the tap where the echo really is, how loud). */
    struct TapView
    {
        int id = 0;
        bool live = false;
        float distance = 0.0f; // where its tap is now (gliding toward the dot), map units
        float peak = 0.0f;     // its echo's loudest sample in the last block
    };
    TapView tap (int slot) const noexcept
    {
        const auto& s = slots[size_t (slot)];
        return { s.dot.id, s.live, float (s.cur / std::max (1.0, lastSpd)), s.peak };
    }
    /** The falloff curve's level at a distance (the table, as the engine reads it). */
    static float falloffAt (const EngineParams&, double distance) noexcept;

private:
    struct Slot
    {
        bool active = false, live = false, fresh = true; // live: still sounding (fading out after removal)
        DotIn dot {};
        FracDelay line;          // its echoes e_i (feedback, ricochet)
        ParamSmoother glide;     // its delay, gliding (doppler)
        double xA = 0.0, xB = 0.0; // crossfade: from, to (samples)
        int xfLeft = 0;
        bool xfMode = false;
        double target = 0.0, cur = 0.0;
        float peak = 0.0f;
        Ramp gain, lpCoef, smear, apGain, headMix;
        float lp = 0.0f;
        std::array<fjaru::dsp::Allpass, 4> ap;
        fjaru::dsp::Head head;
        fjaru::dsp::HeadParams headParams;
        float panL = 0.7f, panR = 0.7f, panLPrev = 0.7f, panRPrev = 0.7f;
        double beamAngle = 0.0; // radians, 0 front, + right (the map's direction after ROTATE)
        int rank = -1;          // its place in ORDER (TURNS)
        std::array<ParamSmoother, kSlots> ric; // D_ij in samples
        std::array<float, kSlots> w {};          // w_ij
        bool ricFresh = true;
    };

    double fs = 48000.0;
    int maxBlock = 512, fadeLen = 480, fadeLeft = 0, xfLen = 1200, quietFor = 0;
    double maxDelay = 1.0;
    bool inputOpen = true;
    float inGain = 1.0f;
    fjaru::dsp::FracDelay input;
    std::array<Slot, kSlots> slots;
    std::vector<float> mono[kSlots], hl, hr;
    std::array<float, kSlots> next {};
    double lastSpd = 1.0;
    int turnCount = 0;
};

} // namespace eko
