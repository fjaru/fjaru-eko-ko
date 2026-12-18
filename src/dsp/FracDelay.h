#pragma once

#include <cmath>
#include <vector>

namespace fjaru::dsp
{

/** Circular buffer with fractional reads (power-of-two size). Write once per sample, then read
    any number of taps "d samples ago" (d >= 0; d = 0 is the sample just written).
    Allocates only in prepare(). */
class FracDelay
{
public:
    void prepare (int maxDelaySamples)
    {
        int size = 4;
        while (size < maxDelaySamples + 4)
            size <<= 1;
        buf.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        w = 0;
    }

    void reset() noexcept
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        w = 0;
    }

    /** Largest delay a read may ask for. */
    double maxDelay() const noexcept { return static_cast<double> (mask - 3); }

    void push (float x) noexcept
    {
        w = (w + 1) & mask;
        buf[static_cast<size_t> (w)] = x;
    }

    float at (int d) const noexcept { return buf[static_cast<size_t> ((w - d) & mask)]; }

    float readLinear (double d) const noexcept
    {
        d = clampDelay (d);
        const int i = static_cast<int> (d);
        const float f = static_cast<float> (d - i);
        const float a = at (i), b = at (i + 1);
        return a + f * (b - a);
    }

    /** 4-point Hermite (cubic): clean for moving reads (ITD, doppler). */
    float readCubic (double d) const noexcept
    {
        d = clampDelay (d);
        int i = static_cast<int> (d);
        float f = static_cast<float> (d - i);
        if (i < 1) // no newer sample to interpolate with: linear
        {
            const float a = at (0), b = at (1);
            return a + f * (b - a);
        }
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

private:
    double clampDelay (double d) const noexcept { return d < 0.0 ? 0.0 : d > maxDelay() ? maxDelay() : d; }

    std::vector<float> buf { 0.0f, 0.0f, 0.0f, 0.0f };
    int mask = 3, w = 0;
};

/** One-pole low-pass, coefficient set directly (y += a * (x - y)). */
struct OnePole
{
    float y = 0.0f;
    float process (float x, float a) noexcept { y += a * (x - y); return y; }
    void reset() noexcept { y = 0.0f; }
    /** Coefficient for a cutoff in Hz (matched to the analog pole). */
    static float coef (double hz, double sampleRate) noexcept
    {
        const double c = 1.0 - std::exp (-2.0 * 3.14159265358979323846 * hz / sampleRate);
        return static_cast<float> (c < 0.0 ? 0.0 : c > 1.0 ? 1.0 : c);
    }
};

/** Light binaural placement for echoes and reflections (no elevation): ITD (in samples,
    applied by the caller as two reads), a far-ear gain and shade, and a shade behind. */
struct LitePan
{
    double itdL = 0.0, itdR = 0.0;  // extra delay per ear, samples
    float gainL = 1.0f, gainR = 1.0f;
    float shadeL = 0.0f, shadeR = 0.0f; // 0..1: how much of the low-passed signal that ear hears

    /** azimuth in degrees (0 = front, + = right), hyper 0..1. */
    static LitePan make (double azDeg, double hyper, double sampleRate) noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        const double a = azDeg * kPi / 180.0;
        const double x = std::sin (a), z = std::cos (a);
        const double lat = std::asin (std::fmax (-1.0, std::fmin (1.0, x)));
        const double itd = (0.0875 / 343.0) * (lat + std::sin (lat)) * (1.0 + 2.0 * hyper) * sampleRate; // samples, signed (+ = right ear leads)
        LitePan p;
        p.itdL = itd > 0.0 ? itd : 0.0;
        p.itdR = itd < 0.0 ? -itd : 0.0;
        const double far = 1.0 - (0.35 + 0.45 * hyper) * std::fabs (x);
        const double shadeFar = std::fabs (x) * (0.55 + 0.4 * hyper);
        const double behind = z < 0.0 ? -z * (0.35 + 0.4 * hyper) : 0.0;
        p.gainL = static_cast<float> (x > 0.0 ? far : 1.0);
        p.gainR = static_cast<float> (x < 0.0 ? far : 1.0);
        p.shadeL = static_cast<float> (std::fmin (1.0, (x > 0.0 ? shadeFar : 0.0) + behind));
        p.shadeR = static_cast<float> (std::fmin (1.0, (x < 0.0 ? shadeFar : 0.0) + behind));
        return p;
    }
};

} // namespace fjaru::dsp
