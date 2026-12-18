#pragma once

#include "dsp/DspUtil.h"
#include "dsp/FracDelay.h"

#include <array>

namespace fjaru::dsp
{

/** Linear ramp to a per-block target: continuous, reaches the target at the end of the block. */
struct Ramp
{
    double v = 0.0, target = 0.0, inc = 0.0;
    void snap (double t) noexcept { v = target = t; inc = 0.0; }
    void set (double t, int n) noexcept { target = t; inc = n > 0 ? (t - v) / n : 0.0; if (n <= 0) v = t; }
    double next() noexcept
    {
        v += inc;
        if ((inc > 0.0 && v > target) || (inc < 0.0 && v < target))
            v = target;
        return v;
    }
};

/** Where the dot is, and how the head hears it (fjaru-space.md §2). */
struct HeadParams
{
    double azimuthDeg = 0.0, elevationDeg = 0.0, distance = 0.4;
    double widthDeg = 60.0, hyper = 0.35, air = 0.5, doppler = 0.3;
};

/** The dot's placement: a structural binaural head (Brown-Duda): ITD, head shadow, pinna and
    shoulder reflections, a shade behind, distance (level, air, doppler) and an "in your head"
    zone near the centre where the input's own stereo returns.

    Stereo in, stereo out. The input's mid sits at the dot; its side is spread to -/+ width/2
    (inverted on the right), so mono material never combs and width 0 is a point.
    Real-time safe: allocates only in prepare(). */
class Head
{
public:
    static constexpr double kMaxDopplerMs = 30.0;
    static constexpr int kPinnaTaps = 5;
    static constexpr int kSources = 3; // mid at the dot, side at -/+ width/2

    void prepare (double sampleRate);
    void reset() noexcept;

    /** Snap every smoother to these parameters (no glide on the next block). */
    void snapTo (const HeadParams& p) noexcept;

    /** In place, n samples. Parameters glide from the previous block's. */
    void process (float* l, float* r, int n, const HeadParams& p) noexcept;

    /** 0..1: how lateral the sound is right now (for the activity ring). */
    float getLaterality() const noexcept { return laterality; }
    /** Current doppler delay change, samples per sample (pitch bend amount). */
    float getDopplerRate() const noexcept { return dopplerRate; }

private:
    struct EarTargets
    {
        double offset = 0.0, gain = 0.0, alpha = 1.0, pinnaW = 0.0, shoulderG = 0.0, shoulderTau = 0.0, behind = 0.0;
        std::array<double, kPinnaTaps> tau {};
    };

    struct Ear
    {
        ParamSmoother offset;
        Ramp gain, alpha, pinnaW, shoulderG, shoulderTau, behind;
        std::array<Ramp, kPinnaTaps> tau;
        // Head-shadow shelf (bilinear one-pole/one-zero) and the behind shade.
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        OnePole shade;
    };

    struct Source
    {
        FracDelay line;
        std::array<Ear, 2> ear;
    };

    EarTargets targetsFor (int source, int ear, const HeadParams& p) const noexcept;
    void setShadow (Ear& e, double alpha) const noexcept;
    double airCoefFor (const HeadParams& p) const noexcept;

    double fs = 48000.0;
    std::array<Source, kSources> src;
    std::array<OnePole, 2> airLp;
    Ramp airCoef;
    float shadeCoef = 0.3f;
    float laterality = 0.0f, dopplerRate = 0.0f;
    double lastOffset = 0.0;
    int sideHold = 0; // samples the side sources stay on after the last side signal
};

} // namespace fjaru::dsp
