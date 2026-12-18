#pragma once

#include <algorithm>
#include <cmath>

namespace fjaru::dsp
{

/** Level floor for detector and curve: just below the 24-bit noise floor (-144 dBFS),
    so boosts of 100+ dB can still tell quiet material from silence. */
constexpr double kMinDb = -150.0;

inline double dbToGain (double db) noexcept { return std::exp (db * 0.11512925464970228); } // ln(10)/20
inline double gainToDb (double g) noexcept  { return g > 0.0 ? 20.0 * std::log10 (g) : kMinDb; }

/** One-pole coefficient for a time constant in ms. 0 ms = instant. */
inline double onePoleCoef (double ms, double sampleRate) noexcept
{
    return ms > 0.0 ? std::exp (-1.0 / (ms * 0.001 * sampleRate)) : 0.0;
}

/** Parameter smoother: two cascaded one-poles. Continuous in value and slope (no clicks),
    including when the target changes mid-flight (automation). */
class ParamSmoother
{
public:
    void prepare (double sampleRate, double timeMs) noexcept { coef = onePoleCoef (timeMs * 0.5, sampleRate); }

    void reset (double v) noexcept { s1 = s2 = target = v; }
    void setTarget (double v) noexcept { target = v; }

    double next() noexcept
    {
        s1 = target + coef * (s1 - target);
        s2 = s1 + coef * (s2 - s1);
        return s2;
    }

    double getTarget() const noexcept { return target; }

private:
    double coef = 0.0, s1 = 0.0, s2 = 0.0, target = 0.0;
};

} // namespace fjaru::dsp
